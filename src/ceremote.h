/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* ceremote.h - shared declarations (CosmosEx Remote). The same sources build two engines: 68030 (TT) and, with
   ENGINE_ST, 68000 (ST, STE, Mega STE). */
#ifndef CEREMOTE_H
#define CEREMOTE_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;
typedef short s16;
typedef long s32;
#define NULL ((void *)0)

#ifndef VERSION
#define VERSION "?"
#endif
#define MAGIC 0x4345524DUL /* "CERM": cookie on the TT, XBRA identifier on the ST */

/* ---- settings of each engine */
/* CW, CH: canvas sent to the client, in pixels. TX, TY: the same, in 16x16 blocks. TX_MAX, TY_MAX: the largest one */
#ifdef ENGINE_ST
#define CW 640
#define CH 400 /* filled by all three ST modes */
#define TX 40
#define TY 25
#define TX_MAX TX
#define TY_MAX TY
/* µs of work per VBL: about 60 %, only while the screen is changing (71 Hz in monochrome, 50 or 60 in colour) */
#define BUDGET (V.planes == 1 ? 8500 : 12500)
#define BLOCKS_PER_CHECK 1     /* ZRLE blocks encoded between two looks at the clock */
#define LINES_PER_PASS 25      /* search for changes, at each VBL */
#define LINES_PER_BATCH 5      /* same, between two looks at the answer of the CosmosEx */
#define MAX_PENDING_BLOCKS 200 /* above this, no point in looking for more changes */
#define SMALL_IMAGE 30000      /* bytes: up to this size, it leaves within the same slice */
#else
/* 1280x960 in TT high, 640x480 in all the other modes. Chosen when a client connects, see canvas_fit */
extern struct canvas {
  int w, h, tx, ty;
} canvas;

#define CW canvas.w
#define CH canvas.h
#define TX canvas.tx
#define TY canvas.ty
#define TX_MAX 80
#define TY_MAX 60
#define BUDGET 9000
#define BLOCKS_PER_CHECK 4
#define LINES_PER_PASS ((V.h + 7) >> 3)
#define LINES_PER_BATCH 2
#define MAX_PENDING_BLOCKS (TX * TY + 1)
#define SMALL_IMAGE 3000
#endif

/* ---- common.S, and start.S or start_st.S */
extern u8 *basepage;
extern u32 prgsize;
extern s32 tos_call(int trapno, const s16 *params, int nshorts);
extern void ptermres(s32 size);
extern void *linea_base(void) __attribute__((returns_nonnull));
extern void call_mousevec(void *routine, u8 *packet);
extern int set_ipl(int sr); /* returns the previous SR */
extern void dcache_clear(void);
extern void warm_start(void) __attribute__((noreturn));
extern int line_diff(const void *a, const void *b, int nlongs);  /* first longword that differs, -1 if equal */
extern int line_diff2(const void *a, const void *b, int nlongs); /* every other longword; TT only */
extern void *memcpy(void *, const void *, unsigned long);
extern void *memset(void *, int, unsigned long);
/* p2c.S: 16 pixels per line, from interleaved planes to one byte per pixel */
extern void hot_p2c_tile(const u16 *src, int planes, long stride, int nlines, u32 *dst);

/* ---- os.c: TOS calls, never made from the interrupt */
extern int fr; /* 1 = French TOS */
#define FR(f, e) (fr ? (f) : (e))
extern void language_init(void); /* in supervisor mode */
extern void puts_(const char *);
extern s32 key_wait(void);
extern int key_pressed(void);
extern int from_desktop(void);
extern void *mxalloc(s32 n, int mode);
extern s32 super_(s32);
extern int f_create(const char *);
extern int f_open(const char *);
extern s32 f_read(int, void *, s32);
extern s32 f_write(int, const void *, s32);
extern void f_close(int);
extern int fmt(char *o, const char *f, ...); /* %d %u %x %s %c */
extern u32 cookie_get(u32 id, int *ok);
#define COOKIE_MCH 0x5F4D4348UL /* _MCH: machine */
#define COOKIE_CPU 0x5F435055UL /* _CPU */
#define COOKIE_AKP 0x5F414B50UL /* _AKP: language */

