/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* session.c - listening ports, life of the sessions, sending and receiving through the CosmosEx */
#include "session.h"

#define PORT 5900
#define NP 3          /* ports 5900, 5901, 5902 */
#define ACSI_MAX 8192 /* bytes per command */

int sess_h, outpos;
u32 st_bytes, st_sessions, st_why, st_net_down;

static struct {
  int h; /* connection number, 0 = not open */
  u32 t; /* next attempt */
} port[NP];

static int ports_up; /* ports open */
static int nerr;     /* failed state readings, in a row */
static int unacked;  /* bytes of the last net_getchars, to be acknowledged by the next one */
static u32 t_open;   /* next attempt to open */
static u32 t_info;   /* last state reading */
static u32 t_quiet;  /* nothing is tried before this */

int network_up(void) { return ports_up; }

int network_idle(void) { return !sess_h && (ports_up ? !elapsed(t_info, 12) : !elapsed(t_open, 0)); }

/* ---- ports */

/* A port may be refused: a program started by the CosmosEx (music) inherits the open connections and keeps them until
   it ends, even once closed on our side. We then try again every 2 s, without touching the other ports, which stay
   reachable. */
static void port_open(int i)
{
  int h = net_listen(PORT + i);
  port[i].h = h < 0 ? 0 : h;
  port[i].t = vbl + 2 * VBL_S;
}

/* is at least one port open? */
static int port_reachable(void)
{
  int i;
  for (i = 0; i < NP; i++)
    if (port[i].h) return 1;
  return 0;
}

/* closes the three ports */
static void ports_close(void)
{
  int i;
  for (i = 0; i < NP; i++) {
    net_close(port[i].h);
    port[i].h = 0;
  }
  ports_up = 0;
}

/* The CosmosEx no longer answers: each attempt freezes the Atari for one second, so they are spaced out (2, 4, 8 then
   16 s) */
static u32 retry_delay(void) { return net_fail ? VBL_S << (net_fail > 4 ? 4 : net_fail) : 5 * VBL_S; }

/* start all over; our old listening connections will be closed when the ports are opened again */
static void network_lost(void)
{
  int i;
  for (i = 0; i < NP; i++) port[i].h = 0;
  ports_up = 0;
  t_open = vbl + retry_delay();
}

/* opens the three ports, after closing what an earlier session of the Atari left behind */
static void ports_open(void)
{
  u8 stale[NET_H1 - NET_H0];
  int h, i;
  if (!net_info()) {
    st_net_down++;
    t_open = vbl + retry_delay();
    return;
  }
  /* after a reboot of the Atari, the CosmosEx still holds our old listening connections: close them, recognised by
     their port */
  for (h = NET_H0; h < NET_H1; h++) /* write everything down first: net_close overwrites the state just read */
    stale[h - NET_H0] = net_state(h) != TCLOSED && net_lport(h) >= PORT && net_lport(h) < PORT + NP;
  for (h = NET_H0; h < NET_H1; h++)
    if (stale[h - NET_H0]) net_close(h);
  for (i = 0; i < NP && !net_fail; i++) port_open(i);
  if (!port_reachable()) { /* CosmosEx missing, or rebooting */
    network_lost();
    return;
  }
  ports_up = 1;
  nerr = 0;
  t_info = vbl;
}

/* ---- sessions */

/* forgets the client, without touching the network */
static void session_forget(int reason)
{
  if (!sess_h) return;
  image_client_lost(reason == END_CLIENT || reason >= END_SEND);
  st_why = reason;
  input_release();
  sess_h = outlen = outpos = close_reason = 0;
}

/* closes the connection of the client and listens on its port again */
static void session_close(int reason)
{
  int i, h = sess_h;
  if (!h) return;
  session_forget(reason);
  if (net_fail) {
    network_lost();
    return;
  }
  for (i = 0; i < NP; i++)
    if (port[i].h == h) {
      net_close(h);
      port_open(i);
    }
}

/* new client on connection h */
static void session_open(int h)
{
  sess_h = h;
  st_sessions++;
  outpos = unacked = 0;
  protocol_new_session();
  t_request = t_input = t_screen = vbl;
  video_refresh(0);
  canvas_fit();
  pal_refresh();
  mark_all();
}

void network_suspend(void)
{
  session_close(END_SUSPENDED);
  ports_close();
  t_open = vbl;
}

