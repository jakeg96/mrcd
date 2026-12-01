# Scope

MRCD — Minimal Reader Companion Device. Firmware for small e-ink readers:
Seeed reTerminal Sticky (primary), Xteink X4 Pro, EEGO A4, M5Stack Paper Mono,
Metalio E-Ink 4 and Onyx BOOX Picco: touchscreen devices only.

## Goal

A minimal firmware that prioritises reading and **replaces the useful functions
of your smartphone**, so you can leave it behind more often. Phones are designed
to pull you in; each time check, lookup or quick calculation is a way in.

A feature belongs if it encourages reading or replaces something you would
otherwise reach for a phone to do: look up a word, check the time or date, do a
quick calculation, see reading progress, choose the next book, get books onto
the device.

## In scope

- Reading: EPUB/TXT/XTC rendering, typography, fonts, navigation, bookmarks.
- Learning: dictionary with history, highlights/clippings, notes, review tools,
  reading stats.
- Everyday tools: clock, calendar, lock-screen time, calculator.
- Getting books on and notes off: file transfer, OPDS, Calibre, sync.

## Rules

- Calm by design: no feeds, notifications or attention-seeking features.
- Touchscreen devices only. Design for touch first; buttons are a convenience.
- Home menu entries are apps: no back chevron on an app's first screen.
- Prefer offline features; network features stay optional.
- Minimal means one clear way to do each thing, in the MRCD theme.
