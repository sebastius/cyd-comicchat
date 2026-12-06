#pragma once
// ---------------------------------------------------------------------------
// Comic Chat for the CYD: your settings.
//
//   cp include/config.example.h include/config.h
//
// and edit config.h. It is listed in .gitignore, so your Wi-Fi password
// never ends up in git.
// ---------------------------------------------------------------------------

// Wi-Fi (the ESP32 only does 2.4 GHz)
#define WIFI_SSID     "my-network"
#define WIFI_PASS     "my-password"

// IRC server
#define IRC_HOST      "irc.libera.chat"
#define IRC_PORT      6697
#define IRC_TLS       1           // 1 = TLS (usually port 6697), 0 = plain text (usually 6667)
// With TLS the server certificate is checked against the Let's Encrypt roots
// (fine for Libera.Chat, OFTC and most networks). For a server with another
// CA either paste its root certificate here as a PEM string...
// #define IRC_CA_CERT "-----BEGIN CERTIFICATE-----\n...\n-----END CERTIFICATE-----\n"
// ...or switch the check off (encrypted, but not protected against a man in the middle):
// #define IRC_TLS_INSECURE 1
// #define IRC_SERVER_PASS "secret"   // only for servers that need a PASS

// Who and where
#define IRC_NICK      "my_comicchat"  // a "_" is appended while the nick is taken
#define IRC_CHANNEL   "#my-channel"
#define IRC_REALNAME  "Comic Chat on a CYD"
