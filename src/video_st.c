/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* video_st.c - ST engine: video registers, palette, search for changes. Addresses move forward by additions:
   multiplications are slow on a 68000. */
#include "ceremote.h"

#define SHIFTER_ST (*(volatile u8 *)0xFFFF8260UL) /* mode */
#define PALETTE_ST ((volatile u16 *)0xFFFF8240UL) /* 16 colours */
/* STE only */
#define LINE_EXTRA (*(volatile u8 *)0xFFFF820FUL)  /* words added to each line */
#define FINE_SCROLL (*(volatile u8 *)0xFFFF8265UL) /* fine scrolling, in pixels */

int ste;

/* reads the video registers; the base address is that of the displayed screen */
void video_read(struct video *v)
{
  int m = SHIFTER_ST & 3;
  if (m == 3) m = 2;
  v->base = video_address();
  v->mode = m;
  v->ty0 = 0;
  v->tyn = TY;
  v->w = m == 0 ? 320 : 640;
  v->h = m == 2 ? 400 : 200;
  v->planes = m == 0 ? 4 : m == 1 ? 2 : 1;
  v->xs = m == 0 ? 2 : 1;
  v->ys = m == 2 ? 1 : 2;
  v->bpl = v->sbpl = m == 2 ? 80 : 160;
  if (ste) {
    v->base |= VIDEO_LOW & 0xFE;
    v->sbpl += 2 * LINE_EXTRA;
    if (FINE_SCROLL & 15) v->sbpl += 2 * v->planes;
  }
  if (v->base < 0x800 || v->base + mul16((u16)v->sbpl, (u16)v->h) > stram_top) video_none(v);
}

/* colour of the ST (3 bits per component) or of the STE (4 bits, the lowest one stored first) */
static u32 rgb(u16 c)
{
  u32 x = 0;
  int k;
  for (k = 8; k >= 0; k -= 4) {
    int q = c >> k & 15;
    x = x << 8 | (ste ? ((q & 7) << 1 | q >> 3) * 17 : (q & 7) * 73 >> 1);
  }
  return x;
}

/* reads the palette; only registers that changed are translated */
int pal_refresh(void)
{
  static u16 seen[16]; /* registers already translated */
  volatile u16 *p = PALETTE_ST;
  int i, n = V.planes ? 1 << V.planes : 0, all = n != pal_n, change = all;
  pal_n = n;
  for (i = 0; i < n; i++) {
    u16 c = n == 2 ? (p[0] ^ i) & 1 : p[i] & (ste ? 0xFFF : 0x777); /* monochrome: bit 0 = inversion */
    if (c == seen[i] && !all) continue;
    seen[i] = c;
    pal_rgb[i] = n == 2 ? (c ? 0xFFFFFF : 0) : rgb(c);
    change = 1;
  }
  pal_rgb[BORDER] = 0;
  return change;
}

/* group g of 16 pixels of screen line y */
static void mark_group(int y, int g) { mark(y >> (V.ys == 2 ? 3 : 4), V.xs == 2 ? 2 * g : g); }

/* marks the groups of longword l, returns the first longword of the next group */
static int mark_longword(int y, int l)
{
  if (V.planes == 1) { /* two groups per longword */
    mark_group(y, 2 * l);
    mark_group(y, 2 * l + 1);
    return l + 1;
  }
  if (V.planes == 2) {
    mark_group(y, l);
    return l + 1;
  }
  mark_group(y, l >> 1);
  return (l | 1) + 1;
}

/* One line in 8 per pass in colour, one in 16 in monochrome (one per text line), shifted from one pass to the next */
void scan_work(int lines)
{
  static int y = 999, phase, step, sbpl;
  static s32 screen_offset, copy_offset; /* line y */
  int nl = V.bpl >> 2;
  if (!V.planes) return;
  if (V.sbpl != sbpl) { /* line length changed by the program: start again */
    sbpl = V.sbpl;
    y = 999;
  }
  while (lines-- > 0) {
    const u32 *a, *b;
    int o = 0, d;
    if (y >= V.h) {
      step = V.planes == 1 ? 16 : 8;
      phase = (phase + 5) & (step - 1);
      y = phase;
      screen_offset = mul16((u16)phase, (u16)V.sbpl);
      copy_offset = mul16((u16)phase, (u16)V.bpl);
    }
    a = (const u32 *)(V.base + screen_offset);
    b = (const u32 *)(shadow + copy_offset);
    while (o < nl && (d = line_diff(a + o, b + o, nl - o)) >= 0) o = mark_longword(y, o + d);
    y += step;
    screen_offset += step == 8 ? V.sbpl << 3 : V.sbpl << 4;
    copy_offset += step == 8 ? V.bpl << 3 : V.bpl << 4;
  }
}
