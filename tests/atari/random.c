/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* random.c - RANDOM.TOS: fills the screen with random blocks, in every mode the monitor can show (TT high needs its
   own monitor). Each screen stays still for 60 seconds, long enough to run tests/check.py <address> pictures. The mode,
   the palette and the screen are put back at the end. */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;

#define R8(a) (*(volatile u8 *)(a))
#define R16(a) (*(volatile u16 *)(a))
#define HZ200 (*(volatile u32 *)0x4BAUL)
#define SHIFTER_ST R8(0xFFFF8260UL)
#define SHIFTER_TT R16(0xFFFF8262UL)
#define SECONDS 60

static u32 seed = 987654321;

static u32 rnd(void)
{
  seed ^= seed << 13;
  seed ^= seed >> 17;
  seed ^= seed << 5;
  return seed;
}

static int is_tt(void)
{
  const u32 *c = *(const u32 **)0x5A0UL; /* cookie jar */
  if (!c) return 0;
  for (; c[0]; c += 2)
    if (c[0] == 0x5F4D4348UL) return c[1] >> 16 == 2; /* _MCH */
  return 0;
}

/* One line of a block. kind: 1 = solid, 2 = sparse, 3 = checkerboard, 4 = bar, 5 = noise in two colours, 6 = the same
   with a few stray pixels, 7 = every colour, 0 = two colours like 5 */
static void line(u16 *p, int planes, int kind, int bg, int fg, u16 mask)
{
  int k;
  for (k = 0; k < planes; k++) {
    u16 v = (u16)((bg >> k & 1 ? ~mask : 0) | (fg >> k & 1 ? mask : 0));
    if (kind == 7) v = (u16)rnd();
    if (kind == 6) v ^= (u16)(rnd() & rnd() & rnd());
    p[k] = v;
  }
}

/* 16-bit product: the 68000 has no 32-bit multiplication */
static __attribute__((noinline)) int mul(u16 a, u16 b) { return (int)((u32)a * b); }

/* w = groups of 16 pixels per line. About two blocks in three repeat the one on their left: the server has to notice */
static void fill(u16 *screen, int w, int h, int planes)
{
  int block = h == 200 ? 8 : 16, colors = (1 << planes) - 1, x, y, i, kind = 0, bg = 0, fg = 1,
      step = mul((u16)w, (u16)planes);
  u32 same = 1;
  for (y = 0; y < h; y += block, screen += step << (block == 8 ? 3 : 4)) {
    u16 *group = screen;
    for (x = 0; x < w; x++, group += planes) {
      u16 *p = group, mask = 0;
      u32 keep;
      if (!x || !(rnd() & 3)) {
        kind = (int)(rnd() & 7);
        if (rnd() & 1) {
          bg = (int)rnd() & colors;
          fg = (int)rnd() & colors;
        }
        same = rnd() | 1;
      }
      keep = seed;
      seed = same; /* same numbers = same block */
      for (i = 0; i < block; i++, p += step) {
        if (!i || rnd() & 1) mask = (u16)rnd();
        if (kind == 2) mask &= (u16)(rnd() & rnd());
        line(p, planes, kind, bg, fg,
             kind == 1   ? 0
             : kind == 3 ? (i & 1 ? 0xAAAA : 0x5555)
             : kind == 4 ? 0x0FF0
                         : mask);
      }
      seed = keep;
    }
  }
}

int main(void)
{
  static const struct {
    int mode, w, h, planes;
  } modes[6] = {{0, 20, 200, 4}, {1, 40, 200, 2}, {2, 40, 400, 1}, {4, 40, 480, 4}, {7, 20, 480, 8}, {6, 80, 960, 1}};

  static u16 saved[76800], palette[256];
  int tt = is_tt(), old = tt ? SHIFTER_TT : SHIFTER_ST, colors = tt ? 256 : 16, i, k, words = tt ? 76800 : 16000;
  volatile u16 *pal = (volatile u16 *)(tt ? 0xFFFF8400UL : 0xFFFF8240UL);
  u16 *screen = (u16 *)((u32)R8(0xFFFF8201UL) << 16 | (u32)R8(0xFFFF8203UL) << 8);
  for (i = 0; i < words; i++) saved[i] = screen[i];
  for (i = 0; i < colors; i++) palette[i] = pal[i];
  for (k = 0; k < (tt ? 6 : 3); k++) {
    u32 t;
    if (tt && ((old >> 8 & 7) == 6) != (modes[k].mode == 6)) continue; /* TT high alone, or all the others */
    if (!tt && ((old & 3) == 2) != (k == 2)) continue; /* ST: a monitor is either colour or monochrome */
    if (tt)
      SHIFTER_TT = (u16)(modes[k].mode << 8);
    else
      SHIFTER_ST = (u8)modes[k].mode;
    if (tt || k < 2)
      for (i = 0; i < colors; i++) pal[i] = (u16)rnd() & (tt ? 0xFFF : 0x777);
    if (tt) { /* colours of the monochrome mode */
      pal[254] = 0xFFF;
      pal[255] = 0x00F;
    }
    fill(screen, modes[k].w, modes[k].h, modes[k].planes);
    for (t = HZ200; HZ200 - t < SECONDS * 200UL;);
  }
  if (tt)
    SHIFTER_TT = (u16)old;
  else
    SHIFTER_ST = (u8)old;
  for (i = 0; i < colors; i++) pal[i] = palette[i];
  for (i = 0; i < words; i++) screen[i] = saved[i];
  return 0;
}
