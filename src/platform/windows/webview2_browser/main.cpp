#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <wrl.h>

#include <WebView2.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "comctl32.lib")

namespace {

constexpr wchar_t kWindowClassName[] = L"HelixWebBrowserWindow";
constexpr wchar_t kDefaultHomeUrl[] = L"https://example.com";

constexpr int kToolbarHeight = 36;
constexpr int kTabStripHeight = 30;

constexpr int kIdAddressEdit = 1001;
constexpr int kIdTabStrip = 1002;
constexpr int kIdBack = 1003;
constexpr int kIdForward = 1004;
constexpr int kIdReload = 1005;
constexpr int kIdHome = 1006;
constexpr int kIdNewTab = 1007;
constexpr int kIdCloseTab = 1008;
constexpr int kIdBookmark = 1009;
constexpr int kIdGo = 1010;
constexpr int kIdHistory = 1011;
constexpr int kIdBookmarks = 1012;

constexpr int kIdHistoryBase = 4000;
constexpr int kIdBookmarkBase = 4100;
constexpr int kIdMenuLimit = 20;
constexpr int kIdClearHistory = 4998;
constexpr int kIdClearBookmarks = 4999;

std::wstring Utf8ToWide(const std::string& value) {
  if (value.empty()) {
    return L"";
  }
  const int len = MultiByteToWideChar(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), nullptr, 0);
  if (len <= 0) {
    return L"";
  }
  std::wstring out(static_cast<std::size_t>(len), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), out.data(), len);
  return out;
}

std::string WideToUtf8(const std::wstring& value) {
  if (value.empty()) {
    return "";
  }
  const int len = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
  if (len <= 0) {
    return "";
  }
  std::string out(static_cast<std::size_t>(len), '\0');
  WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), out.data(), len, nullptr, nullptr);
  return out;
}

std::wstring Trim(const std::wstring& input) {
  const auto left = input.find_first_not_of(L" \t\r\n");
  if (left == std::wstring::npos) {
    return L"";
  }
  const auto right = input.find_last_not_of(L" \t\r\n");
  return input.substr(left, (right - left) + 1);
}

std::wstring NormalizeUrl(const std::wstring& raw) {
  std::wstring url = Trim(raw);
  if (url.empty()) {
    return L"";
  }
  if (url.find(L"://") == std::wstring::npos) {
    url = L"https://" + url;
  }
  return url;
}

std::wstring ClampTitle(const std::wstring& title) {
  if (title.empty()) {
    return L"New Tab";
  }
  if (title.size() <= 28) {
    return title;
  }
  return title.substr(0, 25) + L"...";
}

std::filesystem::path GetDataDir() {
  wchar_t* env = _wgetenv(L"LOCALAPPDATA");
  std::filesystem::path base = env != nullptr ? env : L".";
  return base / L"HelixBrowser";
}

std::filesystem::path GetDownloadsDir() {
  wchar_t* env = _wgetenv(L"USERPROFILE");
  std::filesystem::path base = env != nullptr ? env : L".";
  return base / L"Downloads" / L"HelixBrowser";
}

void EnsureDir(const std::filesystem::path& dir) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
}

std::vector<std::wstring> LoadUtf8Lines(const std::filesystem::path& path) {
  std::vector<std::wstring> lines;
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) {
    return lines;
  }
  std::string line;
  while (std::getline(in, line)) {
    const std::wstring wide = Trim(Utf8ToWide(line));
    if (!wide.empty()) {
      lines.push_back(wide);
    }
  }
  return lines;
}

void AppendUtf8Line(const std::filesystem::path& path, const std::wstring& line) {
  std::ofstream out(path, std::ios::app | std::ios::binary);
  if (!out.is_open()) {
    return;
  }
  out << WideToUtf8(line) << "\n";
}

void SaveUtf8Lines(const std::filesystem::path& path, const std::vector<std::wstring>& lines) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out.is_open()) {
    return;
  }
  for (const auto& line : lines) {
    out << WideToUtf8(line) << "\n";
  }
}

