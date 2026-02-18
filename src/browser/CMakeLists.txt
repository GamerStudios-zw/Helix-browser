cmake_minimum_required(VERSION 3.16)

add_executable(helix_browser
  app/main.cpp
)

target_link_libraries(helix_browser
  PRIVATE
    network_client
    html_parsing
)