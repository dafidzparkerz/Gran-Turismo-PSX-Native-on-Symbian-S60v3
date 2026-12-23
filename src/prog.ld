/* the console has no write protection and the game does write into its constants: they go with the variables */
SECTIONS {
  .text : { *(.text) *(.text.*) }
  .data 0 : { @P@_data0 = .; @P@_orig = .;
/* first the variables, each where the original has it: the game reads and writes across the borders of some */
@LAYOUT@
. = ALIGN(16); *(.rodata) *(.rodata.*) . = ALIGN(16); *(.data) *(.data.*) *(.sdata) . = ALIGN(16); @P@_data1 = .; }
  .bss 0 : { . = ALIGN(32); @P@_bss0 = .; *(.bss) *(.bss.*) *(.sbss) *(COMMON) . = ALIGN(16); @P@_bss1 = .; }
}
