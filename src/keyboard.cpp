// On-screen QWERTY keyboard, 320x240 landscape.
#include "keyboard.h"

#define RGB(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
static const uint16_t BG = RGB(30, 30, 40), KEY = RGB(70, 70, 85), KEYHI = RGB(250, 160, 40),
                      SPECIAL = RGB(50, 50, 65), TXT = RGB(255, 255, 255);

static const int TOP = 50, ROWH = 38, MAXLEN = 350;
static String text;
static bool shift = false, sym = false;
static int pressed = -1;
static uint32_t lastRepeat = 0;

enum Code : uint8_t { C_CHAR, C_SHIFT, C_SYM, C_SMILE, C_SPACE, C_DEL, C_SEND };
struct Key { int16_t x, y, w, h; char ch; uint8_t code; const char *label; };
static Key keys[48];
static int nkeys = 0;

static const char *rows[2][4] = {
  {"1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm,."},
  {"!@#$%^&*()", "-_=+[]{}/\\", ";:\"<>|~`?'", "#@&*+=,.!"},
};

static void layout() {
  nkeys = 0;
  for (int r = 0; r < 4; r++) {
    const char *row = rows[sym][r];
    int n = strlen(row), x = 0, kw = 32;
    if (r == 3) {
      keys[nkeys++] = {0, (int16_t)(TOP + r * ROWH), 50, ROWH, 0, C_SHIFT, "shift"};
      x = 50; kw = 30;
    }
    for (int i = 0; i < n; i++) {
      keys[nkeys++] = {(int16_t)x, (int16_t)(TOP + r * ROWH), (int16_t)kw, ROWH, row[i], C_CHAR, nullptr};
      x += kw;
    }
  }
  int y = TOP + 4 * ROWH;
  keys[nkeys++] = {0, (int16_t)y, 50, ROWH, 0, C_SYM, sym ? "abc" : "123"};
  keys[nkeys++] = {50, (int16_t)y, 40, ROWH, 0, C_SMILE, ":)"};
  keys[nkeys++] = {90, (int16_t)y, 110, ROWH, ' ', C_SPACE, "spatie"};
  keys[nkeys++] = {200, (int16_t)y, 50, ROWH, 0, C_DEL, "<--"};
  keys[nkeys++] = {250, (int16_t)y, 70, ROWH, 0, C_SEND, "zend"};
}

static void drawKey(TFT_eSPI &t, int i, bool hi) {
  const Key &k = keys[i];
  uint16_t bg = hi ? KEYHI : (k.code == C_CHAR ? KEY : SPECIAL);
  if (k.code == C_SEND && !hi) bg = RGB(40, 140, 70);
  if (k.code == C_SHIFT && shift && !hi) bg = RGB(60, 110, 200);
  t.fillRect(k.x, k.y, k.w, k.h, BG);
  t.fillRoundRect(k.x + 2, k.y + 2, k.w - 4, k.h - 4, 4, bg);
  t.setTextColor(TXT, bg);
  char buf[2] = {k.ch, 0};
  if (k.code == C_CHAR && shift && !sym) buf[0] = toupper(k.ch);
  t.drawCentreString(k.label ? k.label : buf, k.x + k.w / 2, k.y + k.h / 2 - 7, 2);
}

static void drawText(TFT_eSPI &t) {
  t.fillRect(0, 0, 320, TOP, BG);
  t.fillRoundRect(2, 2, 268, TOP - 4, 4, RGB(250, 250, 240));
  // last part of the text, 2 lines of 21 characters at size 2
  String shown = text + "_";
  int maxc = 42;
  if ((int)shown.length() > maxc) shown = shown.substring(shown.length() - maxc);
  t.setTextColor(RGB(20, 20, 20), RGB(250, 250, 240));
  t.setTextSize(2);
  t.drawString(shown.substring(0, 21), 7, 7, 1);
  if (shown.length() > 21) t.drawString(shown.substring(21), 7, 26, 1);
  t.setTextSize(1);
  t.fillRoundRect(274, 2, 44, TOP - 4, 4, RGB(170, 50, 50));
  t.setTextColor(TXT, RGB(170, 50, 50));
  t.drawCentreString("X", 296, 16, 2);
}

static void drawAll(TFT_eSPI &t) {
  layout();
  t.fillRect(0, TOP, 320, 240 - TOP, BG);
  for (int i = 0; i < nkeys; i++) drawKey(t, i, false);
  drawText(t);
}

void kbOpen(TFT_eSPI &t) {
  text = "";
  shift = sym = false;
  pressed = -1;
  drawAll(t);
}

const String &kbText() { return text; }

static void apply(TFT_eSPI &t, const Key &k) {
  switch (k.code) {
    case C_CHAR:
      if ((int)text.length() < MAXLEN) text += (shift && !sym) ? (char)toupper(k.ch) : k.ch;
      if (shift) { shift = false; drawAll(t); }
      break;
    case C_SPACE: if ((int)text.length() < MAXLEN) text += ' '; break;
    case C_SMILE: if ((int)text.length() < MAXLEN - 3) text += (text.length() && !text.endsWith(" ")) ? " :)" : ":)"; break;
    case C_DEL: if (text.length()) text.remove(text.length() - 1); break;
    case C_SHIFT: shift = !shift; drawAll(t); break;
    case C_SYM: sym = !sym; shift = false; drawAll(t); break;
  }
  drawText(t);
}

KbResult kbPress(TFT_eSPI &t, int x, int y) {
  if (y < TOP) {
    if (x >= 272) return KB_CANCEL;
    return KB_NONE;
  }
  for (int i = 0; i < nkeys; i++) {
    const Key &k = keys[i];
    if (x >= k.x && x < k.x + k.w && y >= k.y && y < k.y + k.h) {
      if (k.code == C_SEND) return text.length() ? KB_SEND : KB_NONE;
      bool redraws = k.code == C_SHIFT || k.code == C_SYM || (k.code == C_CHAR && shift);
      apply(t, k);
      if (!redraws) { drawKey(t, i, true); pressed = i; }
      lastRepeat = millis();
      return KB_NONE;
    }
  }
  return KB_NONE;
}

void kbHold(TFT_eSPI &t, int, int, uint32_t heldMs) {
  if (pressed < 0 || keys[pressed].code != C_DEL) return;
  if (heldMs > 500 && millis() - lastRepeat > 90) {
    lastRepeat = millis();
    apply(t, keys[pressed]);
  }
}

void kbRelease(TFT_eSPI &t) {
  if (pressed >= 0) drawKey(t, pressed, false);
  pressed = -1;
}
