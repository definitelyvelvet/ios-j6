/* SPDX-License-Identifier: GPL-2.0-only
 * Galaxy J6 (j6lte, Exynos7870) EL1/MMU-off XNU loader.
 * Adapted from the a5xelte loader (orhunnx/ios-a5xelte shim/a5xelte/xnu_boot.c):
 * same SWEETXNU v1 payload and boot_args contract; J6 RAM window, watchdog,
 * log page and an on-screen progress console instead of the A5 DECON handoff.
 */
#include <stdint.h>
#include "../fdt.h"
#include "j6con.h"
#include "lz4.h"

/* RAM given to XNU: free DRAM between the GNSS reservation (ends 0xb8000000)
 * and dram_init (0xeffff000). 894 MiB, no reserved-memory node inside. */
#define RAM_BASE 0xb8000000UL
#define RAM_END  0xefe00000UL
#define LOG_BASE 0x46801000UL
#define WDT      0x10170000UL     /* exynos7-wdt: WTCON +0, WTDAT +4, WTCNT +8 */
#define PAGE_SIZE 4096UL
/* S-Boot rejects large ramdisks ("invalid ramdisk length"), so the payload
 * may arrive LZ4-compressed ("J6LZ4PL1") and is unpacked here first. Free DRAM:
 * above the video/scaler reservations (end 0x89400000) and S-Boot's ECT
 * (0x90000000+0x14000), below mfc_nfw (0xae600000). */
#define UNPACK_BASE 0xa0000000UL
#define UNPACK_END  0xae000000UL
#define BOOT_LINE_LENGTH 608

static const struct { char magic[8]; uint64_t base, end; } j6_ram_contract
    __attribute__((used)) = { { 'J', '6', 'X', 'R', 'A', 'M', '0', '1' }, RAM_BASE, RAM_END };

struct payload_seg { uint64_t vmaddr, vmsize, file_off, file_size; };
struct payload {
    char magic[8];
    uint32_t version, nsegs;
    uint64_t virt_base, entry_va, adt_off, adt_size, kernel_end;
    uint64_t phys_base, mem_size;
    char cmdline[BOOT_LINE_LENGTH];
    struct payload_seg segs[];
};
struct boot_video { uint64_t v_baseAddr, v_display, v_rowBytes, v_width, v_height, v_depth; };
struct boot_args {
    uint16_t Revision, Version;
    uint64_t virtBase, physBase, memSize, topOfKernelData;
    struct boot_video Video;
    uint32_t machineType;
    uint64_t deviceTreeP;
    uint32_t deviceTreeLength;
    char CommandLine[BOOT_LINE_LENGTH];
    uint64_t bootFlags, memSizeActual;
};
_Static_assert(__builtin_offsetof(struct payload, segs) == 0x2a8, "payload layout");
_Static_assert(__builtin_offsetof(struct boot_args, CommandLine) == 108, "boot_args layout");
_Static_assert(sizeof(struct boot_args) == 736, "boot_args size");

static void wdt_keepalive(void)
{
    volatile uint32_t *w = (volatile uint32_t *)WDT;
    if (w[0] & (1U << 5)) {                 /* only if S-Boot left it enabled */
        uint32_t count = w[1] & 0xffffU;
        w[2] = count ? count : 0xffffU;
        __asm__ volatile("dsb sy" ::: "memory");
    }
}

static void zero_bytes(uintptr_t dst, uint64_t size)
{
    if (!(dst & 7)) {
        volatile uint64_t *w = (volatile uint64_t *)dst;
        while (size >= 8) { if (!(size & 0xffffU)) wdt_keepalive(); *w++ = 0; size -= 8; }
        dst = (uintptr_t)w;
    }
    volatile uint8_t *d = (volatile uint8_t *)dst;
    for (uint64_t i = 0; i < size; ++i) d[i] = 0;
}

static void copy_bytes(uintptr_t dst, uintptr_t src, uint64_t size)
{
    if (!((dst | src) & 7)) {
        volatile uint64_t *dw = (volatile uint64_t *)dst;
        volatile const uint64_t *sw = (volatile const uint64_t *)src;
        while (size >= 8) { if (!(size & 0xffffU)) wdt_keepalive(); *dw++ = *sw++; size -= 8; }
        dst = (uintptr_t)dw; src = (uintptr_t)sw;
    }
    volatile uint8_t *d = (volatile uint8_t *)dst;
    volatile const uint8_t *s = (volatile const uint8_t *)src;
    for (uint64_t i = 0; i < size; ++i) d[i] = s[i];
}

