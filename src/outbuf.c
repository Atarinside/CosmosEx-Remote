/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* outbuf.c - send buffer: bytes, rectangle headers, zlib wrapping of ZRLE */
#include "image.h"

u8 *out;
int outlen, nb_rect, zlib_started;

void p8(unsigned v) { out[outlen++] = (u8)v; }

void p16(unsigned v)
{
  p8(v >> 8);
  p8(v);
}

void p32(u32 v)
{
  p16((unsigned)(v >> 16));
  p16((unsigned)v);
}

void ptext(const char *t, int n)
{
  memcpy(out + outlen, t, n);
  outlen += n;
}

int rect_open(int tx, int ty, int encoding)
{
  int at = outlen;
  p16(tx * 16);
  p16(ty * 16);
  p16(16);
  p16(16);
  p32(encoding);
  nb_rect++;
  return at;
}

void rect_width(int at, int blocks)
{
  out[at + 4] = (u8)(blocks >> 4);
  out[at + 5] = (u8)(blocks << 4);
}

/* The zlib stream of ZRLE only holds "stored" blocks: no compression work at all, and the client reads it normally */
int zrle_open(int tx, int ty)
{
  int at = rect_open(tx, ty, ENCODING_ZRLE);
  p32(0); /* number of bytes: see zrle_size */
  if (!zlib_started) {
    p16(0x7801);
    zlib_started = 1;
  }
  return at;
}

void zrle_size(int at, int blocks)
{
  int n = outlen - at - 16;
  rect_width(at, blocks);
  out[at + 13] = (u8)(n >> 16);
  out[at + 14] = (u8)(n >> 8);
  out[at + 15] = (u8)n;
}

void zlib_header(u8 *h, int n)
{
  h[0] = 0;
  h[1] = (u8)n;
  h[2] = (u8)(n >> 8);
  h[3] = (u8)~n;
  h[4] = (u8)(~n >> 8);
}
