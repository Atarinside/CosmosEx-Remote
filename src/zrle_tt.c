/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* zrle_tt.c - TT engine: picks, block by block, the shorter of Hextile and ZRLE. Hextile is used for blocks of one or
   two colours, ZRLE for dithered areas and pictures: a palette, then 1, 2 or 4 bits per pixel taken straight from the
   planes. A ZRLE rectangle = a row of 16 lines, in tiles of 64 pixels (4 blocks); the last one may be shorter. */
#include "image.h"

static u16 spread2[256]; /* byte spread over 2 bits per pixel */
static u32 spread4[256]; /* and over 4 bits per pixel */

static int rect_at, rect_tx; /* open ZRLE rectangle: position in out (-1 = none), first block */
static int zlib_at;          /* its zlib block */
static int bits_used;        /* 0 = Hextile, otherwise bits per pixel; -1 = to be chosen. Kept if the block repeats */

/* pending tile: the next blocks of the same kind are added to it */
static struct {
  int n, tx, bits, bg, fg;
  u16 bits1[4][16]; /* 1 bit per pixel */
  u32 bits2[4][16]; /* 2 bits */
  u32 bits4[4][32]; /* 4 bits */
} T;

void zrle_init(void)
{
  int i, b;
  for (i = 0; i < 256; i++)
    for (b = 0; b < 8; b++)
      if (i >> b & 1) {
        spread4[i] |= 1UL << (4 * b);
        spread2[i] |= (u16)(1 << (2 * b));
      }
}

void zrle_start(void)
{
  rect_at = bits_used = -1;
  T.n = 0;
}

/* fills in the sizes of the rectangle, known only now */
static void rect_finish(void)
{
  zlib_header(out + zlib_at, outlen - zlib_at - 5);
  zrle_size(rect_at, T.tx + T.n - rect_tx);
  rect_at = -1;
}

/* writes the pending tile: number of colours, palette, then the pixels line by line */
static void tile_write(int ty)
{
  const int n = T.n;
  int k, y, nc = 1 << T.bits;
  u8 *o;
  if (rect_at < 0) {
    rect_at = zrle_open(T.tx, ty);
    rect_tx = T.tx;
    zlib_at = outlen;
    outlen += 5;
  }
  o = out + outlen;
  *o++ = (u8)nc;
  if (T.bits == 1) {
    o = putcpix(putcpix(o, T.bg), T.fg);
    for (y = 0; y < 16; y++)
      for (k = 0; k < n; k++, o += 2) *(u16 *)o = T.bits1[k][y];
  } else {
    o = putcpixels(o, nc);
    if (T.bits == 2)
      for (y = 0; y < 16; y++)
        for (k = 0; k < n; k++, o += 4) *(u32 *)o = T.bits2[k][y];
    else
      for (y = 0; y < 32; y += 2)
        for (k = 0; k < n; k++, o += 8) {
          ((u32 *)o)[0] = T.bits4[k][y];
          ((u32 *)o)[1] = T.bits4[k][y + 1];
        }
  }
  outlen = o - out;
  st_zrle++;
  if (n < 4) rect_finish();
  T.tx += n;
  T.n = 0;
}

/* writes what is pending and ends the rectangle */
static void close_rects(int ty)
{
  if (T.n) tile_write(ty);
  if (rect_at >= 0) rect_finish();
}

/* writes the block as Hextile; 0 = too many rectangles, it will be shorter as ZRLE */
static int try_hextile(int tx, int ty)
{
  int n;
  close_rects(ty);
  hex_open(tx, ty);
  n = tpl_same && hex_can_repeat() ? hex_repeat(out + outlen) : hex_two(out + outlen, 28);
  if (n < 0) {
    hex_cancel(tx);
    return 0;
  }
  outlen += n;
  return 1;
}

/* adds the block to the pending tile, after writing that tile if it is of another kind */
static void add_zrle(int tx, int ty)
{
  const u8 *p = (const u8 *)tpl;
  int y, n = scaled_down(16, V.ys), twice = V.ys == 2;
  hex_close(tx);
  hex_forget();
  if (T.n && (T.bits != bits_used || (bits_used == 1 && (T.bg != two_bg || T.fg != two_fg)))) tile_write(ty);
  if (!T.n) {
    T.tx = tx;
    T.bits = bits_used;
    T.bg = two_bg;
    T.fg = two_fg;
  }
  if (bits_used == 1) {
    u16 *q = T.bits1[T.n];
    for (y = 0; y < n; y++) {
      *q++ = two_mask[y];
      if (twice) *q++ = two_mask[y];
    }
  } else if (bits_used == 2) {
    u32 *q = T.bits2[T.n];
    for (y = n; y--; p += 8) {
      u32 v = (u32)(spread2[p[0]] | spread2[p[2]] << 1) << 16 | (spread2[p[1]] | spread2[p[3]] << 1);
      *q++ = v;
      if (twice) *q++ = v;
    }
  } else {
    u32 *q = T.bits4[T.n];
    for (y = n; y--; p += 8) {
      u32 left = spread4[p[0]] | spread4[p[2]] << 1 | spread4[p[4]] << 2 | spread4[p[6]] << 3;
      u32 right = spread4[p[1]] | spread4[p[3]] << 1 | spread4[p[5]] << 2 | spread4[p[7]] << 3;
      *q++ = left;
      *q++ = right;
      if (twice) {
        *q++ = left;
        *q++ = right;
      }
    }
  }
  if (++T.n == 4) tile_write(ty);
}

/* Encodes one block. The choice depends on its number of colours: one or two = Hextile, unless that takes more than 28
   rectangles; otherwise ZRLE */
int zrle_block(int tx, int ty)
{
  unmark(ty, tx);
  if (!tile_planes(tx, ty)) { /* border, or 256 colour mode */
    bits_used = -1;
    close_rects(ty);
    hex_block(tx, ty);
    return tx + 1;
  }
  if (!tpl_same || bits_used < 0) bits_used = classify() < 2 ? 0 : V.planes;
  if (!bits_used && (T.n || rect_at >= 0)) { /* dry run: do not close the ZRLE rectangle for nothing */
    if (hex_two(out + outlen + 16, 28) < 0) bits_used = 1;
    hex_forget();
  }
  if (!bits_used && !try_hextile(tx, ty)) bits_used = 1;
  if (bits_used) add_zrle(tx, ty);
  return tx + 1;
}

void zrle_close(int tx, int ty)
{
  hex_close(tx);
  close_rects(ty);
}