static void clean_bytes(uintptr_t start, uintptr_t end)
{
    uint64_t ctr; __asm__ volatile("mrs %0, CTR_EL0" : "=r"(ctr));
    uintptr_t line = 4UL << ((ctr >> 16) & 0xf);
    for (uintptr_t p = start & ~(line - 1); p < end; p += line) {
        if (!(p & 0xffffU)) wdt_keepalive();
        __asm__ volatile("dc cvac, %0" :: "r"(p) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

static int magic_ok(const char *v)
{
    const char *want = "SWEETXNU";
    for (unsigned i = 0; i < 8; ++i) if (v[i] != want[i]) return 0;
    return 1;
}
static uintptr_t align_page(uintptr_t v) { return (v + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1); }

static void ok(const char *s)  { con_color(0xff40ff60U); con_puts("[ OK ] "); con_color(0xffffffffU); con_puts(s); }
static void bad(const char *s) { con_color(0xffff4040U); con_puts("[FAIL] "); con_puts(s); con_puts("\n       rebooting to TWRP in 5 s\n"); con_flush(); }
static void kv(const char *k, uint64_t v) { con_puts(k); con_hex(v, 9); con_putc('\n'); }

uintptr_t j6_prepare_xnu(uintptr_t fdt, volatile uint64_t *log)
{
    con_init();
    con_color(0xff40c0ffU); con_puts("\n  iOS port for Galaxy J6 - XNU loader\n\n");
    ok("loader running at EL1\n");

    volatile uint32_t *wdt = (volatile uint32_t *)WDT;
    log[21] = wdt[0];
    wdt[0] = (uint32_t)log[21] & ~((1U << 5) | 1U);   /* stop S-Boot's watchdog, if any */
    __asm__ volatile("dsb sy" ::: "memory");
    log[22] = wdt[0];
    kv("watchdog WTCON before ", log[21]);

    uint64_t rd_start, rd_end;
    log[10] = (uint64_t)-1;
    if (!fdt_chosen_u64(fdt, "linux,initrd-start", &rd_start) ||
        !fdt_chosen_u64(fdt, "linux,initrd-end", &rd_end) ||
        rd_start < 0x40000000ULL || rd_end <= rd_start || rd_end > RAM_BASE) {
        bad("no initrd (payload) in the FDT\n"); return 0;
    }
    log[11] = rd_start; log[12] = rd_end;
    {
        const volatile char *m = (const volatile char *)(uintptr_t)rd_start;
        const char *want = "J6LZ4PL1";
        int lz = rd_end - rd_start > 32;
        for (int i = 0; lz && i < 8; i++) if (m[i] != want[i]) lz = 0;
        if (lz) {
            uint64_t raw = 0, comp = 0;      /* byte reads: rd_start may be unaligned */
            for (int i = 7; i >= 0; i--) {
                raw = (raw << 8) | (uint8_t)m[8 + i];
                comp = (comp << 8) | (uint8_t)m[16 + i];
            }
            ok("compressed payload, "); con_dec(comp); con_puts(" -> "); con_dec(raw);
            con_puts(" bytes\n       unpacking (takes a few seconds)...\n"); con_flush();
            if (comp > rd_end - rd_start - 32 || raw > UNPACK_END - UNPACK_BASE) {
                bad("LZ4 header sizes invalid\n"); return 0;
            }
            long got = j6_lz4_decode((const uint8_t *)(uintptr_t)(rd_start + 32), comp,
                                     (uint8_t *)UNPACK_BASE, raw, wdt_keepalive);
            log[25] = (uint64_t)got;
            if (got != (long)raw) { bad("LZ4 decode failed\n"); return 0; }
            rd_start = UNPACK_BASE; rd_end = UNPACK_BASE + raw;
            ok("unpacked to "); con_hex(rd_start, 9); con_putc('\n'); con_flush();
        }
    }
    ok("payload at "); con_hex(rd_start, 9); con_puts("\n       size "); con_dec(rd_end - rd_start); con_puts(" bytes\n");

    const struct payload *p = (const struct payload *)(uintptr_t)rd_start;
    uint64_t length = rd_end - rd_start;
    log[10] = (uint64_t)-2;
    if (length < sizeof(*p) || !magic_ok(p->magic) || p->version != 1 ||
        !p->nsegs || p->nsegs > 32 ||
        __builtin_offsetof(struct payload, segs) + p->nsegs * sizeof(struct payload_seg) > length ||
        p->adt_off > length || p->adt_size > length - p->adt_off) {
        bad("payload header (SWEETXNU) invalid\n"); return 0;
    }
    log[10] = (uint64_t)-3;
    if (p->phys_base < RAM_BASE || p->phys_base >= RAM_END ||
        !p->mem_size || p->mem_size > RAM_END - p->phys_base ||
        p->entry_va < p->virt_base || p->kernel_end < p->virt_base) {
        bad("payload RAM range outside the J6 window\n"); return 0;
    }
    log[13] = p->phys_base; log[14] = p->mem_size;
    uintptr_t memory_end = p->phys_base + p->mem_size;
    uintptr_t kernel_end = p->phys_base + (p->kernel_end - p->virt_base);
    if (kernel_end >= memory_end) { bad("kernel larger than RAM\n"); return 0; }
    ok("payload header valid, "); con_dec(p->nsegs); con_puts(" segments\n");
    kv("       RAM base ", p->phys_base);
    kv("       RAM size ", p->mem_size);
    con_flush();

    for (uint32_t i = 0; i < p->nsegs; ++i) {
        const struct payload_seg *s = &p->segs[i];
        if (s->vmaddr < p->virt_base || s->file_size > s->vmsize ||
            s->file_off > length || s->file_size > length - s->file_off ||
            s->vmsize > p->mem_size || s->vmaddr - p->virt_base > p->mem_size - s->vmsize) {
            bad("bad segment\n"); return 0;
        }
        uintptr_t dst = p->phys_base + (s->vmaddr - p->virt_base);
        log[18] = i + 1;
        copy_bytes(dst, rd_start + s->file_off, s->file_size);
        zero_bytes(dst + s->file_size, s->vmsize - s->file_size);
        clean_bytes(dst, dst + s->vmsize);
    }
    log[10] = 4;
    ok("segments copied\n");

    uintptr_t adt_pa = kernel_end;
    uintptr_t ba_pa = align_page(adt_pa + p->adt_size);
    if (ba_pa + PAGE_SIZE > memory_end || ba_pa < adt_pa) { bad("no room for ADT\n"); return 0; }
    copy_bytes(adt_pa, rd_start + p->adt_off, p->adt_size);
    zero_bytes(ba_pa, PAGE_SIZE);
    volatile struct boot_args *ba = (volatile struct boot_args *)ba_pa;
    ba->Revision = 2;
    ba->Version = 2;
    ba->virtBase = p->virt_base;
    ba->physBase = p->phys_base;
    ba->memSize = p->mem_size;
    ba->topOfKernelData = ba_pa + PAGE_SIZE;
    ba->Video.v_baseAddr = J6_FB;
    ba->Video.v_display = 1;
    ba->Video.v_rowBytes = J6_FB_W * 4;
    ba->Video.v_width = J6_FB_W;
    ba->Video.v_height = J6_FB_H;
    ba->Video.v_depth = 32;
    ba->deviceTreeP = p->virt_base + (adt_pa - p->phys_base);
    ba->deviceTreeLength = (uint32_t)p->adt_size;
    for (unsigned i = 0; i < BOOT_LINE_LENGTH; ++i) ba->CommandLine[i] = p->cmdline[i];
    ba->memSizeActual = p->mem_size;
    clean_bytes(adt_pa, ba_pa + PAGE_SIZE);
    ok("device tree + boot_args ready\n");

    uintptr_t entry_pa = p->phys_base + (p->entry_va - p->virt_base);
    if (entry_pa >= kernel_end) { bad("entry outside kernel\n"); return 0; }
    log[15] = entry_pa; log[16] = p->nsegs; log[17] = ba_pa;
    log[10] = 5;
    kv("       entry      ", entry_pa);
    kv("       boot_args  ", ba_pa);
    con_color(0xff40c0ffU); con_puts("\njumping to kernel...\n");
    con_flush();
    clean_bytes(LOG_BASE, LOG_BASE + PAGE_SIZE);
    __asm__ volatile("ic iallu; dsb sy; isb" ::: "memory");
    return entry_pa;
}
