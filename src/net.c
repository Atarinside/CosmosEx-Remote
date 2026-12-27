/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* net.c - talks to the original network module of the CosmosEx, through the ACSI port. Same commands as CE_STING
   (public sources at github.com/atarijookie/ce-atari), code written for this project. Own buffers, no system call:
   can be used inside the VBL interrupt. */
#include "ceremote.h"

/* ACSI: DMA controller and interrupt line */
#define DMA_DATA (*(volatile u16 *)0xFFFF8604UL)
#define DMA_MODE (*(volatile u16 *)0xFFFF8606UL)
#define DMA_HI (*(volatile u8 *)0xFFFF8609UL)
#define DMA_MID (*(volatile u8 *)0xFFFF860BUL)
#define DMA_LO (*(volatile u8 *)0xFFFF860DUL)
#define GPIP (*(volatile u8 *)0xFFFFFA01UL)
/* bits of DMA_MODE */
#define M_A0 0x002
#define M_HDC 0x008
#define M_SC 0x010
#define M_NODMA 0x080
#define M_WR 0x100
/* commands of the network module */
#define MOD_DISK 3
#define MOD_NETWORK 4
#define DISK_CONFIG 0x61 /* command of MOD_DISK */
#define CMD_OPEN 0x10
#define CMD_CLOSE 0x11
#define CMD_SEND 0x12
#define CMD_GETCHAR 0x42
#define CMD_INFO 0x47

int net_id = -1;
static u32 loops_per_ms = 1000; /* wait loop rounds per millisecond */
u32 st_acsi_us, st_acsi_bytes, st_acsi_err, st_acsi_cmds, st_acsi_max;
u8 *dma_buf;
int (*net_bg)(void);
int net_fail;

/* waits for the end of the operation: counted in loop rounds, not with a timer (a program may stop timer C) */
static int wait_irq(u32 loops)
{
  (void)GPIP;
  (void)GPIP;
  (void)GPIP; /* about 3 µs: lets the CosmosEx release the line before reading it */
  while (loops--)
    if (!(GPIP & 0x20)) return 1;
  return 0;
}

/* waits for the answer: the CosmosEx takes about 1 ms (plus the transfer), the screen is scanned in the meantime */
static int wait_end(u32 loops)
{
  u32 step = loops_per_ms / 8 + 1;
  (void)GPIP;
  (void)GPIP;
  (void)GPIP;
  for (;;) {
    if (!(GPIP & 0x20)) return 1;
    if (net_bg) {
      if (!net_bg()) net_bg = NULL;
      if (loops <= step) return !(GPIP & 0x20);
      loops -= step;
    } else if (!loops--)
      return 0;
  }
}

/* measures loops_per_ms over 50 ms, reading GPIP exactly as the wait loops do */
void net_calibrate(void)
{
  u32 t0 = HZ200, n;
  while (HZ200 == t0);
  t0 = HZ200;
  for (n = 0; HZ200 - t0 < 10; n += 200) {
    u32 k;
    for (k = 200; k--;)
      if (GPIP == 0x5A && k == 9999) return; /* never true: takes the same time as a real test */
  }
  loops_per_ms = n / 50 + 1;
}

/* cmd: 6 bytes (short) or 13 (long, first byte = ICD mark). is_read = CosmosEx -> Atari. Returns the status, or -1 */
static int acsi(int is_read, const u8 *cmd, int n, u8 *buf, int sect)
{
  int i, st = -1;
  u16 w1 = is_read ? M_WR : 0, w2 = is_read ? (M_HDC | M_A0) : (M_WR | M_HDC | M_A0);
  u32 a = (u32)buf, t0;
  int sr = set_ipl(0x2700);
  if (FLOCK) {
    set_ipl(sr);
    return NET_BUSY;
  }
  FLOCK = 0xFFFF;
  set_ipl(sr);
  t0 = utime();
  st_acsi_cmds++;
  DMA_LO = (u8)a;
  DMA_MID = (u8)(a >> 8);
  DMA_HI = (u8)(a >> 16);
  DMA_MODE = M_NODMA | M_HDC;
  DMA_DATA = cmd[0];
  DMA_MODE = M_NODMA | M_HDC | M_A0;
  if (!wait_irq(loops_per_ms * 100)) goto end;
  for (i = 1; i < n - 1; i++) {
    DMA_DATA = cmd[i];
    DMA_MODE = M_NODMA | M_HDC | M_A0;
    if (!wait_irq(loops_per_ms * 100)) goto end;
  }
  DMA_MODE = w1 | M_NODMA | M_SC;
  DMA_MODE = w2 | M_NODMA | M_SC; /* empties the FIFO, selects the counter */
  DMA_DATA = (u16)sect;
  DMA_MODE = w2 | M_NODMA | M_HDC | M_A0;
  DMA_DATA = cmd[n - 1];
  DMA_MODE = w2; /* last byte, then transfer */
  if (!wait_end(loops_per_ms * 1000)) goto end;
  DMA_MODE = w2 | M_NODMA | M_HDC | M_A0;
  st = DMA_DATA & 0xFF;
end:
  DMA_MODE = M_NODMA;
  (void)DMA_MODE;
  FLOCK = 0;
  if (is_read) dcache_clear();
  t0 = utime() - t0;
  st_acsi_us += t0;
  if (t0 > st_acsi_max && t0 < 5000000UL) st_acsi_max = t0;
  if (st < 0) {
    st_acsi_err++;
    net_fail++;
  } else {
    net_fail = 0;
    st_acsi_bytes += (u32)sect << 9;
  }
  return st;
}

