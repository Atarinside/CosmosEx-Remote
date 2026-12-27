/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* image.c - one picture (FramebufferUpdate): choice of the encoding, palette, changed blocks, over several slices.
   What the client asks for (colour format, encodings) is only applied between two pictures. */
#include "session.h"

/* Maximum size of a picture. Sending through the CosmosEx is blocking: when its kernel has no room left (45 KB at the
   start of a session), the whole CosmosEx waits, disks included. A client asks for picture N+1 as soon as N starts to
   arrive: at most two pictures are on their way. */
#define IMAGE_MAX 20000L

int image_busy;
static int header;      /* its position in out */
static int tx, ty;      /* next block to look at */
static int zlib_before; /* zlib_started before the picture, to be able to drop it */

static enum { ENC_RAW, ENC_HEXTILE, ENC_ZRLE } encoding;

static int encodings_pending, want_hextile, want_zrle;
static int format_pending;
static u8 wanted_format[20];

static enum { PAL_TO_SEND, PAL_SENT, PAL_CHANGED } palette;

/* Client gone just after receiving ZRLE, twice in a row: it may not understand it, so Hextile is used instead. A bad
   network looks the same from here, so ZRLE is tried again after a while: one more loss is then enough to give up */
static int zrle_trial;    /* 0 = no ZRLE in this session, otherwise 1 + pictures requested since */
static int zrle_failures; /* sessions lost in a row */
static u32 t_zrle_lost;   /* the last one */
#define ZRLE_ACCEPTED 3
#define ZRLE_REJECTED 2
#define ZRLE_RETRY (120 * VBL_S)

static int zrle_allowed(void)
{
  if (zrle_failures >= ZRLE_REJECTED && elapsed(t_zrle_lost, ZRLE_RETRY)) zrle_failures = ZRLE_REJECTED - 1;
  return zrle_failures < ZRLE_REJECTED;
}

void image_new_session(void)
{
  encoding = ENC_RAW;
  encodings_pending = format_pending = 0;
  palette = PAL_TO_SEND;
  image_busy = 0;
  zlib_started = zrle_trial = 0;
  F.bpp = 8;
  F.bigend = 1;
  F.truecol = 0;
}

void image_set_format(const u8 *request)
{
  memcpy(wanted_format, request, sizeof(wanted_format));
  format_pending = 1;
}

void image_set_encodings(int hextile, int zrle)
{
  want_hextile = hextile;
  want_zrle = zrle;
  encodings_pending = 1;
}

void image_requested(void)
{
  if (zrle_trial && zrle_trial < ZRLE_ACCEPTED) zrle_trial++;
}

/* dropped = 1 if the client broke the connection itself: it may not understand ZRLE */
void image_client_lost(int dropped)
{
  image_busy = 0;
  if (zrle_trial >= ZRLE_ACCEPTED)
    zrle_failures = 0;
  else if (zrle_trial && dropped && zrle_failures < ZRLE_REJECTED) {
    zrle_failures++;
    t_zrle_lost = vbl;
  }
}

/* new screen mode: the picture in progress is worthless */
void image_mode_changed(void)
{
  palette = PAL_TO_SEND;
  if (!image_busy) return;
  image_busy = 0; /* picture started in the previous mode: dropped */
  outlen = 0;
  zlib_started = zlib_before;
}

void image_palette(void)
{
  if (!pal_refresh() || palette != PAL_SENT) return;
  palette = PAL_CHANGED;
  if (F.truecol) mark_all();
}

int image_needed(void) { return ndirty || palette != PAL_SENT || format_pending; }

/* applies the SetPixelFormat message; everything has to be sent again. Returns 0 if the format is impossible */
static int apply_format(void)
{
  const u8 *p = wanted_format;
  format_pending = 0;
  F.bpp = p[4];
  F.bigend = p[6];
  F.truecol = p[7];
  F.rmax = p[8] << 8 | p[9];
  F.gmax = p[10] << 8 | p[11];
  F.bmax = p[12] << 8 | p[13];
  F.rsh = p[14];
  F.gsh = p[15];
  F.bsh = p[16];
  if (F.bpp != 8 && F.bpp != 16 && F.bpp != 32) {
    F.bpp = 8;
    F.truecol = 0;
  }
  if (F.bpp != 8 && !F.truecol) return 0;
  palette = PAL_TO_SEND;
  mark_all();
  return 1;
}

