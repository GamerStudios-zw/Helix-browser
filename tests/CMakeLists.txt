cmake_minimum_required(VERSION 3.16)

add_executable(parser_tests
  parser_tests/html_utils_tests.cpp
)

target_link_libraries(parser_tests
  PRIVATE
    html_parsing
)

add_test(NAME parser_tests COMMAND parser_tests)