// habit-tracker: check off a few daily habits, from the window or the tray icon, and watch the
// streaks and a GitHub-style heatmap grow. Everything stays in %LOCALAPPDATA%\HabitTracker.
//
// The habits live here, not in the page: the tray menu checks them off and the daily reminder
// looks at them while the window is closed. The window (one WebView2 showing src/ui.html, embedded
// in the exe as resource 2) exists only while it is open: closing it hides it to the tray and
// closes the WebView2, so waiting in the tray costs a few MB. The habits, settings and the page's
// messages are in core.h.
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl.h>

#include <algorithm>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>

#include "WebView2.h"
#include "core.h"
#include "version.h"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kClass[] = L"Weili920.HabitTracker";
constexpr wchar_t kMutex[] = L"Local\\Weili920.HabitTracker";
// The page's --bg in each theme: the window and the WebView2 take it, so nothing flashes white
// while the page loads.
constexpr COLORREF kBgDark = RGB(13, 17, 23), kBgLight = RGB(246, 248, 250);
constexpr int kUiResource = 2;             // res/app.rc
constexpr int kTodoIcon = 3;               // res/app.rc: the tray icon while something is left today
// Client sizes in CSS pixels: on first opening, and the smallest the page lays out well in.
constexpr int kStartW = 980, kStartH = 720, kMinW = 640, kMinH = 480;

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"HabitTracker";

constexpr UINT WM_APP_RUN = WM_APP + 1;   // lParam: a std::function<void()>* to run on the UI thread
constexpr UINT WM_APP_TRAY = WM_APP + 2;  // the tray icon's events
constexpr UINT WM_APP_SHOW = WM_APP + 3;  // another copy was started: show this one instead
constexpr UINT kTrayId = 1;
constexpr UINT_PTR kTickTimer = 1;
constexpr UINT kTickMs = 20000;  // how often a new day and the reminder are looked for
enum : UINT { kMenuOpen = 1, kMenuQuit, kMenuHabit = 100 };  // kMenuHabit + the habit's index

// What this file says itself, in each UI language (src/ui.html's WORDS has the page's). {1}, {2}:
// what Fill puts in.
struct Words {
  const char* lang;  // as the page names it
  const wchar_t *appName, *needRuntime, *noWebView, *open, *quit, *noHabits, *streak, *tipCount, *tipAll,
      *remindTitle, *listSep, *hereTitle, *hereText;
};
constexpr Words kEnglish{
    "en", L"Habit Tracker",
    L"Habit Tracker needs the Microsoft Edge WebView2 Runtime (built into Windows 11). Install it, then open Habit Tracker again.",
    L"WebView2 couldn't start.", L"Open Habit Tracker", L"Quit", L"No habits yet", L"{1}-day streak",
    L"{1} of {2} done today", L"All done today", L"Still to do today", L", ", L"Habit Tracker is still running",
    L"Click this icon to check off a habit or open the window. Quit is in the same menu."};
constexpr Words kChinese{
    "zh-TW", L"習慣打卡",
    L"這個程式需要 Microsoft Edge WebView2 Runtime（Windows 11 已內建）。請先安裝，再重新開啟。",
    L"WebView2 無法啟動。", L"開啟習慣打卡", L"結束", L"還沒有習慣", L"連續 {1} 天", L"今天完成 {1}/{2}",
    L"今天全部完成", L"今天還沒打卡", L"、", L"習慣打卡還在背景執行",
    L"按這個圖示就能打卡或開啟視窗，結束程式也在同一個選單。"};

HWND g_hwnd = nullptr;
HICON g_iconBig = nullptr, g_iconSmall = nullptr, g_iconTodo = nullptr;
NOTIFYICONDATAW g_nid{};
std::wstring g_dir;      // DataDir()
bool g_showMax = false;  // the first ShowMain maximizes: it was maximized when last closed
const Words* g_words = &kEnglish;

core::Data g_data;
core::Settings g_cfg;
int g_today = 0;           // core::DayNumber of the local date, as of the last Tick
int g_remindedDay = -1;    // the day the reminder was last shown (or skipped)
bool g_light = false;      // core::LightTheme, as of the last ApplyTheme

ComPtr<ICoreWebView2Environment> g_env;
ComPtr<ICoreWebView2Controller> g_ctl;
ComPtr<ICoreWebView2> g_view;
unsigned g_viewGen = 0;  // bumped by StopView, so a WebView2 still being made is dropped
bool g_viewPending = false;