/* 6-byte command, one sector: mod = module, c = command, arg = its argument */
static int shortcmd(int is_read, int mod, int c, int arg, u8 *buf)
{
  u8 k[6];
  k[0] = (u8)(net_id << 5);
  k[1] = 'C';
  k[2] = 'E';
  k[3] = (u8)mod;
  k[4] = (u8)c;
  k[5] = (u8)arg;
  return acsi(is_read, k, 6, buf, 1);
}

/* 13-byte command on connection h: len = bytes to send, used = bytes read earlier and now handled */
static int longcmd(int is_read, int c, int h, int len, int used, u8 *buf, int sect)
{
  u8 k[13];
  int i;
  for (i = 0; i < 13; i++) k[i] = 0;
  k[0] = (u8)((net_id << 5) | 0x1F);
  k[1] = 0xA0;
  k[2] = 'C';
  k[3] = 'E';
  k[4] = MOD_NETWORK;
  k[5] = (u8)c;
  k[6] = (u8)h;
  k[7] = (u8)(len >> 8);
  k[8] = (u8)len;
  k[10] = (u8)used;
  return acsi(is_read, k, 13, buf, sect);
}

/* search by the identification of the "translated disk" module: unlike that of the network module, it does not close
   the connections opened by another program */
int net_find(void)
{
  static const char sig[] = "CosmosEx translated disk";
  int id, i;
  for (id = 0; id < 8; id++) {
    net_id = id;
    memset(dma_buf, 0, 512);
    if (shortcmd(1, MOD_DISK, 0, 0, dma_buf) != 0) continue;
    for (i = 0; i < 24 && dma_buf[i] == (u8)sig[i]; i++);
    if (i == 24) return id;
  }
  net_id = -1;
  return -1;
}

/* IP addresses of the CosmosEx: 10 bytes, present (1 or 0) + 4 bytes for the cable, then the same for Wi-Fi. NULL = no
   answer. Asked to the "translated disk" module too, for the same reason */
const u8 *net_addresses(void)
{
  u32 t = HZ200;
  int st;
  memset(dma_buf, 0, 512);
  while ((st = shortcmd(1, MOD_DISK, DISK_CONFIG, 0, dma_buf)) == NET_BUSY && HZ200 - t < 200);
  return st == 0 ? dma_buf + 14 : NULL;
}

/* listens on a port: connection number, or -1 */
int net_listen(int port)
{
  int st;
  memset(dma_buf, 0, 512); /* remote address 0 = listen */
  dma_buf[8] = 0x7F;
  dma_buf[9] = 0xFF; /* requested buffer size */
  dma_buf[14] = (u8)(port >> 8);
  dma_buf[15] = (u8)port;
  st = shortcmd(0, MOD_NETWORK, CMD_OPEN, 0, dma_buf);
  return st >= NET_H0 && st < NET_H1 ? st : -1;
}

/* closes connection h, or stops listening */
void net_close(int h)
{
  if (h <= 0) return;
  memset(dma_buf, 0, 512);
  dma_buf[1] = (u8)h;
  shortcmd(0, MOD_NETWORK, CMD_CLOSE, 0, dma_buf);
}

int net_info(void) { return shortcmd(1, MOD_NETWORK, CMD_INFO, 0, dma_buf) == 0; }

int net_bytes(int h) { return *(s32 *)(dma_buf + 4 * (h - NET_H0)) > 0; }

int net_state(int h) { return dma_buf[128 + h - NET_H0]; }

int net_lport(int h)
{
  int o = 160 + 2 * (h - NET_H0);
  return dma_buf[o] << 8 | dma_buf[o + 1];
}

/* reads what arrived on connection h, 250 bytes at most; used = bytes of the previous call that were handled */
int net_getchars(int h, int used, u8 **d)
{
  int st = longcmd(1, CMD_GETCHAR, h, 0, used, dma_buf, 1);
  if (st != 0) return st == NET_BUSY ? NET_BUSY : -1;
  *d = dma_buf + 1;
  return dma_buf[0];
}

int net_send(int h, const u8 *p, int len) { return longcmd(0, CMD_SEND, h, len, 0, (u8 *)p, (len + 511) >> 9); }
