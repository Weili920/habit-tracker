# habit-tracker — plan

A daily check-in for a few habits: check them off from the window or the tray icon, and see each
habit's streaks and a GitHub-style heatmap of the past year. Everything stays on the computer.

## v0.1 (2026-12-15)

### Habits
- Up to 20 habits, in the order the user puts them. Each has a name (at most 60 characters; control
  characters become spaces, runs of spaces become one, ends trimmed) and a color (see Colors).
- New habit (header button, or the empty page's) opens a dialog with the name and color; Add is
  off while the name is empty. A habit's ⋯ menu has Edit… (the same dialog), Move up, Move down
  and Delete… (asks first, saying how many days of check-ins go with it).
- Habits are daily: a day is done or not. Days are local dates.

### Checking off
- Each habit's round button checks off today, or takes it back.
- Clicking a day on a habit's heatmap checks it off or takes it back, so a missed day can be
  fixed. Days after today can't be checked off.
- The tray menu does the same for today (see Tray).

### Streaks and stats
- Current streak: the days in a row up to today. While today isn't done yet it counts up to
  yesterday, so a streak isn't shown as broken before the day is over.
- Longest: the longest run of days in a row ever. In all: every day done.
- The header shows the date and how many habits are done today ("2 of 3 done today", "All 3 done
  today").

### Heatmap
- Weeks are columns with Sunday (or Monday, see Appearance) on top; the last column holds today,
  outlined. Up to 53 weeks (or the shorter range chosen), fewer when the window is narrow (at
  least 8, unless the range is shorter). Month names sit over the column where a month starts; the
  first column gets one only if the next is 3 or more columns away. Mon, Wed and Fri are labeled.
- A habit's done days are green, the All habits card's darkest green (its "all done"), for every
  habit; the last 7 days too. Hovering a day shows its date and whether it was done.
- With 2 or more habits, an "All habits" card on top shades each day by the share of habits done
  that day (4 greens: up to a quarter, half, three quarters, all), with a Less–More legend.

### Tray
- The icon is grey while something is left today (or there are no habits) and green once every
  habit is done; its tooltip says "2 of 3 done today", "All done today" or "No habits yet".
- A left or right click opens the menu: each habit (ticked when done today, its current streak on
  the right), then Open Habit Tracker and Quit. Choosing a habit checks it off for today or takes
  it back. Clicking a notification opens the window.
- Closing the window hides it to the tray and closes the WebView2 (a few MB left). The first time,
  a notification says it is still running. Starting the exe again shows the running copy's window.
  `--tray` (used by Start with Windows) starts without the window.
- The app looks for a new day every 20 s and when the clock or the power state changes: after
  midnight the icon turns grey again and the open page moves to the new day.

### Daily reminder
- On by default at 21:00. When the time is reached and some habit isn't done today, a
  notification (with the system's sound) lists those habits. At most once a day; nothing when
  every habit is done.
- If the app starts after the time, the reminder comes at the first check (within 20 s). Moving
  the time to one already past today, or turning it on then, starts it tomorrow.

### Settings (⚙)
- Language: Same as Windows (the top of the Windows preferred languages: Traditional Chinese for
  zh-Hant, zh-TW, zh-HK and zh-MO, English otherwise), English, or 繁體中文. The window title, the
  tray menu, tooltip and notifications follow it too.
- Start with Windows, in the tray: `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\HabitTracker`
  runs the exe with `--tray`. While it is on, each start rewrites it with the exe's current path.
- Daily reminder: on or off, and its time.
- Your data: Open folder opens `%LOCALAPPDATA%\HabitTracker` in Explorer. The version is shown at
  the bottom.

### Window
- Opens centered at 980×720 CSS px the first time, then where it was last closed (maximized too).
  The minimum size is 640×480. Dark or light (see Appearance). Browser behavior is off: no F5,
  Ctrl+F/P or zoom, no DevTools, file drops are ignored, and only text fields get a context menu.

### Files
- `%LOCALAPPDATA%\HabitTracker`, nothing next to the exe:
  - `habits.txt`: a `#` line, then one line per habit in order:
    `<id> TAB <#rrggbb> TAB <name> TAB <YYYY-MM-DD> <YYYY-MM-DD> ...` (days done, ascending).
    Reading skips lines without a valid id, repeated ids and bad dates. A color 0–5 (the files of
    `# habit-tracker 1` had those) is green, blue, purple, orange, pink or yellow of the middle
    row; one that can't be read is green. The file is written as `# habit-tracker 2` at the next
    change.
  - `habits.bak`: `habits.txt` as it was before the first change of each run.
  - `settings.txt`: `key=value` lines: `lang` (auto, en, zh-TW), `remind` (1/0), `remindAt`
    (HH:MM), `trayTip` (1 once the tray notification was shown), and `look.<key>=<value>` for each
    Appearance option set (sorted by key; keys and values of 1–16 letters and digits, at most 32).
    The app keeps these as they come and reads only `look.theme`; the page's `LOOK` lists the
    options and values, and puts the default in for one missing or unknown.
  - `window.bin` (the window's place) and `EBWebView\` (WebView2's cache).

## v0.2 (2026-12-15)

### Drag to reorder
- With 2 or more habits, a card can be dragged to another place: press anywhere on it but its
  buttons and heatmap days (the pointer is an open hand there) and move at least 4 px. The card
  follows the pointer, kept between the first and last habit, and the others slide aside; past
  another card's middle is past that card. Near the list's top or bottom edge it scrolls.
  Releasing settles the card into its place; Esc puts it back.

### Colors
- A habit's color is any `#rrggbb`. The New habit / Edit dialog offers 50: 10 hues across (red,
  orange, yellow, green, teal, cyan, blue, purple, pink, gray), each in 5 shades from light (top)
  to dark. The middle row holds the six colors habits had before, the row under it their old
  light-theme versions. Hovering one shows its name and code.
- Under them: a dot in the color chosen and its code. Typing a code (`#rrggbb` or `#rgb`, the `#`
  optional, either case) sets the color as soon as it is one; while it isn't, the field is
  outlined red and Add/Save is off (Enter too). Leaving the field writes the code out in full, or
  puts back the last good one.
- Custom shows or hides a picker: a square (saturation across, brightness up) and a hue bar under
  it. Press or drag on them, or focus one and use the arrow keys (1 step, 10 with Shift). A grey
  keeps the hue the picker had. The dialog opens with the picker shown when the habit's color
  isn't one of the 50.
- A habit's color is only on its round button (the ring, and the fill when done), as chosen in
  both themes; its streak and days done are in the theme's own colors (see Heatmap). The tick on
  a done habit's button is dark or white, whichever stands out more on the color (WCAG luminance
  over 0.19: dark).
- A new habit takes the first middle-row color no habit has (green, blue, purple, orange, pink,
  yellow, teal, red, cyan, gray), or the next one round when all are taken.

### Appearance (header button with sliders)
- A panel on the right of the window; the list behind it changes as soon as an option does.
  Clicking outside it, ✕ or Esc closes it. The options are kept in `settings.txt`.
- Presets on top set what is shown; the one matching the options is outlined (none when they
  match no preset). They leave the heatmap and style options alone:
  - Full (the default): the heatmap, all three numbers, the All habits card, roomy spacing.
  - Week: the last 7 days, streak and longest, the All habits card, roomy spacing.
  - Compact: no days, the streak only, no All habits card, tight spacing.
- Show:
  - Days done: Heatmap (under each habit), Last 7 days (beside each name, today last, each day
    under its weekday's letter; clicked like the heatmap's days), or Hidden.
  - Numbers: Streak, Longest, In all, each on or off.
  - All habits card on top: on or off; with Last 7 days it shows those 7 days. Never with Hidden
    (the box is off then).
- Heatmap (only while Days done is Heatmap; the group is dimmed otherwise):
  - Shows up to: 1 month (5 weeks), 3 months (13), 6 months (26), 1 year (53).
  - Weeks start on Sunday or Monday.
  - Month and weekday names: on or off (off gives the days the room).
- Style:
  - Day size: Small (9 px), Medium (11 px), Large (14 px) heatmap days; the last 7 days are 14,
    18 or 22 px.
  - Day shape: Square or Round.
  - Spacing: Roomy, or Tight (smaller cards, a name and its numbers on one line).
  - Theme: Dark (the default), Light, or Same as Windows (Windows' app mode, followed when it
    changes). The title bar and the window's background follow it; habits' buttons keep their colors
    (see Colors).
- Reset to default sets every option back (off while they are all at their defaults).

### Page ↔ app messages
- Page to app (strings): `ready`; `set:<id>,<YYYY-MM-DD>,<1|0>` (done or not that day);
  `add:<#rrggbb>,<name>`; `edit:<id>,<#rrggbb>,<name>` (refused without a color code);
  `move:<id>,<to>` (to place `to`, 0 the top;
  the habits in between close up); `delete:<id>`;
  `lang:<auto|en|zh-TW>`; `remind:<1|0>,<HH:MM>`; `look:<key>=<value>,<key>=<value>...` (set
  together, or none if one is bad); `look:` (every look option back to its default);
  `autostart:<1|0>`; `folder`. A name is last, so it may hold commas. Habit edits are
  `core::ApplyEdit`, settings `core::ApplySetting`.
- App to page (JSON, field `t`):
  - `state` (after `ready` and every change, from the page, the tray or a new day): `version`,
    `today` (YYYY-MM-DD), `lang` (the setting), `uiLang` (en or zh-TW, auto resolved), `remind`,
    `remindAt`, `autostart`, `uiTheme` (dark or light, theme auto resolved), `look` (an object of
    the look options set), and `habits`: each `id`, `color` (`#rrggbb`, lowercase), `name`,
    `streak`, `best`, `total` and `days` (YYYY-MM-DD, ascending). Streaks are computed in
    `core.h`, not the page.
  - `toast` with `key`: a word of the page's (`autostartFailed`, `saveFailed`).
