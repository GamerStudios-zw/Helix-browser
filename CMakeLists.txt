cmake_minimum_required(VERSION 3.16)
project(HelixBrowser VERSION 0.1.0 LANGUAGES CXX)

option(HELIX_BUILD_TESTS "Build HelixBrowser tests" ON)
option(HELIX_BUILD_WEBVIEW2_BROWSER "Build the Windows WebView2 desktop browser" ON)
option(HELIX_BUILD_LEGACY_COMPONENTS "Build legacy curl/parser/CLI components" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(HELIX_BUILD_LEGACY_COMPONENTS)
  add_subdirectory(src/network)
  add_subdirectory(src/engine/parsing)
  add_subdirectory(src/browser)
endif()

if(WIN32 AND HELIX_BUILD_WEBVIEW2_BROWSER)
  add_subdirectory(src/platform/windows/webview2_browser)
endif()

if(HELIX_BUILD_TESTS AND HELIX_BUILD_LEGACY_COMPONENTS)
  enable_testing()
  add_subdirectory(tests)
endif()
