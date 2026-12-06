// Comic Chat for the CYD (ESP32-2432S024R): an IRC client that shows one
// channel as a comic strip, after Microsoft Comic Chat. Settings: include/config.h.
#include <Arduino.h>
#include <WiFi.h>
#include <TFT_eSPI.h>
#include <algorithm>
#include <esp_system.h>
#include <Preferences.h>
#include "art.h"
#include "hyph.h"
#include "settings.h"
#include "comic.h"
#include "render.h"
#include "irc.h"
#include "keyboard.h"


#define LED_R 4
#define LED_G 17   // CYD-HARDWARE.md had G and B swapped; ledtest showed G = 17, B = 16
#define LED_B 16

static const int STATUS_H = 14, PANEL_Y = 15;
static const int SLOT_X[2] = {2, 162};

TFT_eSPI tft;
TFT_eSprite spr(&tft);

enum Mode { M_VIEW, M_KEYBOARD };
static Mode mode = M_VIEW;
static bool live = true;          // follow the newest panel
static uint32_t viewSeq = 0;      // seq of the right-hand panel when not live
static uint32_t drawnSeq[2] = {0xFFFFFFFF, 0xFFFFFFFF};
static uint16_t drawnRev[2] = {0, 0};
static String drawnStatus;

// ------------------------------------------------------------ touch

bool readTouch(int &x, int &y) {
  if (tft.getTouchRawZ() < 600) return false;
  uint16_t xs[5], ys[5];
  for (int i = 0; i < 5; i++) if (!tft.getTouchRaw(&xs[i], &ys[i])) return false;
  if (tft.getTouchRawZ() < 600) return false;
  std::sort(xs, xs + 5); std::sort(ys, ys + 5);
  if (xs[3] - xs[1] > 50 || ys[3] - ys[1] > 50) return false;
  x = constrain(map(xs[2], 320, 3740, 0, 320), 0, 319);
  y = constrain(map(ys[2], 350, 3650, 0, 240), 0, 239);
  return true;
}

// ------------------------------------------------------------ view



static uint8_t ledLevel[3][3] = {{8, 0, 0}, {8, 3, 0}, {0, 3, 0}};   // status LED: red, yellow, green (0..255)
static void setBackground(int i);
static void invalidate() { drawnSeq[0] = drawnSeq[1] = 0xFFFFFFFF; drawnStatus = ""; }

// index of the right-hand panel currently shown
static int rightIndex() {
  int n = comicCount();
  if (!n) return -1;
  if (live) return n - 1;
  int i = comicIndexOfSeq(viewSeq);
  if (i < 0) { i = 0; viewSeq = comicPanel(0)->seq; }
  return i;
}

static void drawSlot(int slot, int idx) {
  const Panel *p = comicPanel(idx);
  uint32_t seq = p ? p->seq : 0;
  uint16_t rev = p ? p->rev : 0;
  if (drawnSeq[slot] == seq && drawnRev[slot] == rev) return;
  if (p) renderPanel(spr, *p);
  else renderEmptyPanel(spr, comicCount() ? "" : "even geduld...");
  spr.pushSprite(SLOT_X[slot], PANEL_Y);
  drawnSeq[slot] = seq;
  drawnRev[slot] = rev;
}

static void drawStatus() {
  String st = ircStatus();
  int n = comicCount(), r = rightIndex();
  String nav = (!live && r >= 0) ? String("<< ") + (n - 1 - r) + " terug" : "";
  String key = st + "|" + nav;
  if (key == drawnStatus) return;
  drawnStatus = key;
  uint16_t bar = TFT_BLACK;
  tft.fillRect(0, 0, 320, STATUS_H, bar);
  tft.setTextColor(TFT_WHITE, bar);
  tft.drawString(IRC_CHANNEL, 3, 3, 1);
  tft.setTextColor(ircInChannel() ? TFT_GREENYELLOW : TFT_ORANGE, bar);
  tft.drawString(st, 70, 3, 1);
  if (nav.length()) { tft.setTextColor(TFT_YELLOW, bar); tft.drawString(nav, 170, 3, 1); }
  tft.fillRoundRect(262, 1, 56, STATUS_H - 2, 3, TFT_DARKGREEN);
  tft.setTextColor(TFT_WHITE, TFT_DARKGREEN);
  tft.drawCentreString("typ", 290, 3, 1);
}

static void drawView() {
  int r = rightIndex();
  drawSlot(1, r);
  drawSlot(0, r - 1);
  drawStatus();
}

static void enterView() {
  mode = M_VIEW;
  tft.fillScreen(TFT_WHITE);
  invalidate();
  drawView();
}

