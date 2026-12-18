/* SPDX-License-Identifier: GPL-2.0-only
 * Fake kernel: proves the J6 loader copied a SWEETXNU payload into the
 * 0xb8000000 window and handed over boot_args exactly as XNU expects. */
#include <stdint.h>
#include "j6con.h"
struct boot_video { uint64_t base, display, row, w, h, depth; };
struct boot_args {
    uint16_t Revision, Version;
    uint64_t virtBase, physBase, memSize, topOfKernelData;
    struct boot_video Video;
    uint32_t machineType;
    uint64_t deviceTreeP;
    uint32_t deviceTreeLength;
    char CommandLine[608];
    uint64_t bootFlags, memSizeActual;
};
static void kv(const char *k, uint64_t v) { con_puts(k); con_hex(v, 16); con_putc('\n'); }
static inline uint64_t cntpct(void) { uint64_t v; __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(v)); return v; }

void fake_main(volatile struct boot_args *ba)
{
    uint64_t pc; __asm__ volatile("adr %0, ." : "=r"(pc));
    con_init();
    con_color(0xffff60e0U); con_puts("\n  >> FAKE KERNEL RUNNING <<\n\n");
    con_color(0xffffffffU);
    kv("my PC         ", pc);
    kv("boot_args PA  ", (uint64_t)(uintptr_t)ba);
    con_puts("Revision/Ver  "); con_dec(ba->Revision); con_putc('/'); con_dec(ba->Version); con_putc('\n');
    kv("virtBase      ", ba->virtBase);
    kv("physBase      ", ba->physBase);
    kv("memSize       ", ba->memSize);
    kv("topOfKernData ", ba->topOfKernelData);
    kv("deviceTreeP   ", ba->deviceTreeP);
    con_puts("ADT length    "); con_dec(ba->deviceTreeLength); con_putc('\n');
    kv("video base    ", ba->Video.base);
    con_puts("video         "); con_dec(ba->Video.w); con_putc('x'); con_dec(ba->Video.h);
    con_putc('x'); con_dec(ba->Video.depth); con_putc('\n');
    /* ADT physical address = physBase + (deviceTreeP - virtBase) */
    volatile const char *adt = (volatile const char *)(uintptr_t)(ba->physBase + (ba->deviceTreeP - ba->virtBase));
    con_puts("ADT text      \"");
    for (int i = 0; i < 24 && adt[i]; i++) con_putc(adt[i]);
    con_puts("\"\ncmdline:\n  ");
    for (int i = 0; i < 80 && ba->CommandLine[i]; i++) con_putc(ba->CommandLine[i]);
    con_color(0xff40ff60U); con_puts("\n\n[ OK ] loader -> kernel handoff works!\n");
    con_color(0xff40c0ffU); con_puts("\nback to TWRP in 10 s\n");
    con_flush();
    uint64_t t = cntpct();
    for (uint64_t n = 0; n < 900000000ULL; n++) if (cntpct() - t > 260000000ULL) break;
    *(volatile uint32_t *)0x10480808UL = 0x12345678U;
    *(volatile uint32_t *)0x1048080cUL = 0x12345674U;
    __asm__ volatile("dsb sy" ::: "memory");
    *(volatile uint32_t *)0x10480400UL = 1;
}
