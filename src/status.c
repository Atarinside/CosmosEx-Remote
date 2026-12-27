/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* status.c - what both engines share at installation: status screen, search for the CosmosEx, messages. Everything
   runs in user mode, except info_fill. */
#include "ceremote.h"

INFO info;
static char txt[1600];

/* Displayed texts: character set of the Atari, \202 = é, \212 = è, \205 = à, \220 = É */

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

static const char *yes_no(int v) { return v ? FR("oui", "yes") : FR("non", "no"); }

/* in supervisor mode: the data of the resident program is up to date there, 68030 cache included */
static int status_text(const INFO *i)
{
  int k, n;
  n = fmt(txt, "CosmosEx Remote %s\r\n", i->ver);
#ifdef ENGINE_ST
  n += fmt(txt + n, FR("Machine : %s\r\n", "Machine: %s\r\n"), i->mach);
#endif
  n += fmt(txt + n, FR("\220tat : %s, %s\r\n", "Status: %s, %s\r\n"),
           *i->paused ? FR("SUSPENDU", "SUSPENDED") : FR("actif", "running"),
           *i->sess ? FR("client connect\202", "viewer connected")
                    : FR("en attente d'un client", "waiting for a viewer"));
  n += fmt(txt + n, FR("CosmosEx : ID %d - Mode : %s\r\n", "CosmosEx: ID %d - Mode: %s\r\n"), *i->id,
           mode_name(i->v->mode));
  n += fmt(txt + n, FR("Mot de passe : %s\r\n", "Password: %s\r\n"), yes_no(*i->password_on));
  for (k = 0; k < NB_COUNTERS; k++)
    n += fmt(txt + n, "%s : %u%s", FR(counters[k].name_fr, counters[k].name_en), *i->cpt[k], k % 2 ? "\r\n" : "   ");
  return n + fmt(txt + n, "\r\n");
}

/* second launch of the program */
void status_screen(INFO *i)
{
  puts_("(c) 2026 Atarinside.com\r\n\r\n");
  for (;;) {
    s32 ssp = super_(0), k;
    int n = status_text(i), h;
    super_(ssp);
    puts_(txt);
    h = f_create("CEREMOTE.LOG");
    if (h >= 0) {
      f_write(h, txt, n);
      f_close(h);
    }
    puts_(FR("[S] suspendre  [E] relire  autre : fin\r\n", "[S] suspend  [E] refresh  other: quit\r\n"));
    k = key_wait() & 0xDF;
    if (k == 'S') {
      ssp = super_(0);
      *i->paused = !*i->paused;
      super_(ssp);
    } else if (k != 'E')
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
  super_(ssp);
  return net_id >= 0;
}

/* last thing shown by the installation */
void installed_message(void)
{
#ifdef ENGINE_ST
  fmt(txt, FR("Install\202 : %s.\r\n", "Installed: %s.\r\n"), machine);
  puts_(txt);
#else
  puts_(FR("Install\202.\r\n", "Installed.\r\n"));
#endif
  fmt(txt,
      FR("CosmosEx : ID %d. Ports 5900, 5901, 5902 (secours).\r\nMot de passe : %s.\r\nRelancer le programme = "
         "\202tat, "
         "suspension.\r\n",
         "CosmosEx: ID %d. Ports 5900, 5901, 5902 (spare).\r\nPassword: %s.\r\nRun the program again: status, "
         "suspend.\r\n"),
      net_id, yes_no(password_on));
  puts_(txt);
}
