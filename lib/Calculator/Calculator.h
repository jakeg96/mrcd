#pragma once

#include <cstddef>

// Four-function pocket calculator: immediate execution (2 + 3 × 4 = 20), one
// pending operation, fixed buffers. Pure logic, no device dependencies.
class Calculator {
 public:
  // clang-format off
  enum class Key { Digit0, Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9,
                   Point, Add, Subtract, Multiply, Divide, Equals, Clear, Delete, Negate, Percent };
  // clang-format on

  void press(Key key);

  // Number being entered, or the last result. "Error" after division by zero or overflow.
  const char* display() const { return error ? "Error" : entry; }
  // The pending left operand and operator ("12 +"), empty when none.
  const char* pendingLine() const { return pending; }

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

  char entry[24] = "0";
  char pending[40] = "";
  double accumulator = 0;
  Op op = Op::None;
  bool newEntry = true;  // the next digit starts a new number
  bool error = false;
};
