/* SPDX-License-Identifier: GPL-2.0-only
 * Minimal bounds-checked LZ4 *block* decoder for the J6 loader (MMU off:
 * byte accesses only). Returns decoded size, or -1 on malformed input. */
#include <stdint.h>
#include "lz4.h"

long j6_lz4_decode(const uint8_t *src, uint64_t srclen, uint8_t *dst, uint64_t dstcap,
                   void (*tick)(void))
{
    const uint8_t *ip = src, *iend = src + srclen;
    uint8_t *op = dst, *oend = dst + dstcap;
    uint64_t n = 0;
    while (ip < iend) {
        if (tick && !((++n) & 0x3fff)) tick();
        unsigned token = *ip++;
        uint64_t lit = token >> 4;
        if (lit == 15) { unsigned b; do { if (ip >= iend) return -1; b = *ip++; lit += b; } while (b == 255); }
        if (lit > (uint64_t)(iend - ip) || lit > (uint64_t)(oend - op)) return -1;
        for (uint64_t i = 0; i < lit; i++) op[i] = ip[i];
        op += lit; ip += lit;
        if (ip >= iend) break;                 /* last sequence has no match */
        if (iend - ip < 2) return -1;
        uint64_t off = ip[0] | (ip[1] << 8); ip += 2;
        if (!off || off > (uint64_t)(op - dst)) return -1;
        uint64_t mlen = token & 15;
        if (mlen == 15) { unsigned b; do { if (ip >= iend) return -1; b = *ip++; mlen += b; } while (b == 255); }
        mlen += 4;
        if (mlen > (uint64_t)(oend - op)) return -1;
        const uint8_t *m = op - off;
        for (uint64_t i = 0; i < mlen; i++) op[i] = m[i];   /* overlap-safe forward copy */
        op += mlen;
    }
    return (long)(op - dst);
}
