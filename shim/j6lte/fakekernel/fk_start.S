/* Fake "XNU" for the J6 loader test: entered MMU off, x0 = boot_args PA. */
.section .text.head, "ax"
.global _start
_start:
    msr daifset, #15
    adr x1, fk_stack_top
    mov sp, x1
    bl fake_main
1:  wfe
    b 1b
.section .data
.balign 16
fk_stack: .space 8192
fk_stack_top:
