add_executable(CalculatorTest
  CalculatorTest.cpp
  ${REPO_ROOT}/lib/Calculator/Calculator.cpp
)

target_include_directories(CalculatorTest PRIVATE ${REPO_ROOT}/lib/Calculator)

target_link_libraries(CalculatorTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(CalculatorTest)
