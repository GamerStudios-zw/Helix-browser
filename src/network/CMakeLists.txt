cmake_minimum_required(VERSION 3.10)
project(networking_layer)

add_library(network_client
  impl/http_client.cpp
  impl/libcurl_wrapper.cpp
)

target_include_directories(network_client PUBLIC include)
find_package(CURL REQUIRED)
target_link_libraries(network_client PUBLIC CURL::libcurl)
set_target_properties(network_client PROPERTIES CXX_STANDARD 17)