/* SetColourMapEntries message: n colours from the first one */
static void palette_message(int first, int n)
{
  int i;
  p16(1 << 8);
  p16(first);
  p16(n);
  for (i = first; i < first + n; i++) {
    u32 c = pal_rgb[i];
    p16((c >> 16 & 255) * 257);
    p16((c >> 8 & 255) * 257);
    p16((c & 255) * 257);
  }
}

/* Starts a picture: applies what the client asked for, sends the palette if it changed, writes the header.
   Returns 0 if the format is impossible */
int image_begin(void)
{
  int change;
  if (format_pending && !apply_format()) return 0;
  if (encodings_pending) {
    encodings_pending = 0;
    encoding = !want_hextile ? ENC_RAW : want_zrle && zrle_allowed() ? ENC_ZRLE : ENC_HEXTILE;
  }
  outlen = 0;
  change = pal_refresh();
  if (change || palette != PAL_SENT) {
    colors_update();
    if (F.truecol) {
      if (change) mark_all();
    } else {
      palette_message(0, pal_n);
      if (pal_n < 256) palette_message(BORDER, 1);
      if (!ndirty) mark(0, 0); /* a palette alone does not answer the request of the client */
    }
    palette = PAL_SENT;
  }
  header = outlen;
  p32(0); /* FramebufferUpdate message, number of rectangles: filled at the end */
  image_busy = 1;
  tx = ty = 0;
  nb_rect = 0;
  zlib_before = zlib_started;
  hex_start();
  zrle_start();
  return 1;
}

/* one uncompressed block: a rectangle of its own */
static int raw_block(void)
{
  static u32 px[64];
  if (tile_planes(tx, ty))
    tile_expand(px);
  else
    tile_pixels(tx, ty, px);
  rect_open(tx, ty, ENCODING_RAW);
  outlen = putraw(out + outlen, (const u8 *)px, 256) - out;
  return tx + 1;
}

/* encodes the marked blocks from tx on, returns the next tx */
static int encode_next(void)
{
  if (encoding == ENC_ZRLE) return zrle_block(tx, ty);
  unmark(ty, tx);
  if (encoding == ENC_RAW) return raw_block();
  hex_block(tx, ty);
  return tx + 1;
}

/* ends the open rectangle before the current block */
static void close_rects(void)
{
  if (encoding == ENC_ZRLE)
    zrle_close(tx, ty);
  else
    hex_close(tx);
}

/* encodes blocks until the time allowed is over (µs since t0), max blocks at most; 1 = picture ready */
int image_step(u32 t0, u32 budget, int max)
{
  const int step = encoding == ENC_ZRLE ? BLOCKS_PER_CHECK : 4;
  int done = 0, next_check = step; /* reading the clock takes time too */
  long full = IMAGE_MAX - 280 * (F.truecol ? F.bpp >> 3 : 1);
  for (;;) {
    int next;
    if (tx >= TX) {
      close_rects();
      tx = 0;
      ty++;
    }
    if (ty >= TY || !ndirty || outlen > full) break;
    if (!tx && !rowd[ty]) {
      ty++;
      continue;
    }
    if (!dirty[ty][tx]) {
      const u8 *row = dirty[ty];
      close_rects();
      while (++tx < TX && !row[tx]);
      continue;
    }
    if (done >= max) return 0;
    if (done >= next_check) {
      if (utime() - t0 > budget) return 0;
      next_check = done + step;
    }
    next = encode_next();
    done += next - tx;
    st_tiles += next - tx;
    tx = next;
  }
  close_rects();
  image_busy = 0;
  if (!nb_rect) { /* nothing to send after all */
    outlen = 0;
    return 0;
  }
  out[header + 2] = (u8)(nb_rect >> 8);
  out[header + 3] = (u8)nb_rect;
  if (zlib_started && !zrle_trial) zrle_trial = 1;
  return 1;
}
