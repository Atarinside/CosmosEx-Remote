/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* Both engines in a single program: ST first, then TT. Once installed on an ST, the program gives everything after
   s_st_end back to TOS, and the unused TT engine becomes its send buffer: 512 bytes to read the state of the
   CosmosEx, then the picture. */
ENTRY(_start)
SECTIONS
{
  . = 0;
  .text :
  {
    build/boot.o(.text)
    . = ALIGN(16);
    build/s.o(.text .text.* .rodata .rodata.*)
    . = ALIGN(16);
    s_tt_area = .;
    build/t.o(.text .text.* .rodata .rodata.*)
    . = ALIGN(16);
    s_tt_area_end = .;
  }
  .data :
  {
    *(.data .data.*)
    . = ALIGN(16);
  }
  .bss : ALIGN(16)
  {
    build/s.o(.bss .bss.* COMMON)
    . = ALIGN(16);
    s_st_end = .;
    build/t.o(.bss .bss.* COMMON)
    . = ALIGN(16);
    s_all_end = .;
  }
  /DISCARD/ : { *(.comment .note* .eh_frame*) }
}
/* picture: 20000 bytes, plus the last blocks (see image.c) */
ASSERT(s_tt_area_end - s_tt_area >= 24576, "TT engine too small to be used as the ST send buffer")
