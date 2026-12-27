/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* status.c - what both engines share at installation: status screen, search for the CosmosEx, messages. Everything
   runs in user mode, except info_fill, log_text and address_read. Texts must fit in 40 columns (ST low resolution). */
#include "ceremote.h"

INFO info;
static char txt[1600];
static char address[40]; /* what to type in the VNC viewer; empty = unknown */

/* Displayed texts: character set of the Atari, \202 = é, \212 = è, \205 = à, \220 = É */

/* figures for whoever looks into a problem: only written to CEREMOTE.LOG */
static const struct {
  u32 *value;
  const char *name_fr, *name_en;
} counters[] = {
    {&st_slices, "tranches", "slices"},
    {&st_slice_max, "tranche max us", "longest slice us"},
    {&st_slice_sum, "somme us", "total us"},
    {&st_updates, "images", "pictures"},
    {&st_tiles, "blocs", "blocks"},
    {&st_bytes, "octets", "bytes"},
    {&st_sessions, "sessions", "sessions"},
    {&st_flock, "verrou disque", "disk lock"},
    {&st_scan_us, "analyse us", "scan us"},
    {&st_enc_us, "encodage us", "encoding us"},
    {&st_why, "fin de session", "session end"},
    {&st_net_down, "pannes r\202seau", "network failures"},
    {&st_acsi_cmds, "commandes", "commands"},
    {&st_acsi_us, "dur\202e us", "duration us"},
    {&st_acsi_bytes, "octets ACSI", "ACSI bytes"},
    {&st_acsi_err, "erreurs ACSI", "ACSI errors"},
    {&st_acsi_max, "commande max us", "longest command us"},
    {&st_zrle, "tuiles ZRLE", "ZRLE tiles"},
#ifdef ENGINE_ST
    {&retaken_vbl, "VBL repris", "VBL taken back"},
    {&retaken_hz, "horloge reprise", "timer taken back"},
#endif
};
#define NB_COUNTERS (int)(sizeof(counters) / sizeof(counters[0]))

/* record left in memory by the resident program: a second launch reads it to show the status */
void info_fill(void)
{
  int i;
  for (i = 0; i < NB_COUNTERS; i++) info.cpt[i] = counters[i].value;
  info.magic = MAGIC;
  info.ver = VERSION;
  info.paused = &paused;
  info.sess = &sess_h;
  info.id = &net_id;
  info.v = &V;
  info.password_on = &password_on;
#ifdef ENGINE_ST
  info.mach = machine;
#endif
}

/* name of a video mode (numbers of the TT; those of the ST are the first three) */
static const char *mode_name(int m)
{
  static const char *const f[] = {"ST basse", "ST moyenne", "ST haute", "?", "TT moyenne", "?", "TT haute", "TT basse"};
  static const char *const e[] = {"ST low", "ST medium", "ST high", "?", "TT medium", "?", "TT high", "TT low"};
  return FR(f, e)[m & 7];
}

/* reads the address of the CosmosEx again, in supervisor mode. Before the installation, or from a second launch: the
   interrupt uses the same buffer */
static void address_read(void)
{
  const u8 *a = net_addresses();
  int k, n = 0;
  address[0] = 0;
  if (!a) return;
  for (k = 0; k < 2; k++, a += 5)
    if (a[0] == 1)
      n += fmt(address + n, "%s%u.%u.%u.%u", n ? FR(" ou ", " or ") : "", (u32)a[1], (u32)a[2], (u32)a[3], (u32)a[4]);
}

/* value of a counter of the resident program */
static u32 counter(const INFO *i, const u32 *which)
{
  int k;
  for (k = 0; counters[k].value != which; k++);
  return *i->cpt[k];
}

/* what the user needs to know */
typedef struct {
  int paused, connected, password, mode;
  u32 errors;
} STATE;

/* content of CEREMOTE.LOG, and s. In supervisor mode: the data of the resident program is up to date there, 68030 cache
   included. The address stays out of the file, which is meant to be sent to others */
static int log_text(const INFO *i, STATE *s)
{
  struct video v; /* read here: the resident program only follows the mode while a viewer is connected */
  int k, n;
  video_read(&v);
  s->paused = *i->paused;
  s->connected = !s->paused && *i->sess;
  s->password = *i->password_on;
  s->mode = v.mode;
  s->errors = counter(i, &st_acsi_err) + counter(i, &st_net_down);
  n = fmt(txt, "CosmosEx Remote %s\r\n", i->ver);
#ifdef ENGINE_ST
  n += fmt(txt + n, FR("machine : %s\r\n", "machine: %s\r\n"), i->mach);
#else
  n += fmt(txt + n, FR("machine : %s\r\n", "machine: %s\r\n"), machine);
#endif
  n += fmt(txt + n,
           FR("pause : %d\r\nclient : %d\r\nmot de passe : %d\r\nID ACSI : %d\r\nmode : %s\r\n",
              "pause: %d\r\nviewer: %d\r\npassword: %d\r\nACSI ID: %d\r\nmode: %s\r\n"),
           s->paused, s->connected, s->password, *i->id, mode_name(s->mode));
  for (k = 0; k < NB_COUNTERS; k++)
    n += fmt(txt + n, FR("%s : %u\r\n", "%s: %u\r\n"), FR(counters[k].name_fr, counters[k].name_en), *i->cpt[k]);
  return n;
}

static void line(const char *name, const char *value)
{
  puts_(name);
  puts_(value);
  puts_("\r\n");
}

static void show_address(void)
{
  puts_(
      FR("Adresse \205 taper dans votre client VNC :\r\n\r\n    ", "Address to type in your VNC viewer:\r\n\r\n    "));
  puts_(address[0] ? address : FR("inconnue pour l'instant", "not known yet"));
  puts_("\r\n\r\n");
}

static void show_state(const INFO *i, const STATE *s)
{
  char n[12];
  puts_("\033E\033p CosmosEx Remote "); /* \033E: clears the screen, \033p and \033q: reverse video on and off */
  puts_(i->ver);
  puts_(" \033q\r\n(c) 2026 Atarinside.com\r\n\r\n");
  line(FR("Acc\212s distant : ", "Remote access: "), s->paused ? FR("en pause", "paused") : FR("activ\202", "on"));
  line(FR("Connexion     : ", "Connection   : "),
       s->connected ? FR("un appareil connect\202", "viewer connected") : FR("aucune", "none"));
  line(FR("Mot de passe  : ", "Password     : "), s->password ? FR("activ\202", "on") : FR("aucun", "none"));
  line(FR("R\202solution    : ", "Resolution   : "), mode_name(s->mode));
  fmt(n, "%u", s->errors);
  line(FR("Erreurs       : ", "Errors       : "), s->errors ? n : FR("aucune", "none"));
  puts_("\r\n");
  show_address();
}

/* second launch of the program */
void status_screen(INFO *i)
{
  u8 *buf = mxalloc(512 + 16, 0); /* ST-RAM, for ACSI */
  s32 ssp = super_(0);
  net_calibrate();
  super_(ssp);
  for (;;) {
    STATE s;
    int n, h, k;
    ssp = super_(0);
    n = log_text(i, &s);
    net_id = *i->id;
    dma_buf = (u8 *)(((u32)buf + 15) & ~15UL);
    if (buf) address_read();
    super_(ssp);
    show_state(i, &s);
    h = f_create("CEREMOTE.LOG");
    if (h >= 0) {
      f_write(h, txt, n);
      f_close(h);
    }
    puts_(s.paused ? FR("[P] Reprendre", "[P] Resume")
                   : FR("[P] Mettre en pause (coupe la connexion)", "[P] Pause (ends the connection)"));
    puts_(FR("\r\n[A] Actualiser\r\nAutre touche : quitter\r\n", "\r\n[R] Refresh\r\nAny other key: quit\r\n"));
    if (h >= 0) puts_(FR("\r\nD\202tails techniques : CEREMOTE.LOG\r\n", "\r\nTechnical details: CEREMOTE.LOG\r\n"));
    k = (int)key_wait() & 0xDF;
    if (k == 'P') {
      ssp = super_(0);
      *i->paused = !*i->paused;
      super_(ssp);
    } else if (k != 'A' && k != 'R')
      return;
  }
}

/* error message, readable for 3 s; never waits for a key, so as not to block a boot. Returns 1 (exit code) */
int give_up(const char *message)
{
  s32 ssp;
  u32 t;
  puts_(message);
  puts_(FR("Rien d'install\202.\r\n", "Nothing installed.\r\n"));
  ssp = super_(0);
  t = HZ200;
  while (HZ200 - t < 600);
  super_(ssp);
  return 1;
}

/* after power-on, the CosmosEx may still be starting: 15 s at most. Returns 0 if it does not answer */
int cosmosex_find(void)
{
  s32 ssp = super_(0);
  u32 t0 = HZ200;
  int told = 0;
  while (net_find() < 0 && HZ200 - t0 < 3000) {
    u32 t = HZ200;
    if (!told++) {
      super_(ssp);
      puts_(FR("Attente du CosmosEx (15 s au plus)...\r\n", "Waiting for the CosmosEx (15 s max)...\r\n"));
      ssp = super_(0);
    }
    while (HZ200 - t < 200);
  }
  if (net_id >= 0) address_read();
  super_(ssp);
  return net_id >= 0;
}

/* the desktop erases the text as soon as the program ends: leaves time to read it, until a key or 15 s */
static void wait_reader(void)
{
  u32 start = 0, now;
  puts_(FR("\r\nAppuyez sur une touche.\r\n", "\r\nPress any key.\r\n"));
  do {
    s32 ssp = super_(0);
    now = HZ200;
    super_(ssp);
    if (!start) start = now;
    if (key_pressed()) {
      key_wait();
      return;
    }
  } while (now - start < 3000);
}

/* last thing shown by the installation */
void installed_message(void)
{
  fmt(txt, FR("Install\202 : %s.\r\n\r\n", "Installed: %s.\r\n\r\n"), machine);
  puts_(txt);
  show_address();
  line(FR("Mot de passe : ", "Password: "), password_on ? FR("activ\202", "on") : FR("aucun", "none"));
  puts_(FR("Relancez le programme pour voir l'\202tat.\r\n", "Run the program again: status screen.\r\n"));
  if (from_desktop()) wait_reader();
}
