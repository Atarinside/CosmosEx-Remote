/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* fuzz.c - runs the engine on a PC (32-bit x86) against thousands of clients that send anything, with the address and
   undefined behaviour checkers of gcc. Everything is real except the hardware: network, TOS, video registers, screen
   and assembly routines are replaced here. fuzz.sh prepares the sources and builds the program.
   Usage: fuzz_tt|fuzz_st <connections> <seed>. Any error stops the program with an explanation. */
#include <stdio.h>
#include <stdlib.h>
#undef NULL
#include "session.h"

#ifdef ENGINE_ST
#define OUT_SIZE 24064 /* what is left of the TT engine, at worst: see ceremote.ld */
#else
#define OUT_SIZE 49152
#endif
#define SCREEN_SIZE 240000L
#define STREAM_SIZE 200000

static int rnd(int n) { return rand() % n; }

#define CHECK(condition)                                                                                               \
  if (!(condition)) {                                                                                                  \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition);                                                            \
    abort();                                                                                                           \
  }

/* ---- fake machine: fuzz.sh makes the sources use these */
u8 fake_registers[0x10000], *fake_screen;
u32 fake_hz200, fake_sysbase;
u16 fake_flock;
static u32 clock_us;

u32 utime(void)
{
  clock_us += rnd(40);
  return clock_us;
}

int set_ipl(int sr) { return sr; }

void dcache_clear(void) {}

void warm_start(void) { abort(); }

/* ---- fake TOS: keyboard queue and tables, Line-A variables, mouse routine */
static s16 linea[1000];
static u8 key_buffer[256], key_tables[3][128], tos_header[0x30], shift_byte[4];
static u32 system_variables[4];

static struct {
  u8 *buf;
  s16 size, head, tail, low, high;
} iorec = {key_buffer, 256, 0, 0, 0, 0};

static u8 *keytbl[3] = {key_tables[0], key_tables[1], key_tables[2]};
static void *kbdvbase[7];

s32 tos_call(int trap, const s16 *p, int n)
{
  (void)trap;
  (void)n;
  return p[0] == 34 ? (s32)kbdvbase : p[0] == 14 ? (s32)&iorec : (s32)keytbl;
}

void *linea_base(void) { return linea + 500; }

void call_mousevec(void *routine, u8 *packet)
{
  s16 *x = &linea[500 - 0x25A / 2], *y = &linea[500 - 0x258 / 2];
  (void)routine;
  CHECK((packet[0] & 0xF8) == 0xF8);
  *x += (signed char)packet[1];
  *y += (signed char)packet[2];
  if (*x < 0) *x = 0;
  if (*y < 0) *y = 0;
  if (*x > 639) *x = 639;
  if (*y > 479) *y = 479;
}

int f_open(const char *name)
{
  (void)name;
  return -1;
}

s32 f_read(int h, void *b, s32 n)
{
  (void)h;
  (void)b;
  (void)n;
  return 0;
}

void f_close(int h) { (void)h; }

/* ---- fake CosmosEx: one client on port 5900, which sends the bytes of stream */
u32 st_acsi_us, st_acsi_bytes, st_acsi_err, st_acsi_cmds, st_acsi_max;
int net_id, net_fail;
int (*net_bg)(void);
u8 *dma_buf;
static u8 *stream;
static int stream_len, stream_pos, client_gone, breakdown;

/* what net.c does while it waits */
static void waiting(void)
{
  if (net_bg)
    while (rnd(6) && net_bg());
}

int net_listen(int port)
{
  if (breakdown) {
    net_fail++;
    return -1;
  }
  return rnd(50) ? NET_H0 + port - 5900 : -1;
}

void net_close(int h)
{
  (void)h;
  client_gone = 1;
}

int net_info(void)
{
  waiting();
  net_fail = breakdown ? net_fail + 1 : 0;
  return !breakdown;
}

int net_state(int h) { return h != NET_H0 ? 1 : client_gone ? TCLOSED : TESTABLISH; }

int net_lport(int h) { return h - NET_H0 + 5900; }

int net_bytes(int h)
{
  (void)h;
  return stream_pos < stream_len;
}

