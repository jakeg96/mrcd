#include <gtest/gtest.h>

#include "Calculator.h"

namespace {
using Key = Calculator::Key;

// Presses keys written as "12+3=": digits, . + - * / = C (clear) D (delete) N (negate) %.
void type(Calculator& calc, const char* keys) {
  for (; *keys; ++keys) {
    const char c = *keys;
    if (c >= '0' && c <= '9') {
      calc.press(static_cast<Key>(c - '0'));
      continue;
    }
    switch (c) {
      case '.':
        calc.press(Key::Point);
        break;
      case '+':
        calc.press(Key::Add);
        break;
      case '-':
        calc.press(Key::Subtract);
        break;
      case '*':
        calc.press(Key::Multiply);
        break;
      case '/':
        calc.press(Key::Divide);
        break;
      case '=':
        calc.press(Key::Equals);
        break;
      case 'C':
        calc.press(Key::Clear);
        break;
      case 'D':
        calc.press(Key::Delete);
        break;
      case 'N':
        calc.press(Key::Negate);
        break;
      case '%':
        calc.press(Key::Percent);
        break;
      default:
        FAIL() << "unknown key " << c;
    }
  }
}

std::string run(const char* keys) {
  Calculator calc;
  type(calc, keys);
  return calc.display();
}
}  // namespace

TEST(Calculator, StartsAtZero) { EXPECT_EQ(run(""), "0"); }

TEST(Calculator, Arithmetic) {
  EXPECT_EQ(run("12+30="), "42");
  EXPECT_EQ(run("5-8="), "-3");
  EXPECT_EQ(run("6*7="), "42");
  EXPECT_EQ(run("1/4="), "0.25");
  EXPECT_EQ(run("0.1+0.2="), "0.3");
}

TEST(Calculator, ImmediateExecution) { EXPECT_EQ(run("2+3*4="), "20"); }

TEST(Calculator, SecondOperatorReplacesFirst) { EXPECT_EQ(run("9+-4="), "5"); }

TEST(Calculator, ResultStartsNextCalculation) {
  EXPECT_EQ(run("2+3=*10="), "50");
  EXPECT_EQ(run("2+3=7"), "7");
}

TEST(Calculator, PendingLine) {
  Calculator calc;
  type(calc, "12+");
  EXPECT_STREQ(calc.pendingLine(), "12 +");
  EXPECT_STREQ(calc.display(), "12");
  type(calc, "3=");
  EXPECT_STREQ(calc.pendingLine(), "");
}

TEST(Calculator, DivideByZeroIsErrorUntilNextKey) {
  Calculator calc;
  type(calc, "5/0=");
  EXPECT_STREQ(calc.display(), "Error");
  type(calc, "7");
  EXPECT_STREQ(calc.display(), "7");
  type(calc, "/0=+");
  EXPECT_STREQ(calc.display(), "0");
}

TEST(Calculator, DecimalPoint) {
  EXPECT_EQ(run(".5"), "0.5");
  EXPECT_EQ(run("1..2"), "1.2");
}

TEST(Calculator, DeleteAndClear) {
  EXPECT_EQ(run("123D"), "12");
  EXPECT_EQ(run("7D"), "0");
  EXPECT_EQ(run("2+3=D"), "5");
  EXPECT_EQ(run("12+3C"), "0");
}

TEST(Calculator, Negate) {
  EXPECT_EQ(run("5N"), "-5");
  EXPECT_EQ(run("5NN"), "5");
  EXPECT_EQ(run("0N"), "0");
  EXPECT_EQ(run("10-N3="), "13");
}

TEST(Calculator, Percent) {
  EXPECT_EQ(run("50%"), "0.5");
  EXPECT_EQ(run("200+10%="), "220");
  EXPECT_EQ(run("200*10%="), "20");
}

TEST(Calculator, DigitLimit) { EXPECT_EQ(run("1234567890123"), "123456789012"); }

TEST(Calculator, LargeResultsUseExponent) { EXPECT_EQ(run("999999999999*999999999999="), "9.99999999998e+23"); }