static void step(int dir) {
  int n = comicCount();
  if (!n) return;
  int r = rightIndex() + dir;
  if (r >= n - 1) { live = true; return; }
  r = max(r, min(1, n - 1));
  live = false;
  viewSeq = comicPanel(r)->seq;
}

// ------------------------------------------------------------ input

static void onPress(int x, int y) {
  if (mode == M_KEYBOARD) {
    KbResult r = kbPress(tft, x, y);
    if (r == KB_CANCEL) enterView();
    else if (r == KB_SEND) {
      String t = kbText();
      if (ircSend(t.c_str())) comicSay(ircNick(), t.c_str());
      else comicEvent("Niet verzonden: niet verbonden");
      live = true;
      enterView();
    }
  }
}

static void onRelease(int x, int y) {
  if (mode == M_KEYBOARD) { kbRelease(tft); return; }
  if (y < STATUS_H + 6) {
    if (x >= 250) { mode = M_KEYBOARD; kbOpen(tft); }
    else if (x < 66) setBackground(renderBackground() + 1);   // tap the room name: next background
    else live = true;
  } else {
    step(x < 160 ? -1 : +1);
  }
}

static void pollTouch() {
  static bool down = false;
  static int cand = 0, px, py, dx, dy;
  static uint32_t lastSeen = 0, downAt = 0;
  int x, y;
  uint32_t now = millis();
  if (readTouch(x, y)) {
    lastSeen = now;
    if (!down) {
      // two agreeing readings before we accept a press
      if (cand && abs(x - px) < 30 && abs(y - py) < 30) {
        down = true; dx = x; dy = y; downAt = now; cand = 0;
        onPress(x, y);
      } else { cand = 1; px = x; py = y; }
    } else if (mode == M_KEYBOARD) {
      kbHold(tft, x, y, now - downAt);
    }
  } else if (now - lastSeen > 80) {
    cand = 0;
    if (down) { down = false; onRelease(dx, dy); }
  }
}

// ------------------------------------------------------------ serial test hooks

static void screenshot() {
  // binary dump: header line, then 320*240 RGB565 big-endian
  Serial.printf("\nSHOT 320 240\n");
  uint16_t row[320];
  for (int y = 0; y < 240; y++) {
    tft.readRect(0, y, 320, 1, row);
    for (int x = 0; x < 320; x++) { Serial.write(row[x] >> 8); Serial.write(row[x] & 0xFF); }
  }
  Serial.printf("\nENDSHOT\n");
}

// dump panel (n back from the newest) straight from the sprite buffer
static void panelShot(int back) {
  const Panel *p = comicPanel(comicCount() - 1 - back);
  if (!p) return;
  renderPanel(spr, *p);
  Serial.printf("\nSHOT %d %d\n", PW, PH);
  if (spr.getColorDepth() == 16) {
    uint16_t *buf = (uint16_t *)spr.getPointer();      // stored byte-swapped
    Serial.write((uint8_t *)buf, PW * PH * 2);
  }
  Serial.printf("\nENDSHOT\n");
  drawnSeq[0] = drawnSeq[1] = 0xFFFFFFFF;
}

// Local-only fake conversation for testing the renderer; nothing is sent.
static void demo() {
  static const char *lines[][2] = {
    {"alice", "hoi allemaal!"},
    {"bob", "hey alice, hoe is het?"},
    {"alice", "prima! ik heb net de lasersnijder gerepareerd :)"},
    {"bob", "WOW DAT IS ECHT GAAF"},
    {"carol", "(zou de koffie al op zijn?)"},
    {"alice", "bob: heb jij de soldeerbout gezien?"},
    {"bob", "geen idee... misschien in de kast?"},
    {"carol", "hahaha lol"},
    {"dave", "meh, de wifi doet weer raar :("},
    {"alice", "grr, wie heeft de 3d-printer op 300 graden gezet"},
    {"eve", "woohoo \\o/ release is af!"},
    {"dave", "ik ga naar huis, doei!"},
  };
  static int i = 0;
  const char *n = lines[i % 12][0], *t = lines[i % 12][1];
  if (i % 12 == 7) comicSay(n, "deelt koekjes uit", true);
  comicSay(n, t);
  i++;
}

static Preferences prefs;

static void prepareBackground() {
  if (ART_NBGS <= 0) return;
  tft.setTextColor(TFT_BLACK, TFT_WHITE);
  tft.drawCentreString("achtergrond klaarzetten...", 160, 120, 2);
  artPrepareBackground(ART_BGS[renderBackground()]);
}

static void setBackground(int i) {
  renderSetBackground(i);
  prepareBackground();
  prefs.putInt("bg", renderBackground());
  if (ART_NBGS > 0) Serial.printf("background %d: %s\n", renderBackground(), ART_BGS[renderBackground()].name);
  invalidate();
}