// The UI language Windows asks for: the top of the user's preferred languages (Settings › Time &
// language › Language & region), not the display language, which can be English with Chinese
// preferred. Traditional Chinese for zh-Hant, zh-TW, zh-HK and zh-MO; English for anything else.
const Words& WindowsWords() {
  constexpr wchar_t kKey[] = L"Control Panel\\International\\User Profile";
  std::wstring top;
  DWORD size = 0;
  if (RegGetValueW(HKEY_CURRENT_USER, kKey, L"Languages", RRF_RT_REG_MULTI_SZ, nullptr, nullptr, &size) == ERROR_SUCCESS &&
      size) {
    std::wstring list(size / sizeof(wchar_t) + 1, L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, L"Languages", RRF_RT_REG_MULTI_SZ, nullptr, list.data(), &size) ==
        ERROR_SUCCESS)
      top = list.c_str();  // the first of the list
  }
  if (top.empty()) {  // no list: the display language
    wchar_t name[LOCALE_NAME_MAX_LENGTH];
    if (LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), name, LOCALE_NAME_MAX_LENGTH, 0)) top = name;
  }
  const auto has = [&](const wchar_t* part) { return top.find(part) != std::wstring::npos; };
  const bool zh = top.rfind(L"zh", 0) == 0 && (top.size() == 2 || top[2] == L'-');
  return zh && !has(L"Hans") && (has(L"Hant") || has(L"-TW") || has(L"-HK") || has(L"-MO")) ? kChinese : kEnglish;
}

// Windows' app mode (Settings › Personalization › Colors): light unless it says dark.
bool WindowsLight() {
  DWORD v = 1, size = sizeof v;
  RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
               L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &size);
  return v != 0;
}

COLORREF Bg() { return g_light ? kBgLight : kBgDark; }

// The window in the page's theme: its title bar, its background and the WebView2's.
void ApplyTheme() {
  g_light = core::LightTheme(g_cfg, WindowsLight());
  BOOL dark = !g_light;
  DwmSetWindowAttribute(g_hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
  COLORREF caption = Bg();  // Windows 11: the title bar takes the page's color; ignored on Windows 10
  DwmSetWindowAttribute(g_hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof caption);
  if (HBRUSH old = (HBRUSH)SetClassLongPtrW(g_hwnd, GCLP_HBRBACKGROUND, (LONG_PTR)CreateSolidBrush(Bg())))
    DeleteObject(old);
  ComPtr<ICoreWebView2Controller2> c2;
  if (g_ctl && SUCCEEDED(g_ctl.As(&c2)))
    c2->put_DefaultBackgroundColor({255, GetRValue(Bg()), GetGValue(Bg()), GetBValue(Bg())});
}

// The words for the language setting: "en", "zh-TW", or "auto" for Windows' choice.
const Words& WordsFor(const std::string& setting) {
  if (setting == kEnglish.lang) return kEnglish;
  if (setting == kChinese.lang) return kChinese;
  return WindowsWords();
}

// `pattern` with {1}, {2}... replaced by `args`.
std::wstring Fill(const wchar_t* pattern, std::initializer_list<std::wstring> args) {
  std::wstring s = pattern;
  int i = 0;
  for (const auto& a : args) {
    const std::wstring mark = L"{" + std::to_wstring(++i) + L"}";
    if (const size_t at = s.find(mark); at != std::wstring::npos) s.replace(at, mark.size(), a);
  }
  return s;
}

void Fatal(const wchar_t* msg) { MessageBoxW(g_hwnd, msg, g_words->appName, MB_ICONERROR); }

int Scale(int css, UINT dpi) { return MulDiv(css, dpi, 96); }

std::wstring Wide(std::string_view s) {
  const int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(len, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), len);
  return w;
}

std::string Utf8(std::wstring_view w) {
  const int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(len, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), len, nullptr, nullptr);
  return s;
}

int Today() {
  SYSTEMTIME t;
  GetLocalTime(&t);
  return core::DayNumber(t.wYear, t.wMonth, t.wDay);
}

int MinuteOfDay() {
  SYSTEMTIME t;
  GetLocalTime(&t);
  return t.wHour * 60 + t.wMinute;
}

