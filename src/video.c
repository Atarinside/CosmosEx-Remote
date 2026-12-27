/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* video.c - picture of the Atari, part shared by both engines: mode, blocks to send again, reading a block. The
   screen is read directly (video registers, no TOS) and compared with a copy: shadow. */
#include "ceremote.h"

struct video V;
u8 *shadow;
u32 stram_top;
u8 dirty[TY_MAX][TX_MAX] __attribute__((aligned(4))); /* cleared and read as longwords */
u8 rowd[TY_MAX];
int ndirty;
u32 pal_rgb[256];
int pal_n;
u32 tpl[32];
int tpl_same;
static int tpl_ok; /* tpl holds the last block read */

/* ---- blocks to send again */
static void mark_one(int ty, int tx)
{
  if (dirty[ty][tx]) return;
  dirty[ty][tx] = 1;
  rowd[ty]++;
  ndirty++;
}

void mark(int ty, int tx)
{
  mark_one(ty, tx);
  if (V.xs == 2) mark_one(ty, tx ^ 1); /* 320 pixels: a group of 16 screen pixels = two blocks */
}

void mark_all(void)
{
  int ty;
  memset(dirty, 0, sizeof(dirty)); /* the canvas may have been larger before */
  memset(rowd, 0, sizeof(rowd));
  for (ty = 0; ty < TY; ty++) memset(dirty[ty], 1, TX);
  memset(rowd, TX, TY);
  ndirty = TX * TY;
}

/* ---- screen mode */
int video_refresh(int peek)
{
  struct video n;
  video_read(&n);
  if (n.mode == V.mode && n.planes == V.planes) {
    V.base = n.base; /* double buffering: always compare with the displayed screen */
    V.sbpl = n.sbpl;
    return 0;
  }
  if (!peek) {
    V = n;
    pal_n = 0;
    tpl_ok = 0;
    mark_all();
  }
  return 1;
}

/* unknown mode, or address outside the memory (certain bus error): do not read the screen */
void video_none(struct video *v)
{
  v->planes = 0;
  v->ty0 = v->tyn = 0;
}

/* point of the canvas sent to the client -> point of the screen */
void canvas_to_screen(int cx, int cy, int *sx, int *sy)
{
  *sx = scaled_down(cx, V.xs);
  *sy = scaled_down(cy - V.ty0 * 16, V.ys);
  if (*sy < 0) *sy = 0;
  if (V.w && *sx >= V.w) *sx = V.w - 1;
  if (V.h && *sy >= V.h) *sy = V.h - 1;
}

/* 1 = a group of 16 pixels differs between the screen (a) and the copy (b), over n lines. One loop per kind of mode, so
   that nothing is tested again on each line */
static int group_differs(const u8 *a, const u8 *b, int n)
{
  const int step_a = V.sbpl, step_b = V.bpl, planes = V.planes;
#define DIFFERS(type, k) (((const type *)a)[k] != ((const type *)b)[k])
  if (planes == 1) {
    for (; n--; a += step_a, b += step_b)
      if (DIFFERS(u16, 0)) return 1;
  } else if (planes == 2) {
    for (; n--; a += step_a, b += step_b)
      if (DIFFERS(u32, 0)) return 1;
  } else if (planes == 4) {
    for (; n--; a += step_a, b += step_b)
      if (DIFFERS(u32, 0) || DIFFERS(u32, 1)) return 1;
  } else
    for (; n--; a += step_a, b += step_b)
      if (DIFFERS(u32, 0) || DIFFERS(u32, 1) || DIFFERS(u32, 2) || DIFFERS(u32, 3)) return 1;
#undef DIFFERS
  return 0;
}

