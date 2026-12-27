/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* zrle_st.c - ST engine: everything is sent as ZRLE, in tiles of 64x16 canvas pixels (4 blocks). Pixels are not
   converted: the planes that vary within the tile are copied (1 plane) or interleaved (2 or 4 planes). Each tile is a
   zlib block of its own, of even size: the data always lands on an even address, as the 68000 requires. */
#include "image.h"

/* tables also read by conv_st.S: one byte spread out */
u16 spread2[256]; /* over 2 bits per pixel */
u16 double1[256]; /* each pixel doubled, 1 bit per pixel */
u32 double2[256]; /* doubled, 2 bits */
u32 double4[512]; /* doubled, 4 bits: 2 longwords per byte */

/* conv_st.S */
/* result of tile_read_12 and tile_read_4: OR of the 4 planes, then AND (one word per plane) */
extern u32 tile_or_and[4];
extern void tile_read_12(const void *screen, void *copy, void *t, int gap_screen, int gap_copy, int lines, int longs);
extern void tile_read_4(const void *screen, void *copy, void *t, int gap_screen, int gap_copy, int lines, int longs);
/* compares two planes: 0 = equal, 1 = opposite, -1 = neither */
extern int compare_planes(const u16 *t, int gap, int np, int n);
extern void conv1_med(const void *plane, const void *unused, u8 *o);
extern void conv1_low(const void *plane, const void *unused, u8 *o);
extern void conv2_med(const void *plane0, const void *plane1, u8 *o);
extern void conv2_low(const void *plane0, const void *plane1, u8 *o);
extern void conv4_low(const void *plane0, const void *unused, u8 *o);

static int rect_at, rect_tx; /* open rectangle: position in out (-1 = none), first block */

/* colours of a tile: the planes that vary, and the colour given by the others */
struct colors {
  int n, plane[4];
  int bg, fg; /* fg: when a single plane varies */
};

void zrle_init(void)
{
  int i, b;
  for (i = 0; i < 256; i++)
    for (b = 0; b < 8; b++)
      if (i >> b & 1) {
        spread2[i] |= (u16)(1 << (2 * b));
        double1[i] |= (u16)(3 << (2 * b));
        double2[i] |= 5UL << (4 * b);
        double4[2 * i + (b < 4)] |= 0x11UL << (8 * (b & 3));
      }
}

void zrle_start(void) { rect_at = -1; }

void zrle_close(int tx, int ty)
{
  (void)ty;
  if (rect_at < 0) return;
  zrle_size(rect_at, tx - rect_tx);
  rect_at = -1;
}

/* closes the zlib block started at h; an empty block brings us back to an even address */
static void tile_finish(u8 *h, u8 *o)
{
  zlib_header(h, o - h - 5);
  if ((o - h) & 1) {
    zlib_header(o, 0);
    o += 5;
  }
  outlen = o - out;
}

/* ors, ands: OR and AND of all the words of each plane; t: the tile, n words per plane */
static void find_colors(struct colors *c, const u16 *ors, const u16 *ands, const u16 *t, int n)
{
  int np = V.planes, k, m = 0, bg, fg;
  c->n = c->bg = 0;
  for (k = 0; k < np; k++) {
    if (!ors[k]) continue;
    if (ands[k] == 0xFFFF)
      c->bg |= 1 << k;
    else
      c->plane[c->n++] = k;
  }
  if (!c->n) return;
  bg = c->bg;
  fg = bg | 1 << c->plane[0];
  /* planes equal or opposite to the first one (black text on white): only two colours */
  for (k = 1; k < c->n && m >= 0; k++) {
    m = compare_planes(t + c->plane[0], (c->plane[k] - c->plane[0]) * 2, np, n);
    if (m > 0)
      bg |= 1 << c->plane[k];
    else
      fg |= 1 << c->plane[k];
  }
  if (m >= 0) {
    c->n = 1;
    c->bg = bg;
    c->fg = fg;
  }
}

