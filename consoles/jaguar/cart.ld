OUTPUT_FORMAT("elf32-m68k")
ENTRY(_start)
MEMORY { rom (rx) : ORIGIN = 0x800000, LENGTH = 6M   ram (rwx) : ORIGIN = 0x4000, LENGTH = 0x1F8000 }
SECTIONS {
  .head : { *(.head) } > rom
  .bin : { *(.rodata_bin) . = ALIGN(4); } > rom
  .data : ALIGN(4) { __data_start = .; *(.text*) *(.rodata .rodata.*) *(.data*) . = ALIGN(4); __data_end = .; } > ram AT > rom
  __data_from = LOADADDR(.data);
  .bss (NOLOAD) : ALIGN(16) { __bss_start = .; *(.bss* COMMON) . = ALIGN(4); __bss_end = .; } > ram
  /DISCARD/ : { *(.comment) *(.eh_frame*) *(.note*) }
}