/* Compares a rectangle of the screen, bounds included, block by block. Blocks already marked are skipped */
void check_area(int x0, int y0, int x1, int y1)
{
  const int shift = V.ys == 2 ? 3 : 4, group = V.planes * 2; /* a block = 8 or 16 screen lines */
  int g, g0, g1;
  if (!V.planes) return;
  if (x0 < 0) x0 = 0;
  if (x1 >= V.w) x1 = V.w - 1;
  if (y0 < 0) y0 = 0;
  if (y1 >= V.h) y1 = V.h - 1;
  g0 = x0 >> 4;
  g1 = x1 >> 4;
  while (y0 <= y1) { /* one row of blocks */
    const u32 left = mul16((u16)g0, (u16)group);
    const u8 *a = (const u8 *)V.base + mul16((u16)y0, (u16)V.sbpl) + left;
    const u8 *b = shadow + mul16((u16)y0, (u16)V.bpl) + left;
    int ty = (y0 >> shift) + V.ty0, end = y0 | ((1 << shift) - 1);
    if (end > y1) end = y1;
    for (g = g0; g <= g1; g++, a += group, b += group) {
      int tx = V.xs == 2 ? g << 1 : g;
      if (!dirty[ty][tx] && group_differs(a, b, end - y0 + 1)) mark(ty, tx);
    }
    y0 = end + 1;
  }
}

/* ---- reading a block as planes, into tpl. s: screen, d: copy, n lines. Returns 0 if tpl did not change. Wherever
   there is a loop, V is first copied into local variables: the compiler keeps them in registers */
static u32 read_4_planes(const u8 *s, u8 *d, int n)
{
  const int step_s = V.sbpl, step_d = V.bpl;
  u32 *q = tpl, diff = 0;
  for (; n--; s += step_s, d += step_d, q += 2) {
    u32 a = ((const u32 *)s)[0], b = ((const u32 *)s)[1];
    ((u32 *)d)[0] = a;
    ((u32 *)d)[1] = b;
    diff |= (a ^ q[0]) | (b ^ q[1]);
    q[0] = a;
    q[1] = b;
  }
  return diff;
}

static u32 read_2_planes(const u8 *s, u8 *d, int n)
{
  const int step_s = V.sbpl, step_d = V.bpl;
  u32 *q = tpl, diff = 0;
  for (; n--; s += step_s, d += step_d, q += 2) {
    u32 a = *(const u32 *)s;
    *(u32 *)d = a;
    diff |= a ^ q[0];
    q[0] = a;
    q[1] = 0;
  }
  return diff;
}

static u32 read_1_plane(const u8 *s, u8 *d, int n)
{
  const int step_s = V.sbpl, step_d = V.bpl;
  u32 *q = tpl, diff = 0;
  for (; n--; s += step_s, d += step_d, q += 2) {
    u16 m = *(const u16 *)s;
    u32 a = (u32)m << 16;
    *(u16 *)d = m;
    diff |= a ^ q[0];
    q[0] = a;
    q[1] = 0;
  }
  return diff;
}

/* ST low: one half (0 or 1) of the group of 16 pixels, widened to 16 */
static u32 read_half(const u8 *s, u8 *d, int n, int half, int *change)
{
  static u16 dbl[256]; /* byte with each pixel doubled */
  const int step_s = V.sbpl, step_d = V.bpl;
  u32 *q = tpl, diff = 0;
  if (!dbl[1]) {
    int i, b;
    for (i = 0; i < 256; i++)
      for (b = 0; b < 8; b++)
        if (i >> b & 1) dbl[i] |= (u16)(3 << (2 * b));
  }
  for (; n--; s += step_s, d += step_d, q += 2) {
    u32 a = ((const u32 *)s)[0], b = ((const u32 *)s)[1];
    if (((u32 *)d)[0] != a || ((u32 *)d)[1] != b) {
      ((u32 *)d)[0] = a;
      ((u32 *)d)[1] = b;
      *change = 1;
    }
    a = (u32)dbl[d[half]] << 16 | dbl[d[2 + half]];
    b = (u32)dbl[d[4 + half]] << 16 | dbl[d[6 + half]];
    diff |= (a ^ q[0]) | (b ^ q[1]);
    q[0] = a;
    q[1] = b;
  }
  return diff;
}