int net_getchars(int h, int used, u8 **d)
{
  static u8 b[1 + NET_READ_MAX]; /* exact size, so that reading too far is noticed */
  int n = stream_len - stream_pos, most = 1 + rnd(NET_READ_MAX);
  (void)h;
  (void)used;
  waiting();
  if (!rnd(500)) return NET_BUSY;
  if (!rnd(5000)) return -1;
  if (n > most) n = most;
  memcpy(b + 1, stream + stream_pos, n);
  stream_pos += n;
  *d = b + 1;
  if (stream_pos >= stream_len && !rnd(60)) client_gone = 1;
  return n;
}

int net_send(int h, const u8 *p, int len)
{
  static volatile u8 sum;
  int i;
  (void)h;
  CHECK(len > 0 && len <= 8192);
  for (i = 0; i < len; i++) sum ^= p[i];
  waiting();
  return rnd(3000) ? 0 : -1;
}

/* ---- assembly routines, in C */
int line_diff(const void *a, const void *b, int n)
{
  const u32 *x = a, *y = b;
  int i;
  for (i = 0; i < n; i++)
    if (x[i] != y[i]) return i;
  return -1;
}

int line_diff2(const void *a, const void *b, int n)
{
  const u32 *x = a, *y = b;
  int i;
  for (i = 0; i < n; i++)
    if (x[2 * i] != y[2 * i]) return i;
  return -1;
}

void hot_p2c_tile(const u16 *s, int planes, long stride, int nlines, u32 *d)
{
  u8 *o = (u8 *)d;
  int x, p;
  for (; nlines--; s = (const u16 *)((const u8 *)s + stride))
    for (x = 0; x < 16; x++) {
      int v = 0;
      for (p = 0; p < planes; p++) v |= (s[p] >> (15 - x) & 1) << p;
      *o++ = (u8)v;
    }
}

#ifdef ENGINE_ST
const char *machine = "Atari STE";
u32 tile_or_and[4];

static void read_tile(const u32 *s, u32 *d, u32 *t, int gap_s, int gap_d, int lines, int longs, int groups)
{
  int i;
  for (i = 0; i < 2; i++) {
    tile_or_and[i] = 0;
    tile_or_and[2 + i] = 0xFFFFFFFFUL;
  }
  for (; lines--; s = (const u32 *)((const u8 *)s + gap_s), d = (u32 *)((u8 *)d + gap_d))
    for (i = 0; i < longs; i++) {
      u32 v = *s++;
      *d++ = v;
      *t++ = v;
      tile_or_and[i % groups] |= v;
      tile_or_and[2 + i % groups] &= v;
    }
}

void tile_read_12(const void *s, void *d, void *t, int gap_s, int gap_d, int lines, int longs)
{
  read_tile(s, d, t, gap_s, gap_d, lines, longs, 1);
}

void tile_read_4(const void *s, void *d, void *t, int gap_s, int gap_d, int lines, int longs)
{
  read_tile(s, d, t, gap_s, gap_d, lines, longs, 2);
}

int compare_planes(const u16 *t, int gap, int np, int n)
{
  int equal = 1, opposite = 1;
  for (; n--; t += np) {
    u16 x = t[0] ^ t[gap / 2];
    if (x) equal = 0;
    if (x != 0xFFFF) opposite = 0;
  }
  return equal ? 0 : opposite ? 1 : -1;
}

/* the pixels do not matter here, only how much is written */
void conv1_med(const void *a, const void *b, u8 *o) { (void)a, (void)b, memset(o, 1, 128); }

void conv1_low(const void *a, const void *b, u8 *o) { (void)a, (void)b, memset(o, 1, 128); }

void conv2_med(const void *a, const void *b, u8 *o) { (void)a, (void)b, memset(o, 1, 256); }

void conv2_low(const void *a, const void *b, u8 *o) { (void)a, (void)b, memset(o, 1, 256); }

void conv4_low(const void *a, const void *b, u8 *o) { (void)a, (void)b, memset(o, 1, 512); }
#else
const char *machine = "Atari TT030";
#endif

/* ---- what the clients send */
static void s8(int v) { stream[stream_len++] = (u8)v; }

static void s16be(int v)
{
  s8(v >> 8);
  s8(v);
}

static void s32be(u32 v)
{
  s16be((int)(v >> 16));
  s16be((int)v);
}

