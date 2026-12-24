ENTRY(_start)
SECTIONS
{
  . = 0x310000;
  .text : { *(.text.start) *(.text*) }
  .rodata : { *(.rodata*) }
  .data : { *(.data*) }
  /DISCARD/ : { *(.comment) *(.eh_frame) *(.note*) }
}
