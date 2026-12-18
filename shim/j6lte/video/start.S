/* J6 bare-metal video player: Samsung Image header, EL1 entry. */
.section .text.head, "ax"
.global _start
_start:
    b entry
    .long 0
    .quad 0x80000
    .quad 0
    .quad 0
    .quad 0, 0, 0
    .byte 0x41, 0x52, 0x4d, 0x64
    .long 0
entry:
    msr daifset, #15
    mov x19, x0
    /* FP/SIMD on at EL1 (stb_image uses NEON) */
    mov x1, #(3 << 20)
    msr cpacr_el1, x1
    isb
    /* zero .bss (page tables, stack, statics): S-Boot leaves it random */
    adr x1, _bss_start
    adr x2, _bss_end
2:  stp xzr, xzr, [x1], #16
    cmp x1, x2
    b.lo 2b
    adr x1, stack_top
    mov sp, x1
    mov x0, x19
    bl player_main
1:  wfe
    b 1b
.section .bss
.balign 4096
.global j6_l1, j6_l2_1g
j6_l1:    .space 4096
j6_l2_1g: .space 4096
.balign 16
stack:    .space 262144
stack_top:
