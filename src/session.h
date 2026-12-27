/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* session.h - what the protocol, the network and the work slice share */
#ifndef SESSION_H
#define SESSION_H
#include "image.h"

/* ---- clock, in VBLs */
extern u32 vbl;       /* VBLs since installation */
extern u32 t_request; /* last request of the client, or last picture ready */
extern u32 t_input;   /* last key, mouse event or cursor move */
extern u32 t_screen;  /* last real change on the screen */
#define VBL_S 60      /* about one second (50 to 72 depending on the mode) */

static inline int elapsed(u32 t, s32 n) { return (s32)(vbl - t) >= n; }

static inline int user_active(void) { return !elapsed(t_input, 2 * VBL_S); }

/* ---- protocol.c */
extern enum state { E_VERSION, E_SECURITY, E_CHALLENGE, E_REFUSED, E_INIT, E_NORMAL } state;

/* why a session ends (status screen, "session end") */
enum {
  END_CLIENT = 1,   /* closed by the client */
  END_TOO_LONG = 2, /* message too long */
  END_READ = 3,     /* read error */
  END_SILENT = 4,   /* connected, but says nothing */
  END_SECURITY = 5, /* unexpected type of authentication */
  END_REPLACED = 7, /* a new client took over */
  END_SUSPENDED = 8,
  END_FORMAT = 9,    /* impossible colour format */
  END_NETWORK = 10,  /* the CosmosEx no longer answers */
  END_PASSWORD = 11, /* wrong password */
  END_SIZE = 12,     /* the screen mode needs another canvas size: the client has to connect again */
  END_MESSAGE = 100, /* + type of the unknown message */
  END_SEND = 200     /* + answer of the CosmosEx */
};

extern int close_reason; /* reason, 0 = the session goes on */
extern int image_wanted; /* the client is waiting for a picture */
extern int image_full;   /* and asked for it without waiting for a change */
extern int probe_sent;   /* block sent to find out whether the client is still there */
extern void protocol_new_session(void);
extern void protocol_receive(const u8 *d, int n);
extern void protocol_refuse(void); /* what follows a wrong password */

/* ---- session.c */
extern int outpos; /* bytes of out already sent */
extern int network_up(void);
extern int network_idle(void);  /* 1 = nobody there, and nothing to do this time */
extern void network_step(void); /* one per VBL */
extern void network_suspend(void);
extern void network_quit(void); /* before a reboot */
extern int send_data(void);     /* 0 = stop there (disk busy or session closed) */
#endif
