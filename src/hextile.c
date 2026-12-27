/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* hextile.c - Hextile encoding (RFB, type 5). In modes with 4 planes or fewer, blocks of one or two colours are
   encoded straight from the planes. */
#include "image.h"

/* first byte of a Hextile block */
#define H_RAW 1
#define H_BG 2
#define H_FG 4
#define H_SUBRECTS 8
#define H_COLORED 16

u16 two_mask[16];
int two_bg, two_fg;
static int rect_at, rect_tx;   /* open Hextile rectangle: position in out (-1 = none) and first block */
static int known_bg, known_fg; /* colours the client already knows in this rectangle, -1 = unknown */

/* Previous block. If the next one is identical (dithered desktop), its code is copied instead of computed again */
static struct {
  int head_byte; /* H_..., without H_BG or H_FG; -1 = nothing to repeat */
  int bg, fg, len;
  const u8 *body; /* in out */
  int px_ok;      /* px is up to date */
  u32 px[64];
} prev = {-1, 0, 0, 0, NULL, 0, {0}};

int hex_can_repeat(void) { return prev.head_byte >= 0; }

void hex_forget(void) { prev.head_byte = -1; }

void hex_start(void)
{
  hex_forget();
  rect_at = -1;
}

/* writes the previous block again at o, returns its size. Colours are only sent if the client does not have them */
int hex_repeat(u8 *o)
{
  int head_byte = prev.head_byte;
  u8 *start = o++;
  if (head_byte == H_RAW)
    known_bg = known_fg = -1;
  else {
    if (prev.bg != known_bg) {
      head_byte |= H_BG;
      o = putpix(o, prev.bg);
      known_bg = prev.bg;
    }
    if (head_byte & H_COLORED)
      known_fg = -1;
    else if (head_byte & H_SUBRECTS && prev.fg != known_fg) {
      head_byte |= H_FG;
      o = putpix(o, prev.fg);
      known_fg = prev.fg;
    }
  }
  *start = (u8)head_byte;
  memcpy(o, prev.body, prev.len);
  return o + prev.len - start;
}

/* block of a single colour c */
static int hex_solid(int c, u8 *o)
{
  u8 *start = o++;
  *start = 0;
  if (c != known_bg) {
    *start = H_BG;
    o = putpix(o, c);
    known_bg = c;
  }
  prev.head_byte = 0;
  prev.bg = c;
  prev.len = 0;
  prev.px_ok = 0;
  return o - start;
}

/* colour of pixel i (0 = rightmost) of a block line: a = planes 0 and 1, b = planes 2 and 3 */
static int color(u32 a, u32 b, int i)
{
  return (int)((a >> (16 + i) & 1) | (a >> i & 1) << 1 | (b >> (16 + i) & 1) << 2 | (b >> i & 1) << 3);
}

/* a whole line of colour c, in planes */
static void solid_planes(int c, u32 *a, u32 *b)
{
  *a = (c & 1 ? 0xFFFF0000UL : 0) | (c & 2 ? 0xFFFFUL : 0);
  *b = (c & 4 ? 0xFFFF0000UL : 0) | (c & 8 ? 0xFFFFUL : 0);
}

/* Counts the colours of the block in planes (tpl): 0 = solid, 1 = two colours, 2 = more */
int classify(void)
{
  int c, y, n = scaled_down(16, V.ys);
  u32 fa, fb, ta = 0, tb = 0; /* background and foreground, in planes; foreground relative to the background */
  const u32 *l = tpl;
  two_bg = color(l[0], l[1], 15); /* background: the most frequent colour of the corners */
  two_fg = -1;
  c = color(l[0], l[1], 0);
  if (c != two_bg && c == color(l[2 * n - 2], l[2 * n - 1], 15)) two_bg = c;
  solid_planes(two_bg, &fa, &fb);
  for (y = 0; y < n; y++, l += 2) {
    u32 a = l[0] ^ fa, b = l[1] ^ fb, m = a | b, v;
    m = (m | m >> 16) & 0xFFFF;
    two_mask[y] = (u16)m;
    if (!m) continue;
    if (two_fg < 0) {
      int d = color(a, b, 31 - __builtin_clz(m));
      two_fg = two_bg ^ d;
      solid_planes(d, &ta, &tb);
    }
    v = m << 16 | m;
    if (a != (v & ta) || b != (v & tb)) return 2;
  }
  return two_fg >= 0;
}

