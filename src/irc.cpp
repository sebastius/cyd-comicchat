#include "irc.h"
#include "comic.h"
#include "art.h"
#include "certs.h"
#include "settings.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>

#ifndef IRC_TLS
#define IRC_TLS 1
#endif
#ifndef IRC_REALNAME
#define IRC_REALNAME "Comic Chat on a CYD"
#endif
#include <vector>
#include <map>

#if IRC_TLS
static WiFiClientSecure cli;
#else
static WiFiClient cli;
#endif
static String host, wantNick, curNick, chan;
static uint16_t port;

enum State { S_WIFI, S_WAIT, S_REG, S_ON };
static State st = S_WIFI;
static bool inChan = false, everConnected = false, announcedDown = false;
static uint32_t nextTry = 0, backoff = 5000, lastRx = 0, lastPing = 0, rejoinAt = 0;
static int nickTries = 0;
static String capList;
static std::vector<String> members;

static char line[1024];
static size_t len = 0;
static bool overflow = false;

const char *ircNick() { return curNick.c_str(); }
const char *ircChannel() { return chan.c_str(); }
bool ircInChannel() { return inChan; }
int ircMemberCount() { return members.size(); }

static int memberIndex(const char *nick) {
  for (size_t i = 0; i < members.size(); i++) if (!strcasecmp(members[i].c_str(), nick)) return i;
  return -1;
}
bool ircIsMember(const char *nick) { return memberIndex(nick) >= 0; }
static void addMember(const char *nick) { if (memberIndex(nick) < 0 && members.size() < 400) members.push_back(nick); }
static bool removeMember(const char *nick) {
  int i = memberIndex(nick);
  if (i < 0) return false;
  members.erase(members.begin() + i);
  return true;
}

String ircStatus() {
  switch (st) {
    case S_WIFI: return "wifi...";
    case S_WAIT: return "wacht...";
    case S_REG: return "verbinden...";
    case S_ON: return inChan ? String(members.size()) + " aanwezig" : "joinen...";
  }
  return "";
}

static void sendRaw(const String &s) {
  String out = s + "\r\n";
  cli.write((const uint8_t *)out.c_str(), out.length());
  Serial.print("> "); Serial.println(s);
}

void ircBegin(const char *h, uint16_t p, const char *nick, const char *channel) {
  host = h; port = p; wantNick = nick; curNick = nick; chan = channel;
}

static void disconnected(const char *why) {
  cli.stop();
  inChan = false;
  members.clear();
  st = S_WAIT;
  nextTry = millis() + backoff;
  backoff = min<uint32_t>(backoff * 2, 120000);
  Serial.printf("disconnected: %s (retry in %u ms)\n", why, nextTry - millis());
  if (everConnected && !announcedDown) { comicEvent(String("Verbinding verbroken: ") + why); announcedDown = true; }
}

static void connectNow() {
  Serial.printf("connecting %s:%u, heap %u\n", host.c_str(), port, ESP.getFreeHeap());
#if IRC_TLS
#if defined(IRC_TLS_INSECURE) && IRC_TLS_INSECURE
  cli.setInsecure();
#elif defined(IRC_CA_CERT)
  cli.setCACert(IRC_CA_CERT);
#else
  cli.setCACert(LETSENCRYPT_CA);
#endif
  cli.setHandshakeTimeout(20);
#endif
  if (!cli.connect(host.c_str(), port)) {
    char err[100] = "";
#if IRC_TLS
    cli.lastError(err, sizeof(err));
#endif
    Serial.printf("connect failed: %s\n", err);
    disconnected("kan niet verbinden");
    return;
  }
  st = S_REG;
  len = 0; overflow = false;
  capList = "";
  nickTries = 0;
  curNick = wantNick;
  lastRx = lastPing = millis();
#ifdef IRC_SERVER_PASS
  sendRaw(String("PASS ") + IRC_SERVER_PASS);
#endif
  sendRaw("CAP LS 302");
  sendRaw("NICK " + wantNick);
  sendRaw(String("USER comicchat 0 * :") + IRC_REALNAME);
}

// ------------------------------------------------------------ parsing

struct Msg { char *nick; char *cmd; char *p[16]; int np; };

static void parse(char *s, Msg &m) {
  memset(&m, 0, sizeof(m));
  if (*s == '@') {                       // IRCv3 tags: not used
    s = strchr(s, ' ');
    if (!s) return;
    while (*s == ' ') s++;
  }
  if (*s == ':') {
    char *pre = s + 1;
    s = strchr(s, ' ');
    if (!s) return;
    *s++ = 0;
    char *bang = strpbrk(pre, "!@");
    if (bang) *bang = 0;
    m.nick = pre;
    while (*s == ' ') s++;
  }
  m.cmd = s;
  s = strchr(s, ' ');
  if (s) *s++ = 0;
  while (s && *s && m.np < 16) {
    while (*s == ' ') s++;
    if (!*s) break;
    if (*s == ':') { m.p[m.np++] = s + 1; break; }
    m.p[m.np++] = s;
    s = strchr(s, ' ');
    if (s) *s++ = 0;
  }
}

static const char *P(const Msg &m, int i) { return i < m.np ? m.p[i] : ""; }
static bool isMe(const char *n) { return n && !strcasecmp(n, curNick.c_str()); }

static String clip(const char *s, int n) {
  String r(s);
  if ((int)r.length() > n) r = r.substring(0, n - 3) + "...";
  return r;
}

static void handleCap(const Msg &m) {
  String sub = P(m, 1);
  if (sub == "LS") {
    bool more = m.np >= 4 && !strcmp(P(m, 2), "*");
    capList += " ";
    capList += more ? P(m, 3) : P(m, 2);
    if (more) return;
    static const char *wanted[] = {"multi-prefix", "away-notify", nullptr};
    String req;
    for (const char **w = wanted; *w; w++) {
      String needle = String(" ") + *w;
      int k = capList.indexOf(needle);
      if (k >= 0) {
        char after = capList[k + needle.length()];
        if (after == ' ' || after == '=' || after == 0) { if (req.length()) req += ' '; req += *w; }
      }
    }
    if (req.length()) sendRaw("CAP REQ :" + req);
    else sendRaw("CAP END");
  } else if (sub == "ACK" || sub == "NAK") {
    sendRaw("CAP END");
  }
}

static void handleCtcp(const Msg &m, const char *target, char *body) {
  char *end = strchr(body, 1);
  if (end) *end = 0;
  char *arg = strchr(body, ' ');
  if (arg) *arg++ = 0; else arg = (char *)"";
  bool toChan = !strcasecmp(target, chan.c_str());
  if (!strcmp(body, "ACTION")) {
    if (toChan) comicSay(m.nick, arg, true);
    else { Serial.printf("query action from %s: %s\n", m.nick, arg); }   // queries aren't drawn
  } else if (!toChan && m.nick) {
    if (!strcmp(body, "VERSION"))
      sendRaw(String("NOTICE ") + m.nick + " :\001VERSION CYD Comic Chat (ESP32)\001");
    else if (!strcmp(body, "PING"))
      sendRaw(String("NOTICE ") + m.nick + " :\001PING " + arg + "\001");
  }
}

// Comic Chat's "# Appears as ANNA." (protsupp.cpp ChatAnnounceNewAvatar), sent
// to the channel or privately. In a query also "appears as anna" or "avatar anna",
// so people with a normal IRC client can pick their character.
// Replies in a query: avatar confirmations and help for anything else.
// Rate limited (help once per nick per 10 min, other replies once per nick per
// 3 s, at most one reply per 2 s overall) and never to services, so two bots
// can't keep answering each other.
enum Reply : uint8_t { R_HELP, R_UNKNOWN, R_SET };
static std::map<String, uint32_t> helpedAt, repliedAt;
static uint32_t lastReply;

