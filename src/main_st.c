/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* main_st.c - ST, STE and Mega STE engine (68000): installation of the resident server. Second launch: status screen
   (status.c) */
#include "image.h"
#define XBRA 0x58425241UL
#define COPY_SIZE 32000L /* copy of the screen */
#define VEC_VBL 0x70UL
#define VEC_HZ 0x114UL /* 200 Hz timer */
#define VECTOR(a) (*(volatile u32 *)(a))
const char *machine;
u32 retaken_vbl, retaken_hz;
extern void vbl_common(void), hz_common(void);
extern volatile u8 vbl_seen, hz_seen;

/* a hook: XBRA mark, then "push the address of the next routine and jump to the common part". One hook for each
   routine met: a program that restores an older value gets the right follow-up again. */
typedef struct {
  u32 xbra, id, next;
  u16 code[2], jump;
  u32 target;
  INFO *i;
} __attribute__((packed)) HOOK;

#define NC 12
static HOOK cv[NC], ch[NC];
static int nv, nh;

/* Returns the hook that calls the routine next and then ours, building it if needed. t = table of hooks (VBL or timer),
   n = last slot reused, target = vbl_common or hz_common. The code written is move.l next(pc),-(sp) ; jmp target */
static u32 hook_get(HOOK *t, int *n, u32 next, void (*target)(void))
{
  int i;
  HOOK *c;
  for (i = 0; i < NC && t[i].xbra; i++)
    if (t[i].next == next) return (u32)t[i].code;
  if (i == NC) i = *n = *n + 1 >= NC ? 1 : *n + 1; /* table full: number 0 (TOS routine) is always kept */
  c = &t[i];
  c->next = next;
  c->xbra = XBRA;
  c->id = MAGIC;
  c->code[0] = 0x2F3A;
  c->code[1] = 0xFFFA;
  c->jump = 0x4EF9;
  c->target = (u32)target;
  c->i = &info;
  return (u32)c->code;
}

/* does the vector v point into our table? */
static int is_ours(HOOK *t, u32 v) { return v >= (u32)t && v < (u32)(t + NC); }

/* called by the timer (level 6) when the VBL has not come through us for 60 ms */
void guard_vbl(void)
{
  u32 v = VECTOR(VEC_VBL);
  if (paused || is_ours(cv, v) || v < 0x400 || v & 1) return;
  VECTOR(VEC_VBL) = hook_get(cv, &nv, v, vbl_common);
  retaken_vbl++;
}

/* called at each VBL when the timer no longer comes through us */
void guard_hz(void)
{
  static int missed;
  u32 v;
  if (hz_seen) {
    hz_seen = 0;
    missed = 0;
    return;
  }
  if (++missed < 4 || paused) return;
  missed = 0;
  v = VECTOR(VEC_HZ);
  if (is_ours(ch, v) || v < 0x400 || v & 1) return;
  {
    int sr = set_ipl(0x2700);
    VECTOR(VEC_HZ) = hook_get(ch, &nh, v, hz_common);
    set_ipl(sr);
  }
  retaken_hz++;
}

/* already installed? follow both XBRA chains */
static INFO *already(void)
{
  static const u32 vec[2] = {VEC_VBL, VEC_HZ};
  int k, n;
  for (k = 0; k < 2; k++) {
    u32 a = VECTOR(vec[k]);
    for (n = 0; n < 30 && a > 0x400 && !(a & 1) && a < 0x1000000UL && *(u32 *)(a - 12) == XBRA; n++) {
      if (*(u32 *)(a - 8) == MAGIC) return ((HOOK *)(a - 12))->i;
      a = *(u32 *)(a - 4);
    }
  }
  return NULL;
}

/* takes both vectors, interrupts off */
static void install(void)
{
  int sr = set_ipl(0x2700);
  VECTOR(VEC_VBL) = hook_get(cv, &nv, VECTOR(VEC_VBL), vbl_common);
  VECTOR(VEC_HZ) = hook_get(ch, &nh, VECTOR(VEC_HZ), hz_common);
  set_ipl(sr);
}

/* Installation. The part of the program after st_end is given back to TOS, and tt_area becomes the send buffer: see
   ceremote.ld */
int main(void)
{
  s32 ssp;
  int ok;
  u32 c;
  INFO *old;
  void *copy;
  puts_("\r\n\033p CosmosEx Remote " VERSION " - VNC \033q\r\n");
  ssp = super_(0);
  language_init();
  old = already();
  c = cookie_get(COOKIE_MCH, &ok); /* missing on old TOS versions */
  stram_top = PHYSTOP;
  super_(ssp);
  if (old) {
    status_screen(old);
    return 0;
  }
  ste = ok && c >> 16 == 1;
  machine = !ste ? "Atari ST" : (c & 0xFFFF) == 0x10 ? "Atari Mega STE" : "Atari STE";
  if (auth_init() < 0)
    return give_up(FR("CEREMOTE.INF : ligne PASSWORD= absente.\r\n", "CEREMOTE.INF: no PASSWORD= line.\r\n"));
  copy = mxalloc(COPY_SIZE + 16, 0);
  if (!copy) return give_up(FR("M\202moire insuffisante.\r\n", "Not enough memory.\r\n"));
  shadow = (u8 *)(((u32)copy + 15) & ~15UL);
  dma_buf = tt_area;
  out = tt_area + 512; /* the TT engine is no longer needed: its room becomes the send buffer */
  ssp = super_(0);
  input_init();
  net_calibrate();
  memset(shadow, 0, COPY_SIZE);
  super_(ssp);
  if (!cosmosex_find()) return give_up(FR("CosmosEx introuvable sur l'ACSI.\r\n", "No CosmosEx found on ACSI.\r\n"));
  ssp = super_(0);
  core_setup();
  info_fill();
  install();
  super_(ssp);
  installed_message();
  ptermres((s32)(st_end - basepage));
  return 0;
}