/* number of colours and palette of the tile */
static u8 *palette(u8 *o, const struct colors *c)
{
  int k;
  if (!c->n) {
    *o++ = 1;
    return putcpix(o, c->bg);
  }
  if (c->n == 1) {
    *o++ = 2;
    return putcpix(putcpix(o, c->bg), c->fg);
  }
  if (c->n == 2) {
    *o++ = 4;
    for (k = 0; k < 4; k++) o = putcpix(o, c->bg | (k & 1) << c->plane[0] | (k >> 1) << c->plane[1]);
    return o;
  }
  *o++ = 16;
  return putcpixels(o, 16);
}

/* ---- narrow tile (1 to 3 blocks): mouse, cursor, text */

/* t -> 1 bit per pixel. g = groups of 16 screen pixels, nb = blocks */
static u8 *narrow_1(const u16 *q, u16 *u, int g, int nb)
{
  int np = V.planes, i, y;
  for (y = scaled_down(16, V.ys); y--;) {
    if (V.xs == 2)
      for (i = g; i--; q += np) {
        *u++ = double1[*q >> 8];
        *u++ = double1[*q & 255];
      }
    else
      for (i = g; i--; q += np) *u++ = *q;
    if (V.ys == 2)
      for (i = nb; i--; u++) *u = u[-nb];
  }
  return (u8 *)u;
}

/* t -> 2 bits per pixel, medium resolution */
static u8 *narrow_2_med(const u16 *q, u16 *u, int g)
{
  int i, y;
  for (y = 8; y--;) {
    for (i = g; i--; q += 2) {
      *u++ = spread2[q[0] >> 8] | spread2[q[1] >> 8] << 1;
      *u++ = spread2[q[0] & 255] | spread2[q[1] & 255] << 1;
    }
    for (i = 2 * g; i--; u++) *u = u[-2 * g];
  }
  return (u8 *)u;
}

/* t -> 2 bits per pixel, low resolution: planes a and b */
static u8 *narrow_2_low(const u16 *a, const u16 *b, u32 *u, int g)
{
  int i, y;
  for (y = 8; y--;) {
    for (i = g; i--; a += 4, b += 4) {
      *u++ = double2[*a >> 8] | double2[*b >> 8] << 1;
      *u++ = double2[*a & 255] | double2[*b & 255] << 1;
    }
    for (i = 2 * g; i--; u++) *u = u[-2 * g];
  }
  return (u8 *)u;
}

/* t -> 4 bits per pixel, low resolution */
static u8 *narrow_4(const u16 *q, u32 *u, int g)
{
  int i, k, y;
  for (y = 8; y--;) {
    for (i = g; i--; q += 4, u += 4) {
      u32 a = 0, b = 0, c = 0, d = 0;
      for (k = 3; k >= 0; k--) {
        const u32 *x = double4 + 2 * (q[k] >> 8), *z = double4 + 2 * (q[k] & 255);
        a = a + a | x[0];
        b = b + b | x[1];
        c = c + c | z[0];
        d = d + d | z[1];
      }
      u[0] = a;
      u[1] = b;
      u[2] = c;
      u[3] = d;
    }
    for (i = 4 * g; i--; u++) *u = u[-4 * g];
  }
  return (u8 *)u;
}

/* s: screen, d: copy; nb blocks, in pairs in low resolution */
static u8 *tile_narrow(const u16 *s, u16 *d, u8 *o, int nb)
{
  static u16 t[48];
  struct colors c;
  u16 ors[4] = {0, 0, 0, 0}, ands[4] = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF}, *q = t;
  int np = V.planes, n = scaled_down(16, V.ys), g = scaled_down(nb, V.xs), i, k, y;
  int words = np == 4 ? g << 2 : np == 2 ? g << 1 : g, gap_s = (V.sbpl >> 1) - words, gap_d = (V.bpl >> 1) - words;
  for (y = n; y--; s += gap_s, d += gap_d)
    for (i = g; i--;)
      for (k = 0; k < np; k++) {
        u16 v = *s++;
        *d++ = v;
        *q++ = v;
        ors[k] |= v;
        ands[k] &= v;
      }
  find_colors(&c, ors, ands, t, n == 16 ? g << 4 : g << 3);
  o = palette(o, &c);
  switch (c.n) {
  case 0: return o;
  case 1: return narrow_1(t + c.plane[0], (u16 *)o, g, nb);
  case 2: return np == 2 ? narrow_2_med(t, (u16 *)o, g) : narrow_2_low(t + c.plane[0], t + c.plane[1], (u32 *)o, g);
  }
  return narrow_4(t, (u32 *)o, g);
}

