#pragma once

#include <cstddef>
#include <cstring>

// Four-function pocket calculator: immediate execution (2 + 3 × 4 = 20), one
// pending operation, fixed buffers. Pure logic, no device dependencies.
class Calculator {
 public:
  // clang-format off
  enum class Key { Digit0, Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9,
                   Point, Add, Subtract, Multiply, Divide, Equals, Clear, Negate, Percent };
  // clang-format on

  void press(Key key);

  // Number being entered, or the last result. "Error" after division by zero or overflow.
  const char* display() const { return error ? "Error" : entry; }
  // The sum so far: "12 +" while the second number is entered, "12 + 3" after =.
  const char* pendingLine() const { return pending; }
  // Clear acts as CE (clears just the number being typed) while one is being typed.
  bool clearsEntry() const { return !error && !newEntry && strcmp(entry, "0") != 0; }

  static constexpr size_t kMaxDigits = 12;

 private:
  enum class Op { None, Add, Subtract, Multiply, Divide };

  void reset();
  void inputDigit(char c);
  void inputPoint();
  void applyOp(Op next);
  void equals();
  bool compute();  // accumulator <op> entry -> entry; false on error
  double entryValue() const;
  void setEntry(double value);
  void updatePending();
  void formatNumber(char* out, size_t size, double value) const;

  char entry[24] = "0";
  char pending[64] = "";  // two numbers and an operator
  double accumulator = 0;
  Op op = Op::None;
  bool newEntry = true;     // the next digit starts a new number
  bool hasOperand = false;  // the pending operator has its right-hand number
  bool error = false;
};
