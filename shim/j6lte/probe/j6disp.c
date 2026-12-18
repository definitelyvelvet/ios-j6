/* SPDX-License-Identifier: GPL-2.0-only
 * j6lte (Galaxy J6, Exynos 7870) display probe v4.
 * READS display controller registers (no display register writes), paints
 * RGB stripes into the bootloader framebuffer RAM at 0x67000000, waits ~5 s,
 * logs to log_kernel page 0x46801000 and soft-resets into recovery.
 */
#include <stdint.h>
typedef volatile uint64_t vu64;

#define LOG      0x46801000UL
#define FB       0x67000000UL
#define FB_W     720U
#define FB_H     1480U
#define DECON    0x14830000UL
#define DSIM     0x14800000UL
#define SYSMMU   0x14860000UL
#define PMU      0x10480000UL

static inline uint32_t rd(uintptr_t a) { return *(volatile uint32_t *)a; }
static inline void wr32(uintptr_t a, uint32_t v) { *(volatile uint32_t *)a = v; __asm__ volatile("dsb sy" ::: "memory"); }
static inline uint64_t cntpct(void) { uint64_t v; __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(v)); return v; }

static void dcache_clean(uintptr_t s, uintptr_t e, int invalidate)
{
    uint64_t ctr; __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    uintptr_t line = 4UL << ((ctr >> 16) & 15);
    for (uintptr_t p = s & ~(line - 1); p < e; p += line) {
        if (invalidate) __asm__ volatile("dc ivac, %0" :: "r"(p) : "memory");
        else __asm__ volatile("dc cvac, %0" :: "r"(p) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

void j6_main(void)
{
    vu64 *log = (vu64 *)LOG;
    dcache_clean(LOG, LOG + 4096, 1);
    for (int i = 0; i < 512; i++) log[i] = 0;
    log[0] = 0x343030554e58364aULL;            /* "J6XNU004" */
    log[1] = 1;                                /* stage */

    /* --- read-only display state --- */
    static const uint16_t decon_regs[] = {
        0x000, 0x004, 0x010, 0x030, 0x040, 0x050, 0x054, 0x058, 0x130, 0x134,
        0x230, 0x234, 0x340, 0x500, 0x504, 0x600, 0x610, 0x614, 0x618, 0x61c,
        0x620, 0x630, 0x6b0, 0x710, 0x880, 0x884, 0x888 };
    for (unsigned i = 0; i < sizeof decon_regs / 2; i++)
        log[16 + i] = ((uint64_t)decon_regs[i] << 32) | rd(DECON + decon_regs[i]);
    log[2] = 2;
    for (unsigned i = 0; i < 16; i++)            /* DSIM 0x00..0x3c */
        log[48 + i] = ((uint64_t)(i * 4) << 32) | rd(DSIM + i * 4);
    log[3] = 3;
    log[64] = rd(SYSMMU + 0x0);                  /* SYSMMU CTRL */
    log[65] = rd(SYSMMU + 0x4);                  /* CFG */
    log[66] = rd(SYSMMU + 0x8);                  /* STATUS */
    log[67] = rd(SYSMMU + 0xc);                  /* PT base (v5: 0x0c) */
    log[4] = 4;

    /* --- paint stripes into framebuffer RAM only --- */
    volatile uint32_t *fb = (volatile uint32_t *)FB;
    for (uint32_t y = 0; y < FB_H; y++) {
        uint32_t c = y < FB_H / 3 ? 0x00ff0000U : y < 2 * FB_H / 3 ? 0x0000ff00U : 0x000000ffU;
        if (y >= 700 && y < 780) c = 0x00ffffffU;  /* white bar in the middle */
        for (uint32_t x = 0; x < FB_W; x++) fb[y * FB_W + x] = c | 0xff000000U;
    }
    dcache_clean(FB, FB + FB_W * FB_H * 4, 0);
    log[5] = 5;

    /* --- ~5 s wait: 26 MHz counter, with a loop cap in case it is stopped --- */
    uint64_t t0 = cntpct();
    log[6] = t0;
    for (uint64_t n = 0; n < 300000000ULL; n++) {
        if (cntpct() - t0 > 26000000ULL * 5) break;
    }
    log[7] = cntpct();
    log[8] = 8;
    dcache_clean(LOG, LOG + 4096, 0);

    /* --- reboot into recovery (Samsung sec_reboot sequence) --- */
    wr32(PMU + 0x808, 0x12345678U);
    wr32(PMU + 0x80c, 0x12345674U);
    wr32(PMU + 0x400, 1);
}
