/* SPDX-License-Identifier: GPL-2.0-only
 * Galaxy J6 bare-metal video player (for Velvet's TikTok).
 * S-Boot -> this Image (EL1, MMU off). Turns on a 4 KiB identity MMU with
 * caches, decodes JPEG frames from the BOOT ramdisk ("J6VIDEO1" container)
 * with stb_image, draws them 2x scaled into the 0x67000000 framebuffer
 * (720x1480, video-mode panel), then reboots into Samsung Download mode.
 * No storage, no EFS, no display-register writes.
 */
#include <stdint.h>
#include <stddef.h>
#include "fdt.h"
#include "j6con.h"

/* ---------------- tiny libc for stb_image ---------------- */
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n)
{
    uint8_t *a = d; const uint8_t *b = s;
    if (a < b) while (n--) *a++ = *b++; else { a += n; b += n; while (n--) *--a = *--b; }
    return d;
}
int memcmp(const void *x, const void *y, size_t n)
{ const uint8_t *a = x, *b = y; for (; n; n--, a++, b++) if (*a != *b) return *a - *b; return 0; }
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (uint8_t)*a - (uint8_t)*b; }
int strncmp(const char *a, const char *b, size_t n) { for (; n; n--, a++, b++) { if (*a != *b || !*a) return (uint8_t)*a - (uint8_t)*b; } return 0; }
int abs(int v) { return v < 0 ? -v : v; }
double ldexp(double x, int e) { (void)e; return x; }   /* HDR-only, compiled out */
double pow(double x, double y) { (void)y; return x; }  /* HDR-only, compiled out */

/* bump allocator in cacheable RAM, reset for every frame */
#define HEAP_BASE 0xb8000000UL
#define HEAP_SIZE (64UL << 20)
static uintptr_t heap_top = HEAP_BASE;
struct hdr { size_t size; size_t pad; };
void *malloc(size_t n)
{
    n = (n + 15) & ~(size_t)15;
    if (heap_top + sizeof(struct hdr) + n > HEAP_BASE + HEAP_SIZE) return 0;
    struct hdr *h = (struct hdr *)heap_top;
    h->size = n;
    heap_top += sizeof(struct hdr) + n;
    return h + 1;
}
void free(void *p) { (void)p; }
void *realloc(void *p, size_t n)
{
    void *q = malloc(n);
    if (p && q) { size_t old = ((struct hdr *)p - 1)->size; memcpy(q, p, old < n ? old : n); }
    return q;
}

#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#define STBI_ASSERT(x) ((void)0)
#define STB_IMAGE_IMPLEMENTATION
#pragma clang diagnostic ignored "-Weverything"
#include "stb_image.h"

/* ---------------- MMU: 32-bit identity map ---------------- */
extern uint64_t j6_l1[512], j6_l2_1g[512];
#define BLK      1ULL
#define TBL      3ULL
#define AF       (1ULL << 10)
#define SH_IN    (3ULL << 8)
#define XN       ((1ULL << 53) | (1ULL << 54))
#define ATTR(i)  ((uint64_t)(i) << 2)       /* MAIR index */
#define DEV      (ATTR(0) | AF | XN)
#define NORMAL   (ATTR(1) | AF | SH_IN)
#define NC       (ATTR(2) | AF | XN)

static void dcache_inval_all(void)
{
    uint64_t clidr; __asm__ volatile("mrs %0, clidr_el1" : "=r"(clidr));
    for (unsigned lvl = 0; lvl < 7; lvl++) {
        unsigned ctype = (clidr >> (lvl * 3)) & 7;
        if (ctype < 2) continue;              /* no data cache at this level */
        uint64_t ccsidr;
        __asm__ volatile("msr csselr_el1, %0; isb" : : "r"((uint64_t)lvl << 1) : "memory");
        __asm__ volatile("mrs %0, ccsidr_el1" : "=r"(ccsidr));
        unsigned line = (ccsidr & 7) + 4;
        unsigned ways = ((ccsidr >> 3) & 0x3ff) + 1;
        unsigned sets = ((ccsidr >> 13) & 0x7fff) + 1;
        unsigned wshift = __builtin_clz(ways - 1 ? ways - 1 : 1);
        if (ways == 1) wshift = 0;
        for (unsigned w = 0; w < ways; w++)
            for (unsigned s = 0; s < sets; s++) {
                uint64_t v = ((uint64_t)w << wshift) | ((uint64_t)s << line) | (lvl << 1);
                __asm__ volatile("dc isw, %0" :: "r"(v) : "memory");
            }
    }
    __asm__ volatile("dsb sy; isb" ::: "memory");
}

