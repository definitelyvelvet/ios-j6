/* SPDX-License-Identifier: GPL-2.0-only
 * j6lte text console (v5): draws text into the bootloader framebuffer
 * (0x67000000, 720x1480 XRGB8888, video-mode panel keeps scanning it).
 * Read-only on display registers. Logs to 0x46801000, then soft-resets
 * into recovery after a countdown.
 */
#include <stdint.h>
extern const uint8_t j6_font8x16[95 * 16];

#define LOG    0x46801000UL
#define FB     0x67000000UL
#define FB_W   720U
#define FB_H   1480U
#define SCALE  2U
#define COLS   (FB_W / (8 * SCALE))
#define ROWS   (FB_H / (16 * SCALE))
#define DECON  0x14830000UL
#define DSIM   0x14800000UL
#define SYSMMU 0x14860000UL
#define PMU    0x10480000UL

static inline uint32_t rd(uintptr_t a) { return *(volatile uint32_t *)a; }
static inline void wr32(uintptr_t a, uint32_t v) { *(volatile uint32_t *)a = v; __asm__ volatile("dsb sy" ::: "memory"); }
static inline uint64_t cntpct(void) { uint64_t v; __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(v)); return v; }
#define SYSREG(name) ({ uint64_t _v; __asm__ volatile("mrs %0, " #name : "=r"(_v)); _v; })

static void dcache(uintptr_t s, uintptr_t e, int inval)
{
    uint64_t ctr; __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    uintptr_t line = 4UL << ((ctr >> 16) & 15);
    for (uintptr_t p = s & ~(line - 1); p < e; p += line) {
        if (inval) __asm__ volatile("dc ivac, %0" :: "r"(p) : "memory");
        else __asm__ volatile("dc cvac, %0" :: "r"(p) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

/* ---------- console ---------- */
static unsigned cx, cy;
static uint32_t fg = 0xffffffffU, bg = 0xff101018U;

static void fill(uint32_t y0, uint32_t y1, uint32_t c)
{
    volatile uint32_t *fb = (volatile uint32_t *)FB;
    for (uint32_t i = y0 * FB_W; i < y1 * FB_W; i++) fb[i] = c;
}

static void glyph(unsigned col, unsigned row, char ch)
{
    if (ch < 32 || ch > 126) ch = '?';
    const uint8_t *g = &j6_font8x16[(ch - 32) * 16];
    volatile uint32_t *fb = (volatile uint32_t *)FB;
    uint32_t x0 = col * 8 * SCALE, y0 = row * 16 * SCALE;
    for (uint32_t y = 0; y < 16 * SCALE; y++) {
        uint8_t bits = g[y / SCALE];
        volatile uint32_t *p = fb + (y0 + y) * FB_W + x0;
        for (uint32_t x = 0; x < 8 * SCALE; x++)
            p[x] = (bits & (0x80 >> (x / SCALE))) ? fg : bg;
    }
}

static void con_putc(char c)
{
    if (c == '\n' || cx >= COLS) { cx = 0; cy++; if (c == '\n') goto out; }
    if (cy >= ROWS) cy = 0;                       /* wrap to top */
    glyph(cx++, cy, c);
out:
    if (cy >= ROWS) cy = 0;
}
static void con_puts(const char *s) { while (*s) con_putc(*s++); }
static void con_hex(uint64_t v, int digits)
{
    con_puts("0x");
    for (int i = digits - 1; i >= 0; i--) con_putc("0123456789abcdef"[(v >> (i * 4)) & 15]);
}
static void con_dec(uint64_t v)
{
    char b[21]; int i = 20; b[i] = 0;
    do { b[--i] = '0' + v % 10; v /= 10; } while (v);
    con_puts(&b[i]);
}
static void kv(const char *k, uint64_t v, int digits) { con_puts(k); con_hex(v, digits); con_putc('\n'); }
static void flush(void) { dcache(FB, FB + FB_W * FB_H * 4, 0); }

void j6_main(void)
{
    volatile uint64_t *log = (volatile uint64_t *)LOG;
    dcache(LOG, LOG + 4096, 1);
    for (int i = 0; i < 512; i++) log[i] = 0;
    log[0] = 0x353030554e58364aULL;            /* "J6XNU005" */

    fill(0, FB_H, bg);
    fill(0, 6, 0xff2060ffU);
    cy = 1;
    fg = 0xff40c0ffU; con_puts("  iOS port for Galaxy J6\n");
    fg = 0xffa0a0a0U; con_puts("  by Velvet + Claude\n\n");
    fg = 0xff40ff60U; con_puts("[ OK ] our code runs on the J6\n");
    con_puts("[ OK ] text console on screen\n\n");
    fg = 0xffffffffU;
    kv("CurrentEL   ", SYSREG(CurrentEL) >> 2, 1);
    kv("MPIDR       ", SYSREG(mpidr_el1), 8);
    kv("MIDR        ", SYSREG(midr_el1), 8);
    kv("MMFR0       ", SYSREG(id_aa64mmfr0_el1), 4);
    kv("SCTLR_EL1   ", SYSREG(sctlr_el1), 8);
    con_putc('\n');
    fg = 0xffffd040U; con_puts("display (read only)\n"); fg = 0xffffffffU;
    kv("DECON VIDCON0 ", rd(DECON + 0x000), 8);
    kv("DECON OUTCON0 ", rd(DECON + 0x004), 8);
    kv("DECON TRIGCON ", rd(DECON + 0x6b0), 8);
    kv("DECON WINCON0 ", rd(DECON + 0x050), 8);
    kv("DECON BUF0    ", rd(DECON + 0x880), 8);
    kv("DSIM  STATUS  ", rd(DSIM + 0x004), 8);
    kv("DSIM  CONFIG  ", rd(DSIM + 0x018), 8);
    kv("SYSMMU CTRL   ", rd(SYSMMU + 0x000), 8);
    con_putc('\n');
    log[16] = rd(DECON + 0x000); log[17] = rd(DECON + 0x004); log[18] = rd(DECON + 0x6b0);
    log[19] = rd(DECON + 0x050); log[20] = rd(DECON + 0x880); log[21] = rd(DSIM + 0x004);
    log[22] = rd(DSIM + 0x018); log[23] = rd(SYSMMU);

    /* measure the counter: is CNTPCT running? */
    uint64_t t0 = cntpct();
    for (volatile int i = 0; i < 2000000; i++) { }
    uint64_t t1 = cntpct();
    con_puts("CNTPCT ticks in busy loop: "); con_dec(t1 - t0); con_putc('\n');
    log[24] = t1 - t0;
    flush();

    /* countdown, then reboot into TWRP */
    fg = 0xff40c0ffU;
    con_puts("\nback to TWRP in: ");
    unsigned save = cx;
    for (int s = 10; s > 0; s--) {
        cx = save; con_dec(s); con_puts(" s ");
        flush();
        uint64_t t = cntpct();
        for (uint64_t n = 0; n < 60000000ULL; n++)
            if (t1 != t0 && cntpct() - t > 26000000ULL) break;
    }
    cx = save; con_puts("bye!    \n"); flush();
    log[8] = 8;
    dcache(LOG, LOG + 4096, 0);
    wr32(PMU + 0x808, 0x12345678U);
    wr32(PMU + 0x80c, 0x12345674U);
    wr32(PMU + 0x400, 1);
}
