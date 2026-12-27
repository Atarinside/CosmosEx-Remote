/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* elf2prg - ELF 68k (ld --emit-relocs, linked at address 0) -> TOS program with its relocation table. Usage: elf2prg
   in.elf out.prg [program flags, default 7] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8;
typedef unsigned int u32;
static u8 *d;
static long size;

static void die(const char *m)
{
  fprintf(stderr, "elf2prg: %s\n", m);
  exit(1);
}

static u32 r32(long o)
{
  if (o < 0 || o + 4 > size) die("truncated file");
  return (u32)d[o] << 24 | (u32)d[o + 1] << 16 | (u32)d[o + 2] << 8 | d[o + 3];
}

static u32 r16(long o)
{
  if (o < 0 || o + 2 > size) die("truncated file");
  return (u32)d[o] << 8 | d[o + 1];
}

typedef struct {
  u32 type, addr, off, size;
  int found;
} SEC;

static u32 shoff;
static int nsec, strsec;

static SEC sec(const char *name)
{
  SEC s;
  int i;
  u32 names = r32(shoff + strsec * 40L + 16);
  memset(&s, 0, sizeof(s));
  for (i = 0; i < nsec; i++) {
    long h = shoff + i * 40L, n = (long)names + r32(h);
    if (n + (long)strlen(name) < size && !strcmp((char *)d + n, name)) {
      s.type = r32(h + 4);
      s.addr = r32(h + 12);
      s.off = r32(h + 16);
      s.size = r32(h + 20);
      s.found = 1;
      if (s.type != 8 && (long)s.off + (long)s.size > size) die("truncated section");
      break;
    }
  }
  return s;
}

static int cmp(const void *a, const void *b)
{
  u32 x = *(const u32 *)a, y = *(const u32 *)b;
  return x < y ? -1 : x > y;
}

static void w32(FILE *f, u32 v)
{
  putc((int)(v >> 24), f);
  putc((int)(v >> 16 & 255), f);
  putc((int)(v >> 8 & 255), f);
  putc((int)(v & 255), f);
}

int main(int argc, char **argv)
{
  FILE *f;
  SEC t, da, b;
  u32 *rel;
  int n = 0, i, k, flags = argc > 3 ? (int)strtol(argv[3], 0, 0) : 7;
  static const char *const rn[] = {".rela.text", ".rela.data"};
  if (argc < 3) die("usage: elf2prg in.elf out.prg [flags]");
  if (!(f = fopen(argv[1], "rb"))) die("cannot open input file");
  fseek(f, 0, SEEK_END);
  size = ftell(f);
  rewind(f);
  d = malloc((size_t)size + 1);
  if (!d || fread(d, 1, (size_t)size, f) != (size_t)size) die("read error");
  fclose(f);
  d[size] = 0;
  if (size < 52 || memcmp(d, "\177ELF\1\2", 6)) die("not a 32-bit big-endian ELF file");
  shoff = r32(32);
  nsec = (int)r16(48);
  strsec = (int)r16(50);
  t = sec(".text");
  da = sec(".data");
  b = sec(".bss");
  if (!t.found || t.addr || (da.size && da.addr != t.size) || (b.size && b.addr != t.size + da.size))
    die("text, data and bss must follow each other from address 0");
  rel = malloc(((size_t)size / 12 + 1) * sizeof(u32));
  if (!rel) die("out of memory");
  for (k = 0; k < 2; k++) {
    SEC s = sec(rn[k]);
    u32 o;
    if (!s.found || s.type != 4) continue;
    for (o = s.off; o < s.off + s.size; o += 12) {
      int ty = (int)(r32(o + 4) & 255);
      if (ty == 1) {
        rel[n] = r32(o);
        if (rel[n] & 1) die("relocation at an odd address");
        n++;
      } /* R_68K_32 */
      else if (ty && ty != 4 && ty != 5 && ty != 6)
        die("unsupported relocation type"); /* PC relative: nothing to do */
    }
  }
  qsort(rel, (size_t)n, sizeof(u32), cmp);
  if (!(f = fopen(argv[2], "wb"))) die("cannot create output file");
  putc(0x60, f);
  putc(0x1A, f);
  w32(f, t.size);
  w32(f, da.size);
  w32(f, b.size);
  w32(f, 0);
  w32(f, 0);
  w32(f, (u32)flags);
  putc(0, f);
  putc(0, f);
  fwrite(d + t.off, 1, t.size, f);
  if (da.size) fwrite(d + da.off, 1, da.size, f);
  if (!n)
    w32(f, 0);
  else {
    u32 p = rel[0];
    w32(f, p);
    for (i = 1; i < n; i++) {
      u32 g = rel[i] - p;
      if (!g) continue;
      while (g > 254) {
        putc(1, f);
        g -= 254;
      }
      putc((int)g, f);
      p = rel[i];
    }
    putc(0, f);
  }
  if (fclose(f)) die("write error");
  printf("%s: text %u, data %u, bss %u, relocations %d\n", argv[2], t.size, da.size, b.size, n);
  return 0;
}
