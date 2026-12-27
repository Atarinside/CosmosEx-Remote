/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* image.h - what the picture encoders share: colours, send buffer, Hextile and ZRLE. A block = 16x16 pixels of the
   canvas sent to the client; tx and ty count blocks. */
#ifndef IMAGE_H
#define IMAGE_H
#include "ceremote.h"

/* ---- colors.c: colour format requested by the client */
struct format {
  int bpp, bigend, truecol;
  int rmax, gmax, bmax;
  int rsh, gsh, bsh;
};
extern struct format F;
extern void colors_update(void);              /* to be done again when the palette or the format changes */
extern u8 *putpix(u8 *o, unsigned c);         /* writes colour c, returns the next position */
extern u8 *putraw(u8 *o, const u8 *p, int n); /* n pixels */

/* the first 16 colours in the compact form of ZRLE (CPIXEL), ready to copy, and their size */
extern u8 cpixel[16][4];
extern int cpixel_size;
extern u8 cpixel_row[16 * 4]; /* the same, one after the other */

static inline u8 *putcpix(u8 *o, unsigned c)
{
  const u8 *p = cpixel[c];
  *o++ = p[0];
  if (cpixel_size == 1) return o;
  *o++ = p[1];
  if (cpixel_size == 2) return o;
  *o++ = p[2];
  if (cpixel_size == 4) *o++ = p[3];
  return o;
}

/* the first n colours */
static inline u8 *putcpixels(u8 *o, int n)
{
  n *= cpixel_size;
  memcpy(o, cpixel_row, n);
  return o + n;
}

/* ---- outbuf.c: send buffer and headers */
#define ENCODING_RAW 0
#define ENCODING_HEXTILE 5
#define ENCODING_ZRLE 16
extern u8 *out;          /* in ST-RAM, as ACSI requires */
extern int outlen;       /* bytes written into out */
extern int nb_rect;      /* rectangles of the current picture */
extern int zlib_started; /* start of the zlib stream already sent in this session */
extern void p8(unsigned v);
extern void p16(unsigned v);
extern void p32(u32 v);
extern void ptext(const char *t, int n);
extern int rect_open(int tx, int ty, int encoding); /* a rectangle one block wide; returns its position */
extern void rect_width(int at, int blocks);         /* final width */
extern int zrle_open(int tx, int ty);               /* ZRLE rectangle, with the start of the zlib stream if needed */
extern void zrle_size(int at, int blocks);          /* final width and number of bytes */
extern void zlib_header(u8 *h, int n);              /* "stored" zlib block of n bytes: 5 bytes at h */

/* ---- hextile.c */
extern void hex_start(void);           /* new picture */
extern void hex_block(int tx, int ty); /* adds a block, in a rectangle opened if needed */
extern void hex_close(int tx);         /* end of the rectangle, before block tx */
/* details of the encoding, for zrle_tt.c which chooses between Hextile and ZRLE */
extern u16 two_mask[16];   /* after classify(): pixels of the second colour, per screen line */
extern int two_bg, two_fg; /* the two colours; two_fg = -1: solid block */
extern int classify(void); /* colours of the block in planes: 0 = one, 1 = two, 2 = more */
extern int hex_two(u8 *o, int max);
extern int hex_repeat(u8 *o);
extern int hex_can_repeat(void); /* 1 = the previous block can be repeated */
extern void hex_forget(void);
extern void hex_open(int tx, int ty);
extern void hex_cancel(int tx); /* rectangle opened for nothing on this block: remove it */

/* ---- zrle_tt.c or zrle_st.c, depending on the engine */
extern void zrle_init(void);           /* tables, at installation */
extern void zrle_start(void);          /* new picture */
extern int zrle_block(int tx, int ty); /* encodes one or more marked blocks, returns the next tx */
extern void zrle_close(int tx, int ty);

/* ---- image.c: one picture, encoded over several slices */
extern int image_busy;
extern void image_new_session(void);                    /* new client */
extern void image_set_format(const u8 *request);        /* SetPixelFormat message */
extern void image_set_encodings(int hextile, int zrle); /* SetEncodings message */
extern void image_requested(void);                      /* FramebufferUpdateRequest message */
extern void image_client_lost(int dropped);
extern void image_mode_changed(void);               /* the screen changed mode */
extern void image_palette(void);                    /* reads the palette of the Atari again */
extern int image_needed(void);                      /* 1 = there is something to send */
extern int image_begin(void);                       /* 0 = the requested format is impossible */
extern int image_step(u32 t0, u32 budget, int max); /* 1 = picture ready to leave */
#endif
