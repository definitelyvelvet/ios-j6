#!/usr/bin/env python3
"""Wrap a SWEETXNU payload as J6LZ4PL1: magic[8], u64 raw, u64 comp, u64 0, LZ4 block."""
import struct, sys
import lz4.block   # pip install lz4
raw = open(sys.argv[1], 'rb').read()
comp = lz4.block.compress(raw, mode='high_compression', compression=12, store_size=False)
assert lz4.block.decompress(comp, uncompressed_size=len(raw)) == raw
open(sys.argv[2], 'wb').write(struct.pack('<8sQQQ', b'J6LZ4PL1', len(raw), len(comp), 0) + comp)
print(f'{sys.argv[2]}: {len(raw)} -> {len(comp) + 32} bytes')
