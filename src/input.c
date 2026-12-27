/* Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE) */
/* input.c - mouse and keyboard. TOS pointers are collected at installation; no system call afterwards */
#include "ceremote.h"

/* ---- TOS structures */
static s16 *la; /* Line-A variables */
#define CURSOR_X la[-0x25A / 2]
#define HIDE_COUNT la[-0x256 / 2] /* 0 = the pointer is visible */
#define CURSOR_Y la[-0x258 / 2]

static struct { /* Kbdvbase */
  void *midivec, *vkbderr, *vmiderr, *statvec, *mousevec, *clockvec, *joyvec;
} *vectors;

static struct { /* Iorec of the keyboard */
  u8 *buf;
  s16 size, head, tail, low, high;
} *queue;

static struct { /* Keytbl */
  u8 *normal, *shift, *caps;
} *keyboard;

static volatile u8 *kbshift; /* state of the Shift, Ctrl and Alt keys as seen by TOS */
#define SHIFT_R 1
#define SHIFT_L 2
#define SHIFT 3
#define CTRL 4
#define ALT 8
#define ALL_SHIFTS 15

static int buttons, shift_state; /* as held down by the client */

/* at installation, in supervisor mode */
void input_init(void)
{
  static const s16 kbdvbase[] = {34}, iorec[] = {14, 1}, keytbl[] = {16, -1, -1, -1, -1, -1, -1};
  u32 header = *(u32 *)(SYSBASE + 8);
  la = (s16 *)linea_base();
  vectors = (void *)tos_call(14, kbdvbase, 1);
  queue = (void *)tos_call(14, iorec, 2);
  keyboard = (void *)tos_call(14, keytbl, 7);
  if (*(u16 *)(header + 2) >= 0x0102)
    kbshift = *(volatile u8 **)(header + 0x24);
  else
    kbshift = (volatile u8 *)0xE1BUL; /* TOS 1.00: fixed address */
}

/* ---- mouse */
void cursor_pos(int *x, int *y)
{
  *x = CURSOR_X;
  *y = CURSOR_Y;
}

/* 1 = pointer hidden: full-screen program, or drawing in progress */
int cursor_hidden(void) { return HIDE_COUNT != 0; }

/* packet of the Atari keyboard: relative move and buttons */
static void send_mouse(int dx, int dy)
{
  static u8 packet[4];
  packet[0] = (u8)(0xF8 | buttons);
  packet[1] = (u8)dx;
  packet[2] = (u8)dy;
  call_mousevec(vectors->mousevec, packet);
}

static int clamp(int v) { return v > 100 ? 100 : v < -100 ? -100 : v; }

/* Moves the TOS mouse to a point of the canvas. TOS only accepts relative moves and may limit them, hence the loop */
void input_pointer(int cx, int cy, int mask)
{
  int x, y, px, py, b = (mask & 1 ? 2 : 0) | (mask & 4 ? 1 : 0), n;
  canvas_to_screen(cx, cy, &x, &y);
  for (n = 0; n < 24; n++) {
    int nx, ny;
    cursor_pos(&px, &py);
    if (x == px && y == py) break;
    send_mouse(clamp(x - px), clamp(y - py));
    cursor_pos(&nx, &ny);
    if (nx == px && ny == py) break; /* edge of the screen, or a program without GEM mouse */
  }
  if (b != buttons) {
    buttons = b;
    send_mouse(0, 0);
  }
}

/* ---- Shift, Ctrl and Alt keys */
static void show_shift(int state) { *kbshift = (u8)((*kbshift & 0xF0) | state); }

/* PC keys missing on the Atari (End, Page Up, Page Down): they stand for Shift + another key. The AES reads the state
   of Shift separately, when it reads the key: we show it as held down (and Ctrl, Alt as released) until 5 VBLs after
   the key is read, one second at most. */
static struct {
  int active, since_read, age;
} fake_shift;

/* shows Shift as held down */
static void fake_shift_start(void)
{
  show_shift(SHIFT_L);
  fake_shift.active = 1;
  fake_shift.since_read = fake_shift.age = 0;
}

/* shows the real state again */
static void fake_shift_end(void)
{
  if (!fake_shift.active) return;
  fake_shift.active = 0;
  show_shift(shift_state);
}

