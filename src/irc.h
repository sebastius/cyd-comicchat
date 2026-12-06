#pragma once
// Small IRCv3-aware client: TLS, CAP negotiation, nick collision handling,
// keepalive and automatic reconnect with backoff. One channel.
#include <Arduino.h>

void ircBegin(const char *host, uint16_t port, const char *nick, const char *channel);
void ircLoop();
bool ircSend(const char *text);      // PRIVMSG to the channel (plain text)
const char *ircNick();
const char *ircChannel();
String ircStatus();                   // short human-readable state
bool ircIsMember(const char *nick);
int ircMemberCount();
bool ircInChannel();

// Implemented by the application
