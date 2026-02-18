cmake_minimum_required(VERSION 3.16)

add_library(html_parsing
  impl/html_utils.cpp
)

target_include_directories(html_parsing
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)