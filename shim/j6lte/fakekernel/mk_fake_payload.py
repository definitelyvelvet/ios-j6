#!/usr/bin/env python3
"""Build a SWEETXNU v1 payload holding the fake kernel (same format as tools/mkpayload.py)."""
import struct, sys
code = open('fake.bin', 'rb').read()
vmsize = int(sys.argv[1], 16)            # memory size incl. .bss
VIRT = 0xfffffff007004000
PHYS = 0xb8000000
MEM  = 0x37e00000                        # 894 MiB, matches the loader window
adt = b'J6 FAKE ADT - hello Velvet\0'.ljust(64, b'\0')
cmd = b'rd=md0 debug=0x8 -v j6-loader-test serial=3'.ljust(608, b'\0')
seg_table = 0x2a8
hdr_len = seg_table + 32
code_off = (hdr_len + 0xfff) & ~0xfff
adt_off = (code_off + len(code) + 0xfff) & ~0xfff
kend = (VIRT + vmsize + 0xfff) & ~0xfff
out = bytearray(adt_off + len(adt))
struct.pack_into('<8sII', out, 0, b'SWEETXNU', 1, 1)
struct.pack_into('<7Q', out, 0x10, VIRT, VIRT, adt_off, len(adt), kend, PHYS, MEM)
out[0x48:0x48 + 608] = cmd
struct.pack_into('<4Q', out, seg_table, VIRT, vmsize, code_off, len(code))
out[code_off:code_off + len(code)] = code
out[adt_off:] = adt
open('fake-payload.bin', 'wb').write(out)
print('payload', len(out), 'bytes; code at', hex(code_off), 'adt at', hex(adt_off))
