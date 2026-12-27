#!/bin/sh
# Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE)
# Builds and runs fuzz.c for both engines: ./fuzz.sh [connections] [seed]
# Debian / Ubuntu package: gcc-multilib (32-bit programs)
set -e
cd "$(dirname "$0")/../.."
W=build/fuzz; rm -rf $W; mkdir -p $W
cp src/*.c src/*.h tests/fuzz/fuzz.c $W/
cd $W
# hardware registers and system variables become variables of fuzz.c
sed -i -E \
  -e 's/^  return \(u32\) ?\* ?\(volatile u8 \*\)0xFFFF8201UL.*/  return (u32)fake_screen;/' \
  -e 's/\| VIDEO_LOW;/| 0;/; s/\|= VIDEO_LOW \& 0xFE/|= 0/' \
  -e 's/0xFFFF(8[0-9A-F]{3})UL/(fake_registers + 0x\1)/g; s/0xE1BUL/(fake_registers + 0x10)/' \
  -e 's/^#define HZ200 .*/#define HZ200 fake_hz200/; s/^#define FLOCK .*/#define FLOCK fake_flock/; s/^#define SYSBASE .*/#define SYSBASE fake_sysbase/' \
  -e 's/^typedef long s32;/typedef long s32;\nextern u8 fake_registers[], *fake_screen;\nextern u32 fake_hz200, fake_sysbase;\nextern u16 fake_flock;/' \
  $(ls *.c *.h | grep -v fuzz.c)
FLAGS="-m32 -g -O1 -w -fsanitize=address,undefined -fno-sanitize=alignment,shift -fno-sanitize-recover=undefined -fno-builtin -fno-strict-aliasing -fno-omit-frame-pointer"
COMMON="video.c colors.c outbuf.c hextile.c image.c protocol.c session.c slice.c auth.c input.c"
gcc $FLAGS fuzz.c $COMMON video_tt.c zrle_tt.c -o fuzz_tt
gcc $FLAGS -DENGINE_ST fuzz.c $COMMON video_st.c zrle_st.c -o fuzz_st
./fuzz_tt "${1:-500}" "${2:-1}"
./fuzz_st "${1:-500}" "${2:-1}"
