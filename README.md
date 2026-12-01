# MRCD — Minimal Reader Companion Device

MRCD is firmware for small portable e-ink readers, a personal fork of
[CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
(see [Attribution](#attribution)). It is a minimal firmware that prioritises
reading and removes the need for your phone by providing tools that **replace the
useful functions of your smartphone**. It is stripped back to what encourages
reading and lets the phone stay away: a searchable dictionary, a view-only
calendar, a calculator and glanceable time.

This is a personal project that suits my needs. I am, however, open to suggestions
that build on the same philosophy.

## Why

Our phones do a lot of useful things, but they are designed to pull you in. Each
notification, time check, dictionary lookup or quick calculation can lead to hours
lost. MRCD aims to be a companion to your tasks, providing the functions that let
you leave your phone behind more often without losing the tools you need.

## Features

- **Reading**: EPUB, TXT and XTC books with hyphenation, kerning, footnotes,
  bookmarks, chapter navigation, highlights (clippings) and KOReader progress sync.
- **Dictionary**: MRCD's own offline English dictionary (Wiktionary), one tap
  to download over Wi-Fi, styled for Wiktionary entries (headword,
  pronunciation, numbered senses with examples). Any StarDict dictionary works too. Tap a word in a
  definition to look it up, and see every lookup in **History**, from books and
  from search. See [docs/dictionary.md](docs/dictionary.md).
- **Home**: a calm three-page home: the book you're reading, a text menu, and
  reading stats (day streak, time this week, books finished this year,
  average session, pages turned), with a note on whether today's reading is
  done. Swipe across for your last six books.
- **Calendar**: a simple month view with today marked.
- **Calculator**: a four-function pocket calculator with percent, sign change
  and clear entry.
- **Lock-screen clock**: tap the power button while asleep to see the time and
  date over the sleep screen; press again to wake.
- **Library and Files**: a cover-free library sorted by title or author,
  and a file browser with sizes and item counts.
- **Getting books on**: web file transfer at `http://mrcd.local/`, Calibre
  wireless transfer, OPDS catalogs and USB drive mode on supported boards.
- **MRCD theme**: a minimal interface with large text and no clutter.

### Apps, not menus

Everything on the Home menu (Library, Files, Dictionary, Calendar, Calculator,
Transfer, Settings) is treated as an app. An app's first screen has no back
chevron in its header: swipe in from the left edge, or press Back, to return
Home. Screens deeper inside an app (a subfolder, a settings page) keep their
chevron.

## Devices

| Device | Build environment |
| --- | --- |
| Seeed reTerminal Sticky | `sticky` |
| Xteink X4 Pro | `x4pro` |
| EEGO Reader A4 | `eego_a4` |
| M5Stack Paper Mono | `papermono` |
| Metalio E-Ink 4 | `metalio_eink4` |
| Onyx BOOX Picco / Tiles | `picco` |

**MRCD supports touchscreen devices only.** The Sticky is the primary target.
Devices without touch (the Xteink X3, X4 and X4 Classic) are no longer built or
supported; CrossPoint Reader still supports them. Every supported device is an
ESP32-S3. Devices other than the Sticky are built from CrossPoint's board support and have not
been tested with MRCD.

## Installing

Firmware is built by GitHub Actions on request (**Actions → CI (build) → Run
workflow**, then pick the board); download `firmware-<device>` from the run's artifacts
(a zip holding `firmware.bin`). Published
releases attach `mrcd-<version>-<device>.bin`, which **Settings → Check for
updates** installs over Wi-Fi.

To build locally with [PlatformIO](https://platformio.org/):

```bash
git submodule update --init --recursive
pio run -e sticky -t upload
```

On the Onyx BOOX Picco, `pio run -e picco -t upload` writes only the app into
the stock `app` slot, so Onyx's bootloader and recovery partition stay intact.

## Documentation

- [User guide](USER_GUIDE.md)
- [Dictionary setup](docs/dictionary.md)
- [Project scope](SCOPE.md) and [roadmap](ROADMAP.md)
- Developer documentation in [docs/](docs/) (inherited from CrossPoint; names
  in code such as `CrossPointSettings` are kept for compatibility)

## Attribution

MRCD is built on the work of others:

- **[CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)**
  by the CrossPoint Reader organization and its contributors, which provides
  the reader engine, device support and most of the firmware. Licensed under
  the MIT License.
- **[FreeInk SDK](https://freeink.org)**, the board profiles, drivers and UI
  components MRCD runs on.
- **[Wiktionary](https://en.wiktionary.org)** contributors, for the English
  dictionary (CC BY-SA 4.0), via
  [xxyzz/wiktionary_stardict](https://github.com/xxyzz/wiktionary_stardict).
- **[Lucide](https://lucide.dev)** icons and **Noto Sans** fonts, plus the
  third-party libraries listed in [licenses/](licenses/).

Changes for MRCD are by [jakegreen.dev](https://jakegreen.dev). MRCD is not
affiliated with or endorsed by the CrossPoint Reader project. Features such as
CrossPoint Sync and the CrossPoint Calibre plugin keep their names because they
are CrossPoint services.

## License

MIT, as [LICENSE](LICENSE). The original CrossPoint Reader copyright notice is
retained. Third-party components keep their own licenses, listed in
[licenses/](licenses/).
