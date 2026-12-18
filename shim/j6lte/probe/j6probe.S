/* SPDX-License-Identifier: GPL-2.0-only
 * Samsung j6lte (Galaxy J6, Exynos 7870) pre-XNU probe, adapted from the a5xelte probe. Diagnostic candidate, not device tested.
 * Uses the Linux port's observed EL1/MMU-off Image handoff and reserved
 * log_kernel page 0x46801000. No storage, EFS or display accesses; ends with a PMU soft reset into recovery.
 *
 * Log layout, little-endian u64:
 * 0 signature "J6XNU001"; 1 CurrentEL; 2 SCTLR_EL1; 3 incoming FDT;
 * 4 actual image address; 5 MPIDR_EL1; 6 ID_AA64MMFR0_EL1;
 * 7 ID_AA64PFR0_EL1; 8 CNTFRQ_EL0; 9 FDT magic (big endian source);
 * 10 result (1=entry, 2=registers captured, 3=valid FDT).
 */
.section .text.head, "ax"
.global _start
_start:
    b entry
    .long 0
    .quad 0x80000            /* text_offset used by the J6 stock kernel */
    .quad 0                   /* legacy image_size, as in working wrapper */
    .quad 0
    .quad 0, 0, 0
    .byte 0x41, 0x52, 0x4d, 0x64
    .long 0

entry:
    msr daifset, #15
    mov x19, x0              /* FDT from bootloader */
    mrs x20, CurrentEL
    cmp x20, #4              /* EL1 only; no assumption about EL2 */
    b.ne halt
    mrs x21, sctlr_el1
    tbnz x21, #0, halt       /* MMU must be off */
    /* The proven Linux wrapper uses this last 4 KiB of reserved log_kernel. */
    /* J6: second page of log_kernel (0x46800000, 2 MiB). It is always inside
     * what TWRP saves as /proc/last_kmsg; the last page is NOT safe because
     * its final 8 bytes hold Samsung's "buffer full" magic. */
    mov x13, #0x46800000
    add x13, x13, #0x1000
    mov x14, x13
    add x15, x13, #4096
inval:
    dc ivac, x14
    add x14, x14, #32
    cmp x14, x15
    b.lo inval
    dsb sy
    mov x14, x13
zero:
    stp xzr, xzr, [x14], #16
    cmp x14, x15
    b.lo zero
    ldr x14, =0x313030554e58364a /* "J6XNU001" */
    str x14, [x13, #0]
    str x20, [x13, #8]
    str x21, [x13, #16]
    str x19, [x13, #24]
    adr x14, _start
    str x14, [x13, #32]
    mov x14, #1
    str x14, [x13, #80]
    mrs x14, mpidr_el1
    str x14, [x13, #40]
    mrs x14, id_aa64mmfr0_el1
    str x14, [x13, #48]
    mrs x14, id_aa64pfr0_el1
    str x14, [x13, #56]
    mrs x14, cntfrq_el0
    str x14, [x13, #64]
    mov x14, #2
    str x14, [x13, #80]
    cbz x19, flush
    tst x19, #7
    b.ne flush
    ldr w14, [x19]
    str x14, [x13, #72]
    rev w14, w14
    ldr w15, =0xd00dfeed
    cmp w14, w15
    b.ne flush
    mov x14, #3
    str x14, [x13, #80]
flush:
    dmb sy
    mov x14, x13
    add x15, x13, #4096
flush_line:
    dc cvac, x14
    add x14, x14, #32
    cmp x14, x15
    b.lo flush_line
    dsb sy
    /* J6 / Exynos7870 reboot-to-recovery, as in Samsung sec_reboot.c:
     * PMU 0x10480000: INFORM2 (0x808) = SEC_POWER_RESET, INFORM3 (0x80c) =
     * SEC_RESET_REASON_RECOVERY, then SWRESET (0x400) = 1. A soft reset keeps
     * DRAM, so TWRP's /proc/last_kmsg can show the marker page. */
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