/* system variables */
#define HZ200 (*(volatile u32 *)0x4BAUL)
#define FLOCK (*(volatile u16 *)0x43EUL) /* disk access in progress */
#define PHYSTOP (*(u32 *)0x42EUL)
#define SYSBASE (*(u32 *)0x4F2UL)
#define COOKIES                                                                                                        \
  (*(u32 **)0x5A0UL)    /* (name, value) pairs, ended by a zero name and the size; NULL on old TOS versions */
extern u32 utime(void); /* µs */

/* ---- net.c: network module of the CosmosEx through the ACSI port, without CE_STING or any system call */
extern int net_id;   /* ACSI id of the CosmosEx, -1 = not found */
extern int net_fail; /* commands left without an answer, in a row */
extern u8 *dma_buf;  /* 512 bytes in ST-RAM */
extern u32 st_acsi_us, st_acsi_bytes, st_acsi_err, st_acsi_cmds, st_acsi_max;
extern void net_calibrate(void);
extern int net_find(void);
extern const u8 *net_addresses(void);
extern int net_listen(int port);
extern void net_close(int h);
#define NET_BUSY (-2) /* returned by net_send and net_getchars: disk access in progress, nothing was sent */
extern int net_send(int h, const u8 *p, int len); /* 0 = sent */
extern int net_getchars(int h, int used, u8 **d); /* bytes present (0 to 250), -1 = error */
#define NET_READ_MAX 250
extern int net_info(void); /* 1 = state read again into dma_buf, for the next three functions */
extern int net_state(int h);
extern int net_lport(int h); /* local port */
extern int net_bytes(int h); /* 1 = bytes to read */
#define TCLOSED 0
#define TESTABLISH 4
#define NET_H0 0x50 /* connection numbers: NET_H0 to NET_H1 - 1 */
#define NET_H1 0x70
extern int (*net_bg)(void); /* work done while waiting for the CosmosEx; returns 0 when it is finished */

/* ---- video.c, and video_tt.c or video_st.c */
#define BORDER 255 /* colour of the border */

/* Read by a second launch of the program, possibly of another version: never insert a field, only add at the end */
struct video {
  int mode, planes, w, h;
  int bpl;      /* bytes per line of the copy */
  int xs, ys;   /* magnification: 1 or 2 */
  int ty0, tyn; /* rows of blocks covered by the screen */
  u32 base;
  int sbpl; /* bytes per line of the screen (adjustable on the STE) */
};

extern struct video V;
extern u8 *shadow; /* copy of the screen */
extern u32 stram_top;
extern int ste;
extern u32 pal_rgb[256];
extern int pal_n;
extern u8 dirty[TY_MAX][TX_MAX]; /* blocks to send again */
extern u8 rowd[TY_MAX];          /* how many in each row */
extern int ndirty;               /* how many in total */

extern int video_refresh(int peek); /* 1 = the mode changed; peek: in that case, do not apply anything */
extern void video_read(struct video *v);
extern void video_none(struct video *v);
#ifdef ENGINE_ST
static inline int canvas_fit(void) { return 0; } /* always the same size */
#else
extern int canvas_fit(void); /* gives the canvas the size the screen mode needs; 1 = it changed */
#endif
extern int pal_refresh(void); /* 1 = the palette changed */
extern void mark_all(void);
extern void mark(int ty, int tx);
extern void scan_work(int lines);                       /* looks for changes, in the background */
extern void check_area(int x0, int y0, int x1, int y1); /* right now, a rectangle of the screen */
extern void canvas_to_screen(int cx, int cy, int *sx, int *sy);

