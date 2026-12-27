/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* main.c - TT engine (68030): installation of the resident server. Second launch: status screen (status.c) */
#include "image.h"
#define COPY_SIZE 153600L /* copy of the screen */
#define SEND_SIZE 49152L  /* send buffer */
#define VBL 28            /* vector number */
#define OUR_JAR 40
const char *machine = "Atari TT030";
extern u32 get_vbr(void);
extern void set_vbr(u32);
extern void caches_clear(void);
extern void vbl_entry(void);
extern u32 vbl_oldvec;
static u32 vtab[256] __attribute__((aligned(16)));
static u16 stubs[256 * 4];

/* interrupt table moved by the VBR register; the VBL (vector 28) goes through us */
static void install(void)
{
  u32 old = get_vbr();
  int i, sr;
  for (i = 0; i < 256; i++) { /* each vector reads the original location again: move.l address,-(sp) ; rts */
    u32 a = old + i * 4;
    u16 *s = stubs + i * 4;
    s[0] = 0x2F39;
    s[1] = (u16)(a >> 16);
    s[2] = (u16)a;
    s[3] = 0x4E75;
    vtab[i] = (u32)s;
  }
  vtab[0] = *(u32 *)old;
  vtab[1] = *(u32 *)(old + 4);
  vbl_oldvec = old + VBL * 4;
  vtab[VBL] = (u32)vbl_entry;
  caches_clear();
  sr = set_ipl(0x2700);
  set_vbr((u32)vtab);
  set_ipl(sr);
}

/* adds our cookie; jar full: it is copied, larger, into our resident memory */
static int cookie_add(u32 id, u32 val)
{
  static u32 jar[2 * OUR_JAR];
  u32 *c = COOKIES, *end = c, size;
  int n, i;
  if (!c) return 0;
  for (n = 0; *end; n++) end += 2;
  size = end[1];
  if (n + 1 >= (int)size) {
    if (n + 2 > OUR_JAR) return 0;
    for (i = 0; i < n * 2; i++) jar[i] = c[i];
    c = jar;
    end = jar + n * 2;
    size = OUR_JAR;
  }
  end[2] = 0; /* the new end first */
  end[3] = size;
  end[1] = val;
  end[0] = id;
  COOKIES = c;
  return 1;
}

/* next multiple of 16 */
static u8 *align16(void *p) { return (u8 *)(((u32)p + 15) & ~15UL); }

/* installation */
int main(void)
{
  s32 ssp;
  int ok, tt;
  u32 c;
  INFO *old = NULL;
  void *copy, *send_buf;
  puts_("\r\n\033p CosmosEx Remote " VERSION " - VNC \033q\r\n");
  ssp = super_(0);
  language_init();
  c = cookie_get(MAGIC, &ok);
  if (ok && *(u32 *)c == MAGIC) old = (INFO *)c;
  tt = cookie_get(COOKIE_MCH, &ok) >> 16 == 2 && cookie_get(COOKIE_CPU, &ok) == 30;
  stram_top = PHYSTOP;
  super_(ssp);
  if (old) {
    status_screen(old);
    return 0;
  }
  if (!tt) return give_up(FR("Ce programme demande un Atari TT030.\r\n", "This program needs an Atari TT030.\r\n"));
  if (auth_init() < 0)
    return give_up(FR("CEREMOTE.INF : ligne PASSWORD= absente.\r\n", "CEREMOTE.INF: no PASSWORD= line.\r\n"));
  copy = mxalloc(COPY_SIZE + 16, 3);
  send_buf = mxalloc(SEND_SIZE + 1024 + 16, 0); /* send_buf: ST-RAM required by ACSI */
  if (!copy || !send_buf) return give_up(FR("M\202moire insuffisante.\r\n", "Not enough memory.\r\n"));
  shadow = align16(copy);
  out = align16(send_buf);
  dma_buf = out + SEND_SIZE;
  ssp = super_(0);
  input_init();
  net_calibrate();
  memset(shadow, 0, COPY_SIZE);
  super_(ssp);
  if (!cosmosex_find()) return give_up(FR("CosmosEx introuvable sur l'ACSI.\r\n", "No CosmosEx found on ACSI.\r\n"));
  ssp = super_(0);
  core_setup();
  info_fill();
  ok = cookie_add(MAGIC, (u32)&info);
  if (ok) install();
  super_(ssp);
  if (!ok) return give_up(FR("Bocal \205 cookies plein.\r\n", "Cookie jar full.\r\n"));
  installed_message();
  ptermres((s32)prgsize);
  return 0;
}
