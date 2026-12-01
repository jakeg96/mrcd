# MRCD agent guide

MRCD (Minimal Reader Companion Device) is a personal fork of CrossPoint Reader:
e-reader firmware for ESP32 e-ink devices. Goal: a minimal firmware that
prioritises reading and replaces the useful functions of a smartphone
(dictionary, calendar, calculator, clock) so the phone can stay away. See
`SCOPE.md`.
The Seeed reTerminal Sticky is the primary device.

## Targets

| Env | Device | MCU / memory |
| --- | --- | --- |
| `x4pro` | Xteink X4 Pro | ESP32-S3, 8 MB PSRAM |
| `eego_a4` | EEGO Reader A4 | ESP32-S3, 8 MB PSRAM |
| `sticky` | Seeed reTerminal Sticky | ESP32-S3, 8 MB PSRAM |
| `papermono` | M5Stack Paper Mono | ESP32-S3 |
| `metalio_eink4` | Metalio E-Ink 4 | ESP32-S3, 8 MB PSRAM |
| `picco` | Onyx BOOX Picco / Tiles | ESP32-S3, 8 MB PSRAM (stock partitions) |

MRCD supports touchscreen devices only; boards without touch (X3, X4, X4
Classic) were dropped. Every target is an ESP32-S3, but RAM is still finite: avoid large or long-lived heap allocations and prefer streaming from
the SD card over loading whole files. Design for touch first; physical buttons
remain as a convenience.

Screens opened from the Home menu are apps: their first screen has no back
chevron (Back and the left-edge swipe return Home). Deeper screens keep it.

Hardware drivers and board profiles live in the `freeink-sdk/` submodule
(`git submodule update --init` if it is empty). Keep device-specific code
behind the HAL/SDK, not in reader code.

## Commands

- Build: `pio run -e <env>` (`pio run` builds `sticky`).
- Host tests: `pio run -t unit-tests`, or CMake/CTest in `test/`.
- Format: `./bin/clang-format-fix -g` (do not run raw `clang-format`).
- Translations: edit `lib/I18n/translations/*.yaml`, then
  `python3 scripts/gen_i18n.py lib/I18n/translations lib/I18n/`.
- Web UI: edit `src/network/html/`; the `*.generated.h` files are built automatically.
- CI (`.github/workflows/ci.yml`) is manual-only; it builds one board (Sticky by
  default, chosen when run). Run it
  only when the owner asks for a build.

## How to work

- Keep it simple. Reuse existing activities, list/UI components and stores
  before adding new ones.
- Verification is proportionate: build the affected env(s) and run the
  relevant host tests. No multi-agent reviews unless asked.
- Hardware testing is done by the owner.
- Internal names (`CrossPointSettings`, `/.crosspoint/` on the SD card) stay as
  they are; user-facing text says MRCD. CrossPoint Sync and the CrossPoint
  Calibre plugin keep their names (they are CrossPoint services).
- Commit only when asked; push only when asked.
- If a cache/file format changes, bump its version (see
  `.agents/rules/generated-files-cache.md`).

## Reference (read only when relevant)

- `.agents/rules/hardware-resources.md`: memory and flash limits
- `.agents/rules/coding-standards.md`: naming, comments, pitfalls
- `.agents/rules/ui-activities.md`: activities, input, lists, workers, fonts
- `.agents/rules/architecture-hal.md`: HAL, build flags, services
- `.agents/rules/generated-files-cache.md`: generated files, cache versioning