/* 1 = still shown */
static int fake_shift_track(void)
{
  if (!fake_shift.active) return 0;
  if (queue->head == queue->tail) fake_shift.since_read++;
  if (fake_shift.since_read <= 5 && ++fake_shift.age <= 60) return 1;
  fake_shift_end();
  return 0;
}

/* ---- one key: X11 "keysym" codes to Atari codes */
enum {
  K_BACKSPACE = 0xFF08,
  K_TAB = 0xFF09,
  K_RETURN = 0xFF0D,
  K_ESCAPE = 0xFF1B,
  K_DELETE = 0xFFFF,
  K_PAD_DELETE = 0xFF9F,
  K_HOME = 0xFF50,
  K_LEFT,
  K_UP,
  K_RIGHT,
  K_DOWN,
  K_PAGE_UP,
  K_PAGE_DOWN,
  K_END,
  K_INSERT = 0xFF63,
  K_HELP = 0xFF6A,
  K_PAD_ENTER = 0xFF8D,
  K_PAD_TIMES = 0xFFAA,
  K_PAD_PLUS = 0xFFAB,
  K_PAD_COMMA = 0xFFAC,
  K_PAD_MINUS = 0xFFAD,
  K_PAD_DOT = 0xFFAE,
  K_PAD_DIVIDE = 0xFFAF,
  K_PAD_0 = 0xFFB0,
  K_PAD_9 = 0xFFB9,
  K_F1 = 0xFFBE,
  K_F10 = 0xFFC7,
  K_F11,
  K_F12,
  K_SHIFT_L = 0xFFE1,
  K_SHIFT_R,
  K_CTRL_L,
  K_CTRL_R,
  K_META_L = 0xFFE7,
  K_META_R,
  K_ALT_L,
  K_ALT_R,
  K_ALTGR = 0xFE03
};

/* Atari key codes */
enum { A_HOME = 0x47, A_UP = 0x48, A_LEFT = 0x4B, A_RIGHT = 0x4D, A_DOWN = 0x50, A_INSERT = 0x52 };

static const struct {
  u16 ks;
  u8 code, chr;
} keys[] = {{K_RETURN, 0x1C, 13},      {K_PAD_ENTER, 0x72, 13},  {K_BACKSPACE, 0x0E, 8},   {K_TAB, 0x0F, 9},
            {K_ESCAPE, 0x01, 27},      {K_DELETE, 0x53, 127},    {K_HOME, A_HOME, 0},      {K_LEFT, A_LEFT, 0},
            {K_UP, A_UP, 0},           {K_RIGHT, A_RIGHT, 0},    {K_DOWN, A_DOWN, 0},      {K_INSERT, A_INSERT, 0},
            {K_PAGE_UP, A_UP, 0},      {K_PAGE_DOWN, A_DOWN, 0}, {K_END, A_RIGHT, 0}, /* with Shift, see type_key */
            {K_F11, 0x61, 0},                                                         /* Undo */
            {K_F12, 0x62, 0},                                                         /* Help */
            {K_HELP, 0x62, 0},         {K_PAD_TIMES, 0x66, '*'}, {K_PAD_PLUS, 0x4E, '+'},  {K_PAD_MINUS, 0x4A, '-'},
            {K_PAD_DIVIDE, 0x65, '/'}, {K_PAD_DOT, 0x71, '.'},   {K_PAD_COMMA, 0x71, '.'}, {0, 0, 0}};

/* Latin-1 -> character set of the Atari */
static const u8 latin[][2] = {
    {0xE9, 0x82}, {0xE8, 0x8A}, {0xEA, 0x88}, {0xEB, 0x89}, {0xE0, 0x85}, {0xE2, 0x83}, {0xE4, 0x84},
    {0xE7, 0x87}, {0xF9, 0x97}, {0xFB, 0x96}, {0xFC, 0x81}, {0xEE, 0x8C}, {0xEF, 0x8B}, {0xF4, 0x93},
    {0xF6, 0x94}, {0xB0, 0xF8}, {0xA7, 0xDD}, {0xA3, 0x9C}, {0xB5, 0xE6}, {0xB2, 0xFD}, {0xC9, 0x90},
    {0xC7, 0x80}, {0xA8, 0xB9}, {0xB4, 0xBA}, {0xE5, 0x86}, {0xF1, 0xA4}, {0xD1, 0xA5}, {0xDF, 0x9E},
    {0xA1, 0xAD}, {0xBF, 0xA8}, {0xC0, 0xB6}, {0xC3, 0xB7}, {0xE3, 0xB0}, {0xF5, 0xB1}, {0xE1, 0xA0},
    {0xED, 0xA1}, {0xF3, 0xA2}, {0xFA, 0xA3}, {0xC4, 0x8E}, {0xC5, 0x8F}, {0xD6, 0x99}, {0xDC, 0x9A},
    {0xF2, 0x95}, {0xEC, 0x8D}, {0xAB, 0xAE}, {0xBB, 0xAF}, {0xA2, 0x9B}, {0xA5, 0x9D}, {0, 0}};

