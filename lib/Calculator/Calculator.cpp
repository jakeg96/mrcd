#include "Calculator.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
// Results beyond this magnitude, or that need an exponent wider than the display, read as Error.
constexpr double kMaxMagnitude = 1e100;

const char* opSymbol(const int op) {
  static constexpr const char* SYMBOLS[] = {"", "+", "\xE2\x88\x92", "\xC3\x97", "\xC3\xB7"};  // + − × ÷
  return SYMBOLS[op];
}

size_t digitCount(const char* s) {
  size_t n = 0;
  for (; *s; ++s) n += (*s >= '0' && *s <= '9');
  return n;
}
}  // namespace

void Calculator::reset() {
  strcpy(entry, "0");
  pending[0] = '\0';
  hasOperand = false;
  accumulator = 0;
  op = Op::None;
  newEntry = true;
  error = false;
}

double Calculator::entryValue() const { return strtod(entry, nullptr); }

void Calculator::formatNumber(char* out, const size_t size, double value) const {
  if (value == 0) value = 0;  // no "-0"
  // Twelve significant digits fit the display; %g switches to an exponent for very large or small values.
  snprintf(out, size, "%.*g", static_cast<int>(kMaxDigits), value);
}

void Calculator::setEntry(const double value) { formatNumber(entry, sizeof(entry), value); }

void Calculator::updatePending() {
  if (op == Op::None) {
    pending[0] = '\0';
    return;
  }
  char left[sizeof(entry)];
  formatNumber(left, sizeof(left), accumulator);
  snprintf(pending, sizeof(pending), "%s %s", left, opSymbol(static_cast<int>(op)));
}

bool Calculator::compute() {
  const double right = entryValue();
  double result = 0;
  switch (op) {
    case Op::Add:
      result = accumulator + right;
      break;
    case Op::Subtract:
      result = accumulator - right;
      break;
    case Op::Multiply:
      result = accumulator * right;
      break;
    case Op::Divide:
      if (right == 0) return false;
      result = accumulator / right;
      break;
    case Op::None:
      result = right;
      break;
  }
  if (!std::isfinite(result) || std::fabs(result) > kMaxMagnitude) return false;
  setEntry(result);
  return true;
}

void Calculator::inputDigit(const char c) {
  if (newEntry) {
    strcpy(entry, "0");
    newEntry = false;
  }
  if (digitCount(entry) >= kMaxDigits) return;
  if (strcmp(entry, "0") == 0) {
    entry[0] = c;
    return;
  }
  if (strcmp(entry, "-0") == 0) {
    entry[1] = c;
    return;
  }
  const size_t len = strlen(entry);
  entry[len] = c;
  entry[len + 1] = '\0';
}

void Calculator::inputPoint() {
  if (newEntry) {
    strcpy(entry, "0");
    newEntry = false;
  }
  if (strchr(entry, '.') || digitCount(entry) >= kMaxDigits) return;
  strcat(entry, ".");
}

void Calculator::applyOp(const Op next) {
  // A second operator before a new number only replaces the first.
  if (op != Op::None && !hasOperand) {
    op = next;
    updatePending();
    return;
  }
  if (op != Op::None) {
    if (!compute()) {
      error = true;
      return;
    }
  }
  accumulator = entryValue();
  op = next;
  strcpy(entry, "0");
  newEntry = true;
  hasOperand = false;
  updatePending();
}

void Calculator::equals() {
  if (op == Op::None) {
    newEntry = true;
    return;
  }
  char left[sizeof(entry)];
  char right[sizeof(entry)];
  formatNumber(left, sizeof(left), accumulator);
  formatNumber(right, sizeof(right), entryValue());
  const Op done = op;
  if (!compute()) {
    error = true;
    return;
  }
  op = Op::None;
  newEntry = true;
  snprintf(pending, sizeof(pending), "%s %s %s", left, opSymbol(static_cast<int>(done)), right);
}

void Calculator::press(const Key key) {
  if (key <= Key::Point || key == Key::Negate || key == Key::Percent) hasOperand = true;
  if (error && key != Key::Clear) {
    // Any key after an error starts over; a digit or point also begins the new number.
    reset();
    if (key > Key::Point) return;
  }
  switch (key) {
    case Key::Point:
      inputPoint();
      break;
    case Key::Add:
      applyOp(Op::Add);
      break;
    case Key::Subtract:
      applyOp(Op::Subtract);
      break;
    case Key::Multiply:
      applyOp(Op::Multiply);
      break;
    case Key::Divide:
      applyOp(Op::Divide);
      break;
    case Key::Equals:
      equals();
      break;
    case Key::Clear:
      if (clearsEntry()) {
        strcpy(entry, "0");  // CE: keep the pending sum
      } else {
        reset();
      }
      break;
    case Key::Negate:
      if (newEntry && op != Op::None) {
        // Right after an operator: start a negative number.
        strcpy(entry, "-0");
        newEntry = false;
        break;
      }
      if (strcmp(entry, "0") == 0) break;
      if (entry[0] == '-') {
        memmove(entry, entry + 1, strlen(entry));
      } else {
        memmove(entry + 1, entry, strlen(entry) + 1);
        entry[0] = '-';
      }
      break;
    case Key::Percent: {
      // 200 + 10% = 220: with + or − pending, percent is of the left operand.
      const double v = entryValue();
      const bool ofLeft = op == Op::Add || op == Op::Subtract;
      setEntry(ofLeft ? accumulator * v / 100 : v / 100);
      newEntry = true;
      break;
    }
    default:
      inputDigit(static_cast<char>('0' + static_cast<int>(key)));
      break;
  }
}