static void mmu_on(void)
{
    /* 0-1G device (MMIO), 1-2G: 2 MiB blocks, normal except the framebuffer
     * (0x66e00000..0x67c00000 non-cacheable), 2-4G normal. */
    j6_l1[0] = 0x00000000ULL | DEV | BLK;
    for (unsigned i = 0; i < 512; i++) {
        uint64_t pa = 0x40000000ULL + ((uint64_t)i << 21);
        j6_l2_1g[i] = pa | ((pa >= 0x66e00000ULL && pa < 0x67c00000ULL) ? NC : NORMAL) | BLK;
    }
    j6_l1[1] = (uintptr_t)j6_l2_1g | TBL;
    j6_l1[2] = 0x80000000ULL | NORMAL | BLK;
    j6_l1[3] = 0xc0000000ULL | NORMAL | BLK;
    __asm__ volatile("dsb sy" ::: "memory");
    dcache_inval_all();
    __asm__ volatile("ic iallu; dsb sy; isb" ::: "memory");
    uint64_t mair = 0x00ULL | (0xffULL << 8) | (0x44ULL << 16);   /* dev, WB, NC */
    uint64_t tcr = 32ULL | (1ULL << 8) | (1ULL << 10) | (3ULL << 12) | (1ULL << 23);  /* T0SZ=32, WBWA, inner, 4K, EPD1 */
    __asm__ volatile("msr mair_el1, %0; msr tcr_el1, %1; msr ttbr0_el1, %2; isb; tlbi vmalle1; dsb sy; isb"
                     : : "r"(mair), "r"(tcr), "r"((uintptr_t)j6_l1) : "memory");
    uint64_t sctlr; __asm__ volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
    sctlr &= ~((1ULL << 19) | (1ULL << 1));              /* WXN off, alignment check off */
    sctlr |= (1ULL << 0) | (1ULL << 2) | (1ULL << 12);    /* M, C, I */
    __asm__ volatile("msr sctlr_el1, %0; isb" : : "r"(sctlr) : "memory");
}

static inline uint64_t ticks(void) { uint64_t v; __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(v)); return v; }
#define TICKS_PER_S 26000000ULL

static void reboot(uint32_t reason)
{
    *(volatile uint32_t *)0x10480808UL = 0x12345678U;   /* INFORM2: SEC_POWER_RESET */
    *(volatile uint32_t *)0x1048080cUL = reason;        /* INFORM3 */
    __asm__ volatile("dsb sy" ::: "memory");
    *(volatile uint32_t *)0x10480400UL = 1;             /* SWRESET */
    for (;;) __asm__ volatile("wfe");
}
#define REASON_DOWNLOAD 0x12345671U
#define REASON_RECOVERY 0x12345674U

struct video { char magic[8]; uint32_t nframes, fps, w, h; uint32_t table[]; /* off,size pairs */ };

static void fail(const char *why)
{
    con_color(0xffff4040U); con_puts("\n[FAIL] "); con_puts(why);
    con_puts("\nrebooting to TWRP in 5 s\n"); con_flush();
    uint64_t t = ticks(); while (ticks() - t < 5 * TICKS_PER_S) { }
    reboot(REASON_RECOVERY);
}

void player_main(uintptr_t fdt)
{
    uint64_t rd0 = 0, rd1 = 0;
    con_init();                                   /* black-ish screen while we set up */
    if (!fdt_chosen_u64(fdt, "linux,initrd-start", &rd0) ||
        !fdt_chosen_u64(fdt, "linux,initrd-end", &rd1) || rd1 <= rd0)
        fail("no video data in the FDT");
    if (rd1 > HEAP_BASE && rd0 < HEAP_BASE + HEAP_SIZE) fail("video data overlaps the decode heap");
    mmu_on();
    const struct video *v = (const struct video *)(uintptr_t)rd0;
    const char *m = "J6VIDEO1";
    for (int i = 0; i < 8; i++) if (v->magic[i] != m[i]) fail("video data header bad");

    volatile uint32_t *fb = (volatile uint32_t *)J6_FB;
    /* clear to black once */
    for (uint32_t i = 0; i < J6_FB_W * J6_FB_H; i += 2)
        *(volatile uint64_t *)&fb[i] = 0xff000000ff000000ULL;

    uint32_t outw = v->w * 2, outh = v->h * 2;           /* 360x640 -> 720x1280 */
    uint32_t x0 = (J6_FB_W - outw) / 2, y0 = (J6_FB_H - outh) / 2;
    uint64_t frame_ticks = TICKS_PER_S / v->fps;
    uint64_t start = ticks();
    for (uint32_t f = 0; f < v->nframes; f++) {
        uint32_t off = v->table[f * 2], size = v->table[f * 2 + 1];
        if ((uint64_t)off + size > rd1 - rd0) fail("frame outside data");
        heap_top = HEAP_BASE;
        int w, h, comp;
        uint8_t *px = stbi_load_from_memory((const uint8_t *)(uintptr_t)(rd0 + off), (int)size, &w, &h, &comp, 3);
        if (!px || (uint32_t)w != v->w || (uint32_t)h != v->h) fail("JPEG decode failed");
        for (uint32_t y = 0; y < (uint32_t)h; y++) {
            const uint8_t *s = px + (size_t)y * w * 3;
            volatile uint64_t *r0 = (volatile uint64_t *)&fb[(y0 + y * 2) * J6_FB_W + x0];
            volatile uint64_t *r1 = (volatile uint64_t *)&fb[(y0 + y * 2 + 1) * J6_FB_W + x0];
            for (uint32_t x = 0; x < (uint32_t)w; x++, s += 3) {
                uint64_t c = 0xff000000U | ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2];
                c |= c << 32;                              /* two identical pixels */
                r0[x] = c; r1[x] = c;
            }
        }
        __asm__ volatile("dsb sy" ::: "memory");
        /* pace to the video's frame rate (decoding faster just waits) */
        uint64_t due = start + (uint64_t)(f + 1) * frame_ticks;
        while (ticks() < due) { }
    }
    /* last frame stays up a moment, then Download mode */
    uint64_t t = ticks(); while (ticks() - t < TICKS_PER_S) { }
    reboot(REASON_DOWNLOAD);
}
