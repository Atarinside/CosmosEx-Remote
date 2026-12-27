/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* slice.c - work done at each VBL: find what changed, talk to the client, prepare the next picture */
#include "session.h"

u32 vbl, t_request, t_input, t_screen;
volatile int paused;
int reboot_request;
u32 st_slices, st_slice_max, st_slice_sum, st_flock, st_scan_us, st_enc_us, st_updates, st_tiles, st_zrle;

static int scan_left;  /* lines to compare in this pass */
static int scan_found; /* blocks found changed */

#define CURSOR_SIZE 16 /* pixels, on any side of the hot spot */

static struct {
  int x, y;
} cursor[3]; /* last positions, the latest one first */

static int checks_left; /* checks left to do around them */

/* 1 = session ready to receive pictures */
static int online(void) { return sess_h && state == E_NORMAL && !close_reason; }

/* one piece of the search for changes; also called while waiting for the CosmosEx (net_bg) */
static int scan_batch(void)
{
  int before = ndirty;
  if (scan_left <= 0) return 0;
  scan_left -= LINES_PER_BATCH;
  scan_work(LINES_PER_BATCH);
  scan_found += ndirty - before;
  return 1;
}

/* start of a slice: screen mode, and preparation of a search pass. Returns 1 if a pass is due */
static int scan_prepare(void)
{
  int can_change = image_busy || !outlen, due;
  dcache_clear(); /* screen written in user mode, read here in supervisor mode */
  if (can_change && video_refresh(0)) {
    image_mode_changed();
    t_input = t_screen = vbl;
    if (canvas_fit()) {
      close_reason = END_SIZE;
      return 0;
    }
  }
  if (image_busy || ndirty >= MAX_PENDING_BLOCKS) return 0;
  if (outlen && video_refresh(1)) return 0; /* mode changed while sending: next time */
  /* at each VBL after a real change, every other one if the user is active, one in 8 at rest */
  due = !elapsed(t_screen, 16) || (user_active() ? vbl & 1 : !(vbl & 7));
  if (due || outlen) {
    scan_left = LINES_PER_PASS;
    net_bg = scan_batch;
  }
  return due;
}

static void check_around(int x0, int y0, int x1, int y1)
{
  check_area(x0 - CURSOR_SIZE, y0 - CURSOR_SIZE, x1 + CURSOR_SIZE, y1 + CURSOR_SIZE);
}

/* TOS only redraws the mouse at the next interrupt: the last 3 positions are checked twice more. Nothing to do while
   the pointer is hidden: the checks that are left wait for it to come back */
static void cursor_track(void)
{
  int x, y, x0, x1, y0, y1, k;
  cursor_pos(&x, &y);
  if (x != cursor[0].x || y != cursor[0].y) {
    cursor[2] = cursor[1];
    cursor[1] = cursor[0];
    cursor[0].x = x;
    cursor[0].y = y;
    t_input = vbl;
    checks_left = 3;
  }
  if (!checks_left || cursor_hidden()) return;
  checks_left--;

  x0 = x1 = x;
  y0 = y1 = y;
  for (k = 1; k < 3; k++) {
    if (cursor[k].x < x0) x0 = cursor[k].x;
    if (cursor[k].x > x1) x1 = cursor[k].x;
    if (cursor[k].y < y0) y0 = cursor[k].y;
    if (cursor[k].y > y1) y1 = cursor[k].y;
  }
  if (x1 - x0 + y1 - y0 <= 2 * CURSOR_SIZE) /* close to each other: a single area costs less than three */
    check_around(x0, y0, x1, y1);
  else
    for (k = 0; k < 3; k++) check_around(cursor[k].x, cursor[k].y, cursor[k].x, cursor[k].y);
}

