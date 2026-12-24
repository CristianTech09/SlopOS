ENTRY(_start)
SECTIONS
{
  . = 0x350000;
  .text : { *(.text.start) *(.text*) }
  .rodata : { *(.rodata*) }
  .data : { *(.data*) }
  /DISCARD/ : { *(.comment) *(.eh_frame) *(.note*) }
}