/* ---- full tile (4 blocks), converted by conv_st.S */

/* high resolution: read straight into its place in the output */
static u8 *tile_mono(const u8 *s, u8 *d, u8 *o)
{
  u8 *p = o;
  *p++ = 2;
  p = putcpix(putcpix(p, 0), 1);
  tile_read_12(s, d, p, V.sbpl - 8, V.bpl - 8, 16, 2);
  if (tile_or_and[0] && tile_or_and[2] != 0xFFFFFFFFUL) return p + 128;
  *o++ = 1; /* solid after all */
  return putcpix(o, tile_or_and[0] != 0);
}

/* low and medium resolution: read into t, then converted according to the planes that vary */
static u8 *tile_color(const u8 *s, u8 *d, u8 *o)
{
  static u16 t[64];
  struct colors c;
  int med = V.planes == 2;
  (med ? tile_read_12 : tile_read_4)(s, d, t, V.sbpl - 16, V.bpl - 16, 8, 4);
  find_colors(&c, (u16 *)tile_or_and, (u16 *)tile_or_and + 4, t, med ? 32 : 16);
  o = palette(o, &c);
  switch (c.n) {
  case 0: return o;
  case 1: (med ? conv1_med : conv1_low)(t + c.plane[0], NULL, o); return o + 128;
  case 2: (med ? conv2_med : conv2_low)(t + c.plane[0], t + c.plane[1], o); return o + 256;
  }
  conv4_low(t, NULL, o);
  return o + 512;
}

/* marked blocks in a row from tx on, 4 at most (320 pixels: in pairs); they are no longer marked. Returns how many */
static int unmark_run(int ty, int tx)
{
  u8 *l = &dirty[ty][tx];
  int n = 0, marked = 0, max = TX - tx;
  if (!(tx & 3) && *(u32 *)l == 0x01010101UL) { /* the most frequent case: all four */
    *(u32 *)l = 0;
    n = marked = 4;
  } else {
    if (max > 4) max = 4;
    while (n < max && (l[n] || (V.xs == 2 && l[n + 1]))) {
      int k;
      for (k = V.xs; k--; n++) {
        marked += l[n];
        l[n] = 0;
      }
    }
  }
  rowd[ty] -= marked;
  ndirty -= marked;
  return n;
}

/* tile of 4 blocks at most, starting at tx. Low resolution: blocks go in pairs (16 screen pixels) */
int zrle_block(int tx, int ty)
{
  int xs = V.xs, nb, x;
  u16 line = (u16)(V.ys == 2 ? ty << 3 : ty << 4);
  const u8 *s = (const u8 *)V.base + mul16(line, (u16)V.sbpl);
  u8 *d = shadow + mul16(line, (u16)V.bpl), *h, *o;
  tx &= ~(xs - 1);
  nb = unmark_run(ty, tx);
  if (rect_at < 0) {
    rect_at = zrle_open(tx, ty);
    rect_tx = tx;
  }
  x = V.planes == 1 ? tx << 1 : tx << 2; /* bytes before tx */
  s += x;
  d += x;
  h = out + outlen;
  o = h + 5;
  if (nb < 4)
    o = tile_narrow((const u16 *)s, (u16 *)d, o, nb);
  else if (V.planes == 1)
    o = tile_mono(s, d, o);
  else
    o = tile_color(s, d, o);
  tile_finish(h, o);
  st_zrle++;
  return tx + nb;
}