void network_quit(void)
{
  int i;
  for (i = 0; i < NP && !net_fail; i++) net_close(port[i].h);
}

/* ---- data */

/* with commands of 8 KB at most, within the time allowed */
int send_data(void)
{
  u32 t0 = utime();
  int round;
  if (image_busy) return 1;
  for (round = 0; round < 4 && outpos < outlen; round++) {
    int n = outlen - outpos, st;
    if (round && utime() - t0 >= 5000) break;
    if (n > ACSI_MAX) n = ACSI_MAX;
    st = net_send(sess_h, out + outpos, n);
    if (st == NET_BUSY) return 0;
    if (st) {
      session_close(END_SEND + (st & 255));
      t_info = vbl;
      return 0;
    }
    outpos += n;
    st_bytes += n;
  }
  if (outpos >= outlen) outpos = outlen = 0;
  return 1;
}

/* reads and handles the messages of the client; 0 = as in send_data */
static int receive(void)
{
  u8 *d;
  int n, round = 0;
  do {
    n = net_getchars(sess_h, unacked, &d);
    if (n == NET_BUSY) return 0;
    unacked = 0;
    if (n < 0) {
      session_close(END_READ);
      return 0;
    }
    unacked = n;
    protocol_receive(d, n);
  } while (n == NET_READ_MAX && ++round < 4 && !close_reason);
  return 1;
}

/* ---- monitoring */

/* should the state of the connections be read again? */
static int info_due(void)
{
  if (!sess_h) return elapsed(t_info, 12);
  if (state != E_NORMAL) return elapsed(t_info, 6);
  if (user_active()) return elapsed(t_info, 5);
  return !(vbl & 3); /* at rest: in step with the search for changes, so that it can use the waiting time */
}

/* lost ports to open again, new clients. Returns 0 if the slice has to stop there */
static int ports_check(void)
{
  enum { P_CLOSED, P_LISTENING, P_CONNECTED } seen[NP];

  int i;
  for (i = 0; i < NP; i++) { /* write everything down first: what follows overwrites the state just read */
    int h = port[i].h;
    seen[i] = !h || net_state(h) == TCLOSED || net_lport(h) != PORT + i ? P_CLOSED
              : net_state(h) == TESTABLISH                              ? P_CONNECTED
                                                                        : P_LISTENING;
  }
  for (i = 0; i < NP; i++) {
    int h = port[i].h;
    if (seen[i] == P_CONNECTED && h != sess_h) { /* the new client replaces the old one */
      session_close(END_REPLACED);
      if (ports_up) session_open(h);
      return 0;
    }
    if (seen[i] != P_CLOSED || (!h && !elapsed(port[i].t, 0))) continue;
    if (h && h == sess_h) session_forget(END_CLIENT);
    port_open(i);
    if (!port_reachable()) {
      network_lost();
      return 0;
    }
  }
  return 1;
}

/* the state could not be read: after a few failures, start all over */
static void info_failed(void)
{
  st_net_down++;
  nerr++;
  if (net_fail) t_quiet = vbl + retry_delay();
  if (nerr < (net_fail ? 3 : 10)) return;
  session_forget(END_NETWORK);
  network_lost();
}

/* Network part of a slice: open the ports, send, receive, then watch the connections. Each command of the CosmosEx
   takes about 1 ms, so only what is needed is done */
void network_step(void)
{
  int must_read;
  if (!elapsed(t_quiet, 0)) return;
  if (!ports_up) {
    if (elapsed(t_open, 0)) ports_open();
    return;
  }
  if (sess_h) {
    if (close_reason) {
      session_close(close_reason);
      return;
    }
    protocol_refuse();
    if (!send_data()) return;
    /* when active, read every other VBL; at each VBL if blocks are left and the request of the client is awaited */
    if (state != E_NORMAL ? !outlen : (ndirty > 8 && !image_wanted && !outlen) || (user_active() && (vbl & 1)))
      if (!receive()) return;
  }
  if (!info_due()) return;
  t_info = vbl;
  if (!net_info()) {
    info_failed();
    return;
  }
  nerr = 0;
  /* at rest: only if useful */
  must_read = sess_h && state == E_NORMAL && !user_active() && (unacked || net_bytes(sess_h));
  if (ports_check() && must_read && sess_h) receive();
}
