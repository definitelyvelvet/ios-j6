/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdint.h>
long j6_lz4_decode(const uint8_t *src, uint64_t srclen, uint8_t *dst, uint64_t dstcap, void (*tick)(void));