std::wstring UniqueDownloadPath(const std::filesystem::path& directory, const std::wstring& original_file_name) {
  std::wstring file_name = original_file_name.empty() ? L"download.bin" : original_file_name;
  std::filesystem::path candidate = directory / file_name;
  if (!std::filesystem::exists(candidate)) {
    return candidate.wstring();
  }

  const std::filesystem::path stem = std::filesystem::path(file_name).stem();
  const std::filesystem::path ext = std::filesystem::path(file_name).extension();
  for (int i = 1; i < 10000; ++i) {
    candidate = directory / (stem.wstring() + L" (" + std::to_wstring(i) + L")" + ext.wstring());
    if (!std::filesystem::exists(candidate)) {
      return candidate.wstring();
    }
  }
  return (directory / file_name).wstring();
}

class BrowserWindow {
 public:
  explicit BrowserWindow(std::wstring initial_url) : initial_url_(std::move(initial_url)) {}

  bool Create(HINSTANCE instance) {
    instance_ = instance;

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_TAB_CLASSES;
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &BrowserWindow::StaticWndProc;
    wc.hInstance = instance_;
    wc.lpszClassName = kWindowClassName;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);

    if (RegisterClassExW(&wc) == 0) {
      return false;
    }

    hwnd_ = CreateWindowExW(0, kWindowClassName, L"Helix Browser", WS_OVERLAPPEDWINDOW,
                            CW_USEDEFAULT, CW_USEDEFAULT, 1320, 860,
                            nullptr, nullptr, instance_, this);
    return hwnd_ != nullptr;
  }

  int Run() {
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
  }

 private:
  struct Tab {
    std::uint64_t nonce = 0;
    std::wstring title = L"New Tab";
    std::wstring url;
    Microsoft::WRL::ComPtr<ICoreWebView2Controller> controller;
    Microsoft::WRL::ComPtr<ICoreWebView2> webview;
    Microsoft::WRL::ComPtr<ICoreWebView2_4> webview4;
    EventRegistrationToken source_changed_token{};
    EventRegistrationToken title_changed_token{};
    EventRegistrationToken nav_completed_token{};
    EventRegistrationToken history_changed_token{};
    EventRegistrationToken download_starting_token{};
    bool handlers_registered = false;
  };

  static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    BrowserWindow* self = nullptr;
    if (message == WM_NCCREATE) {
      auto* cs = reinterpret_cast<CREATESTRUCTW*>(lparam);
      self = reinterpret_cast<BrowserWindow*>(cs->lpCreateParams);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
      self->hwnd_ = hwnd;
    } else {
      self = reinterpret_cast<BrowserWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) {
      return DefWindowProcW(hwnd, message, wparam, lparam);
    }
    return self->WndProc(message, wparam, lparam);
  }
  LRESULT WndProc(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
      case WM_CREATE:
        InitializeStorage();
        CreateUi();
        EnsureEnvironment();
        CreateTab(!initial_url_.empty() ? initial_url_ : kDefaultHomeUrl, true);
        return 0;
      case WM_SIZE:
        Layout();
        return 0;
      case WM_NOTIFY: {
        auto* hdr = reinterpret_cast<NMHDR*>(lparam);
        if (hdr != nullptr && hdr->idFrom == kIdTabStrip && hdr->code == TCN_SELCHANGE) {
          ActivateTab(TabCtrl_GetCurSel(tab_strip_));
          return 0;
        }
        break;
      }
      case WM_COMMAND:
        HandleCommand(LOWORD(wparam));
        return 0;
      case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
      default:
        break;
    }
    return DefWindowProcW(hwnd_, message, wparam, lparam);
  }

  void CreateUi() {
    back_button_ = CreateWindowW(L"BUTTON", L"<-", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                 8, 6, 38, 24, hwnd_, reinterpret_cast<HMENU>(kIdBack), instance_, nullptr);
    forward_button_ = CreateWindowW(L"BUTTON", L"->", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                    50, 6, 38, 24, hwnd_, reinterpret_cast<HMENU>(kIdForward), instance_, nullptr);
    reload_button_ = CreateWindowW(L"BUTTON", L"Reload", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                   92, 6, 62, 24, hwnd_, reinterpret_cast<HMENU>(kIdReload), instance_, nullptr);
    home_button_ = CreateWindowW(L"BUTTON", L"Home", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                 158, 6, 58, 24, hwnd_, reinterpret_cast<HMENU>(kIdHome), instance_, nullptr);
    new_tab_button_ = CreateWindowW(L"BUTTON", L"+ Tab", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                    220, 6, 62, 24, hwnd_, reinterpret_cast<HMENU>(kIdNewTab), instance_, nullptr);
    close_tab_button_ = CreateWindowW(L"BUTTON", L"- Tab", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      286, 6, 62, 24, hwnd_, reinterpret_cast<HMENU>(kIdCloseTab), instance_, nullptr);
    bookmark_button_ = CreateWindowW(L"BUTTON", L"Bookmark", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                     352, 6, 80, 24, hwnd_, reinterpret_cast<HMENU>(kIdBookmark), instance_, nullptr);
    history_button_ = CreateWindowW(L"BUTTON", L"History", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                    436, 6, 70, 24, hwnd_, reinterpret_cast<HMENU>(kIdHistory), instance_, nullptr);
    bookmarks_button_ = CreateWindowW(L"BUTTON", L"Library", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      510, 6, 70, 24, hwnd_, reinterpret_cast<HMENU>(kIdBookmarks), instance_, nullptr);

    address_edit_ = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_LEFT | ES_AUTOHSCROLL,
                                  584, 6, 680, 24, hwnd_, reinterpret_cast<HMENU>(kIdAddressEdit), instance_, nullptr);
    go_button_ = CreateWindowW(L"BUTTON", L"Go", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                               1268, 6, 42, 24, hwnd_, reinterpret_cast<HMENU>(kIdGo), instance_, nullptr);
    tab_strip_ = CreateWindowW(WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                               0, kToolbarHeight, 100, kTabStripHeight,
                               hwnd_, reinterpret_cast<HMENU>(kIdTabStrip), instance_, nullptr);

    EnableWindow(back_button_, FALSE);
    EnableWindow(forward_button_, FALSE);
  }

  void Layout() {
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const int width = rc.right - rc.left;

    MoveWindow(address_edit_, 584, 6, std::max(220, width - 636), 24, TRUE);
    MoveWindow(go_button_, width - 50, 6, 42, 24, TRUE);
    MoveWindow(tab_strip_, 0, kToolbarHeight, width, kTabStripHeight, TRUE);

    RECT bounds = WebViewBounds();
    for (auto& tab : tabs_) {
      if (tab.controller) {
        tab.controller->put_Bounds(bounds);
      }
    }
  }

  RECT WebViewBounds() const {
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    RECT bounds{};
    bounds.left = 0;
    bounds.top = kToolbarHeight + kTabStripHeight;
    bounds.right = rc.right;
    bounds.bottom = rc.bottom;
    return bounds;
  }

  void HandleCommand(int id) {
    if (id >= kIdHistoryBase && id < kIdHistoryBase + kIdMenuLimit) {
      const std::size_t offset = static_cast<std::size_t>(id - kIdHistoryBase);
      if (offset < history_.size()) {
        NavigateActive(history_[history_.size() - 1 - offset]);
      }
      return;
    }
    if (id >= kIdBookmarkBase && id < kIdBookmarkBase + kIdMenuLimit) {
      const std::size_t offset = static_cast<std::size_t>(id - kIdBookmarkBase);
      if (offset < bookmarks_.size()) {
        NavigateActive(bookmarks_[bookmarks_.size() - 1 - offset]);
      }
      return;
    }

    switch (id) {
      case kIdBack:
        if (auto* wv = ActiveWebView()) wv->GoBack();
        break;
      case kIdForward:
        if (auto* wv = ActiveWebView()) wv->GoForward();
        break;
      case kIdReload:
        if (auto* wv = ActiveWebView()) wv->Reload();
        break;
      case kIdHome:
        NavigateActive(kDefaultHomeUrl);
        break;
      case kIdNewTab:
        CreateTab(kDefaultHomeUrl, true);
        break;
      case kIdCloseTab:
        CloseActiveTab();
        break;
      case kIdBookmark:
        BookmarkActiveTab();
        break;
      case kIdHistory:
        ShowHistoryMenu();
        break;
      case kIdBookmarks:
        ShowBookmarksMenu();
        break;
      case kIdClearHistory:
        history_.clear();
        SaveUtf8Lines(history_path_, history_);
        break;
      case kIdClearBookmarks:
        bookmarks_.clear();
        SaveUtf8Lines(bookmarks_path_, bookmarks_);
        break;
      case kIdGo:
        NavigateFromAddressBar();
        break;
      default:
        break;
    }
  }

  void EnsureEnvironment() {
    if (environment_) {
      return;
    }

    const std::wstring user_data_folder = data_dir_.wstring() + L"\\webview2";

    CreateCoreWebView2EnvironmentWithOptions(
        nullptr,
        user_data_folder.c_str(),
        nullptr,
        Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
              if (FAILED(result) || env == nullptr) {
                MessageBoxW(hwnd_, L"Failed to initialize WebView2 runtime.", L"Helix Browser", MB_ICONERROR);
                return E_FAIL;
              }
              environment_ = env;
              for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
                if (!tabs_[i].webview) {
                  CreateWebViewForTab(i, tabs_[i].url.empty() ? std::wstring(kDefaultHomeUrl) : tabs_[i].url);
                }
              }
              return S_OK;
            }).Get());
  }

  void CreateTab(const std::wstring& initial_url, bool activate) {
    Tab tab;
    tab.nonce = next_nonce_++;
    tab.url = NormalizeUrl(initial_url);

    tabs_.push_back(std::move(tab));
    const int index = static_cast<int>(tabs_.size()) - 1;

    TCITEMW item{};
    item.mask = TCIF_TEXT;
    std::wstring label = tabs_[index].title;
    item.pszText = label.data();
    TabCtrl_InsertItem(tab_strip_, index, &item);

    if (environment_) {
      CreateWebViewForTab(index, tabs_[index].url.empty() ? std::wstring(kDefaultHomeUrl) : tabs_[index].url);
    }

    if (activate) {
      ActivateTab(index);
      TabCtrl_SetCurSel(tab_strip_, index);
    }
  }
  void CreateWebViewForTab(int index, const std::wstring& url) {
    if (index < 0 || index >= static_cast<int>(tabs_.size()) || tabs_[index].webview || !environment_) {
      return;
    }

    const std::uint64_t nonce = tabs_[index].nonce;

    environment_->CreateCoreWebView2Controller(
        hwnd_,
        Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
            [this, index, nonce, url](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
              if (FAILED(result) || controller == nullptr) {
                return E_FAIL;
              }
              if (index < 0 || index >= static_cast<int>(tabs_.size()) || tabs_[index].nonce != nonce) {
                controller->Close();
                return S_OK;
              }

              tabs_[index].controller = controller;
              controller->get_CoreWebView2(&tabs_[index].webview);
              if (!tabs_[index].webview) {
                return E_FAIL;
              }
              tabs_[index].webview.As(&tabs_[index].webview4);

              RECT bounds = WebViewBounds();
              controller->put_Bounds(bounds);
              controller->put_IsVisible(index == active_tab_ ? TRUE : FALSE);

              tabs_[index].webview->add_SourceChanged(
                  Microsoft::WRL::Callback<ICoreWebView2SourceChangedEventHandler>(
                      [this, index, nonce](ICoreWebView2*, ICoreWebView2SourceChangedEventArgs*) -> HRESULT {
                        if (index < 0 || index >= static_cast<int>(tabs_.size()) || tabs_[index].nonce != nonce) {
                          return S_OK;
                        }
                        LPWSTR source = nullptr;
                        tabs_[index].webview->get_Source(&source);
                        tabs_[index].url = source != nullptr ? source : L"";
                        if (source != nullptr) CoTaskMemFree(source);
                        if (index == active_tab_) SetWindowTextW(address_edit_, tabs_[index].url.c_str());
                        return S_OK;
                      }).Get(),
                  &tabs_[index].source_changed_token);

              tabs_[index].webview->add_DocumentTitleChanged(
                  Microsoft::WRL::Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
                      [this, index, nonce](ICoreWebView2* sender, IUnknown*) -> HRESULT {
                        if (index < 0 || index >= static_cast<int>(tabs_.size()) || tabs_[index].nonce != nonce) {
                          return S_OK;
                        }
                        LPWSTR title = nullptr;
                        sender->get_DocumentTitle(&title);
                        tabs_[index].title = ClampTitle(title != nullptr ? title : L"New Tab");
                        if (title != nullptr) CoTaskMemFree(title);
                        UpdateTabLabel(index);
                        return S_OK;
                      }).Get(),
                  &tabs_[index].title_changed_token);

              tabs_[index].webview->add_NavigationCompleted(
                  Microsoft::WRL::Callback<ICoreWebView2NavigationCompletedEventHandler>(
                      [this, index, nonce](ICoreWebView2* sender, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                        if (index < 0 || index >= static_cast<int>(tabs_.size()) || tabs_[index].nonce != nonce) {
                          return S_OK;
                        }
                        BOOL ok = FALSE;
                        args->get_IsSuccess(&ok);
                        if (ok == TRUE) {
                          LPWSTR source = nullptr;
                          sender->get_Source(&source);
                          const std::wstring url = source != nullptr ? source : L"";
                          if (source != nullptr) CoTaskMemFree(source);
                          tabs_[index].url = url;
                          AddToHistory(url);
                          if (index == active_tab_) SetWindowTextW(address_edit_, url.c_str());
                        }
                        UpdateNavButtons();
                        return S_OK;
                      }).Get(),
                  &tabs_[index].nav_completed_token);

              tabs_[index].webview->add_HistoryChanged(
                  Microsoft::WRL::Callback<ICoreWebView2HistoryChangedEventHandler>(
                      [this](ICoreWebView2*, IUnknown*) -> HRESULT { UpdateNavButtons(); return S_OK; }).Get(),
                  &tabs_[index].history_changed_token);

              RegisterDownloadHandler(index, nonce);
              tabs_[index].handlers_registered = true;
              tabs_[index].webview->Navigate(url.c_str());
              return S_OK;
            }).Get());
  }

  void RegisterDownloadHandler(int index, std::uint64_t nonce) {
    if (!tabs_[index].webview4) {
      return;
    }

    tabs_[index].webview4->add_DownloadStarting(
        Microsoft::WRL::Callback<ICoreWebView2DownloadStartingEventHandler>(
            [this, index, nonce](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT {
              if (index < 0 || index >= static_cast<int>(tabs_.size()) || tabs_[index].nonce != nonce) {
                return S_OK;
              }

              EnsureDir(downloads_dir_);
              LPWSTR original_path = nullptr;
              args->get_ResultFilePath(&original_path);
              std::wstring file_name = std::filesystem::path(original_path != nullptr ? original_path : L"").filename().wstring();
              if (original_path != nullptr) CoTaskMemFree(original_path);

              const std::wstring final_path = UniqueDownloadPath(downloads_dir_, file_name);
              args->put_ResultFilePath(final_path.c_str());

              Microsoft::WRL::ComPtr<ICoreWebView2DownloadOperation> op;
              args->get_DownloadOperation(&op);
              if (op) {
                op->add_StateChanged(
                    Microsoft::WRL::Callback<ICoreWebView2StateChangedEventHandler>(
                        [this, final_path](ICoreWebView2DownloadOperation* download_op, IUnknown*) -> HRESULT {
                          COREWEBVIEW2_DOWNLOAD_STATE state = COREWEBVIEW2_DOWNLOAD_STATE_IN_PROGRESS;
                          download_op->get_State(&state);
                          if (state == COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED) {
                            SetWindowTextW(hwnd_, (L"Helix Browser - Downloaded: " + std::filesystem::path(final_path).filename().wstring()).c_str());
                          } else if (state == COREWEBVIEW2_DOWNLOAD_STATE_INTERRUPTED) {
                            SetWindowTextW(hwnd_, L"Helix Browser - Download interrupted");
                          }
                          return S_OK;
                        }).Get(),
                    nullptr);
              }

              return S_OK;
            }).Get(),
        &tabs_[index].download_starting_token);
  }

  void ActivateTab(int index) {
    if (index < 0 || index >= static_cast<int>(tabs_.size())) {
      return;
    }
    active_tab_ = index;

    for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
      if (tabs_[i].controller) {
        tabs_[i].controller->put_IsVisible(i == active_tab_ ? TRUE : FALSE);
      }
    }

    SetWindowTextW(address_edit_, tabs_[active_tab_].url.c_str());
    UpdateNavButtons();
  }

  void CloseActiveTab() {
    if (active_tab_ < 0 || active_tab_ >= static_cast<int>(tabs_.size())) {
      return;
    }

    Tab& tab = tabs_[active_tab_];
    if (tab.webview && tab.handlers_registered) {
      tab.webview->remove_SourceChanged(tab.source_changed_token);
      tab.webview->remove_DocumentTitleChanged(tab.title_changed_token);
      tab.webview->remove_NavigationCompleted(tab.nav_completed_token);
      tab.webview->remove_HistoryChanged(tab.history_changed_token);
    }
    if (tab.webview4 && tab.handlers_registered) {
      tab.webview4->remove_DownloadStarting(tab.download_starting_token);
    }
    if (tab.controller) {
      tab.controller->Close();
    }

    TabCtrl_DeleteItem(tab_strip_, active_tab_);
    tabs_.erase(tabs_.begin() + active_tab_);

    if (tabs_.empty()) {
      active_tab_ = -1;
      CreateTab(kDefaultHomeUrl, true);
      return;
    }

    const int next = std::min(active_tab_, static_cast<int>(tabs_.size()) - 1);
    TabCtrl_SetCurSel(tab_strip_, next);
    ActivateTab(next);
  }

  void UpdateTabLabel(int index) {
    if (index < 0 || index >= static_cast<int>(tabs_.size())) {
      return;
    }
    std::wstring text = tabs_[index].title;
    TCITEMW item{};
    item.mask = TCIF_TEXT;
    item.pszText = text.data();
    TabCtrl_SetItem(tab_strip_, index, &item);
  }

  void NavigateFromAddressBar() {
    wchar_t buffer[2048] = {};
    GetWindowTextW(address_edit_, buffer, 2048);
    NavigateActive(buffer);
  }

  void NavigateActive(const std::wstring& raw_url) {
    if (active_tab_ < 0 || active_tab_ >= static_cast<int>(tabs_.size())) {
      return;
    }

    const std::wstring url = NormalizeUrl(raw_url);
    if (url.empty()) {
      return;
    }

    tabs_[active_tab_].url = url;
    SetWindowTextW(address_edit_, url.c_str());
    if (tabs_[active_tab_].webview) {
      tabs_[active_tab_].webview->Navigate(url.c_str());
    }
  }
  void UpdateNavButtons() {
    auto* wv = ActiveWebView();
    if (!wv) {
      EnableWindow(back_button_, FALSE);
      EnableWindow(forward_button_, FALSE);
      return;
    }

    BOOL can_go_back = FALSE;
    BOOL can_go_forward = FALSE;
    wv->get_CanGoBack(&can_go_back);
    wv->get_CanGoForward(&can_go_forward);

    EnableWindow(back_button_, can_go_back ? TRUE : FALSE);
    EnableWindow(forward_button_, can_go_forward ? TRUE : FALSE);
  }

  ICoreWebView2* ActiveWebView() {
    if (active_tab_ < 0 || active_tab_ >= static_cast<int>(tabs_.size())) {
      return nullptr;
    }
    return tabs_[active_tab_].webview.Get();
  }

  void InitializeStorage() {
    data_dir_ = GetDataDir();
    downloads_dir_ = GetDownloadsDir();
    EnsureDir(data_dir_);
    EnsureDir(downloads_dir_);

    history_path_ = data_dir_ / L"history.txt";
    bookmarks_path_ = data_dir_ / L"bookmarks.txt";
    history_ = LoadUtf8Lines(history_path_);
    bookmarks_ = LoadUtf8Lines(bookmarks_path_);
  }

  void AddToHistory(const std::wstring& url) {
    if (url.empty()) {
      return;
    }
    if (!history_.empty() && history_.back() == url) {
      return;
    }
    history_.push_back(url);
    AppendUtf8Line(history_path_, url);
  }

  void BookmarkActiveTab() {
    if (active_tab_ < 0 || active_tab_ >= static_cast<int>(tabs_.size())) {
      return;
    }

    const std::wstring url = tabs_[active_tab_].url;
    if (url.empty()) {
      return;
    }

    const bool exists = std::find(bookmarks_.begin(), bookmarks_.end(), url) != bookmarks_.end();
    if (exists) {
      MessageBoxW(hwnd_, L"Already bookmarked.", L"Helix Browser", MB_OK | MB_ICONINFORMATION);
      return;
    }

    bookmarks_.push_back(url);
    AppendUtf8Line(bookmarks_path_, url);
    MessageBoxW(hwnd_, L"Bookmark saved.", L"Helix Browser", MB_OK | MB_ICONINFORMATION);
  }

  void ShowHistoryMenu() {
    ShowCollectionMenu(history_, kIdHistoryBase, kIdClearHistory, history_button_, L"No history");
  }

  void ShowBookmarksMenu() {
    ShowCollectionMenu(bookmarks_, kIdBookmarkBase, kIdClearBookmarks, bookmarks_button_, L"No bookmarks");
  }

  void ShowCollectionMenu(const std::vector<std::wstring>& items,
                          int id_base,
                          int clear_id,
                          HWND anchor,
                          const wchar_t* empty_label) {
    HMENU menu = CreatePopupMenu();
    if (!menu) {
      return;
    }

    const int take = std::min(static_cast<int>(items.size()), kIdMenuLimit);
    if (take == 0) {
      AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, empty_label);
    } else {
      for (int i = 0; i < take; ++i) {
        const std::wstring& item = items[items.size() - 1 - static_cast<std::size_t>(i)];
        const std::wstring label = item.size() > 80 ? (item.substr(0, 77) + L"...") : item;
        AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(id_base + i), label.c_str());
      }
      AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
      AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(clear_id), L"Clear");
    }

    RECT rc{};
    GetWindowRect(anchor, &rc);
    TrackPopupMenu(menu, TPM_LEFTALIGN | TPM_TOPALIGN, rc.left, rc.bottom, 0, hwnd_, nullptr);
    DestroyMenu(menu);
  }

 private:
  HINSTANCE instance_ = nullptr;
  HWND hwnd_ = nullptr;
  HWND tab_strip_ = nullptr;
  HWND address_edit_ = nullptr;
  HWND back_button_ = nullptr;
  HWND forward_button_ = nullptr;
  HWND reload_button_ = nullptr;
  HWND home_button_ = nullptr;
  HWND new_tab_button_ = nullptr;
  HWND close_tab_button_ = nullptr;
  HWND bookmark_button_ = nullptr;
  HWND history_button_ = nullptr;
  HWND bookmarks_button_ = nullptr;
  HWND go_button_ = nullptr;

  Microsoft::WRL::ComPtr<ICoreWebView2Environment> environment_;
  std::vector<Tab> tabs_;
  int active_tab_ = -1;
  std::uint64_t next_nonce_ = 1;

  std::filesystem::path data_dir_;
  std::filesystem::path downloads_dir_;
  std::filesystem::path history_path_;
  std::filesystem::path bookmarks_path_;
  std::vector<std::wstring> history_;
  std::vector<std::wstring> bookmarks_;

  std::wstring initial_url_;
};

std::wstring GetInitialUrlFromCommandLine() {
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv == nullptr) {
    return L"";
  }

  std::wstring url;
  if (argc > 1) {
    url = argv[1];
  }
  LocalFree(argv);
  return url;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
  HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(hr)) {
    MessageBoxW(nullptr, L"COM initialization failed.", L"Helix Browser", MB_ICONERROR);
    return 1;
  }

  BrowserWindow window(GetInitialUrlFromCommandLine());
  if (!window.Create(instance)) {
    CoUninitialize();
    return 1;
  }

  const int result = window.Run();
  CoUninitialize();
  return result;
}
