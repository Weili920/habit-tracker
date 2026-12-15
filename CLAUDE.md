# 習慣打卡（habit-tracker）

每天打卡、看連續天數和像 GitHub 那樣的熱力圖；系統匣一鍵打卡，資料只存本機。功能與規則見 [docs/PLAN.md](docs/PLAN.md)。

## 結構
- `src/core.h`：純邏輯，不碰 Windows API：日期（從 1970-01-01 起算的天數）、連續天數、habits.txt／settings.txt 讀寫、頁面送來的編輯（`ApplyEdit`／`ApplySetting`）、提醒時機、送給頁面的 `StateJson`。`tests/core_test.cpp` 測它，能放這裡的邏輯就放這裡
  - 外觀選項（`Look`）C++ 只照存、不解讀，只看 `theme`（`LightTheme`：決定視窗底色、標題列）。新增外觀選項只改頁面：`LOOK` 加值、面板加 `data-look`／`data-v` 控制項（測試會對兩邊），C++ 不用動
- `src/main.cpp`：視窗、系統匣（選單打卡、圖示灰／綠）、每 20 秒的 `Tick`（換日、每日提醒）、開機啟動、單一執行個體
  - 習慣資料只在 C++（`g_data`）：視窗關著也要能從系統匣打卡、提醒，所以頁面只顯示和送編輯，連續天數也由 C++ 算好送過去
  - WebView2 只在視窗開著時存在（照 mvdis-watch）：關視窗＝`HideMain` 收進系統匣並 `StopView`
  - 頁面訊息一律 `Defer` 後才在 `OnPage` 處理；新增動詞兩邊（core.h／main.cpp 和頁面的 `send`）都要改，PLAN.md 的訊息格式一起改
- `src/ui.html`：介面
  - 純函式區是 `// ---------- core (pure: no DOM) ----------` 到 `// ---------- page ----------`，`tests/core.test.js` 測它
  - `MAX_HABITS`、`MAX_NAME` 要和 core.h 的 `kMaxHabits`、`kMaxName` 一致；`cleanName` 和 `core::CleanName` 規則一致
  - 習慣顏色是 `#rrggbb`（小寫，`parseHex`／`core::ParseColor`），只用在打卡鈕（`--c`），兩個主題都照原色；連續天數的字和打卡的格子用主題色，別再用 `--c`（淺色主題配淡色、深色主題配深色會看不見）。`PALETTE`（10 色系 × 5 深淺）只是色票；core.h 的 `kOldColors` 是舊版 habits.txt 的 0–5，要在 `NEW_COLORS` 最前面、順序一樣（測試會讀 core.h 對）
  - 深色 `:root` 和淺色 `html.light` 的 `--bg` 要和 main.cpp 的 `kBgDark`／`kBgLight` 一致；顏色一律用 CSS 變數，兩個主題都要給值（選色器的漸層、白框例外）
  - `metrics()`／`heatWeeks()` 寫死了 `#list`、`.card`（含 `.look-tight`）、`.wd` 的 padding／寬度，改 CSS 要一起改
  - 對話框用 `<dialog>`；Chromium 不理 dialog 的 `autofocus`，要自己 `focus()`
  - 拖曳排序：拖曳中（`drag` 不是 null，包括放開後歸位的 0.18 秒）`render()` 直接 return，結束時才重畫；放開時先在頁面把 `state.habits` 換好順序再送 `move`，不等 C++ 回傳
- `res/app.ico`（綠底白勾：exe、視窗、全部打完卡的系統匣）、`res/todo.ico`（灰底：還有沒打卡的），都由 `tools/make-icon.ps1` 產生
- 資料在 `%LOCALAPPDATA%\HabitTracker`：`habits.txt`、`habits.bak`、`settings.txt`、`window.bin`、`EBWebView\`

## 建置與驗證
- 建置 → `out\habit-tracker.exe`（約 330 KB）；視窗類別 `Weili920.HabitTracker`
- 測試：`node tests/core.test.js`、`build.ps1 -Test`（`tests/core_test.cpp`）
- headless 截圖：副本注入假的 `chrome.webview`，`postMessage('ready')` 時回一個 `state`（外觀放 `look`、`uiTheme`）；開完後呼叫 `openEdit(1)`、`$('settings-btn').click()`、`$('look-btn').click()`、`openMenu(...)` 造畫面。截選單要拿掉 `render()` 裡的 `closeMenu()` 和 resize 的 `closeMenu`
  - 頁面操作（不碰 exe）：headless Edge 加 `--remote-debugging-port` 開副本，CDP `Input.dispatchMouseEvent`／`Input.insertText`／`Input.dispatchKeyEvent` 操作，假的 `postMessage` 把送出的訊息存起來讀。文字欄按 Enter 時 Chromium 會先發 `change` 再送出表單（色碼欄踩過：要在 `blur` 還原，不能在 `change`）
- 實際 exe：遠端除錯操作頁面、`PostMessage` 叫出系統匣選單（見上層 CLAUDE.md），再看 `habits.txt`／`settings.txt`。測完刪掉 `%LOCALAPPDATA%\HabitTracker` 和 Run 機碼的 `HabitTracker`
  - 使用者自己也在用這個程式：`%LOCALAPPDATA%\HabitTracker` 已經有資料時，測試前先備份 `habits.txt`、`settings.txt`、`window.bin`，測完還原，不要刪
  - 關掉執行中的 exe（例如重建前）：`WM_CLOSE` 只會縮到系統匣，要 `PostMessage(WM_DESTROY)`（會存視窗位置、正常結束）

## 慣例
- 介面語言：英文和繁體中文（預設跟隨 Windows 慣用語言清單第一個，設定可切換），2026-12-15 決定
  - 頁面的字放 ui.html core 的 `WORDS`（兩種語言鍵要一致，測試會檢查），用 `tr()`；標記裡的字用 `data-t`／`data-ph`／`data-title`，`applyLanguage()` 重填
  - main.cpp 自己說的字（系統匣選單、提示、通知）放 `Words`（`kEnglish`／`kChinese`）
  - 程式名稱跟著語言：Habit Tracker／習慣打卡；app.rc 的 FileDescription 固定 Habit Tracker