/* adds a key to the TOS queue, as the keyboard interrupt does */
static void key_push(int shift, int code, int chr)
{
  int sr = set_ipl(0x2700);
  s16 t = queue->tail + 4;
  if (t >= queue->size) t = 0;
  if (t != queue->head) { /* queue full: the key is lost, as on the real keyboard */
    *(u32 *)(queue->buf + t) = (u32)shift << 24 | (u32)code << 16 | chr;
    queue->tail = t;
  }
  set_ipl(sr);
}

/* arrows, Home and Insert: TOS changes their code with Ctrl or Shift */
static int is_arrow(int code)
{
  return code == A_HOME || code == A_UP || code == A_LEFT || code == A_RIGHT || code == A_DOWN || code == A_INSERT;
}

static int is_keypad(int code) { return code == 0x4A || code == 0x4E || (code >= 0x63 && code <= 0x72); }

/* key that gives character c on this Atari keyboard: outside the keypad first, 0 = none */
static int key_for(int c)
{
  int lower = c >= 'A' && c <= 'Z' ? c + 32 : c, i;
  for (i = 1; i < 128; i++)
    if (keyboard->normal[i] == lower && !is_keypad(i)) return i;
  for (i = 1; i < 128; i++)
    if (keyboard->shift[i] == c && !is_keypad(i) && !is_arrow(i)) return i;
  for (i = 1; i < 128; i++)
    if (keyboard->normal[i] == lower) return i;
  for (i = 1; i < 128; i++)
    if (keyboard->caps[i] == c) return i;
  return 0;
}

/* character: key code and value passed on, depending on Ctrl and Alt. Returns 0 if it does not exist on the Atari */
static int character(int c, int *code, int *chr)
{
  int i;
  if (c >= 0x80) {
    for (i = 0; latin[i][0] && latin[i][0] != c; i++);
    c = latin[i][1];
  }
  if (!c) return 0;
  *code = key_for(c);
  *chr = c;
  if ((shift_state & (CTRL | ALT)) == CTRL) *chr = c & 31;
  if ((shift_state & (CTRL | ALT)) == ALT) { /* Ctrl+Alt = AltGr: character unchanged */
    *chr = 0;
    if (c >= '0' && c <= '9') *code = c == '0' ? 0x81 : 0x78 + c - '1';
  }
  return 1;
}

/* types the key ks (keysym), as if pressed on the Atari keyboard */
static void type_key(u32 ks)
{
  static const u8 digits[10] = {0x70, 0x6D, 0x6E, 0x6F, 0x6A, 0x6B, 0x6C, 0x67, 0x68, 0x69}; /* keypad */
  int code = 0, chr = 0, shift = shift_state, i;
  if (ks < 0x100) {
    if (!character((int)ks, &code, &chr)) return;
  } else if (ks >= K_F1 && ks <= K_F10)
    code = (shift & SHIFT ? 0x54 : 0x3B) + (int)(ks - K_F1);
  else if (ks >= K_PAD_0 && ks <= K_PAD_9) {
    code = digits[ks - K_PAD_0];
    chr = '0' + (int)(ks - K_PAD_0);
  } else {
    for (i = 0; keys[i].ks != ks; i++)
      if (!keys[i].ks) return;
    code = keys[i].code;
    chr = keys[i].chr;
  }
  if (ks == K_PAGE_UP || ks == K_PAGE_DOWN || ks == K_END) { /* Shift+Up, Shift+Down, Shift+Right (end of line) */
    if (ks == K_END && shift & CTRL) code = A_HOME;          /* Ctrl+End = Shift+Home (end of text) */
    shift = SHIFT_L;
    fake_shift_start();
  }
  if (is_arrow(code)) { /* as TOS does */
    if (shift & CTRL)
      code = code == A_LEFT ? 0x73 : code == A_RIGHT ? 0x74 : code == A_HOME ? 0x77 : code;
    else if (shift & SHIFT)
      chr = keyboard->shift[code];
  }
  if (code || chr) key_push(shift, code, chr);
}

