/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>
#define J6_FB    0x67000000UL
#define J6_FB_W  720U
#define J6_FB_H  1480U
void con_init(void);
void con_color(uint32_t argb);
void con_putc(char c);
void con_puts(const char *s);
void con_hex(uint64_t v, int digits);
void con_dec(uint64_t v);
void con_flush(void);