static void send_pixel_format(int polite)
{
  static const u8 bpp[] = {8, 16, 32, 32, 7, 0, 255};
  int i;
  s32be(0);
  s8(bpp[rnd(polite ? 4 : 7)]);
  s8(rnd(33));
  s8(rnd(2));
  s8(rnd(4) || polite);
  for (i = 0; i < 3; i++) s16be(rnd(3) ? 255 : rnd(65536));
  for (i = 0; i < 3; i++) s8(rnd(3) || polite ? 8 * i : rnd(256));
  for (i = 0; i < 3; i++) s8(0);
}

static void send_encodings(int polite)
{
  int i, n = rnd(12) || polite ? 1 + rnd(12) : rnd(2) ? rnd(400) : 65535;
  s16be(2 << 8);
  s16be(n);
  for (i = 0; i < n && i < 500; i++) s32be(rnd(3) ? (rnd(2) ? 5 : 16) : (u32)rand());
}

static void send_request(void)
{
  int i, whole = rnd(3);
  s8(3);
  s8(rnd(4) > 0);
  for (i = 0; i < 4; i++) s16be(!whole ? rnd(65536) : i == 2 ? CW : i == 3 ? CH : 0);
}

static void send_key(u32 key, int down)
{
  s8(4);
  s8(down);
  s16be(0);
  s32be(key);
}

static void send_any_key(void)
{
  u32 key = rnd(3) ? (u32)rnd(256) : rnd(2) ? 0xFF00 + (u32)rnd(256) : (u32)rand();
  if (!rnd(8)) key = 'v';
  if (!rnd(6)) key = 0xFFE1 + (u32)rnd(10); /* Shift, Ctrl, Alt */
  send_key(key, rnd(3) > 0);
}

static void send_text(int polite)
{
  int i, n = rnd(8) ? rnd(300) : rnd(6000);
  s32be(6UL << 24);
  s32be(rnd(10) ? (u32)n : (u32)-n);
  for (i = 0; i < n; i++) s8(rnd(256));
  if (!polite) return;
  send_key(0xFFE1, 1); /* Shift+Insert: paste it */
  send_key(0xFF63, 1);
  send_key(0xFF63, 0);
  send_key(0xFFE1, 0);
}

/* extension or unknown message */
static void send_junk(void)
{
  static const u8 types[] = {150, 248, 250, 251, 255};
  int n = rnd(40);
  s8(rnd(20) ? types[rnd(5)] : rnd(256));
  while (n--) s8(rnd(256));
}

static void send_message(int polite)
{
  int kind = rnd(40);
  if (kind < 1 || (!polite && kind < 4))
    send_pixel_format(polite);
  else if (kind < 6)
    send_encodings(polite);
  else if (kind < 24)
    send_request();
  else if (kind < 30)
    send_any_key();
  else if (kind < 35) {
    s8(5);
    s8(rnd(256));
    s16be(rnd(65536));
    s16be(rnd(65536));
  } else if (kind < 38)
    send_text(polite);
  else if (!polite && kind < 39)
    send_junk();
}

/* a polite client follows the protocol, so that its session lasts; the others may send anything from the start */
static void write_stream(void)
{
  int i, n, polite = rnd(10) < 7;
  stream_len = stream_pos = client_gone = 0;
  password_on = !polite && !rnd(3);
  if (polite || rnd(30)) {
    memcpy(stream, "RFB 003.008\n", 12);
    stream_len = 12;
    if (polite || !rnd(4)) stream[10] = (u8) "3789"[rnd(polite ? 3 : 4)];
  } else
    for (i = 0; i < 12; i++) s8(rnd(256));
  if (!polite || stream[10] != '3') s8(password_on ? 2 : polite || rnd(20) ? 1 : rnd(256));
  if (password_on)
    for (i = 0; i < 16; i++) s8(rnd(256));
  s8(1);
  if (password_on && rnd(2)) password_on = 0; /* otherwise nobody would get in */
  if (polite && rnd(3)) {
    s32be(2UL << 24 | 2);
    s32be(5);
    s32be(rnd(2) ? 16 : 0);
  }
  for (n = rnd(300); n-- && stream_len < STREAM_SIZE - 50000;) send_message(polite);
}

