cmake_minimum_required(VERSION 3.16)

add_library(network_client
  impl/http_client.cpp
  impl/libcurl_wrapper.cpp
)

target_include_directories(network_client
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

find_package(CURL REQUIRED)
find_package(Threads REQUIRED)

target_link_libraries(network_client
  PUBLIC
    CURL::libcurl
    Threads::Threads
)