static void queryReply(const char *nick, Reply kind, const char *charName = "") {
  if (strcasestr(nick, "serv") || !strcasecmp(nick, "Global") || strchr(nick, '.')) return;
  uint32_t now = millis();
  if (lastReply && now - lastReply < 2000) return;
  String k(nick); k.toLowerCase();
  auto &seen = kind == R_HELP ? helpedAt : repliedAt;
  auto it = seen.find(k);
  if (it != seen.end() && now - it->second < (kind == R_HELP ? 600000UL : 3000UL)) return;
  if (seen.size() > 100) seen.clear();
  seen[k] = now;
  lastReply = now;
  String to = String("PRIVMSG ") + nick + " :";
  if (kind == R_SET) {
    sendRaw(to + "Je bent nu " + charName + " in de strip van " + chan + ". / You are now " + charName + ".");
    return;
  }
  String list;
  for (int c = 0; c < ART_NCHARS; c++) { if (c) list += ' '; list += ART_CHARS[c].name; }
  sendRaw(to + (kind == R_UNKNOWN ? String("Dat figuur ken ik niet. ") : "Hoi! Ik ben een Comic Chat-scherm in " + chan + ". ") +
          "Kies je figuur met: avatar <naam>  (of zoals Comic Chat: # Appears as <naam>) / "
          "Pick your character with: avatar <name>");
  if (ART_NCHARS > 0) sendRaw(to + "Figuren / characters: " + list);
}

static bool appearsAs(const char *nick, const char *text, bool privately) {
  const char *p = text;
  bool hash = *p == '#';
  if (hash) p++;
  while (*p == ' ') p++;
  if (!strncasecmp(p, "appears as ", 11)) p += 11;
  else if (privately && !hash && !strncasecmp(p, "avatar ", 7)) p += 7;
  else return false;
  if (!hash && !privately) return false;
  while (*p == ' ') p++;
  char name[24];
  int n = 0;
  while (*p && *p != '.' && *p != ' ' && *p != ',' && *p != ')' && n < 23) name[n++] = *p++;
  name[n] = 0;
  int c = n ? comicSetLook(nick, name) : -1;
  Serial.printf("appears as: %s -> %s (%d)\n", nick, name, c);
  if (privately) {                               // queries aren't drawn, only answered
    if (c >= 0) queryReply(nick, R_SET, ART_CHARS[c].name);
    else queryReply(nick, R_UNKNOWN);
  }
  return true;
}

