#!/bin/sh
# Make a Galaxy J6 BOOT image from an XNU kernel built by .github/workflows/xnu-j6.yml.
#   tools/j6lte/make-xnu-boot.sh KERNEL STOCK_BOOT.img OUT.img ["extra boot-args"]
# Host-side only: never touches a phone. Flash with the Windows flash-test-boot.bat
# (BOOT p10 only, readback verified).
set -eu
KERNEL=$1; STOCK=$2; OUT=$3; EXTRA=${4:-}
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../.." && pwd)
work=$(mktemp -d)
# First-boot boot-args: one CPU, verbose, and the A5-wired drivers off
# (a5touch/a5keys poke A5 GPIO/I2C; 0x104e0000 is the J6 GIC).
ARGS="debug=0xc serial=3 cpus=1 keepsyms=1 -enable_kprintf_spam -noprogress a5touch=0 a5keys=0 wdt=-1 $EXTRA"
python3 "$here/mkadt_j6lte.py" "$work/j6.adt"
python3 "$root/tools/mkpayload.py" "$KERNEL" "$work/j6.adt" "$work/payload.raw" --cmdline "$ARGS"
# S-Boot refuses big ramdisks ("invalid ramdisk length"): LZ4-pack the payload,
# shim/j6lte/loader.c unpacks "J6LZ4PL1" to 0xa0000000.
python3 "$here/lz4pack.py" "$work/payload.raw" "$work/payload.bin"
sh "$root/shim/j6lte/build.sh" >/dev/null
python3 "$here/pack_j6_boot.py" "$STOCK" "$root/shim/j6lte/out/Image" "$OUT" "$work/payload.bin"
echo "boot-args: $ARGS"
rm -rf "$work"
