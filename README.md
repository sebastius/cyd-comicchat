# Comic Chat on a Cheap Yellow Display

> **Note:** this project, including its code, tools and documentation, was written by an
> AI coding assistant, directed and tested on real hardware by a human.

An IRC client for a €10 ESP32 touchscreen that shows a channel as a comic strip,
the way **Microsoft Comic Chat** (1996) did. The characters, backgrounds, emotion
rules and panel layout come from Microsoft's own Comic Chat source, which
[Microsoft released under the MIT licence](https://github.com/microsoft/comic-chat).

![Comic Chat panels on the CYD](docs/screenshot.png)

*A title panel and a conversation, as drawn by the board (shown at 2×).
The user interface is in Dutch; the comic itself works in any language.*

## Features

Everything below is modelled on the Comic Chat 2.5 client source (`v2.5-beta-1`):

- **Characters**: all 31 Comic Chat characters (the original set and Art Pack 1),
  stored the way Comic Chat stores them: separate faces and torsos with a white "aura",
  composited at runtime, so any expression fits any gesture (a happy face that waves).
- **Expressions and gestures from the text** with Comic Chat's own rule table and strengths
  (`textpose.cpp`, `chat.rc`): `lol` laughs, `:)` smiles, `;)` winks, ALL CAPS shouts,
  "are you…" points at the other, "I'm…" points at oneself, "Hi"/"Bye" waves. The same
  rules are added in Dutch, like the localised Comic Chat versions had translated rules.
- **Camera** (`LayoutAvatars`): only the people speaking in a panel appear; the camera
  zooms in until they fill the panel (a single speaker gets a close-up), and the first
  panel after the title is an establishing shot. The background zooms along.
- **Balloons** (`balloon.cpp`): capitals, centred, a wavy spline outline and a curved
  tail; whispers are dashed and italic, thoughts get a trail of bubbles, actions and
  events go in boxes. Balloons are placed in reading order without crossing earlier
  tails, and a new panel starts when they don't fit.
- **Title panel** when joining: channel name, "Starring" and the cast with their icons.
- **One background per room** (FIELD by default, as in Comic Chat); tap the channel
  name to cycle through the 9 originals.
- **Font**: Comic Relief, an open, metric-compatible stand-in for Comic Sans MS,
  anti-aliased.
- **Hyphenation** of long words with the TeX patterns for Dutch and English.
- **Pick your character** with Comic Chat's own `# Appears as <name>` message, or a
  query: `/msg <nick> avatar anna`. Anyone else keeps the same character for the
  whole session.
- **On-screen keyboard** to talk back, **TLS** to the IRC server, automatic reconnects.

## Hardware

An **ESP32-2432S024R**: the 2.4" "Cheap Yellow Display" with resistive touch
(ILI9341, 320×240, XPT2046). The common 2.8" ESP32-2432S028R has different pins and
gives a black screen with this configuration; see the notes below to adapt it.

| Function | GPIO |
|---|---|
| TFT SCLK / MOSI / MISO (HSPI) | 14 / 13 / 12 |
| TFT CS / DC / RST | 15 / 2 / – |
| Backlight | 27 (HIGH = on) |
| Touch CS / IRQ (shares the TFT bus) | 33 / 36 |
| RGB LED R / G / B (active low) | 4 / 17 / 16 |

The display is an IPS panel, so colour inversion is on. All of this is in
`platformio.ini`.

## Getting started

1. Install [PlatformIO](https://platformio.org/) (the VS Code extension or the CLI).
2. Clone and configure:

   ```sh
   git clone https://github.com/sebastius/cyd-comicchat
   cd cyd-comicchat
   cp include/config.example.h include/config.h
   ```

   Edit `include/config.h` (see below). It is in `.gitignore`.
3. Connect the board over USB and flash:

   ```sh
   pio run -t upload
   pio device monitor        # optional: log output, 115200 baud
   ```

   The first start takes a few seconds longer while the background is unpacked into flash.

No art conversion is needed: the converted characters and backgrounds are included
(`src/art_data.cpp`).

### Configuration

`include/config.h`:

| Setting | Meaning |
|---|---|
| `WIFI_SSID`, `WIFI_PASS` | Your Wi-Fi network (2.4 GHz only) |
| `IRC_HOST`, `IRC_PORT` | IRC server, e.g. `irc.libera.chat`, `6697` |
| `IRC_TLS` | `1` for TLS (usually port 6697), `0` for plain text (6667) |
| `IRC_CA_CERT` | Optional: the server's root certificate (PEM), if it isn't Let's Encrypt |
| `IRC_TLS_INSECURE` | Optional: `1` to skip certificate checking |
| `IRC_SERVER_PASS` | Optional: server password |
| `IRC_NICK` | The board's nickname (a `_` is appended while it's taken) |
| `IRC_CHANNEL` | The channel to show |
| `IRC_REALNAME` | The "real name" in `/whois` |

### Test build without IRC

`pio run -e cyd-offline -t upload` builds a version that doesn't connect anywhere,
so you can try the renderer with the serial commands below (`demo`, `say`, ...) without
joining a channel. Note that opening the serial port resets the board.

## Using it

- **Tap the left panel** to go back one panel, **the right panel** to go forward,
  **the status bar** to return to the live view.
- **typ** (top right) opens the keyboard; **zend** sends to the channel, **X** cancels.
- **Tap the channel name** (top left) for the next background. The choice is saved.
- **LED** (dimmed): green = in the channel, yellow = Wi-Fi but no IRC, red = no Wi-Fi.

### Choosing your character

Characters: anna, armando, bolo, buck, connor, cro, dan, denise, glenda, hugh, jordan,
kevin, kirby, kwensa, lance, lynnea, margaret, maynard, mike, pedagog, rainbow, rebecca,
sage, scotty, susan, tiki, tongtyed, tux, veronica, waf, xeno.

- In the channel, Comic Chat style: `# Appears as TUX.`
- In a query to the board: `avatar tux` (or `appears as tux`). It replies with a
  confirmation; any other query gets instructions and the list above. Queries are never
  drawn. Replies are rate limited (help once per nick per 10 minutes, at most one reply
  per 2 seconds) and never go to services, so bots can't get into a loop with it.

Lines from real Comic Chat clients (`(#G1E2M3) text`) lose their prefix; their mode
(say, think, whisper) is used.

### Serial commands (115200 baud)

Local test commands; nothing is sent to IRC.

| Command | Does |
|---|---|
| `demo`, `demo12` | Add one / twelve lines of a fake conversation |
| `say <nick> <text>` | A line as if `<nick>` said it in the channel |
| `notice <nick> <text>` | A channel notice (drawn as a box) |
| `title` | A title panel |
| `look <nick> <character>` | Like `# Appears as` |
| `bg [name\|number]` | Set the background (no argument: next one; unknown name: list them) |
| `hyph <words>` | Show hyphenation points |
| `back`, `fwd`, `view`, `kb` | Navigate, keyboard |
| `pshotN` | Dump panel N (0 = newest) as RGB565 |
| `bench`, `heap` | Render time, free memory |
| `led <0\|1\|2> <r> <g> <b>` | Tune the LED levels (red / yellow / green state) |
| `ledtest` | Each LED colour fully on in turn, named on the screen |

## How it is built

```
src/main.cpp        setup, Wi-Fi, touch, view, serial commands, LED
src/irc.cpp         IRC client (TLS, reconnects, NAMES, "# Appears as", query replies)
src/comic.cpp       text → panels: emotion rules, word wrap + hyphenation, panel breaks
src/render.cpp      camera layout, balloon shapes and placement, title panel
src/art.cpp         character compositing (bilinear scaling), background cache
src/font.cpp        anti-aliased bitmap font renderer
src/hyph.cpp        Liang hyphenation
src/*_data.cpp      generated data (art, font, hyphenation patterns)
tools/              the generators (Python 3 + Pillow)
```

**Flash**: the 4 MB flash has one 3.6 MB app partition (no OTA), a 276 KB partition
that caches the decoded background (`partitions_noota.csv`) and a core dump partition.
The firmware uses about 94%. `tools/import_art.py --height 200` saves ~600 KB.

### Regenerating the art

The art comes from Microsoft's repository. To rebuild it, e.g. after changing the tools:

```sh
git clone https://github.com/microsoft/comic-chat
scripts/convert_comicchat_art.sh comic-chat
```

This runs `tools/avb2png.py` (a reader for Comic Chat's `.avb`/`.bgb` files, ported
from Microsoft's `avbfile.cpp`) and `tools/import_art.py`, which shrinks everything to
270 px, quantises each character to its own 62-colour palette, run-length encodes it and
writes `src/art_data.cpp`. Where Art Pack 1 and the original set share a name (bolo,
cro, denise, lynnea), the original wins.

Other Comic Chat characters in `.avb` format (for instance from
[Mermaid Elizabeth's collection](https://mermeliz.com/)) work the same way:
`python3 tools/avb2png.py file.avb && python3 tools/import_art.py`.

### Your own characters

Plain PNGs work too: one picture per pose, with a transparent background and the
character facing **right**.

```
art/characters/<name>/neutral.png      required
art/characters/<name>/<emotion>.png    happy laugh sad angry surprised wink bored
art/characters/<name>/<gesture>.png    wave self point shrug armsup
art/characters/<name>/_icon.png        icon for the title panel
art/characters/<name>/meta.txt         "<pose> <face-x> <bottom-of-head-y>" per pose
art/characters/<name>/flip             empty file: the character faces left
art/backgrounds/<name>.png             cropped to 312×448, bottom kept
art/background.txt                     default background
art/self.txt                           the character for the board's own nick
```

Then `python3 tools/import_art.py` (`--key-white` makes near-white transparent for
images without alpha; `--clear` goes back to the simple built-in drawings).

### Font and hyphenation

```sh
python3 tools/make_font.py     # fonts/ComicRelief-*.ttf → src/font_data.cpp
python3 tools/make_hyph.py hyph/hyph-nl.pat.txt hyph/hyph-nl.hyp.txt \
                           hyph/hyph-en-us.pat.txt hyph/hyph-en-us.hyp.txt
```

Hyphenation only happens when a word doesn't fit on a line, or when a balloon has to
get narrower to fit the panel (then at most one hyphen per balloon, and at least three
letters on each side). The language is guessed per message from common words.

## Differences from Comic Chat

- **Name tags** under the characters: with 31 characters and hundreds of people in a
  channel, the strip is unreadable without them.
- **Shouting** is drawn as a bold balloon; version 2.5 had no shout balloon.
- At most **3 characters** per panel instead of 5, and the panels are portrait instead of
  square, to fit the 320×240 screen with two panels side by side.
- A few **extra, weaker emotion rules** (`grr` angry, `:o` surprised, `meh` bored,
  `\o/` arms up), because Comic Chat could only show those through its emotion wheel.
  Turn them off with `-DEXTRA_EMOTION_RULES=0` in `platformio.ini`.
- The "sentence start" rules (`Hi…`, `I…`) only look at the start of a message. That's
  how Comic Chat behaved too, though it meant to check every sentence.

## Adapting to the 2.8" CYD (ESP32-2432S028R)

Untested, but these are the usual differences: the backlight is on GPIO 21, the touch
controller has its own SPI bus (VSPI: CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36), the panel is
usually not IPS (no `TFT_INVERSION_ON`), and the LED is R 4 / G 16 / B 17. Change
`platformio.ini` and the touch code in `src/main.cpp` accordingly.

## Credits

- **Microsoft Comic Chat** (Microsoft Corporation, 1996–1998), art by **Jim Woodring**,
  source at <https://github.com/microsoft/comic-chat> (MIT).
- **Comic Relief** font by the Comic Relief Project Authors (SIL OFL 1.1).
- Hyphenation patterns by **Piet Tutelaers** (Dutch) and **Frank Liang / Gerard D.C. Kuiken**
  (English), via [tex-hyphen](https://github.com/hyphenation/tex-hyphen).
- [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) and
  [TJpg_Decoder](https://github.com/Bodmer/TJpg_Decoder) by Bodmer.

## Licence

MIT, see [`LICENSE`](LICENSE). The included art, font and hyphenation patterns are under
their own licences; see [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).

This is an independent fan project. "Microsoft" and "Comic Chat" are trademarks of
Microsoft Corporation; this project is not affiliated with or endorsed by Microsoft.
