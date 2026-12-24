ENTRY(_start)
SECTIONS
{
  . = 0x390000;
  .text : { *(.text.start) *(.text*) }
  .rodata : { *(.rodata*) }
  .data : { *(.data*) }
  /DISCARD/ : { *(.comment) *(.eh_frame) *(.note*) }
}
