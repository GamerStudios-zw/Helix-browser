cmake_minimum_required(VERSION 3.16)

set(WEBVIEW2_SDK_DIR "$ENV{WEBVIEW2_SDK_DIR}" CACHE PATH "Path to unpacked Microsoft.Web.WebView2 NuGet package")
set(WEBVIEW2_INCLUDE_DIR "" CACHE PATH "Directory that contains WebView2.h")
set(WEBVIEW2_LOADER_LIB "" CACHE FILEPATH "Path to WebView2LoaderStatic.lib (optional override)")

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(WEBVIEW2_ARCH "x64")
else()
  set(WEBVIEW2_ARCH "x86")
endif()

if(NOT WEBVIEW2_SDK_DIR AND NOT WEBVIEW2_LOADER_LIB)
  message(FATAL_ERROR "Set WEBVIEW2_SDK_DIR (or WEBVIEW2_LOADER_LIB) to build helix_web_browser.")
endif()

if(WEBVIEW2_SDK_DIR)
  if(NOT WEBVIEW2_INCLUDE_DIR)
    set(WEBVIEW2_INCLUDE_DIR "${WEBVIEW2_SDK_DIR}/build/native/include")
  endif()
  if(NOT WEBVIEW2_LOADER_LIB)
    set(WEBVIEW2_LOADER_LIB "${WEBVIEW2_SDK_DIR}/build/native/${WEBVIEW2_ARCH}/WebView2LoaderStatic.lib")
  endif()
endif()

if(NOT EXISTS "${WEBVIEW2_LOADER_LIB}")
  message(FATAL_ERROR "WebView2 loader library not found: ${WEBVIEW2_LOADER_LIB}")
endif()

if(NOT EXISTS "${WEBVIEW2_INCLUDE_DIR}/WebView2.h")
  message(FATAL_ERROR "WebView2 headers not found. Expected WebView2.h at: ${WEBVIEW2_INCLUDE_DIR}")
endif()

add_executable(helix_web_browser WIN32
  main.cpp
)

target_include_directories(helix_web_browser
  PRIVATE
    ${WEBVIEW2_INCLUDE_DIR}
)

target_compile_definitions(helix_web_browser
  PRIVATE
    UNICODE
    _UNICODE
)

target_link_libraries(helix_web_browser
  PRIVATE
    ${WEBVIEW2_LOADER_LIB}
    user32
    comctl32
    ole32
    shell32
)
