/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* protocol.c - messages of the VNC protocol (RFB 3.3, 3.7 and 3.8) */
#include "session.h"

enum state state;
int close_reason, image_wanted, image_full, probe_sent;

static int version; /* 3.x */
static u8 in[1100]; /* message being received */
static int inlen;
static u32 to_skip;   /* bytes left of a copied text: they do not go through in */
static int keep_text; /* and have to be kept */
static int refusal_sent;

/* authentication: none, or DES challenge */
#define SEC_NONE 1
#define SEC_CHALLENGE 2

void protocol_new_session(void)
{
  state = E_VERSION;
  inlen = close_reason = 0;
  to_skip = 0;
  image_wanted = probe_sent = 0;
  image_new_session();
  outlen = 0;
  ptext("RFB 003.008\n", 12);
}

static u32 read16(const u8 *p) { return (u32)p[0] << 8 | p[1]; }

static u32 read32(const u8 *p) { return read16(p) << 16 | read16(p + 2); }

/* ---- messages of a connected client */
enum { SET_PIXEL_FORMAT = 0, SET_ENCODINGS = 2, UPDATE_REQUEST = 3, KEY_EVENT = 4, POINTER_EVENT = 5, CUT_TEXT = 6 };

/* size of the message, -1 = not known yet, 0 = unknown message */
static int message_size(void)
{
  const u8 *p = in;
  switch (p[0]) {
  case SET_PIXEL_FORMAT: return 20;
  case SET_ENCODINGS: return inlen < 4 ? -1 : 4 + 4 * (int)read16(p + 2);
  case UPDATE_REQUEST: return 10;
  case KEY_EVENT: return 8;
  case POINTER_EVENT: return 6;
  case CUT_TEXT: return 8;
  /* extensions some clients send without asking: read, then ignored */
  case 150: return 10;                             /* EnableContinuousUpdates */
  case 248: return inlen < 9 ? -1 : 9 + p[8];      /* ClientFence */
  case 250: return 4;                              /* xvp */
  case 251: return inlen < 8 ? -1 : 8 + 16 * p[6]; /* SetDesktopSize */
  case 255: return inlen < 2 ? -1 : p[1] ? 4 : 12; /* QEMU */
  }
  return 0;
}

/* the client wants a picture: a full one, or only what changed */
static void update_request(const u8 *p)
{
  int x = (int)read16(p + 2), y = (int)read16(p + 4), w = (int)read16(p + 6), h = (int)read16(p + 8), tx, ty;
  image_wanted = 1;
  image_full = !p[1];
  t_request = vbl;
  probe_sent = 0;
  image_requested();
  if (!image_full) return;
  if (!x && !y && w >= CW && h >= CH) {
    mark_all();
    return;
  }
  for (ty = y >> 4; ty < TY && ty << 4 < y + h; ty++)
    for (tx = x >> 4; tx < TX && tx << 4 < x + w; tx++) mark(ty, tx);
}

/* which encodings does the client know? Only Hextile and ZRLE matter */
static void read_encodings(const u8 *p)
{
  int n = (int)read16(p + 2), hextile = 0, zrle = 0;
  for (p += 4; n--; p += 4) {
    u32 c = read32(p);
    if (c == ENCODING_HEXTILE) hextile = 1;
    if (c == ENCODING_ZRLE) zrle = 1;
  }
  image_set_encodings(hextile, zrle);
}

/* a complete message is at p */
static void handle_message(const u8 *p)
{
  switch (p[0]) {
  case SET_PIXEL_FORMAT: image_set_format(p); break;
  case SET_ENCODINGS: read_encodings(p); break;
  case UPDATE_REQUEST: update_request(p); break;
  case KEY_EVENT:
    t_input = vbl;
    input_key(read32(p + 4), p[1]);
    break;
  case POINTER_EVENT:
    t_input = vbl;
    input_pointer((int)read16(p + 2), (int)read16(p + 4), p[1]);
    break;
  case CUT_TEXT: /* negative length: extended format, ignored */
    to_skip = read32(p + 4);
    keep_text = !(to_skip >> 31);
    if (keep_text)
      input_clip(NULL, 0);
    else
      to_skip = 0 - to_skip;
    break;
  }
}

