# Scope

MRCD — Minimal Reader Companion Device. Firmware for small e-ink readers:
Seeed reTerminal Sticky (primary), Xteink X3, X4, X4 Pro, X4 Classic and EEGO A4.

## Goal

A minimal reading companion that **reduces the need to pick up your phone**.
A feature belongs if it answers something a reader would otherwise reach for
a phone to do: look up a word, check the time or date, see reading progress,
choose the next book, get books onto the device.

## In scope

- Reading: EPUB/TXT/XTC rendering, typography, fonts, navigation, bookmarks.
- Learning: dictionary with history, highlights/clippings, notes, review tools,
  reading stats.
- Everyday glanceables: clock, calendar, lock-screen time.
- Getting books on and notes off: file transfer, OPDS, Calibre, sync.

## Rules

- Calm by design: no feeds, notifications or attention-seeking features.
- Must run on the X3/X4 (ESP32-C3, no PSRAM), or be gated so it costs nothing
  there. Bigger features may be limited to the PSRAM boards.
- Prefer offline features; network features stay optional.
- Minimal means one clear way to do each thing, in the Light design.
