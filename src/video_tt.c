/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* video_tt.c - TT engine: video registers, canvas size, palette, search for changes */
#include "ceremote.h"

struct canvas canvas;

#define SHIFTER_TT (*(volatile u16 *)0xFFFF8262UL) /* mode in the high byte, palette bank in the low byte */
#define PALETTE_TT ((volatile u16 *)0xFFFF8400UL)  /* 256 colours */

static const struct {
  s16 w, h;
  u8 planes, xs, ys;
} modes[8] = {
    {320, 200, 4, 2, 2},  /* 0: ST low */
    {640, 200, 2, 1, 2},  /* 1: ST medium */
    {640, 400, 1, 1, 1},  /* 2: ST high */
    {0, 0, 0, 1, 1},      /* 3: does not exist */
    {640, 480, 4, 1, 1},  /* 4: TT medium */
    {0, 0, 0, 1, 1},      /* 5: does not exist */
    {1280, 960, 1, 1, 1}, /* 6: TT high */
    {320, 480, 8, 2, 1},  /* 7: TT low */
};

#define TT_HIGH 6

/* reads the video registers; the base address is that of the displayed screen */
void video_read(struct video *v)
{
  int m = SHIFTER_TT >> 8 & 7;
  v->base = video_address() | VIDEO_LOW;
  v->mode = m;
  v->w = modes[m].w;
  v->h = modes[m].h;
  v->planes = modes[m].planes;
  v->xs = modes[m].xs;
  v->ys = modes[m].ys;
  v->ty0 = m < 3 ? 2 : 0; /* ST modes: 400 useful lines, starting at line 32 of the canvas */
  v->tyn = v->h * v->ys >> 4;
  v->bpl = v->sbpl = v->w * v->planes / 8;
  if (!v->planes || v->base < 0x800 || v->base + (u32)v->bpl * v->h > stram_top) video_none(v);
}

/* The protocol gives the size of the canvas once, at the start of the session: when it changes, the session has to be
   closed. Rare: at each VBL, TOS puts back the mode that suits the monitor, TT high or one of the others. */
int canvas_fit(void)
{
  int high = V.mode == TT_HIGH, w = high ? 1280 : 640;
  if (canvas.w == w) return 0;
  canvas.w = w;
  canvas.h = high ? 960 : 480;
  canvas.tx = canvas.w >> 4;
  canvas.ty = canvas.h >> 4;
  mark_all(); /* what was marked belongs to the previous size */
  return 1;
}

/* reads the palette of the current mode */
int pal_refresh(void)
{
  volatile u16 *p = PALETTE_TT;
  int i, n = V.planes ? 1 << V.planes : 0, change = n != pal_n;
  int bank = (SHIFTER_TT & 15) * 16, inverted = V.planes == 1 ? p[0] >> 1 & 1 : 0;
  pal_n = n;
  for (i = 0; i < n; i++) {
    u32 c = V.planes == 1 ? p[254 + (i ^ inverted)] : V.planes == 8 ? p[i] : p[(bank + i) & 255];
    u32 x = (c >> 8 & 15) * 17 << 16 | (c >> 4 & 15) * 17 << 8 | (c & 15) * 17;
    if (V.mode == TT_HIGH) x = i ? 0 : 0xFFFFFF; /* black on white, whatever the palette holds */
    if (pal_rgb[i] == x) continue;
    pal_rgb[i] = x;
    change = 1;
  }
  if (n < 256) pal_rgb[BORDER] = 0;
  return change;
}

/* group g of 16 pixels of screen line y */
static void mark_group(int y, int g) { mark(y * V.ys / 16 + V.ty0, g * V.xs); }

/* compares a whole line */
static void scan_full_line(int y)
{
  int nl = V.bpl >> 2, group = V.planes * 2, o = 0, d;
  const u8 *a = (const u8 *)V.base + (long)y * V.sbpl, *b = shadow + (long)y * V.bpl;
  while (o < nl && (d = line_diff(a + o * 4, b + o * 4, nl - o)) >= 0) {
    if (group >= 4) {
      int g = (o + d) * 4 / group;
      mark_group(y, g);
      o = (g + 1) * group / 4;
    } else { /* 1 plane: two groups per longword */
      mark_group(y, 2 * (o + d));
      mark_group(y, 2 * (o + d) + 1);
      o += d + 1;
    }
  }
}

/* compares every other longword, the first or the second one depending on half; TT high: 1 plane, two groups in each */
static void scan_half_line(int y, int half)
{
  int k = 0, n = V.bpl >> 3, d, per_group = V.planes >> 2;
  const u8 *a = (const u8 *)V.base + (long)y * V.sbpl + half * 4, *b = shadow + (long)y * V.bpl + half * 4;
  while (k < n && (d = line_diff2(a + k * 8, b + k * 8, n - k)) >= 0) {
    int g;
    k += d;
    if (per_group) {
      g = k / per_group;
      mark_group(y, g);
      k = (g + 1) * per_group;
    } else {
      g = k * 4 + half * 2;
      mark_group(y, g);
      mark_group(y, g + 1);
      k++;
    }
  }
}

/* One line in 8 per pass; the position is kept from one slice to the next. 150 KB screens: every other longword; the
   half that is read alternates from one line and one pass to the next, everything is seen in 16 passes. */
void scan_work(int lines)
{
  static int phase, row, round, pass;
  if (!V.planes) return;
  while (lines-- > 0) {
    int y = row * 8 + phase;
    if (y >= V.h) {
      row = 0;
      phase = (phase + 3) & 7;
      pass++;
      if (!phase) round++;
      y = phase;
    }
    if (V.bpl < 320 && V.mode != TT_HIGH)
      scan_full_line(y);
    else
      scan_half_line(y, (row + pass + round) & 1);
    row++;
  }
}
