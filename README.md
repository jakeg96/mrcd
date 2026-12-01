# MRCD — Minimal Reader Companion Device

MRCD is firmware for small portable e-ink readers based on crosspoint. The goal is to
make a minimal firmware that prioritises reading and removing the need for your phone by providing tools that **replace the useful functions of your
smartphone**. It is stripped back and focuses on providing functionality to remove any need for your smartphone and encourage reading, such as a searchable dictionary, view only calendar, calculator, glancable time.

This is a personal project that suits my needs. I am, however, open to suggestions that build on this same philosophy.

MRCD is a personal fork of [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
(see [Attribution](#attribution)).

## Why

Our phones do a lot of useful things however they are designed to pull you in. Each notification, time-check, dictionary lookup, quick calculation can lead to hours lost. MRCD aims to be a companion to your tasks and provide functionality that allows you to leave your phone behind more often without losing the tools you need. 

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
  average session, pages turned). Swipe across for your last six books.
- **Calendar**: a simple month view with today marked.
- **Lock-screen clock**: tap the power button while asleep to see the time and
  date over the sleep screen; press again to wake.
- **Library and Files**: a cover-free library sorted by recent, title or author,
  and a file browser with sizes and item counts.
- **Getting books on**: web file transfer at `http://mrcd.local/`, Calibre
  wireless transfer, OPDS catalogs and USB drive mode on supported boards.
- **MRCD theme**: a minimal interface with large text and no clutter.

## Devices

| Device | Build environment |
| --- | --- |
| Seeed reTerminal Sticky | `sticky` |
| Xteink X3 / X4 | `default` (or `slim`) |
| Xteink X4 Pro | `x4pro` |
| Xteink X4 Classic | `x4c` |
| EEGO Reader A4 | `eego_a4` |

The Sticky is the primary target. The X3/X4 (ESP32-C3, about 380 KB RAM) sets
the memory limit every feature has to fit in.

## Installing

Firmware is built by GitHub Actions on request (**Actions → CI (build) → Run
workflow**, then pick the board); download `firmware-<device>.bin` from the run's artifacts. Published
releases attach `mrcd-<version>-<device>.bin`, which **Settings → Check for
updates** installs over Wi-Fi.

To build locally with [PlatformIO](https://platformio.org/):

```bash
git submodule update --init --recursive
pio run -e sticky -t upload
```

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
