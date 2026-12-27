#!/bin/sh
# Builds build/RANDOM.TOS. Same packages as the main build.sh, which has to be run first (it builds elf2prg).
set -e
cd "$(dirname "$0")/../.."
P=${CROSS:-m68k-linux-gnu-}
O="-m68000 -mstrict-align -msoft-float -O2 -fomit-frame-pointer -ffreestanding -fno-pic -fno-pie -fno-builtin -fno-store-merging -fno-tree-loop-distribute-patterns -fno-stack-protector -fno-asynchronous-unwind-tables -fno-delete-null-pointer-checks --param=min-pagesize=0 -Wall -Wextra"
for f in start.S random.c; do ${P}gcc $O -c tests/atari/$f -o "build/test_${f%.*}.o"; done
cat > build/test.ld <<'L'
ENTRY(_start)
SECTIONS
{
  . = 0;
  .text : { build/test_start.o(.text) *(.text .text.* .rodata .rodata.*) . = ALIGN(16); }
  .data : { *(.data .data.*) . = ALIGN(16); }
  .bss : ALIGN(16) { *(.bss .bss.* COMMON) . = ALIGN(16); }
  /DISCARD/ : { *(.comment .note* .eh_frame*) }
}
L
${P}ld --no-warn-rwx-segments --no-warn-execstack -T build/test.ld --emit-relocs build/test_start.o build/test_random.o -o build/test.elf
build/elf2prg build/test.elf build/RANDOM.TOS 7
