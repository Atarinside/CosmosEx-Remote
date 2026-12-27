/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* auth.c - password: reads CEREMOTE.INF and performs the standard VNC authentication (RFB, type 2: 16-byte challenge
   encrypted with DES). DES written from the FIPS 46-3 standard. The password (8 characters) is the key, with the bits
   of each byte reversed as the VNC protocol wants. */
#include "ceremote.h"

int password_on; /* 1 = password required */
static u8 ks[16][8];
static u32 counter;
static u8 challenge[16];
static const u8 PC1[56] = {57, 49, 41, 33, 25, 17, 9,  1,  58, 50, 42, 34, 26, 18, 10, 2,  59, 51, 43,
                           35, 27, 19, 11, 3,  60, 52, 44, 36, 63, 55, 47, 39, 31, 23, 15, 7,  62, 54,
                           46, 38, 30, 22, 14, 6,  61, 53, 45, 37, 29, 21, 13, 5,  28, 20, 12, 4};
static const u8 PC2[48] = {14, 17, 11, 24, 1,  5,  3,  28, 15, 6,  21, 10, 23, 19, 12, 4,
                           26, 8,  16, 7,  27, 20, 13, 2,  41, 52, 31, 37, 47, 55, 30, 40,
                           51, 45, 33, 48, 44, 49, 39, 56, 34, 53, 46, 42, 50, 36, 29, 32};
static const u8 PP[32] = {16, 7, 20, 21, 29, 12, 28, 17, 1,  15, 23, 26, 5,  18, 31, 10,
                          2,  8, 24, 14, 32, 27, 3,  9,  19, 13, 30, 6,  22, 11, 4,  25};
static const u8 S[8][64] = {
    {14, 4,  13, 1, 2,  15, 11, 8, 3, 10, 6, 12, 5,  9,  0,  7,  0,  15, 7,  4,  14, 2,
     13, 1,  10, 6, 12, 11, 9,  5, 3, 8,  4, 1,  14, 8,  13, 6,  2,  11, 15, 12, 9,  7,
     3,  10, 5,  0, 15, 12, 8,  2, 4, 9,  1, 7,  5,  11, 3,  14, 10, 0,  6,  13},
    {15, 1,  8, 14, 6,  11, 3,  4, 9, 7, 2,  13, 12, 0, 5, 10, 3,  13, 4,  7, 15, 2,  8, 14, 12, 0, 1, 10, 6, 9, 11, 5,
     0,  14, 7, 11, 10, 4,  13, 1, 5, 8, 12, 6,  9,  3, 2, 15, 13, 8,  10, 1, 3,  15, 4, 2,  11, 6, 7, 12, 0, 5, 14, 9},
    {10, 0,  9,  14, 6, 3,  15, 5,  1,  13, 12, 7, 11, 4,  2,  8,  13, 7, 0,  9, 3, 4,
     6,  10, 2,  8,  5, 14, 12, 11, 15, 1,  13, 6, 4,  9,  8,  15, 3,  0, 11, 1, 2, 12,
     5,  10, 14, 7,  1, 10, 13, 0,  6,  9,  8,  7, 4,  15, 14, 3,  11, 5, 2,  12},
    {7, 13, 14, 3, 0, 6,  9, 10, 1,  2, 8,  5, 11, 12, 4,  15, 13, 8,  11, 5, 6, 15,
     0, 3,  4,  7, 2, 12, 1, 10, 14, 9, 10, 6, 9,  0,  12, 11, 7,  13, 15, 1, 3, 14,
     5, 2,  8,  4, 3, 15, 0, 6,  10, 1, 13, 8, 9,  4,  5,  11, 12, 7,  2,  14},
    {2,  12, 4, 1,  7,  10, 11, 6, 8, 5,  3, 15, 13, 0,  14, 9,  14, 11, 2,  12, 4,  7,
     13, 1,  5, 0,  15, 10, 3,  9, 8, 6,  4, 2,  1,  11, 10, 13, 7,  8,  15, 9,  12, 5,
     6,  3,  0, 14, 11, 8,  12, 7, 1, 14, 2, 13, 6,  15, 0,  9,  10, 4,  5,  3},
    {12, 1,  10, 15, 9,  2,  6, 8,  0, 13, 3,  4,  14, 7,  5, 11, 10, 15, 4, 2, 7, 12,
     9,  5,  6,  1,  13, 14, 0, 11, 3, 8,  9,  14, 15, 5,  2, 8,  12, 3,  7, 0, 4, 10,
     1,  13, 11, 6,  4,  3,  2, 12, 9, 5,  15, 10, 11, 14, 1, 7,  6,  0,  8, 13},
    {4, 11, 2,  14, 15, 0, 8, 13, 3,  12, 9, 7, 5, 10, 6, 1, 13, 0,  11, 7, 4, 9, 1,  10, 14, 3, 5, 12, 2,  15, 8, 6,
     1, 4,  11, 13, 12, 3, 7, 14, 10, 15, 6, 8, 0, 5,  9, 2, 6,  11, 13, 8, 1, 4, 10, 7,  9,  5, 0, 15, 14, 2,  3, 12},
    {13, 2, 8, 4, 6,  15, 11, 1, 10, 9,  3,  14, 5, 0, 12, 7, 1, 15, 13, 8, 10, 3, 7,  4,  12, 5, 6, 11, 0, 14, 9, 2, 7,
     11, 4, 1, 9, 12, 14, 2,  0, 6,  10, 13, 15, 3, 5, 8,  2, 1, 14, 7,  4, 10, 8, 13, 15, 12, 9, 0, 3,  5, 6,  11}};