/* ---- Paste: the VNC client sends the text copied on the PC; Shift+Insert or Ctrl+Alt+V types it here, one key every
   2 VBLs at most and only once the program has read the previous one (the AES queue only holds 8 keys). Any other key
   stops it. */
static struct {
  u8 text[4000];
  int n, i; /* length, position */
  int active;
  int pause;   /* VBLs before the next key */
  int held;    /* shortcut key still held down: wait until it is released */
  int silence; /* VBLs since it last repeated */
} paste;

void input_clip(const u8 *d, int n)
{
  if (!d) {
    paste.n = paste.active = 0;
    return;
  }
  while (n-- > 0 && paste.n < (int)sizeof(paste.text)) paste.text[paste.n++] = *d++;
}

/* Shift+Insert or Ctrl+Alt+V */
static int is_paste_shortcut(int k)
{
  if (k == K_INSERT) return shift_state == SHIFT_R || shift_state == SHIFT_L;
  return k == 'v' && shift_state == (CTRL | ALT);
}

int input_paste(void)
{
  int c;
  if (paste.held && ++paste.silence > 60) paste.held = 0; /* release never received */
  if (fake_shift_track()) return 0;
  if (!paste.active || paste.held || shift_state) return 0;
  if (paste.pause) {
    paste.pause--;
    return 0;
  }
  if (queue->head != queue->tail) return 0;
  while (paste.i < paste.n && (paste.text[paste.i] == 13 || !paste.text[paste.i])) paste.i++;
  if (paste.i >= paste.n) {
    paste.active = 0;
    return 0;
  }
  c = paste.text[paste.i++];
  paste.pause = c == 10 ? 10 : 1;
  type_key(c == 10 ? K_RETURN : c == 9 ? K_TAB : (u32)c);
  return 1;
}

/* ---- KeyEvent message */

/* bit of kbshift, 0 = an ordinary key */
static int shift_bit(u32 ks)
{
  switch (ks) {
  case K_SHIFT_L: return SHIFT_L;
  case K_SHIFT_R: return SHIFT_R;
  case K_CTRL_L:
  case K_CTRL_R: return CTRL;
  case K_META_L:
  case K_META_R:
  case K_ALT_L:
  case K_ALT_R: return ALT;
  }
  return 0;
}

/* KeyEvent message: modifiers, then our own shortcuts, then ordinary keys */
void input_key(u32 ks, int down)
{
  int bit = shift_bit(ks), k = ks == 'V' ? 'v' : (int)ks;
  if (down) fake_shift_end();
  if (bit) {
    shift_state = down ? shift_state | bit : shift_state & ~bit;
    if (down)
      *kbshift |= (u8)bit;
    else
      *kbshift &= (u8)~bit;
    return;
  }
  if (paste.held == k) { /* its repeats do not count */
    paste.silence = 0;
    if (!down) paste.held = 0;
    return;
  }
  if (!down || ks == K_ALTGR) return;
  if ((k == K_DELETE || k == K_PAD_DELETE) && (shift_state & (CTRL | ALT)) == (CTRL | ALT)) {
    if (!reboot_request) reboot_request = 1; /* Ctrl+Alt+Del: see slice.c */
    return;
  }
  if (is_paste_shortcut(k)) {
    paste.held = k;
    paste.silence = paste.i = paste.pause = 0;
    paste.active = paste.n > 0;
    return;
  }
  if (paste.active)
    paste.active = 0;
  else
    type_key(ks);
}

void input_release(void)
{
  paste.active = paste.held = 0;
  fake_shift_end();
  *kbshift &= (u8)~shift_state;
  shift_state = 0;
  if (buttons) {
    buttons = 0;
    send_mouse(0, 0);
  }
}
