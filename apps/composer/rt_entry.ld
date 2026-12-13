/* Avoid the default GNU linker script redefining the app's _edata. */
ENTRY(moth_entry)
SECTIONS {
    .text BOOT_ORIGIN : { KEEP(*(.text)) }
}
ASSERT(SIZEOF(.text) == 0x400, "Moth RT entry block size")
ASSERT(board_vectors == BOOT_ORIGIN + 0x400, "RT application origin")
data_len = _edata - _sdata;
bss_len = _ebss - _sbss;
itcm_len = __ramfunc_hi_end - __ramfunc_start;
wt_len = __wt_data_end - __wt_data_start;
