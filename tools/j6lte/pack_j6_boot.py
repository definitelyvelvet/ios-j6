#!/usr/bin/env python3
"""Pack a Samsung J6 (j6lte) BOOT image: new kernel Image, everything else from
the stock BOOT backup (header fields, ramdisk, DTBH).  Host-side only: it never
touches a phone or a block device.

usage: pack_j6_boot.py STOCK_BOOT.img NEW_KERNEL_Image OUT.img [RAMDISK]
(RAMDISK replaces the stock ramdisk, e.g. a SWEETXNU payload for the J6 loader)
"""
import hashlib, struct, sys

PAGE = 2048
BOOT_PARTITION_SIZE = 32 * 1024 * 1024   # mmcblk0p10 = 65536 sectors


def align(n):
    return (n + PAGE - 1) // PAGE * PAGE


def main(stock_path, kernel_path, out_path, ramdisk_path=None):
    stock = open(stock_path, 'rb').read()
    kernel = open(kernel_path, 'rb').read()
    if stock[:8] != b'ANDROID!':
        sys.exit('stock image has no ANDROID! header')
    (ksize, kaddr, rsize, raddr, ssize, saddr, tags, page, dtsize,
     osver) = struct.unpack_from('<10I', stock, 8)
    if page != PAGE or ssize != 0:
        sys.exit('unexpected stock layout (page %#x, second %#x)' % (page, ssize))
    roff = PAGE + align(ksize)
    doff = roff + align(rsize)
    ramdisk = stock[roff:roff + rsize]
    dt = stock[doff:doff + dtsize]
    if ramdisk_path:
        ramdisk = open(ramdisk_path, 'rb').read()
        rsize = len(ramdisk)
    if dt[:4] != b'DTBH':
        sys.exit('no DTBH where the stock header says it is')
    if kernel[56:60] != b'ARMd':
        sys.exit('new kernel has no arm64 Image magic')

    hdr = bytearray(stock[:PAGE])
    struct.pack_into('<I', hdr, 8, len(kernel))
    struct.pack_into('<I', hdr, 16, len(ramdisk))
    sha = hashlib.sha1()
    for blob in (kernel, ramdisk, b'', dt):
        sha.update(blob)
        sha.update(struct.pack('<I', len(blob)))
    hdr[576:576 + 32] = sha.digest().ljust(32, b'\0')

    out = bytearray(hdr)
    for blob in (kernel, ramdisk, dt):
        out += blob + b'\0' * (align(len(blob)) - len(blob))
    out += b'SEANDROIDENFORCE'
    if len(out) > BOOT_PARTITION_SIZE:
        sys.exit('image too large for BOOT')
    open(out_path, 'wb').write(out)

    # Self-check: parse it back.
    chk = open(out_path, 'rb').read()
    k2 = struct.unpack_from('<I', chk, 8)[0]
    r_off = PAGE + align(k2)
    d_off = r_off + align(rsize)
    assert chk[PAGE:PAGE + k2] == kernel
    assert chk[r_off:r_off + rsize] == ramdisk
    assert chk[d_off:d_off + dtsize] == dt
    print('%s: %d bytes, kernel %d, ramdisk %d, DTBH %d, sha256 %s' % (
        out_path, len(chk), k2, rsize, dtsize, hashlib.sha256(chk).hexdigest()))


if __name__ == '__main__':
    if len(sys.argv) not in (4, 5):
        sys.exit(__doc__)
    main(*sys.argv[1:])