// Runs `f` on the UI thread after the WebView2 event that asked for it returns.
void Defer(std::function<void()> f) {
  auto* p = new std::function<void()>(std::move(f));
  if (!PostMessageW(g_hwnd, WM_APP_RUN, 0, reinterpret_cast<LPARAM>(p))) delete p;
}

// ---------- files ----------
// %LOCALAPPDATA%\HabitTracker: habits.txt, habits.bak, settings.txt, window.bin and WebView2's
// cache, away from the exe so it can sit anywhere on its own. Empty if Windows can't say (nothing
// is remembered).
std::wstring DataDir() {
  PWSTR base = nullptr;
  std::wstring dir;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) dir = std::wstring(base) + L"\\HabitTracker";
  CoTaskMemFree(base);
  return dir;
}

// The whole file, or empty if it can't be read.
std::string ReadAll(const std::wstring& path) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return {};
  std::string s;
  LARGE_INTEGER size;
  if (GetFileSizeEx(f, &size) && size.QuadPart < (1 << 24)) {
    s.resize((size_t)size.QuadPart);
    DWORD got = 0;
    if (!ReadFile(f, s.data(), (DWORD)s.size(), &got, nullptr) || got != s.size()) s.clear();
  }
  CloseHandle(f);
  return s;
}

// Writes through a temporary file, so the old file stays whole if this fails halfway.
bool WriteAll(const std::wstring& path, const void* data, size_t n) {
  const std::wstring tmp = path + L".tmp";
  HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  DWORD put = 0;
  const bool ok = WriteFile(f, data, (DWORD)n, &put, nullptr) && put == n;
  CloseHandle(f);
  if (ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
  DeleteFileW(tmp.c_str());
  return false;
}

bool SaveFile(const wchar_t* name, const void* data, size_t n) {
  if (g_dir.empty()) return false;
  CreateDirectoryW(g_dir.c_str(), nullptr);
  return WriteAll(g_dir + L"\\" + name, data, n);
}

void SaveCfg() {
  const std::string s = core::SaveSettings(g_cfg);
  SaveFile(L"settings.txt", s.data(), s.size());
}

void PostJson(const std::string& json);

// habits.txt. The first save of a run copies the file as it was to habits.bak first.
void SaveHabits() {
  static bool backedUp = false;
  if (g_dir.empty()) return;
  if (!backedUp) {
    backedUp = true;
    CreateDirectoryW(g_dir.c_str(), nullptr);
    CopyFileW((g_dir + L"\\habits.txt").c_str(), (g_dir + L"\\habits.bak").c_str(), FALSE);
  }
  const std::string s = core::SaveData(g_data);
  if (!SaveFile(L"habits.txt", s.data(), s.size())) PostJson("{\"t\":\"toast\",\"key\":\"saveFailed\"}");
}

// ---------- tray ----------
std::wstring TrayTipText() {
  const int total = (int)g_data.habits.size(), done = core::DoneToday(g_data, g_today);
  const std::wstring state = !total         ? g_words->noHabits
                             : done == total ? g_words->tipAll
                                             : Fill(g_words->tipCount, {std::to_wstring(done), std::to_wstring(total)});
  return std::wstring(g_words->appName) + L" · " + state;
}

// Green once every habit is done today, grey while something is left (or there is no habit).
HICON TrayIcon() {
  const int total = (int)g_data.habits.size();
  return total && core::DoneToday(g_data, g_today) == total ? g_iconSmall : g_iconTodo;
}

void TrayAdd() {
  g_nid = {sizeof g_nid};
  g_nid.hWnd = g_hwnd;
  g_nid.uID = kTrayId;
  g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
  g_nid.uCallbackMessage = WM_APP_TRAY;
  g_nid.hIcon = TrayIcon();
  wcsncpy_s(g_nid.szTip, TrayTipText().c_str(), _TRUNCATE);
  Shell_NotifyIconW(NIM_ADD, &g_nid);
  g_nid.uVersion = NOTIFYICON_VERSION_4;
  Shell_NotifyIconW(NIM_SETVERSION, &g_nid);
}

void TrayUpdate() {
  const std::wstring tip = TrayTipText();
  const HICON icon = TrayIcon();
  if (tip == g_nid.szTip && icon == g_nid.hIcon) return;
  wcsncpy_s(g_nid.szTip, tip.c_str(), _TRUNCATE);
  g_nid.hIcon = icon;
  g_nid.uFlags = NIF_ICON | NIF_TIP | NIF_SHOWTIP;
  Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

// A Windows notification from the tray icon, with the system's sound.
void Notify(const std::wstring& title, const std::wstring& text) {
  NOTIFYICONDATAW n = g_nid;
  n.uFlags = NIF_INFO;
  wcsncpy_s(n.szInfoTitle, title.c_str(), _TRUNCATE);
  wcsncpy_s(n.szInfo, text.c_str(), _TRUNCATE);
  n.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON;
  n.hBalloonIcon = g_iconBig;
  Shell_NotifyIconW(NIM_MODIFY, &n);
}

// ---------- the page ----------
void PostJson(const std::string& json) {
  if (g_view) g_view->PostWebMessageAsJson(Wide(json).c_str());
}

void Toast(const char* key) { PostJson(std::string("{\"t\":\"toast\",\"key\":\"") + key + "\"}"); }

bool Autostart() {
  return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

// Starts this exe, in the tray, when the user signs in to Windows.
bool SetAutostart(bool on) {
  if (!on) {
    const LSTATUS s = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue);
    return s == ERROR_SUCCESS || s == ERROR_FILE_NOT_FOUND;
  }
  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  const std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --tray";
  return RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, REG_SZ, cmd.c_str(),
                         (DWORD)((cmd.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

// The tray, and the page if it is open, show the habits as they are now.
void Push() {
  TrayUpdate();
  if (g_view) PostJson(core::StateJson(g_data, g_cfg, {g_today, APP_VERSION, g_words->lang, Autostart(), g_light}));
}

// The daily reminder: what is still to do today, as a notification.
void Remind() {
  std::wstring list;
  for (const auto& h : g_data.habits) {
    if (core::DoneOn(h, g_today)) continue;
    if (!list.empty()) list += g_words->listSep;
    list += Wide(h.name);
  }
  Notify(g_words->remindTitle, list);
}

// Every kTickMs, and when the clock or the power state changes: a new day turns the tray icon
// grey again, and the reminder shows once a day when it is due.
void Tick() {
  const int today = Today();
  if (today != g_today) {
    g_today = today;
    Push();
  }
  if (core::RemindDue(g_cfg, MinuteOfDay(), g_remindedDay == g_today, g_data, g_today)) {
    g_remindedDay = g_today;
    Remind();
  }
}

void OpenDataFolder() {
  if (g_dir.empty()) return;
  CreateDirectoryW(g_dir.c_str(), nullptr);
  ShellExecuteW(nullptr, L"open", g_dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// Messages from the page (src/ui.html), handled after the WebView2 event returns.
void OnPage(const std::string& m) {
  Tick();  // the page acts on today as it was sent: make sure that is still today
  if (m == "ready") {
    Push();
  } else if (core::ApplyEdit(g_data, m, g_today)) {
    SaveHabits();
    Push();
  } else if (m.starts_with("lang:") || m.starts_with("remind:") || m.starts_with("look:")) {
    if (!core::ApplySetting(g_cfg, m)) return;
    SaveCfg();
    g_words = &WordsFor(g_cfg.lang);
    SetWindowTextW(g_hwnd, g_words->appName);
    // A reminder moved to a time already past today starts tomorrow.
    if (m.starts_with("remind:") && MinuteOfDay() >= g_cfg.remindAt) g_remindedDay = g_today;
    if (m.starts_with("look:")) ApplyTheme();
    Push();
  } else if (m == "autostart:1" || m == "autostart:0") {
    if (!SetAutostart(m.back() == '1')) Toast("autostartFailed");
    Push();
  } else if (m == "folder") {
    OpenDataFolder();
  }
}

HRESULT OnPageMessage(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* e) {
  LPWSTR raw = nullptr;
  if (FAILED(e->TryGetWebMessageAsString(&raw)) || !raw) return S_OK;
  std::string m = Utf8(raw);
  CoTaskMemFree(raw);
  Defer([m = std::move(m)] { OnPage(m); });
  return S_OK;
}

// Only text fields get a context menu (cut, copy, paste); a right click elsewhere does nothing,
// as in a native app.
HRESULT OnContextMenu(ICoreWebView2*, ICoreWebView2ContextMenuRequestedEventArgs* e) {
  ComPtr<ICoreWebView2ContextMenuTarget> target;
  BOOL editable = FALSE;
  if (SUCCEEDED(e->get_ContextMenuTarget(&target))) target->get_IsEditable(&editable);
  if (!editable) e->put_Handled(TRUE);
  return S_OK;
}

// The page, decoded from the UTF-8 resource.
std::wstring LoadUi() {
  HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(kUiResource), RT_RCDATA);
  HGLOBAL mem = res ? LoadResource(nullptr, res) : nullptr;
  const char* p = mem ? static_cast<const char*>(LockResource(mem)) : nullptr;
  if (!p) return {};
  int n = (int)SizeofResource(nullptr, res);
  if (n >= 3 && std::memcmp(p, "\xEF\xBB\xBF", 3) == 0) {
    p += 3;
    n -= 3;
  }
  return Wide(std::string_view(p, n));
}

void OnController(HRESULT hr, ICoreWebView2Controller* raw) {
  if (SUCCEEDED(hr) && raw) {
    g_ctl = raw;
    g_ctl->get_CoreWebView2(&g_view);
  }
  if (!g_view) {
    Fatal(g_words->noWebView);
    DestroyWindow(g_hwnd);
    return;
  }
  ComPtr<ICoreWebView2Controller2> c2;
  if (SUCCEEDED(g_ctl.As(&c2))) c2->put_DefaultBackgroundColor({255, GetRValue(Bg()), GetGValue(Bg()), GetBValue(Bg())});
  ComPtr<ICoreWebView2Controller4> c4;
  if (SUCCEEDED(g_ctl.As(&c4))) c4->put_AllowExternalDrop(FALSE);  // a dropped file would replace the page

  ComPtr<ICoreWebView2Settings> s;
  if (SUCCEEDED(g_view->get_Settings(&s))) {
    s->put_AreDevToolsEnabled(FALSE);
    s->put_IsStatusBarEnabled(FALSE);
    s->put_IsZoomControlEnabled(FALSE);
    ComPtr<ICoreWebView2Settings3> s3;  // no F5, Ctrl+F, Ctrl+P...; copy and paste still work
    if (SUCCEEDED(s.As(&s3))) s3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
  }
  ComPtr<ICoreWebView2_11> v11;
  EventRegistrationToken token;
  if (SUCCEEDED(g_view.As(&v11)))
    v11->add_ContextMenuRequested(Callback<ICoreWebView2ContextMenuRequestedEventHandler>(OnContextMenu).Get(), &token);
  g_view->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(OnPageMessage).Get(), &token);

  RECT rc;
  GetClientRect(g_hwnd, &rc);
  g_ctl->put_Bounds(rc);
  g_view->NavigateToString(LoadUi().c_str());
  g_ctl->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

void NoRuntime() {
  Fatal(g_words->needRuntime);
  DestroyWindow(g_hwnd);
}

// Makes the WebView2 (environment, then controller) unless it is there or on its way.
void StartView() {
  if (g_ctl || g_viewPending) return;
  g_viewPending = true;
  const unsigned gen = ++g_viewGen;
  const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
      nullptr, g_dir.empty() ? nullptr : g_dir.c_str(), nullptr,
      Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
          [gen](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
            if (gen != g_viewGen) return S_OK;  // closed meanwhile
            if (SUCCEEDED(hr) && env) {
              g_env = env;
              hr = env->CreateCoreWebView2Controller(
                  g_hwnd, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                              [gen](HRESULT hr, ICoreWebView2Controller* c) -> HRESULT {
                                if (gen != g_viewGen) {
                                  if (c) c->Close();
                                  return S_OK;
                                }
                                g_viewPending = false;
                                OnController(hr, c);
                                return S_OK;
                              })
                              .Get());
            }
            if (FAILED(hr) || !env) {
              g_viewPending = false;
              NoRuntime();
            }
            return S_OK;
          })
          .Get());
  if (FAILED(hr)) {
    g_viewPending = false;
    NoRuntime();
  }
}

// Closes the WebView2: its processes end, and the app is down to this one.
void StopView() {
  ++g_viewGen;
  g_viewPending = false;
  if (g_ctl) g_ctl->Close();
  g_ctl.Reset();
  g_view.Reset();
  g_env.Reset();
}

void SavePlacement() {
  WINDOWPLACEMENT wp{sizeof wp};
  if (IsWindowVisible(g_hwnd) && GetWindowPlacement(g_hwnd, &wp)) SaveFile(L"window.bin", &wp, sizeof wp);
}

void ShowMain() {
  if (!IsWindowVisible(g_hwnd)) {
    ShowWindow(g_hwnd, g_showMax ? SW_SHOWMAXIMIZED : SW_SHOW);
    g_showMax = false;
  }
  if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
  SetForegroundWindow(g_hwnd);
  StartView();
}

// The close button: to the tray, the habits and the reminder still there.
void HideMain() {
  SavePlacement();
  ShowWindow(g_hwnd, SW_HIDE);
  StopView();
  if (!g_cfg.trayTipShown) {
    g_cfg.trayTipShown = true;
    SaveCfg();
    Notify(g_words->hereTitle, g_words->hereText);
  }
}

// A habit's line in the tray menu: its name ("&" doubled, or it would underline the next letter)
// and, after a tab (right-aligned), its streak.
std::wstring MenuLabel(const core::Habit& h) {
  std::wstring s;
  for (const wchar_t c : Wide(h.name)) {
    s += c;
    if (c == L'&') s += L'&';
  }
  if (const int n = core::CurrentStreak(h, g_today)) s += L"\t" + Fill(g_words->streak, {std::to_wstring(n)});
  return s;
}

// Both clicks open this: the habits, checked when done today (choosing one checks it off or
// back), then Open and Quit.
void TrayMenu(int x, int y) {
  Tick();
  HMENU m = CreatePopupMenu();
  for (size_t i = 0; i < g_data.habits.size(); i++) {
    const core::Habit& h = g_data.habits[i];
    AppendMenuW(m, MF_STRING | (core::DoneOn(h, g_today) ? MF_CHECKED : 0), kMenuHabit + i, MenuLabel(h).c_str());
  }
  if (g_data.habits.empty()) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, g_words->noHabits);
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING, kMenuOpen, g_words->open);
  AppendMenuW(m, MF_STRING, kMenuQuit, g_words->quit);
  SetMenuDefaultItem(m, kMenuOpen, FALSE);
  SetForegroundWindow(g_hwnd);  // so the menu closes when the user clicks elsewhere
  const UINT align = GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
  const UINT cmd = (UINT)TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | align, x, y,
                                          g_hwnd, nullptr);
  PostMessageW(g_hwnd, WM_NULL, 0, 0);
  DestroyMenu(m);
  if (cmd == kMenuOpen) ShowMain();
  if (cmd == kMenuQuit) DestroyWindow(g_hwnd);
  if (cmd >= kMenuHabit && cmd - kMenuHabit < g_data.habits.size()) {
    core::Habit& h = g_data.habits[cmd - kMenuHabit];
    core::SetDone(h, g_today, !core::DoneOn(h, g_today));
    SaveHabits();
    Push();
  }
}

LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  static const UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
  if (m == taskbarCreated && taskbarCreated) {  // Explorer restarted: the tray icon is gone
    TrayAdd();
    return 0;
  }
  switch (m) {
    case WM_APP_RUN: {
      const std::unique_ptr<std::function<void()>> f(reinterpret_cast<std::function<void()>*>(l));
      (*f)();
      return 0;
    }
    case WM_APP_TRAY:
      switch (LOWORD(l)) {
        case NIN_SELECT:
        case NIN_KEYSELECT:
        case WM_CONTEXTMENU: TrayMenu((short)LOWORD(w), (short)HIWORD(w)); break;
        case NIN_BALLOONUSERCLICK: ShowMain(); break;
      }
      return 0;
    case WM_APP_SHOW:
      ShowMain();
      return 0;
    case WM_TIMER:
      if (w == kTickTimer) Tick();
      return 0;
    case WM_TIMECHANGE:
      Tick();
      return 0;
    case WM_POWERBROADCAST:
      if (w == PBT_APMRESUMEAUTOMATIC) Tick();
      return TRUE;
    case WM_SETTINGCHANGE:  // Windows' light or dark mode changed: theme "auto" follows it
      if (l && lstrcmpW(reinterpret_cast<const wchar_t*>(l), L"ImmersiveColorSet") == 0) {
        const bool was = g_light;
        ApplyTheme();
        if (g_light != was) Push();
      }
      return 0;
    case WM_SIZE:
      if (g_ctl) {
        g_ctl->put_IsVisible(w != SIZE_MINIMIZED);
        RECT rc;
        GetClientRect(h, &rc);
        g_ctl->put_Bounds(rc);
      }
      return 0;
    case WM_MOVE:  // keeps the page's popups (a select's list, the time picker) by the window
      if (g_ctl) g_ctl->NotifyParentWindowPositionChanged();
      return 0;
    case WM_SETFOCUS:
      if (g_ctl) g_ctl->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
      return 0;
    case WM_GETMINMAXINFO: {
      const UINT dpi = GetDpiForWindow(h);
      RECT r{0, 0, Scale(kMinW, dpi), Scale(kMinH, dpi)};
      AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
      reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {r.right - r.left, r.bottom - r.top};
      return 0;
    }
    case WM_DPICHANGED: {
      const RECT* r = reinterpret_cast<const RECT*>(l);
      SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_CLOSE:
      HideMain();
      return 0;
    case WM_ENDSESSION:
      if (w) SavePlacement();
      return 0;
    case WM_DESTROY:
      SavePlacement();
      StopView();
      KillTimer(h, kTickTimer);
      Shell_NotifyIconW(NIM_DELETE, &g_nid);
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(h, m, w, l);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

  // One copy at a time: a second start shows the first one's window.
  CreateMutexW(nullptr, FALSE, kMutex);
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    if (HWND other = FindWindowW(kClass, nullptr)) {
      DWORD pid = 0;
      GetWindowThreadProcessId(other, &pid);
      AllowSetForegroundWindow(pid);
      PostMessageW(other, WM_APP_SHOW, 0, 0);
    }
    return 0;
  }
  if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
  const bool trayOnly = cmdLine && wcsstr(cmdLine, L"--tray");  // started with Windows

  g_dir = DataDir();
  if (!g_dir.empty()) {
    g_cfg = core::LoadSettings(ReadAll(g_dir + L"\\settings.txt"));
    g_data = core::LoadData(ReadAll(g_dir + L"\\habits.txt"));
  }
  g_words = &WordsFor(g_cfg.lang);
  g_today = Today();

  g_iconBig = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                GetSystemMetrics(SM_CYICON), 0);
  g_iconSmall = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                  GetSystemMetrics(SM_CYSMICON), 0);
  g_iconTodo = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(kTodoIcon), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                 GetSystemMetrics(SM_CYSMICON), 0);
  WNDCLASSEXW wc{sizeof wc};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = g_iconBig;
  wc.hIconSm = g_iconSmall;
  wc.lpszClassName = kClass;  // the background brush: ApplyTheme
  RegisterClassExW(&wc);

  // Centered in the primary monitor's work area, shrunk to fit it.
  const UINT dpi = GetDpiForSystem();
  RECT r{0, 0, Scale(kStartW, dpi), Scale(kStartH, dpi)};
  AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
  RECT work{0, 0, r.right - r.left, r.bottom - r.top};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  const int w = std::min<int>(r.right - r.left, work.right - work.left);
  const int h = std::min<int>(r.bottom - r.top, work.bottom - work.top);
  g_hwnd = CreateWindowExW(0, kClass, g_words->appName, WS_OVERLAPPEDWINDOW, work.left + (work.right - work.left - w) / 2,
                           work.top + (work.bottom - work.top - h) / 2, w, h, nullptr, nullptr, inst, nullptr);
  if (!g_hwnd) return 1;
  ApplyTheme();

  // Where it was last closed (Windows pulls it onto a screen if that one is gone), still hidden.
  const std::string place = g_dir.empty() ? std::string() : ReadAll(g_dir + L"\\window.bin");
  WINDOWPLACEMENT wp{};
  if (place.size() == sizeof wp) std::memcpy(&wp, place.data(), sizeof wp);
  if (wp.length == sizeof wp) {
    g_showMax = wp.showCmd == SW_SHOWMAXIMIZED;
    wp.showCmd = SW_HIDE;
    wp.flags = 0;
    SetWindowPlacement(g_hwnd, &wp);
  }

  TrayAdd();
  if (Autostart()) SetAutostart(true);  // follows the exe if it was moved
  SetTimer(g_hwnd, kTickTimer, kTickMs, nullptr);
  if (!trayOnly) ShowMain();

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return (int)msg.wParam;
}
