#!/bin/sh
# Build the Galaxy J6 (j6lte) XNU loader Image with clang/lld (Linux or macOS).
# Never packages or flashes anything; see tools/j6lte/pack_j6_boot.py.
set -eu
cd "$(dirname "$0")"
mkdir -p out
F="--target=aarch64-none-elf -c -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -nostdlib -fno-asynchronous-unwind-tables -mgeneral-regs-only -mstrict-align -march=armv8-a -Wall -Wextra -Werror"
for f in start.S loader.c lz4.c j6con.c font8x16.c ../fdt.c; do
    clang $F "$f" -o "out/$(basename "${f%.*}").o"
done
ld.lld -static -T link.ld --build-id=none out/start.o out/loader.o out/lz4.o out/j6con.o out/font8x16.o out/fdt.o -o out/j6loader.elf
llvm-objcopy -O binary out/j6loader.elf out/Image
echo "out/Image: $(wc -c < out/Image) bytes"