static void backgroundCommand(String arg) {
  arg.trim();
  if (!arg.length()) { setBackground(renderBackground() + 1); return; }
  for (int i = 0; i < ART_NBGS; i++)
    if (arg.equalsIgnoreCase(ART_BGS[i].name)) { setBackground(i); return; }
  if (isdigit(arg[0])) { setBackground(arg.toInt()); return; }
  Serial.print("backgrounds:");
  for (int i = 0; i < ART_NBGS; i++) Serial.printf(" %s", ART_BGS[i].name);
  Serial.println();
}

static void serialCommands() {
  static String cmd;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      cmd.trim();
      if (cmd == "shot") screenshot();
      else if (cmd == "demo") demo();
      else if (cmd == "title") {
        static const char *cast[] = {IRC_NICK, "alice", "bob", "carol", "dave", "eve"};
        comicTitle(IRC_CHANNEL, cast, 6);
      }
      else if (cmd == "bg" || cmd.startsWith("bg ")) backgroundCommand(cmd.substring(2));
      else if (cmd == "bench") {                    // time to render the newest panels
        for (int k = 0; k < 2 && k < comicCount(); k++) {
          uint32_t t0 = micros();
          renderPanel(spr, *comicPanel(comicCount() - 1 - k));
          extern uint32_t renderTimes[4];
          Serial.printf("panel %d: %u ms (bg %u, actors %u, place %u, balloons %u)\n", k, (micros() - t0) / 1000,
                        renderTimes[0] / 1000, renderTimes[1] / 1000, renderTimes[2] / 1000, renderTimes[3] / 1000);
        }
        invalidate();
      }
      else if (cmd == "ledtest") {                 // each LED pin fully on in turn (no PWM), named on screen
        struct { int pin; const char *name; uint16_t col; } t[] = {
          {LED_R, "ROOD", TFT_RED}, {LED_G, "GROEN", TFT_GREEN}, {LED_B, "BLAUW", TFT_BLUE}, {-1, "UIT", TFT_DARKGREY}};
        for (int pin : {LED_R, LED_G, LED_B}) { ledcDetach(pin); pinMode(pin, OUTPUT); digitalWrite(pin, HIGH); }
        for (int round = 0; round < 3; round++)
          for (auto &x : t) {
            for (int pin : {LED_R, LED_G, LED_B}) digitalWrite(pin, pin == x.pin ? LOW : HIGH);
            tft.fillScreen(TFT_BLACK);
            tft.setTextColor(x.col, TFT_BLACK);
            tft.drawCentreString(x.name, 160, 80, 4);
            tft.setTextColor(TFT_WHITE, TFT_BLACK);
            if (x.pin >= 0) tft.drawCentreString(String("GPIO ") + x.pin + " laag", 160, 130, 4);
            Serial.printf("ledtest: %s (GPIO %d)\n", x.name, x.pin);
            delay(3000);
          }
        for (int pin : {LED_R, LED_G, LED_B}) { ledcAttach(pin, 5000, 8); ledcOutputInvert(pin, true); }
        invalidate();
      }
      else if (cmd.startsWith("led ")) {           // led <0 red|1 yellow|2 green> <r> <g> <b>: tune the levels
        int v[4] = {0}, n = sscanf(cmd.c_str() + 4, "%d %d %d %d", &v[0], &v[1], &v[2], &v[3]);
        if (n == 4 && v[0] >= 0 && v[0] < 3)
          for (int i = 0; i < 3; i++) ledLevel[v[0]][i] = constrain(v[i + 1], 0, 255);
      }
      else if (cmd.startsWith("notice ")) {        // local test: notice <nick> <text>, as a channel NOTICE
        int sp = cmd.indexOf(' ', 7);
        if (sp > 7) comicEvent(cmd.substring(7, sp) + ": " + cmd.substring(sp + 1));
      }
      else if (cmd.startsWith("say ")) {           // local test: say <nick> <text>
        int sp = cmd.indexOf(' ', 4);
        if (sp > 4) comicSay(cmd.substring(4, sp).c_str(), cmd.substring(sp + 1).c_str());
      }
      else if (cmd.startsWith("look ")) {          // look <nick> <character>, like "# Appears as"
        int sp = cmd.indexOf(' ', 5);
        if (sp > 5) Serial.printf("look -> %d\n", comicSetLook(cmd.substring(5, sp).c_str(), cmd.substring(sp + 1).c_str()));
      }
      else if (cmd.startsWith("hyph ")) {          // hyph <words>: show hyphenation points
        String t = cmd.substring(5);
        HyphLang lang = hyphGuessLang(t.c_str());
        String out;
        for (int i = 0, j; i < (int)t.length(); i = j + 1) {
          j = t.indexOf(' ', i);
          if (j < 0) j = t.length();
          bool ok[48];
          int n = min(j - i, 46);
          hyphenate(lang, t.c_str() + i, n, ok);
          for (int k = 0; k < n; k++) { if (ok[k]) out += '-'; out += t[i + k]; }
          out += ' ';
        }
        Serial.printf("hyph %s: %s\n", lang == HYPH_EN ? "en" : "nl", out.c_str());
      }
      else if (cmd.startsWith("pshot")) panelShot(cmd.substring(5).toInt());
      else if (cmd == "demo12") for (int i = 0; i < 12; i++) demo();
      else if (cmd == "back") step(-1);
      else if (cmd == "fwd") step(+1);
      else if (cmd == "kb") { mode = M_KEYBOARD; kbOpen(tft); }
      else if (cmd == "view") enterView();
      else if (cmd == "heap") Serial.printf("heap %u, max block %u\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
      cmd = "";
    } else cmd += c;
  }
}

