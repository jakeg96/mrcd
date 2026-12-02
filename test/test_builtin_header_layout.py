from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
def source(relative):
    return (root / relative).read_text(encoding="utf-8")

base = source("src/components/themes/BaseTheme.cpp")
metrics = source("src/components/themes/BaseTheme.h")
mrcd_metrics = source("src/components/themes/MrcdTheme.h")

# The system header's clock/battery location is independent of built-in theme metrics.
for text in ("HEADER_STATUS_TOP = 20", "HEADER_STATUS_HEIGHT = 24",
             "HEADER_STATUS_EDGE_INSET = 32", "HEADER_TITLE_GAP = 12", "HEADER_TITLE_ROW = 44",
             "HEADER_BAND_SIDE_INSET = 18"):
    assert text in metrics, text
assert "status.batteryLeft = false;" in base
assert "status.clockCentered = false;" in base
assert "status.stripHeight = strip;" in base
assert "const int16_t strip = HEADER_STATUS_HEIGHT;" in base
assert "if (halClock.isAvailable() &&" in base
assert "metrics.headerShowsClock &&" not in base
assert "status.clockCentered = metrics.headerClockCentered" not in base
# The band top moves to the shared status slot; bezel clearance stays in
# the board's headerOffsetY, so the viewable inset must not enter the shift.
shift_helper = base.split("int headerBandTopShift(", 1)[1].split("}  // namespace", 1)[0]
assert re.search(
    r"return\s+BaseTheme::HEADER_STATUS_TOP\s*-\s*"
    r"UITheme::getInstance\(\)\.getMetrics\(\)\.topPadding\s*;",
    shift_helper,
)
assert "getOrientedViewableTRBL" not in shift_helper
assert "static_cast<int16_t>(rect.height - offset)" in base
assert "headerClockCentered = false" in mrcd_metrics

# Design handoff geometry: a 24px status row at y=20, a 12px gap, then a 44px
# title row. Title and buttons centre on that row on every board offset.
assert "props.actionOffsetY = static_cast<int16_t>(headerButtonOffset(renderer));" in base
assert "return HEADER_TITLE_ROW_CENTER - HEADER_BUTTON_SIZE / 2 - 4 + opticalDrop;" in base
assert ("const int bandHeight = metrics.headerHeight - BoardConfig::ACTIVE.headerOffsetY - "
        "headerBandTopShift();") in base
assert "props.titleOffsetY = static_cast<int16_t>(HEADER_TITLE_ROW_CENTER - bandHeight / 2);" in base
assert ".headerHeight = 90," in mrcd_metrics
status_top, status_h, gap, row, btn = 20, 24, 12, 44, 48
row_center = status_h + gap + row // 2
top_padding, header_h = 10, 90
for board_offset in (0, 3, 6):
    shift = status_top - top_padding
    band_y = top_padding + board_offset + shift
    band_h = header_h - board_offset - shift
    # Title: centred on the band, then moved by titleOffsetY (integer maths as in C++).
    title_center2 = 2 * band_y + band_h + 2 * (row_center - band_h // 2)
    assert abs(title_center2 - 2 * (band_y + row_center)) <= 1, board_offset
    # Buttons: band top + 4 + actionOffsetY (before the optical drop).
    button_center = band_y + 4 + (row_center - btn // 2 - 4) + btn // 2
    assert button_center == band_y + row_center
    # The band ends where content starts: 100px on an unshifted board.
    assert band_y + band_h == top_padding + header_h + 0
assert top_padding + header_h == status_top + status_h + gap + row

assert "props.sidePadding = props.status.edgeInset;" in base
assert "props.titleText.align == fui::TextAlign::Left" in base

# Only a titled, left-aligned compact Home header with a visible clock gets
# optical balancing. The clock, band, cover and menu remain untouched.
assert "title && props.status.clockText && rect.height < UITheme::getInstance().getMetrics().headerHeight" in base
assert "ui.target.inkBounds(props.status.battery.text.font, props.status.clockText" in base
assert "ui.target.inkBounds(props.titleText.font, title, props.titleText)" in base
assert "constexpr int clockTitleGap = 12;" in base
assert "const int targetTop = std::min(clockTop + clockInk.height + clockTitleGap," in base
assert "band.bottom() - titleInk.height - 6);" in base
assert "props.titleOffsetY = static_cast<int16_t>(std::max(0, targetTop - titleTop));" in base

# The ink-based target gives the title 12px clearance from the clock
# whenever the compact band's cover-clearance bound does not intervene.
for band_y, band_h, clock_h, title_h, title_line_h, title_ink_y in (
        (16, 64, 12, 18, 24, 3), (10, 70, 12, 18, 24, 3), (18, 62, 11, 20, 27, 4)):
    clock_top = band_y + (20 - clock_h) // 2
    title_top = band_y + (band_h - title_line_h) // 2 + title_ink_y
    target = min(clock_top + clock_h + 12, band_y + band_h - title_h - 6)
    offset = max(0, target - title_top)
    assert title_top + offset == target
    assert target + title_h + 6 <= band_y + band_h
    if target == clock_top + clock_h + 12:
        assert target - (clock_top + clock_h) == 12

# Verify the production geometry keeps the bottom edge fixed, including for
# short Home bands and when a board's headerOffsetY shifts the top edge.
band = base.split("freeink::ui::Rect BaseTheme::headerBand(", 1)[1].split(
    "void BaseTheme::drawHeader(", 1)[0]
assert "const int16_t shift = static_cast<int16_t>(headerBandTopShift());" in band
assert "const int16_t offset = static_cast<int16_t>(BoardConfig::ACTIVE.headerOffsetY + shift);" in band
assert re.search(r"rect\.y\s*\+\s*offset", band)
assert re.search(r"rect\.height\s*-\s*offset", band)
for band_y, band_height in ((5, 84), (10, 84), (13, 84), (0, 62),
                             (0, 76), (13, 24), (5, 51)):
    for board_offset in (0, 3, 6):
        shift = 20 - band_y
        offset = board_offset + shift
        # Match headerBand's Rect{rect.x + left, rect.y + offset,
        #                         rect.width - left - right, rect.height - offset}.
        rect_y, rect_height = band_y, band_height
        band_y_actual = rect_y + offset
        band_height_actual = rect_height - offset
        assert band_height_actual > 0
        assert band_y_actual + band_height_actual == rect_y + rect_height
print("Built-in theme header normalization: PASS")
