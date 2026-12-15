# habit-tracker

Check off your daily habits and watch the streaks grow, on a GitHub-style heatmap. It sits in the
Windows tray, where one click checks off today. The interface is in English or Traditional Chinese:
it follows the top of your Windows preferred languages, or the one you pick in Settings.

- **One exe, nothing installed.** About 330 KB, using the WebView2 that ships with Windows 11.
- **Check off from the tray.** Click the tray icon for a menu of your habits, ticked when done
  today; choose one to check it off without opening the window. The icon turns from grey to green
  once every habit is done for the day.
- **Streaks and a heatmap.** Each habit shows its current and longest streak, its total, and the
  past year day by day. An overview shades each day by how many habits you did.
- **Fix the past.** Forgot to check off yesterday? Click that day on the heatmap.
- **Make it yours.** Full, Week or Compact in one click, or pick each part: the heatmap, the last
  7 days or nothing, which numbers show, the range, day size and shape, spacing, and a dark or
  light theme. See [docs/PLAN.md](docs/PLAN.md#appearance-header-button-with-sliders).
- **A daily reminder.** At the time you choose, a notification lists what is still left today.
- **Your data stays here.** Nothing goes online; the habits are a small text file on your computer.

## Use

1. Download `habit-tracker.exe` from [Releases](../../releases) and put it where it will stay,
   such as `%LOCALAPPDATA%\Programs\HabitTracker\`.
2. Run it and add a habit. Closing the window keeps it in the tray; Quit is in the tray icon's menu.
   To have it there after you sign in to Windows, turn on **Start with Windows** in Settings (⚙).

Windows SmartScreen may warn about an unknown publisher the first time, because the exe isn't
signed. Click "More info", then "Run anyway".

[docs/PLAN.md](docs/PLAN.md) describes every feature and setting.

Your habits and settings are in `%LOCALAPPDATA%\HabitTracker` (Settings › Open folder). To
uninstall, turn off Start with Windows, quit, then delete the exe and that folder.

**Requirements:** Windows 10 or 11 (x64) with the
[Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/).
Windows 11 already has it.

## Build

You need Visual Studio 2022 or later, or just the Build Tools, with the
**Desktop development with C++** workload. Then run:

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

The script downloads the WebView2 SDK from nuget.org into `third_party\` the first time, then
builds `out\habit-tracker.exe`. The window's page is [`src/ui.html`](src/ui.html), embedded in the
exe; [`src/main.cpp`](src/main.cpp) is the window, the tray icon and the reminder, and
[`src/core.h`](src/core.h) keeps the habits.

Tests: `node tests/core.test.js` (the page's logic) and
`powershell -ExecutionPolicy Bypass -File build.ps1 -Test` (`core.h`). GitHub runs both on every
push.