static void handle(char *raw) {
  Serial.print("< "); Serial.println(raw);
  Msg m;
  parse(raw, m);
  if (!m.cmd || !*m.cmd) return;
  String cmd = m.cmd;

  if (cmd == "PING") { sendRaw(String("PONG :") + P(m, 0)); return; }
  if (cmd == "CAP") { handleCap(m); return; }
  if (cmd == "ERROR") { disconnected(clip(P(m, 0), 40).c_str()); return; }

  if (cmd == "001") {
    curNick = P(m, 0);
    st = S_ON;
    backoff = 5000;
    comicEvent((everConnected ? "Weer verbonden als " : "Verbonden met Libera.Chat als ") + curNick);
    everConnected = true;
    announcedDown = false;
    sendRaw("JOIN " + chan);
    return;
  }
  if ((cmd == "433" || cmd == "432" || cmd == "436") && st == S_REG) {
    nickTries++;
    curNick = wantNick.substring(0, 14) + (nickTries == 1 ? String("_") : String(random(10, 99)));
    sendRaw("NICK " + curNick);
    return;
  }
  if (cmd == "JOIN") {
    if (isMe(m.nick)) {
      inChan = true;
      members.clear();
    } else {
      addMember(m.nick);
      comicEvent(String(m.nick) + " komt binnen");
    }
    return;
  }
  if (cmd == "PART") {
    if (isMe(m.nick)) { inChan = false; return; }
    if (removeMember(m.nick)) comicEvent(String(m.nick) + " vertrekt");
    return;
  }
  if (cmd == "QUIT") {
    if (removeMember(m.nick)) {
      String r = clip(P(m, 0), 30);
      comicEvent(String(m.nick) + " is weg" + (r.length() ? " (" + r + ")" : ""));
    }
    return;
  }
  if (cmd == "NICK") {
    const char *nn = P(m, 0);
    if (isMe(m.nick)) { curNick = nn; }
    if (removeMember(m.nick)) addMember(nn);
    comicRename(m.nick, nn);
    if (!isMe(nn)) comicEvent(String(m.nick) + " heet nu " + nn);
    return;
  }
  if (cmd == "KICK") {
    const char *who = P(m, 1);
    comicEvent(String(m.nick) + " schopt " + who + " eruit (" + clip(P(m, 2), 30) + ")");
    if (isMe(who)) { inChan = false; members.clear(); rejoinAt = millis() + 10000; }
    else removeMember(who);
    return;
  }
  if (cmd == "353") {                       // NAMES
    char *list = (char *)P(m, m.np - 1);
    for (char *tok = strtok(list, " "); tok; tok = strtok(nullptr, " ")) {
      while (*tok && strchr("~&@%+", *tok)) tok++;
      if (*tok) addMember(tok);
    }
    return;
  }
  if (cmd == "366") {
    // Comic Chat starts the page with a title panel: room name and the cast
    std::vector<const char *> cast;
    cast.push_back(curNick.c_str());
    for (auto &n : members) if (!isMe(n.c_str())) cast.push_back(n.c_str());
    comicTitle(chan.c_str(), cast.data(), cast.size());
    comicEvent(String(members.size()) + " mensen in " + chan);
    return;
  }
  if (cmd == "332") { comicEvent(String("Onderwerp: ") + clip(P(m, 2), 180)); return; }
  if (cmd == "TOPIC") { comicEvent(String(m.nick) + " zet het onderwerp: " + clip(P(m, 1), 180)); return; }
  if (cmd == "471" || cmd == "473" || cmd == "474" || cmd == "475" || cmd == "477") {
    comicEvent(String("Kan ") + chan + " niet in: " + P(m, m.np - 1));
    return;
  }

  if ((cmd == "PRIVMSG" || cmd == "NOTICE") && m.nick && m.np >= 2) {
    const char *target = P(m, 0);
    char *text = m.p[1];
    if (cmd == "PRIVMSG" && text[0] == 1) { handleCtcp(m, target, text + 1); return; }
    if (cmd == "PRIVMSG" && appearsAs(m.nick, text, isMe(target))) return;
    if (!strcasecmp(target, chan.c_str())) {
      if (cmd == "NOTICE") comicEvent(String(m.nick) + ": " + text);   // bots (e.g. bar): a caption box
      else comicSay(m.nick, text);
    } else if (isMe(target) && cmd == "PRIVMSG") {   // a query: not drawn, only answered
      Serial.printf("query from %s: %s\n", m.nick, text);
      if (!isMe(m.nick)) queryReply(m.nick, R_HELP);
    }
    return;
  }
}

// ------------------------------------------------------------ main loop

void ircLoop() {
  uint32_t now = millis();
  if (WiFi.status() != WL_CONNECTED) {
    if (st == S_REG || st == S_ON) disconnected("wifi weg");
    st = S_WIFI;
    return;
  }
  if (st == S_WIFI) { st = S_WAIT; nextTry = now; }
  if (st == S_WAIT) {
    if ((int32_t)(now - nextTry) >= 0) connectNow();
    return;
  }

  if (!cli.connected()) { disconnected("server sloot verbinding"); return; }

  int budget = 2048;   // keep the UI responsive
  while (budget-- > 0 && cli.available()) {
    int c = cli.read();
    if (c < 0) break;
    lastRx = now;
    if (c == '\n') {
      if (len && line[len - 1] == '\r') len--;
      line[len] = 0;
      if (len) handle(line);
      len = 0; overflow = false;
      if (st == S_WAIT) return;    // handler disconnected
    } else if (len < sizeof(line) - 1) {
      line[len++] = c;
    } else overflow = true;          // truncate over-long lines (huge tag blocks)
  }

  if (st == S_ON && !inChan && rejoinAt && (int32_t)(now - rejoinAt) >= 0) {
    rejoinAt = 0;
    sendRaw("JOIN " + chan);
  }
  if (now - lastRx > 90000 && now - lastPing > 90000) {
    lastPing = now;
    sendRaw("PING :keepalive");
  }
  if (now - lastRx > 240000) disconnected("time-out");
}

bool ircSend(const char *text) {
  if (st != S_ON || !inChan) return false;
  String t(text);
  t.replace("\r", " ");
  t.replace("\n", " ");
  if (t.length() > 400) t = t.substring(0, 400);
  sendRaw("PRIVMSG " + chan + " :" + t);
  return true;
}