/* ---- connection */
static void send_challenge(void)
{
  auth_challenge(out + outlen);
  outlen += 16;
  state = E_CHALLENGE;
  t_request = vbl;
}

/* protocol version of the client, "RFB 003.00x" */
static void got_version(void)
{
  int security = password_on ? SEC_CHALLENGE : SEC_NONE;
  version = (in[8] - '0') * 100 + (in[9] - '0') * 10 + in[10] - '0';
  if (version >= 7) { /* a list with a single type */
    p8(1);
    p8(security);
    state = E_SECURITY;
    return;
  }
  p32(security);
  if (password_on)
    send_challenge();
  else
    state = E_INIT;
}

/* type of authentication chosen by the client */
static void got_security(void)
{
  if (in[0] != (password_on ? SEC_CHALLENGE : SEC_NONE)) {
    close_reason = END_SECURITY;
    return;
  }
  if (password_on) {
    send_challenge();
    return;
  }
  if (version >= 8) p32(0);
  state = E_INIT;
}

/* challenge encrypted by the client */
static void got_response(void)
{
  t_request = vbl;
  if (auth_ok(in)) {
    p32(0);
    state = E_INIT;
  } else {
    state = E_REFUSED;
    refusal_sent = 0;
  }
}

/* screen size, colour format (256 colours, palette), name */
static void send_server_init(void)
{
  int i, n;
  p16(CW);
  p16(CH);
  p8(8);
  p8(8);
  p8(1);
  for (i = 0; i < 13; i++) p8(0);
  for (n = 0; machine[n]; n++);
  p32(n);
  ptext(machine, n);
  state = E_NORMAL;
}

/* The answer to a wrong password leaves after 2 s, to slow down repeated attempts, then the session is closed */
void protocol_refuse(void)
{
  static const char m[] = "Wrong password";
  if (state != E_REFUSED || outlen) return;
  if (refusal_sent) {
    if (elapsed(t_request, VBL_S / 2)) close_reason = END_PASSWORD;
    return;
  }
  if (!elapsed(t_request, 2 * VBL_S)) return;
  p32(1);
  if (version >= 8) {
    p32(sizeof(m) - 1);
    ptext(m, sizeof(m) - 1);
  }
  refusal_sent = 1;
  t_request = vbl;
}

/* ---- splitting what arrives into messages */
/* bytes needed before the next step, -1 = not known yet, 0 = unknown message */
static int expected_size(void)
{
  switch (state) {
  case E_VERSION: return 12;
  case E_CHALLENGE: return 16;
  case E_NORMAL: return inlen ? message_size() : -1;
  default: return 1;
  }
}

/* removes the first n bytes of in */
static void in_drop(int n)
{
  int i;
  inlen -= n;
  for (i = 0; i < inlen; i++) in[i] = in[i + n];
}

/* copied text: returns the number of bytes taken out of n */
static int take_text(const u8 *d, int n)
{
  int k = to_skip < (u32)n ? (int)to_skip : n;
  if (keep_text) input_clip(d, k);
  to_skip -= k;
  return k;
}

/* handles the first message of in; 0 = it is not complete */
static int handle_next(void)
{
  int n = expected_size();
  if (state == E_REFUSED) inlen = 0; /* nothing left to listen to */
  if (!n) close_reason = END_MESSAGE + in[0];
  if (n > (int)sizeof(in)) close_reason = END_TOO_LONG;
  if (close_reason || n < 0 || inlen < n) return 0;
  switch (state) {
  case E_VERSION: got_version(); break;
  case E_SECURITY: got_security(); break;
  case E_CHALLENGE: got_response(); break;
  case E_INIT: send_server_init(); break;
  default: handle_message(in);
  }
  in_drop(n);
  if (to_skip) in_drop(take_text(in, inlen));
  return 1;
}

/* bytes just received: they may hold half a message or several of them */
void protocol_receive(const u8 *d, int n)
{
  while (n > 0 && !close_reason) {
    int k;
    if (to_skip)
      k = take_text(d, n);
    else {
      k = (int)sizeof(in) - inlen;
      if (k > n) k = n;
      memcpy(in + inlen, d, k);
      inlen += k;
      while (handle_next());
    }
    d += k;
    n -= k;
  }
}
