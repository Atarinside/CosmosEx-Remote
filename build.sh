#!/bin/sh
# Builds build/CEREMOTE.PRG (Linux or WSL).
# Debian / Ubuntu packages: gcc gcc-m68k-linux-gnu
# Two engines in one program, built from the same sources: 68030 (TT, prefix t_) and 68000 (ST, STE, Mega STE, prefix s_).
set -e
VERSION=1.12
cd "$(dirname "$0")"; rm -rf build; mkdir -p build/t build/s
P=${CROSS:-m68k-linux-gnu-}; LD="${P}ld --no-warn-rwx-segments --no-warn-execstack"
FLAGS="-msoft-float -O2 -fomit-frame-pointer -ffreestanding -fno-pic -fno-pie -fno-builtin -fno-strict-aliasing -fno-tree-loop-distribute-patterns -fno-stack-protector -fno-asynchronous-unwind-tables -Wall -Wextra -Wshadow -Wno-parentheses -Wno-array-bounds --param=min-pagesize=0 -fno-delete-null-pointer-checks -DVERSION=\"$VERSION\""
engine() {   # engine <t|s> <cpu flags> <files>
  E=$1; CPU=$2; shift 2; O=
  for f in "$@"; do ${P}gcc $CPU $FLAGS -c "src/$f" -o "build/$E/${f%.*}.o"; O="$O build/$E/${f%.*}.o"; done
  LIB=; [ $E = t ] && LIB=$(${P}gcc $CPU -msoft-float -print-libgcc-file-name)
  $LD -r $O $LIB -o build/$E.o; ${P}objcopy --prefix-symbols=${E}_ build/$E.o
}
COMMON="os.c net.c video.c colors.c outbuf.c hextile.c image.c protocol.c session.c slice.c auth.c input.c status.c"
engine t -m68030 start.S common.S p2c.S $COMMON video_tt.c zrle_tt.c main.c
engine s "-m68000 -mstrict-align -fno-store-merging -DENGINE_ST" start_st.S conv_st.S common.S p2c.S $COMMON video_st.c zrle_st.c main_st.c
${P}gcc -m68000 $FLAGS -c src/boot.S -o build/boot.o
$LD -T src/ceremote.ld --emit-relocs build/boot.o build/s.o build/t.o -o build/ceremote.elf
cc -O2 -Wall -o build/elf2prg tools/elf2prg.c
build/elf2prg build/ceremote.elf build/CEREMOTE.PRG 7