// ------------------------------------------------------------ setup / loop

// Status LED, dimmed with PWM (active-low): green = in the channel,
// yellow = wifi but no IRC, red = no wifi. Levels out of 255.
static void led(uint8_t r, uint8_t g, uint8_t b) {
  ledcWrite(LED_R, r); ledcWrite(LED_G, g); ledcWrite(LED_B, b);   // inverted outputs: 0 = off
}

static const char *resetReasonText() {
  switch (esp_reset_reason()) {
    case ESP_RST_BROWNOUT: return "brownout (voeding zakte in)";
    case ESP_RST_PANIC:    return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "watchdog";
    default:               return nullptr;   // gewone power-on / reset-knop / flashen
  }
}

// reason codes from the access point, logged when wifi drops
static volatile int wifiDropReason = 0;

void setup() {
  Serial.begin(115200);
  // The LEDs are active-low. Invert the PWM output in hardware so "off" is duty 0:
  // writing the maximum duty instead (255 -> "100%") left the pin low, i.e. fully on.
  for (int pin : {LED_R, LED_G, LED_B}) { ledcAttach(pin, 5000, 8); ledcOutputInvert(pin, true); }
  led(0, 0, 0);

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_WHITE);

  // allocate the panel sprite before wifi/TLS fragment the heap
  spr.setColorDepth(16);
  if (!spr.createSprite(PW, PH)) {
    spr.setColorDepth(8);
    spr.createSprite(PW, PH);
  }
  Serial.printf("sprite %d bpp, heap %u\n", spr.getColorDepth(), ESP.getFreeHeap());

  prefs.begin("comicchat", false);
  renderSetBackground(prefs.getInt("bg", ART_BG_DEFAULT));
  prepareBackground();
  comicInit();
  comicEvent("Comic Chat op de CYD");
  if (const char *why = resetReasonText()) {
    Serial.printf("reset reason: %s\n", why);
    comicEvent(String("Herstart na ") + why);
  }
  comicEvent(String("Verbinden met wifi ") + WIFI_SSID + "...");
  enterView();

#ifdef OFFLINE
  comicEvent("Offline testbuild: geen wifi/IRC");
  return;
#endif
  WiFi.mode(WIFI_STA);
  // Power save off: the radio otherwise wakes in current pulses, which makes
  // the backlight flicker and can drop TLS connections on a weak supply.
  WiFi.setSleep(false);
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
    wifiDropReason = info.wifi_sta_disconnected.reason;
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  WiFi.setTxPower(WIFI_POWER_15dBm);   // lower peak current; plenty indoors
  ircBegin(IRC_HOST, IRC_PORT, IRC_NICK, IRC_CHANNEL);
}

void loop() {
  static bool wifiWas = false;
  bool wifi = WiFi.status() == WL_CONNECTED;
  if (wifi && !wifiWas) comicEvent("Wifi verbonden (" + WiFi.localIP().toString() + ", " + WiFi.RSSI() + " dBm)");
  if (wifiDropReason) {
    int r = wifiDropReason; wifiDropReason = 0;
    Serial.printf("wifi disconnected, reason %d, rssi %d\n", r, WiFi.RSSI());
    if (wifiWas) comicEvent(String("Wifi weg (reden ") + r + ")");
  }
  wifiWas = wifi;

#ifndef OFFLINE
  ircLoop();
#endif
  pollTouch();
  serialCommands();
  if (mode == M_VIEW) drawView();

  int st = ircInChannel() ? 2 : WiFi.status() == WL_CONNECTED ? 1 : 0;
#ifdef OFFLINE
  st = 2;
#endif
  led(ledLevel[st][0], ledLevel[st][1], ledLevel[st][2]);
  delay(5);
}
