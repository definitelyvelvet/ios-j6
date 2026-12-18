/* SPDX-License-Identifier: GPL-2.0-only
 * Galaxy J6 (j6lte, Exynos7870) Samsung Image wrapper for XNU.
 * Adapted from the a5xelte loader (orhunnx/ios-a5xelte, shim/a5xelte).
 * S-Boot enters at EL1, MMU off, x0 = FDT. Errors reboot into recovery.
 */
#define J6_LOG 0x46801000
.section .text.head, "ax"
.global _start
_start:
    b entry
    .long 0
    .quad 0x80000            /* text_offset, as the J6 stock kernel */
    .quad 0
    .quad 0
    .quad 0, 0, 0
    .byte 0x41, 0x52, 0x4d, 0x64
    .long 0

entry:
    msr daifset, #15
    mov x19, x0
    mrs x20, CurrentEL
    cmp x20, #4
    b.ne fail_nolog
    mrs x21, SCTLR_EL1
    tbnz x21, #0, fail_nolog
    mov x13, #0x46800000
    add x13, x13, #0x1000
    mov x14, x13
    add x15, x13, #4096
zero_log:
    stp xzr, xzr, [x14], #16
    cmp x14, x15
    b.lo zero_log
    ldr x14, =0x303130554e58364a /* "J6XNU010" */
    str x14, [x13]
    str x20, [x13, #8]
    str x21, [x13, #16]
    str x19, [x13, #24]
    adr x14, _start
    str x14, [x13, #32]
    mov x14, #1
    str x14, [x13, #80]
    adr x14, j6_boot_stack_top
    mov sp, x14
    mov x0, x19
    mov x1, x13
    bl j6_prepare_xnu
    mov x13, #0x46800000
    add x13, x13, #0x1000
    cbz x0, fail
    mov x16, x0
    ldr x0, [x13, #136]       /* log[17] = boot_args physical address */
    mrs x14, SCTLR_EL1
    bic x14, x14, #1
    bic x14, x14, #4
    bic x14, x14, #0x1000
    msr SCTLR_EL1, x14
    isb
    br x16
fail_nolog:
    mov x13, #0x46800000
    add x13, x13, #0x1000
fail:
    mov x14, x13
    add x15, x13, #4096
flush_log:
    dc cvac, x14
    add x14, x14, #32
    cmp x14, x15
    b.lo flush_log
    dsb sy
    /* ~5 s so the screen can be read before the reset */
    mrs x14, cntpct_el0
    ldr x15, =130000000
    add x15, x14, x15
    ldr x17, =400000000
wait:
    subs x17, x17, #1
    b.eq reset
    mrs x14, cntpct_el0
    cmp x14, x15
    b.lo wait
reset:
    /* Exynos7870 PMU 0x10480000: INFORM2, INFORM3 = recovery, SWRESET */
    ldr x0, =0x10480000
    ldr w14, =0x12345678
    str w14, [x0, #0x808]
    ldr w14, =0x12345674
    str w14, [x0, #0x80c]
    dsb sy
    mov w14, #1
    str w14, [x0, #0x400]
    dsb sy
halt:
    wfe
    b halt
    .ltorg

.section .data, "aw"
.balign 16
j6_boot_stack:
    .space 8192
j6_boot_stack_top:
