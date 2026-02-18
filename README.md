# HelixBrowser

HelixBrowser now contains two runnable apps:
- `helix_browser`: lightweight CLI fetch tool (libcurl + parser).
- `helix_web_browser` (Windows): real desktop browser shell powered by WebView2.

## Features in `helix_web_browser`
- Multi-tab browsing (`+ Tab` / `- Tab`)
- Address bar + `Go`
- Back, Forward, Reload, Home
- Bookmark current page
- Quick history menu (`History` button) with open + clear
- Quick bookmarks menu (`Library` button) with open + clear
- Download handling via WebView2 `DownloadStarting`
- Persistent history and bookmarks at `%LOCALAPPDATA%\\HelixBrowser`
- Downloads saved to `%USERPROFILE%\\Downloads\\HelixBrowser`

## Windows Build (WebView2)

Prereqs:
- CMake
- Visual C++ toolchain (MSVC)
- WebView2 SDK (NuGet package `Microsoft.Web.WebView2` unpacked locally)

Configure:
```bash
cmake -S . -B build ^
  -DWEBVIEW2_SDK_DIR=C:/path/to/Microsoft.Web.WebView2.1.x.y
```

Build:
```bash
cmake --build build --config Release
```

Run:
```bash
./build/src/platform/windows/webview2_browser/Release/helix_web_browser.exe
```

Optional overrides:
- `-DWEBVIEW2_INCLUDE_DIR=...`
- `-DWEBVIEW2_LOADER_LIB=...`

## CLI Build/Run

```bash
cmake -S . -B build
cmake --build build
./build/src/browser/helix_browser https://example.com
```

## Tests

```bash
ctest --test-dir build --output-on-failure
```