/* Block of one or two colours, after classify(). Returns its size, or -1 if it needs more than max rectangles */
int hex_two(u8 *o, int max)
{
  int head_byte = 0;
  u8 *start = o++, *body;
  if (two_bg != known_bg) {
    head_byte |= H_BG;
    o = putpix(o, two_bg);
  }
  if (two_fg >= 0 && two_fg != known_fg) {
    head_byte |= H_FG;
    o = putpix(o, two_fg);
  }
  body = o;
  if (two_fg >= 0) {
    int y, n = scaled_down(16, V.ys), ys = V.ys, cnt = 0, first = 0;
    u32 before = 0; /* line above */
    head_byte |= H_SUBRECTS;
    o++; /* room for the number of rectangles */
    for (y = 0; y < n; y++) {
      u32 m = two_mask[y], v = m << 16;
      int x = 0, k;
      if (m == before) { /* same line: make the rectangles above taller */
        if (m)
          for (k = first; k < cnt; k++) body[2 + 2 * k] += ys;
        continue;
      }
      before = m;
      first = cnt;
      while (v) {
        int w;
        k = __builtin_clz(v);
        v <<= k;
        x += k;
        w = __builtin_clz(~v);
        v <<= w;
        if (cnt >= max) return -1;
        cnt++;
        *o++ = (u8)(x << 4 | y * ys);
        *o++ = (u8)((w - 1) << 4 | (ys - 1));
        x += w;
      }
    }
    body[0] = (u8)cnt;
    known_fg = two_fg;
  }
  known_bg = two_bg;
  prev.head_byte = head_byte & H_SUBRECTS;
  prev.bg = two_bg;
  prev.fg = two_fg;
  prev.body = body;
  prev.len = o - body;
  prev.px_ok = 0;
  *start = (u8)head_byte;
  return o - start;
}

/* uncompressed block: colour format of the client, no colour kept */
static int hex_raw(const u32 *px, u8 *o)
{
  u8 *start = o;
  *o++ = H_RAW;
  prev.head_byte = H_RAW;
  prev.body = o;
  o = putraw(o, (const u8 *)px, 256);
  prev.len = o - prev.body;
  known_bg = known_fg = -1;
  return o - start;
}

/* rectangles found by split_rects: colour, x << 4 | y, (width - 1) << 4 | (height - 1) */
static struct {
  u8 color[256], xy[256], wh[256];
} rect;

/* Splits a block (one byte per pixel) into rectangles of one colour. Returns how many, or -1 if raw is shorter.
   fg = first colour met besides bg, several = 1 if there are others */
static int split_rects(const u32 *px, int bg, int *fg, int *several)
{
  const u8 *p = (const u8 *)px;
  int bytes = F.truecol ? F.bpp >> 3 : 1, n = 0, y;
  int max = bytes == 1 ? 126 : bytes == 2 ? 254 : 255;        /* 2 bytes per rectangle */
  int max_colored = bytes == 1 ? 84 : bytes == 2 ? 126 : 169; /* 2 bytes and a colour */
  u32 f4 = (u32)bg * 0x01010101UL;
  *fg = -1;
  *several = 0;
  for (y = 0; y < 16; y++, p += 16) {
    const u32 *l = (const u32 *)p;
    int x;
    if (!((l[0] ^ f4) | (l[1] ^ f4) | (l[2] ^ f4) | (l[3] ^ f4))) continue;
    if (y && n && !((l[0] ^ l[-4]) | (l[1] ^ l[-3]) | (l[2] ^ l[-2]) | (l[3] ^ l[-1]))) {
      /* same line as the previous one: make the rectangles that end just above taller */
      int k = n - 1, ok = 0;
      while (k >= 0 && (rect.xy[k] & 15) + (rect.wh[k] & 15) == y - 1) {
        rect.wh[k--]++;
        ok = 1;
      }
      if (ok) continue;
    }
    for (x = 0; x < 16;) {
      int c = p[x], x0 = x;
      while (++x < 16 && p[x] == c);
      if (c == bg) continue;
      if (*fg < 0)
        *fg = c;
      else if (c != *fg) {
        *several = 1;
        max = max_colored;
      }
      if (n >= max) return -1;
      rect.color[n] = (u8)c;
      rect.xy[n] = (u8)(x0 << 4 | y);
      rect.wh[n] = (u8)((x - x0 - 1) << 4);
      n++;
    }
  }
  return n;
}

