/* SPDX-License-Identifier: GPL-2.0-only
 * Galaxy J6 early text console: the S-Boot framebuffer at 0x67000000 stays
 * scanned out by DECON in video mode, so drawing is plain RAM writes.
 * Written for MMU-off (Device memory) use: byte-safe, no unaligned access.
 */
#include "j6con.h"
extern const uint8_t j6_font8x16[95 * 16];
#define SCALE 2U
#define COLS  (J6_FB_W / (8 * SCALE))
#define ROWS  (J6_FB_H / (16 * SCALE))
static unsigned cx, cy;
static uint32_t fg = 0xffffffffU;
static const uint32_t bg = 0xff101018U;

void con_init(void)
{
    volatile uint32_t *fb = (volatile uint32_t *)J6_FB;
    for (uint32_t i = 0; i < J6_FB_W * J6_FB_H; i++) fb[i] = bg;
    cx = cy = 0;
}
void con_color(uint32_t argb) { fg = argb; }
static void glyph(unsigned col, unsigned row, char ch)
{
    if (ch < 32 || ch > 126) ch = '?';
    const uint8_t *g = &j6_font8x16[(ch - 32) * 16];
    volatile uint32_t *fb = (volatile uint32_t *)J6_FB;
    uint32_t x0 = col * 8 * SCALE, y0 = row * 16 * SCALE;
    for (uint32_t y = 0; y < 16 * SCALE; y++) {
        uint8_t bits = g[y / SCALE];
        volatile uint32_t *p = fb + (y0 + y) * J6_FB_W + x0;
        for (uint32_t x = 0; x < 8 * SCALE; x++)
            p[x] = (bits & (0x80 >> (x / SCALE))) ? fg : bg;
    }
}
void con_putc(char c)
{
    if (c == '\n') { cx = 0; if (++cy >= ROWS) cy = 0; return; }
    if (cx >= COLS) { cx = 0; if (++cy >= ROWS) cy = 0; }
    glyph(cx++, cy, c);
}
void con_puts(const char *s) { while (*s) con_putc(*s++); }
void con_hex(uint64_t v, int digits)
{
    con_puts("0x");
    for (int i = digits - 1; i >= 0; i--) con_putc("0123456789abcdef"[(v >> (i * 4)) & 15]);
}
void con_dec(uint64_t v)
{
    char b[21]; int i = 20; b[i] = 0;
    do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    con_puts(&b[i]);
}
void con_flush(void)
{
    uint64_t ctr; __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    uintptr_t line = 4UL << ((ctr >> 16) & 15);
    for (uintptr_t p = J6_FB; p < J6_FB + J6_FB_W * J6_FB_H * 4; p += line)
        __asm__ volatile("dc cvac, %0" :: "r"(p) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}