/* Block of a mode with 4 planes or fewer, left as planes: tpl[2*y] = planes 0 and 1 of line y, tpl[2*y+1] = planes 2
   and 3 (16 / V.ys lines). Updates the copy. Returns 0 if the block is not of this kind (border, 256 colours) */
extern int tile_planes(int tx, int ty);
extern u32 tpl[32];
extern int tpl_same;                              /* same as the block read just before */
extern void tile_expand(u32 *px);                 /* tpl -> 16x16 bytes */
extern void tile_pixels(int tx, int ty, u32 *px); /* any block -> 16x16 bytes */

static inline void unmark(int ty, int tx)
{
  if (!dirty[ty][tx]) return;
  dirty[ty][tx] = 0;
  rowd[ty]--;
  ndirty--;
}

#define VIDEO_LOW (*(volatile u8 *)0xFFFF820DUL) /* low byte of the address, missing on the ST */

static inline u32 video_address(void)
{
  return (u32) * (volatile u8 *)0xFFFF8201UL << 16 | (u32) * (volatile u8 *)0xFFFF8203UL << 8;
}

/* v / factor, factor being 1 or 2: the 68000 divides slowly */
static inline int scaled_down(int v, int factor) { return factor == 2 ? v >> 1 : v; }

/* product of two 16-bit numbers. The compiler does not always see that the 68000 instruction is enough, and then
   calls a much slower 32-bit multiplication */
static inline u32 mul16(u16 a, u16 b)
{
#ifdef __m68k__
  u32 r = a;
  __asm__("mulu.w %1,%0" : "+d"(r) : "dm"(b) : "cc");
  return r;
#else
  return (u32)a * b;
#endif
}

/* ---- input.c */
extern void input_init(void);
extern void input_pointer(int cx, int cy, int mask);
extern void input_key(u32 ks, int down);
extern void input_release(void);            /* releases keys and buttons */
extern void input_clip(const u8 *d, int n); /* text copied on the PC, in pieces; NULL = forget it */
extern int input_paste(void);               /* at each VBL; 1 = a key was sent */
extern void cursor_pos(int *x, int *y);
extern int cursor_hidden(void);

/* ---- auth.c */
extern int password_on;            /* 1 = password required */
extern int auth_init(void);        /* 0 = no file, 1 = password read, -1 = file without a password */
extern void auth_challenge(u8 *o); /* 16 bytes to be encrypted by the client */
extern int auth_ok(const u8 *response);

/* ---- slice.c: work done at each VBL, on our own stack */
extern void core_setup(void);
extern void core_slice(void);
extern volatile int paused;
extern int reboot_request; /* Ctrl+Alt+Del received: VBLs since then, 0 = no */
extern int sess_h;         /* connection of the client, 0 = nobody */
/* counters of the status screen */
extern u32 st_slices, st_slice_max, st_slice_sum, st_flock, st_scan_us, st_enc_us;
extern u32 st_updates, st_tiles, st_zrle, st_bytes, st_sessions, st_why, st_net_down;

/* ---- main.c or main_st.c */
extern const char *machine;
#ifdef ENGINE_ST
extern u32 retaken_vbl, retaken_hz; /* hooks put back in place */
extern u8 tt_area[];                /* room of the TT engine, reused as the send buffer */
extern u8 st_end[];
#endif

/* ---- status.c: messages, status screen */
/* Record read by a second launch, possibly of another version: never insert a field, only add at the end */
typedef struct {
  u32 magic;
  const char *ver;
#ifdef ENGINE_ST
  const char *mach;
#endif
  volatile int *paused;
  int *sess, *id;
  struct video *v;
  int *password_on;
  u32 *cpt[22];
} INFO;

extern INFO info;
extern void info_fill(void);
extern void status_screen(INFO *i);
extern void installed_message(void);
extern int give_up(const char *message);
extern int cosmosex_find(void);
#endif