/* block in bytes: solid, rectangles of one or several colours, otherwise raw */
static int hex_bytes(const u32 *px, u8 *o, int raw)
{
  const u8 *p = (const u8 *)px;
  u8 *start = o;
  int bg = p[0], fg, several, n, i, head_byte = 0;
  if (prev.head_byte >= 0 && prev.px_ok && line_diff(px, prev.px, 64) < 0) return hex_repeat(o);
  memcpy(prev.px, px, 256);
  prev.px_ok = 1;
  if (raw) return hex_raw(px, o);
  if (p[15] == p[240] && p[15] != p[0]) bg = p[15]; /* the most frequent colour of the corners */
  n = split_rects(px, bg, &fg, &several);
  if (n < 0) return hex_raw(px, o);

  o++;
  if (bg != known_bg) {
    head_byte |= H_BG;
    o = putpix(o, bg);
    known_bg = bg;
  }
  prev.bg = bg;
  prev.fg = fg;
  prev.head_byte = !n ? 0 : several ? H_SUBRECTS | H_COLORED : H_SUBRECTS;
  head_byte |= prev.head_byte;
  if (n && !several && fg != known_fg) {
    head_byte |= H_FG;
    o = putpix(o, fg);
    known_fg = fg;
  }
  prev.body = o;
  if (n) *o++ = (u8)n;
  for (i = 0; i < n; i++) {
    if (several) o = putpix(o, rect.color[i]);
    *o++ = rect.xy[i];
    *o++ = rect.wh[i];
  }
  if (several) known_fg = -1;
  prev.len = o - prev.body;
  *start = (u8)head_byte;
  return o - start;
}

/* encodes a block of the canvas at address o, returns its size */
static int hex_encode(int tx, int ty, u8 *o)
{
  static u32 px[64];
  if (tile_planes(tx, ty)) {
    int l = 0;
    if (tpl_same && prev.head_byte >= 0) return hex_repeat(o);
    if (classify() < 2) {
      l = hex_two(o, !F.truecol || F.bpp == 8 ? 126 : F.bpp == 16 ? 254 : 255);
      if (l > 0) return l;
    }
    tile_expand(px);
    prev.px_ok = 0;
    return hex_bytes(px, o, l < 0);
  }
  if (!V.planes || ty < V.ty0 || ty >= V.ty0 + V.tyn) return hex_solid(BORDER, o);
  tile_pixels(tx, ty, px);
  return hex_bytes(px, o, 0);
}

void hex_open(int tx, int ty)
{
  if (rect_at >= 0) return;
  rect_at = rect_open(tx, ty, ENCODING_HEXTILE);
  rect_tx = tx;
  known_bg = known_fg = -1;
}

void hex_close(int tx)
{
  if (rect_at < 0) return;
  rect_width(rect_at, tx - rect_tx);
  rect_at = -1;
}

void hex_block(int tx, int ty)
{
  hex_open(tx, ty);
  outlen += hex_encode(tx, ty, out + outlen);
}

void hex_cancel(int tx)
{
  if (rect_at < 0 || rect_tx != tx) return;
  outlen = rect_at;
  rect_at = -1;
  nb_rect--;
}