/* bits numbered from 1 to 64, as in the standard */
static int bit(const u8 *b, int n)
{
  n--;
  return b[n >> 3] >> (7 - (n & 7)) & 1;
}

/* rotates one half of the key left by one */
static void rotate(u8 *m)
{
  u8 t = m[0];
  int i;
  for (i = 0; i < 27; i++) m[i] = m[i + 1];
  m[27] = t;
}

/* the 16 subkeys */
static void make_subkeys(const u8 *k)
{
  u8 cd[56];
  int r, i, j, n;
  for (i = 0; i < 56; i++) cd[i] = (u8)bit(k, PC1[i]);
  for (r = 0; r < 16; r++) {
    for (n = (r < 2 || r == 8 || r == 15) ? 1 : 2; n; n--) {
      rotate(cd);
      rotate(cd + 28);
    }
    for (i = 0; i < 8; i++) {
      u8 t = 0;
      for (j = 0; j < 6; j++) t = (u8)(t << 1 | cd[PC2[i * 6 + j] - 1]);
      ks[r][i] = t;
    }
  }
}

/* encrypts 8 bytes */
static void des(const u8 *in, u8 *o)
{
  u32 l = 0, r = 0, f, x;
  int i, n;
  for (i = 0; i < 32; i++) {
    l = l << 1 | (u32)bit(in, 58 + (i >> 3) * 2 - (i & 7) * 8);
    r = r << 1 | (u32)bit(in, 57 + (i >> 3) * 2 - (i & 7) * 8);
  } /* initial permutation */
  for (n = 0; n < 16; n++) {
    x = r << 1 | r >> 31;
    f = 0;                /* the 8 overlapping groups of 6 bits: rotate by 4 each time */
    x = x << 4 | x >> 28; /* first group: bits 32,1..5, brought into the 6 low bits */
    for (i = 0; i < 8; i++) {
      int v = (int)(x & 63) ^ ks[n][i];
      f = f << 4 | S[i][(v & 0x20) | (v & 1) << 4 | (v >> 1 & 15)];
      x = x << 4 | x >> 28;
    }
    for (x = 0, i = 0; i < 32; i++) x = x << 1 | (f >> (32 - PP[i]) & 1);
    x ^= l;
    l = r;
    r = x;
  }
  for (i = 0; i < 8; i++) o[i] = 0;
  for (i = 0; i < 32; i++) { /* final (inverse) permutation, halves swapped */
    int a = 58 + (i >> 3) * 2 - (i & 7) * 8 - 1, b = a - 1;
    if (r >> (31 - i) & 1) o[a >> 3] |= (u8)(0x80 >> (a & 7));
    if (l >> (31 - i) & 1) o[b >> 3] |= (u8)(0x80 >> (b & 7));
  }
}

/* start of the next line, or end of the text */
static const char *next_line(const char *p)
{
  while (*p && *p != 10) p++;
  return *p ? p + 1 : p;
}

/* does p start with the name, in upper or lower case? Returns what follows, or NULL */
static const char *after_name(const char *p, const char *name)
{
  for (; *name; name++, p++)
    if (*p != *name && !(*p >= 'a' && *p <= 'z' && *p - 32 == *name)) return NULL;
  return p;
}

/* turns the password into a key: 8 characters at most, padded with zeros. Returns 0 if it is empty */
static int password_read(const char *p)
{
  static u8 k[8];
  int i, b;
  for (i = 0; i < 8; i++) {
    u8 c = 0, r = 0;
    if (*p && *p != 13 && *p != 10) c = (u8)*p++;
    for (b = 0; b < 8; b++)
      if (c >> b & 1) r |= (u8)(0x80 >> b);
    k[i] = r;
  }
  if (!k[0]) return 0;
  make_subkeys(k);
  memset(k, 0, sizeof(k));
  return 1;
}

/* in user mode */
int auth_init(void)
{
  static char t[512];
  const char *p, *q = NULL;
  int h, n;
  h = f_open("CEREMOTE.INF");
  if (h < 0) h = f_open("\\AUTO\\CEREMOTE.INF");
  if (h < 0) return 0;
  n = (int)f_read(h, t, sizeof(t) - 1);
  f_close(h);
  t[n > 0 ? n : 0] = 0;
  for (p = t; *p && !q; p = next_line(p)) q = after_name(p, "PASSWORD=");
  password_on = q && password_read(q);
  memset(t, 0, sizeof(t)); /* do not leave the password in memory */
  return password_on ? 1 : -1;
}

/* a different challenge for each connection: clocks and counters, mixed by the encryption */
void auth_challenge(u8 *o)
{
  u32 g[2];
  int i, x, y;
  cursor_pos(&x, &y);
  g[0] = utime() ^ HZ200 << 16;
  g[1] = ++counter ^ st_acsi_us << 7 ^ (u32)(x << 8 ^ y);
  des((u8 *)g, challenge);
  g[0] ^= utime() << 9 ^ *(u32 *)challenge;
  g[1] ^= *(u32 *)(challenge + 4);
  des((u8 *)g, challenge + 8);
  for (i = 0; i < 16; i++) o[i] = challenge[i];
}

/* 1 = the client encrypted the challenge with the right password. The comparison always takes the same time */
int auth_ok(const u8 *response)
{
  static u8 a[8];
  int i, d = 0;
  des(challenge, a);
  for (i = 0; i < 8; i++) d |= a[i] ^ response[i];
  des(challenge + 8, a);
  for (i = 0; i < 8; i++) d |= a[i] ^ response[i + 8];
  return !d;
}
