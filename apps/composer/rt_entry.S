/* Original Play RT pre-FlexRAM entry. Link against the relocated Moth ELF
 * with --just-symbols. No stack access until Moth configures its TCM. */
.syntax unified
.thumb
.section .text,"ax",%progbits
.global moth_entry
.word 0x20060000             /* inherited MSP, replaced by Reset_Handler */
.word moth_entry
.rept 5
    .word early_fault
.endr
.space 16                   /* reserved core vectors 7..10 */
.word early_fault, early_fault, 0, early_fault, early_fault
.rept 152
    .word early_fault
.endr

/* Five load regions and five zero regions in the original Play header
 * positions. Moth's own reset handler performs initialization. */
.org 0x2a0
.word _sidata, _sdata, data_len
.word __ramfunc_load, __ramfunc_start, itcm_len
.word __wt_data_load, __wt_data_start, wt_len
.word 0, 0, 0
.word 0, 0, 0
.word _sbss, bss_len
.word 0, 0
.word 0, 0
.word 0, 0
.word 0, 0

.thumb_func
early_fault:
    b early_fault
.org 0x32c
.thumb_func
moth_entry:
    b.w Reset_Handler
.org 0x400, 0xff