/* see ceremote.h */
int tile_planes(int tx, int ty)
{
  int r = ty - V.ty0, n = scaled_down(16, V.ys), change = 0;
  int x = scaled_down(tx, V.xs) * V.planes * 2, y = r << (V.ys == 2 ? 3 : 4); /* bytes before tx, first line */
  long start = (long)y * V.sbpl;
  const u8 *s = (const u8 *)V.base + start + x;
  u8 *d = shadow + (V.bpl == V.sbpl ? start : (long)y * V.bpl) + x;
  u32 diff;
  if (V.planes == 0 || V.planes > 4 || r < 0 || r >= V.tyn) {
    tpl_ok = 0;
    return 0;
  }
  if (V.xs == 2) {
    diff = read_half(s, d, n, tx & 1, &change);
    if (change) mark_one(ty, tx ^ 1); /* the copy is up to date: the other half will no longer be seen as changed */
  } else if (V.planes == 4)
    diff = read_4_planes(s, d, n);
  else if (V.planes == 2)
    diff = read_2_planes(s, d, n);
  else
    diff = read_1_plane(s, d, n);
  tpl_same = !diff && tpl_ok;
  tpl_ok = 1;
  return 1;
}

/* ---- conversion to 16x16 bytes */

/* line of 16 pixels written twice */
static void write_twice(u32 *q, u32 a, u32 b, u32 c, u32 d)
{
  q[4] = q[0] = a;
  q[5] = q[1] = b;
  q[6] = q[2] = c;
  q[7] = q[3] = d;
}

/* planes of tpl to 16x16 bytes; lines are doubled if the screen has 200 lines */
void tile_expand(u32 *px)
{
  int y;
  hot_p2c_tile((const u16 *)tpl, V.planes, 8, scaled_down(16, V.ys), px);
  if (V.ys == 1) return;
  for (y = 7; y >= 0; y--) { /* in place, starting from the bottom */
    const u32 *t = px + y * 4;
    write_twice(px + y * 8, t[0], t[1], t[2], t[3]);
  }
}

/* slower way, for the modes tile_planes does not handle (TT low: 256 colours, doubled pixels) */
void tile_pixels(int tx, int ty, u32 *px)
{
  static u32 t[16 * 4]; /* 16 screen pixels per line */
  int r = ty - V.ty0, group = V.planes * 2, n = scaled_down(16, V.ys), y, k, change = 0;
  const u8 *s;
  u8 *d;
  if (!V.planes || r < 0 || r >= V.tyn) {
    memset(px, BORDER, 256);
    return;
  }
  s = (const u8 *)V.base + (long)(r * n) * V.sbpl + scaled_down(tx, V.xs) * group;
  d = shadow + (long)(r * n) * V.bpl + scaled_down(tx, V.xs) * group;
  for (y = 0; y < n; y++)
    for (k = 0; k < group; k += 4) {
      u32 v = *(const u32 *)(s + (long)y * V.sbpl + k), *c = (u32 *)(d + (long)y * V.bpl + k);
      if (*c == v) continue;
      *c = v;
      change = 1;
    }
  if (change) mark_one(ty, tx ^ 1); /* as in tile_planes */
  hot_p2c_tile((const u16 *)d, V.planes, V.bpl, n, t);
  for (y = 0; y < n; y++) { /* one half of the group, each pixel doubled */
    u32 *q = px + y * V.ys * 4;
    const u8 *h = (const u8 *)(t + y * 4) + (tx & 1) * 8;
    for (k = 0; k < 8; k++) ((u16 *)q)[k] = (u16)(h[k] * 0x101);
    if (V.ys == 2) write_twice(q, q[0], q[1], q[2], q[3]);
  }
}
