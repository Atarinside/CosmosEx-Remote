/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* colors.c - from the palette of the Atari to the colour format of the client */
#include "image.h"

struct format F;
static u32 xlat[256]; /* palette in the format of the client, in the order of the bytes to send */
u8 cpixel[16][4];
int cpixel_size;
u8 cpixel_row[16 * 4] __attribute__((aligned(4)));

/* CPIXEL: 3 bytes instead of 4 when red, green and blue fit in the 3 low or high bytes. Returns the first useful byte
   (0 or 1), -1 = no compact form */
static int cpixel_offset(void)
{
  u32 m = (u32)F.rmax << F.rsh | (u32)F.gmax << F.gsh | (u32)F.bmax << F.bsh;
  int in_low = m < 0x1000000UL, in_high = !(m & 255);
  if (!F.truecol || F.bpp != 32 || (!in_low && !in_high)) return -1;
  if (in_low && in_high) return 0;
  return in_low ? F.bigend != 0 : !F.bigend;
}

/* 0xRRGGBB to a pixel of the client, in the order of the bytes to send */
static u32 translate(u32 c)
{
  u32 r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255, x;
  x = ((r * F.rmax + 127) / 255) << F.rsh | ((g * F.gmax + 127) / 255) << F.gsh | ((b * F.bmax + 127) / 255) << F.bsh;
  if (F.bigend || F.bpp == 8) return x;
  if (F.bpp == 16) return (x & 255) << 8 | (x >> 8 & 255);
  return x << 24 | (x & 0xFF00) << 8 | (x >> 8 & 0xFF00) | x >> 24;
}

void colors_update(void)
{
  int i, k, offset = cpixel_offset();
  u8 *row = cpixel_row;
  if (F.truecol) { /* only the colours of the mode and the border: divisions are slow on a 68000 */
    for (i = 0; i < pal_n; i++) xlat[i] = translate(pal_rgb[i]);
    xlat[BORDER] = translate(pal_rgb[BORDER]);
  }
  for (i = 0; i < 16; i++) {
    u8 t[4];
    int n = putpix(t, i) - t;
    cpixel_size = offset < 0 ? n : 3;
    for (k = 0; k < cpixel_size; k++) *row++ = cpixel[i][k] = t[k + (offset > 0)];
  }
}

#ifdef ENGINE_ST /* the 68000 cannot write a word at an odd address */
u8 *putpix(u8 *o, unsigned c)
{
  const u8 *x = (const u8 *)&xlat[c];
  if (!F.truecol) {
    *o++ = (u8)c;
    return o;
  }
  if (F.bpp == 32) {
    *o++ = x[0];
    *o++ = x[1];
  }
  if (F.bpp >= 16) *o++ = x[2];
  *o++ = x[3];
  return o;
}

u8 *putraw(u8 *o, const u8 *p, int n)
{
  if (!F.truecol) {
    memcpy(o, p, n);
    return o + n;
  }
  while (n--) o = putpix(o, *p++);
  return o;
}
#else
u8 *putpix(u8 *o, unsigned c)
{
  u32 x = xlat[c];
  if (!F.truecol) {
    *o = (u8)c;
    return o + 1;
  }
  if (F.bpp == 32) {
    *(u32 *)o = x;
    return o + 4;
  }
  if (F.bpp == 16) {
    *(u16 *)o = (u16)x;
    return o + 2;
  }
  *o = (u8)x;
  return o + 1;
}

u8 *putraw(u8 *o, const u8 *p, int n)
{
  if (!F.truecol) {
    memcpy(o, p, n);
    return o + n;
  }
  if (F.bpp == 32) {
    u32 *q = (u32 *)o;
    while (n--) *q++ = xlat[*p++];
    return (u8 *)q;
  }
  if (F.bpp == 16) {
    u16 *q = (u16 *)o;
    while (n--) *q++ = (u16)xlat[*p++];
    return (u8 *)q;
  }
  while (n--) *o++ = (u8)xlat[*p++];
  return o;
}
#endif