/* ---- what happens on the Atari meanwhile */
static void disturb(void)
{
  static const u32 patterns[] = {0, 0xFFFFFFFFUL, 0xFFFF0000UL, 0xFFFF, 0xAAAA5555UL, 0x0F0F00FF};
  u32 *screen = (u32 *)fake_screen;
  long i;
  fake_hz200 += rnd(200) ? 4 : 0;
  clock_us += rnd(40) ? 1000 : 14000;
  if (!rnd(150)) {  /* video mode, STE registers */
    int m = rnd(8); /* 6 = TT high: closes the session */
    fake_registers[0x8263] = fake_registers[0x8260] = (u8)m;
    fake_registers[0x820F] = rnd(3) ? 0 : (u8)rnd(256);
    fake_registers[0x8265] = (u8)rnd(16);
  }
  if (!rnd(80)) /* palette */
    for (i = 0; i < 32; i++) {
      fake_registers[0x8240 + i] = (u8)rnd(256);
      fake_registers[0x8400 + i] = (u8)rnd(256);
    }
  if (!rnd(8)) { /* a window */
    long start = rnd(59000), len = rnd(900);
    u32 v = patterns[rnd(6)];
    for (i = start; i < start + len && i < SCREEN_SIZE / 4; i++) screen[i] = v;
  }
  if (!rnd(12)) /* a few pixels */
    for (i = rnd(60); i--;) fake_screen[rnd(SCREEN_SIZE)] = (u8)rnd(256);
  if (!rnd(150)) { /* everything */
    int kind = rnd(3);
    for (i = 0; i < SCREEN_SIZE / 4; i++)
      screen[i] = kind == 0     ? (u32)rand() << 16 ^ (u32)rand()
                  : kind == 1   ? 0
                  : i / 160 & 1 ? 0xAAAAAAAAUL
                                : 0x55555555UL;
  }
  if (!rnd(fake_flock ? 20 : 200)) fake_flock = !fake_flock;
  if (!rnd(paused ? 20 : 3000)) paused = !paused;
  breakdown = breakdown ? rnd(8) : !rnd(6000);
  if (rnd(2)) iorec.head = iorec.tail; /* the program reads its keys */
}

static void check_state(void)
{
  int tx, ty, total = 0;
  for (ty = 0; ty < TY; ty++) {
    int row = 0;
    for (tx = 0; tx < TX; tx++) row += dirty[ty][tx];
    CHECK(row == rowd[ty]);
    total += row;
  }
  CHECK(total == ndirty);
  CHECK(outlen >= 0 && outlen <= OUT_SIZE && outpos <= outlen);
  CHECK(iorec.head >= 0 && iorec.head <= 252 && iorec.tail >= 0 && iorec.tail <= 252);
}

static void setup(void)
{
  int i;
  stream = malloc(STREAM_SIZE);
  fake_screen = malloc(SCREEN_SIZE);
  stram_top = (u32)fake_screen + SCREEN_SIZE;
  shadow = calloc(1, 153600); /* as in main.c */
  out = malloc(OUT_SIZE);
  dma_buf = malloc(512);
  for (i = 0; i < 384; i++) key_tables[i / 128][i % 128] = (u8)rnd(256);
  *(u16 *)(tos_header + 2) = 0x306;
  *(u32 *)(tos_header + 0x24) = (u32)shift_byte;
  system_variables[2] = (u32)tos_header;
  fake_sysbase = (u32)system_variables;
#ifdef ENGINE_ST
  ste = 1;
#endif
  input_init();
  core_setup();
}

int main(int argc, char **argv)
{
  long connections = argc > 1 ? atol(argv[1]) : 500, k;
  srand(argc > 2 ? (unsigned)atoi(argv[2]) : 1);
  setup();
  for (k = 0; k < connections; k++) {
    int slices = rnd(20) ? 600 : 4000, n;
    write_stream();
    fake_flock = 0;
    for (n = 0; n < slices && !(client_gone && !sess_h && n > 60); n++) {
      disturb();
      core_slice();
      reboot_request = 0;
      check_state();
    }
    paused = 0;
    client_gone = 1;
    for (n = 0; n < 20; n++) core_slice();
  }
  printf("%s: %ld connections, %lu sessions, %lu pictures, %lu blocks, no error\n", machine, connections, st_sessions,
         st_updates, st_tiles);
  return 0;
}
