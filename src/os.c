/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* os.c - TOS calls (never from the interrupt), text, cookies */
#include "ceremote.h"
#include <stdarg.h>

/* TOS call: trap t, n words */
static s32 T(int t, int n, ...)
{
  s16 p[10];
  int i;
  va_list a;
  va_start(a, n);
  for (i = 0; i < n; i++) p[i] = (s16)va_arg(a, int);
  va_end(a);
  return tos_call(t, p, n);
}

#define HI(x) ((int)((u32)(x) >> 16)), ((int)((u32)(x) & 0xFFFF))

void puts_(const char *s) { T(1, 3, 9, HI(s)); }

s32 key_wait(void) { return T(1, 1, 7); }

int key_pressed(void) { return T(1, 1, 0x0B) != 0; }

void *mxalloc(s32 n, int mode)
{
#ifdef ENGINE_ST /* Malloc: known by every TOS */
  s32 r = T(1, 3, 0x48, HI(n));
  (void)mode;
#else
  s32 r = T(1, 4, 0x44, HI(n), mode);
#endif
  return r > 0 ? (void *)r : NULL;
}

/* The data cache of the 68030 separates user and supervisor accesses: the same address (the stack) written in one
   mode and read in the other may give an old value. The cache is flushed at each switch. */
s32 super_(s32 x)
{
  register s32 r __asm__("d0");
  if (x) { /* back to user mode: TOS restores the USP from before Super(0), so it has to be brought up to date */
    dcache_clear();
    __asm__ volatile("move.l %1,-(%%sp)\n\tmove.w #0x20,-(%%sp)\n\tmove.l %%sp,%%a0\n\tmove.l %%a0,%%usp\n\ttrap "
                     "#1\n\taddq.l #6,%%sp"
                     : "=d"(r)
                     : "d"(x)
                     : "d1", "d2", "a0", "a1", "a2", "cc", "memory");
  } else
    __asm__ volatile("clr.l -(%%sp)\n\tmove.w #0x20,-(%%sp)\n\ttrap #1\n\taddq.l #6,%%sp"
                     : "=d"(r)
                     :
                     : "d1", "d2", "a0", "a1", "a2", "cc", "memory");
  {
    s32 v = r;
    if (!x) dcache_clear();
    return v;
  }
}

/* 1 = started from the desktop, 0 = from the AUTO folder: there, the AES is not running yet and appl_init leaves the
   version at 0 */
int from_desktop(void)
{
  static s16 control[5] = {10, 0, 1, 0, 0}, global[15], in[16], out_[16];
  static s32 addr[2];
  static void *const block[6] = {control, global, in, out_, addr, addr};
  s32 ssp;
  int version;
  __asm__ volatile("move.l %0,%%d1\n\tmove.w #200,%%d0\n\ttrap #2"
                   :
                   : "g"(block)
                   : "d0", "d1", "d2", "a0", "a1", "a2", "cc", "memory");
  ssp = super_(0); /* empties the data cache of the 68030: the AES has written in the other mode */
  version = global[0];
  super_(ssp);
  if (!version) return 0;
  control[0] = 19; /* appl_exit */
  __asm__ volatile("move.l %0,%%d1\n\tmove.w #200,%%d0\n\ttrap #2"
                   :
                   : "g"(block)
                   : "d0", "d1", "d2", "a0", "a1", "a2", "cc", "memory");
  return 1;
}

int f_create(const char *n) { return (int)(s16)T(1, 4, 0x3C, HI(n), 0); }

int f_open(const char *n) { return (int)(s16)T(1, 4, 0x3D, HI(n), 0); }

s32 f_write(int h, const void *b, s32 n) { return T(1, 6, 0x40, h, HI(n), HI(b)); }

s32 f_read(int h, void *b, s32 n) { return T(1, 6, 0x3F, h, HI(n), HI(b)); }

void f_close(int h) { T(1, 2, 0x3E, h); }

/* small sprintf; returns the length */
int fmt(char *o, const char *f, ...)
{
  char *s = o;
  va_list a;
  va_start(a, f);
  for (; *f; f++) {
    if (*f != '%') {
      *o++ = *f;
      continue;
    }
    f++;
    if (*f == 's') {
      const char *t = va_arg(a, const char *);
      while (*t) *o++ = *t++;
    } else if (*f == 'c')
      *o++ = (char)va_arg(a, int);
    else {
      char d[12];
      int n = 0;
      u32 v = va_arg(a, u32), b = *f == 'x' ? 16 : 10;
      if (*f == 'd' && (s32)v < 0) {
        *o++ = '-';
        v = -v;
      }
      do {
        d[n++] = "0123456789ABCDEF"[v % b];
        v /= b;
      } while (v);
      while (n) *o++ = d[--n];
    }
  }
  *o = 0;
  va_end(a);
  return o - s;
}

/* value of a cookie; ok = 0 if it does not exist */
u32 cookie_get(u32 id, int *ok)
{
  u32 *c = COOKIES;
  if (ok) *ok = 0;
  if (!c) return 0;
  for (; c[0]; c += 2)
    if (c[0] == id) {
      if (ok) *ok = 1;
      return c[1];
    }
  return 0;
}

int fr;

/* _AKP cookie (language) if there is one, otherwise the country in the TOS header. 2 = France, 7 = French-speaking
   Switzerland */
void language_init(void)
{
  int ok, l;
  u32 c = cookie_get(COOKIE_AKP, &ok);
  if (ok)
    l = (int)(c >> 8 & 255);
  else {
    u32 header = *(u32 *)(SYSBASE + 8);
    l = *(u16 *)(header + 0x1C) >> 1;
  }
  fr = l == 2 || l == 7;
}

/* time in microseconds: 200 Hz counter + timer C register (26 µs steps) */
u32 utime(void)
{
  u32 h;
  u8 d;
  do {
    h = HZ200;
    d = *(volatile u8 *)0xFFFFFA23UL;
  } while (h != HZ200);
  return h * 5000UL + (u32)(192 - (d > 192 ? 192 : d)) * 26UL;
}