/* prepares the requested picture, in the time left of the slice started at t0 */
static void image_prepare(u32 t0, int max)
{
  if (!image_busy) {
    if (!image_wanted) return;
    if (!(vbl & 7)) image_palette();
    if (!image_needed() && !image_full) return;
    if (!image_begin()) {
      close_reason = END_FORMAT;
      return;
    }
    outpos = 0;
  }
  if (!image_step(t0, BUDGET, max)) return;
  image_wanted = 0;
  st_updates++;
  t_request = vbl;
}

/* silent client */
static void check_silence(void)
{
  if (image_wanted && !probe_sent && elapsed(t_request, 5 * VBL_S)) { /* nothing changed: is it still there? */
    mark(0, 0);
    probe_sent = 1;
  }
  if (!image_wanted && elapsed(t_request, 30 * VBL_S)) { /* window minimised: keep the session */
    t_request = vbl;
    input_release();
  }
}

/* second half of the slice, after the network */
static void slice_images(u32 t0, int scan_due, int max)
{
  u32 t1 = utime(), t2;
  int images_before = st_updates;
  if (!image_busy && outlen) return; /* the previous one has not left yet */
  cursor_track();
  if (scan_due && image_wanted)
    while (scan_batch());
  if (scan_found >= 3) t_screen = vbl; /* a blinking cursor (1 block) does not start the search again */
  scan_found = 0;
  t2 = utime();
  st_scan_us += t2 - t1;
  image_prepare(t0, max);
  st_enc_us += utime() - t2;
  /* small picture: leaves right away, otherwise next time */
  if ((int)st_updates != images_before && outlen <= SMALL_IMAGE && !FLOCK && utime() - t0 < 8000) send_data();
}

/* Ctrl+Alt+Del: warm start of TOS, as on the real keyboard. Waits for the end of the disk access in progress (5 s at
   most: a crashed program may hold the lock), and closes the ports so that the client sees the break and connects
   again. */
static void reboot(void)
{
  if (FLOCK && ++reboot_request < 5 * VBL_S) return;
  if (!FLOCK) network_quit();
  warm_start();
}

/* One slice of work, called at each VBL by start.S or start_st.S, on our own stack, with interrupts allowed again.
   Order: scan the screen, type pasted text, talk to the network, encode a piece of picture. Every step watches the
   clock: the slice stops after about BUDGET µs and the next VBL carries on */
void core_slice(void)
{
  static u32 hz;
  static int hz_frozen; /* slices in a row with a stopped clock: disabled by a program */
  int scan_due = 0;
  u32 t0, duration;
  vbl++;
  if (reboot_request) {
    reboot();
    return;
  }
  if (paused) { /* suspended: ports closed, no more access to the CosmosEx */
    if (network_up() && !FLOCK) network_suspend();
    return;
  }
  if (network_idle()) return;
  t0 = utime();
  st_slices++;
  hz_frozen = HZ200 == hz ? hz_frozen + 1 : 0;
  hz = HZ200;

  if (online()) scan_due = scan_prepare();
  if (online() && input_paste()) t_input = vbl;
  if (FLOCK)
    st_flock++;
  else
    network_step();
  net_bg = NULL;
  if (online()) {
    slice_images(t0, scan_due, hz_frozen > 2 ? 40 : 160); /* clock stopped: time can no longer be measured */
    check_silence();
  } else if (sess_h && !close_reason && elapsed(t_request, state == E_CHALLENGE ? 120 * VBL_S : 10 * VBL_S))
    close_reason = END_SILENT; /* 2 minutes to type the password, otherwise 10 s */
  scan_left = 0;

  duration = utime() - t0;
  if (duration < 5000000UL) { /* above this, the clock was changed */
    st_slice_sum += duration;
    if (duration > st_slice_max) st_slice_max = duration;
  }
}

/* called once at installation, in supervisor mode */
void core_setup(void)
{
  zrle_init(); /* tables: 0.3 s at 8 MHz, so done at installation */
  V.mode = -1;
  video_refresh(0);
  canvas_fit();
  pal_refresh();
  cursor_pos(&cursor[0].x, &cursor[0].y);
}
