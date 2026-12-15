// The habits and settings, without any Windows API: days and streaks, habits.txt and settings.txt,
// the page's edits, and the state sent to the page. tests/core_test.cpp checks all of it.
#pragma once
#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace core {

constexpr size_t kMaxHabits = 20;   // the page's MAX_HABITS
constexpr size_t kMaxName = 60;     // characters (code points); the page's MAX_NAME
// The colors habits.txt kept as the numbers 0-5 before it kept "#rrggbb" (all in the page's
// PALETTE). The first is also a habit's color when its line has none that can be read.
constexpr const char* kOldColors[] = {"#3fb950", "#58a6ff", "#a371f7", "#f0883e", "#f778ba", "#e3b341"};

// ---------- days ----------
// A day is its number counted from 1970-01-01 (day 0), in local time: easy to step and compare.
// Howard Hinnant's days_from_civil / civil_from_days.
constexpr int DayNumber(int y, int m, int d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (unsigned)((153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1);
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int)doe - 719468;
}

struct Ymd {
  int y, m, d;
};

constexpr Ymd FromDayNumber(int z) {
  z += 719468;
  const int era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  const int d = (int)(doy - (153 * mp + 2) / 5 + 1);
  const int m = (int)(mp < 10 ? mp + 3 : mp - 9);
  return {(int)yoe + era * 400 + (m <= 2), m, d};
}

// "YYYY-MM-DD".
inline std::string Iso(int day) {
  const Ymd t = FromDayNumber(day);
  std::string s = "0000-00-00";
  auto put = [&](int at, int v, int n) {
    for (int i = n - 1; i >= 0; i--, v /= 10) s[at + i] = (char)('0' + v % 10);
  };
  put(0, t.y, 4);
  put(5, t.m, 2);
  put(8, t.d, 2);
  return s;
}

// "YYYY-MM-DD" (1900 on) to a day; false for anything else, a date that doesn't exist too.
inline bool ParseIso(std::string_view s, int& day) {
  if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
  int v[3] = {};
  const int at[3] = {0, 5, 8}, len[3] = {4, 2, 2};
  for (int k = 0; k < 3; k++) {
    for (int i = 0; i < len[k]; i++) {
      const char c = s[at[k] + i];
      if (c < '0' || c > '9') return false;
      v[k] = v[k] * 10 + (c - '0');
    }
  }
  if (v[0] < 1900 || v[1] < 1 || v[1] > 12 || v[2] < 1 || v[2] > 31) return false;
  const int n = DayNumber(v[0], v[1], v[2]);
  const Ymd back = FromDayNumber(n);
  if (back.m != v[1] || back.d != v[2]) return false;  // 2026-02-30
  day = n;
  return true;
}

// "HH:MM" to minutes after midnight; false for anything else.
inline bool ParseTime(std::string_view s, int& minutes) {
  if (s.size() != 5 || s[2] != ':') return false;
  for (const int i : {0, 1, 3, 4})
    if (s[i] < '0' || s[i] > '9') return false;
  const int h = (s[0] - '0') * 10 + (s[1] - '0'), m = (s[3] - '0') * 10 + (s[4] - '0');
  if (h > 23 || m > 59) return false;
  minutes = h * 60 + m;
  return true;
}

inline std::string FormatTime(int minutes) {
  const int h = minutes / 60, m = minutes % 60;
  return {(char)('0' + h / 10), (char)('0' + h % 10), ':', (char)('0' + m / 10), (char)('0' + m % 10)};
}

// ---------- small parsing ----------
// Splits `s` at the first `sep`: false if there is none.
inline bool Cut(std::string_view s, char sep, std::string_view& head, std::string_view& rest) {
  const size_t at = s.find(sep);
  if (at == std::string_view::npos) return false;
  head = s.substr(0, at);
  rest = s.substr(at + 1);
  return true;
}

// A non-negative decimal number of at most 9 digits.
inline bool ParseInt(std::string_view s, int& v) {
  if (s.empty() || s.size() > 9) return false;
  int n = 0;
  for (const char c : s) {
    if (c < '0' || c > '9') return false;
    n = n * 10 + (c - '0');
  }
  v = n;
  return true;
}

// "#rrggbb" (hex digits in either case) to `color`, lowercase; false for anything else.
inline bool ParseColor(std::string_view s, std::string& color) {
  if (s.size() != 7 || s[0] != '#') return false;
  std::string o = "#";
  for (size_t i = 1; i < s.size(); i++) {
    const char c = s[i];
    if (c >= 'A' && c <= 'F') o += (char)(c - 'A' + 'a');
    else if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) o += c;
    else return false;
  }
  color = std::move(o);
  return true;
}

// `s` as a JSON string, quotes included, appended to `o`.
inline void Json(std::string& o, std::string_view s) {
  static const char hex[] = "0123456789abcdef";
  o += '"';
  for (const char ch : s) {
    const unsigned char c = (unsigned char)ch;
    switch (c) {
      case '"': o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break;
      case '\r': o += "\\r"; break;
      case '\t': o += "\\t"; break;
      default:
        if (c < 0x20) {
          o += "\\u00";
          o += hex[c >> 4];
          o += hex[c & 15];
        } else {
          o += (char)c;
        }
    }
  }
  o += '"';
}

// A habit's name as kept: UTF-8, no control characters, no runs of spaces, no spaces at either
// end, at most kMaxName characters.
inline std::string CleanName(std::string_view s) {
  std::string o;
  size_t chars = 0;
  bool space = false;
  for (size_t i = 0; i < s.size(); i++) {
    const unsigned char c = (unsigned char)s[i];
    if (c <= 0x20 || c == 0x7F) {
      space = !o.empty();
      continue;
    }
    const bool lead = (c & 0xC0) != 0x80;  // starts a character
    if (lead && chars + (space ? 1 : 0) >= kMaxName) break;
    if (space) {
      o += ' ';
      chars++;
      space = false;
    }
    if (lead) chars++;
    o += (char)c;
  }
  return o;
}

// ---------- habits ----------
struct Habit {
  int id = 0;             // > 0, never reused while the habit exists
  std::string color = kOldColors[0];  // "#rrggbb", lowercase (ParseColor)
  std::string name;       // CleanName'd, UTF-8
  std::vector<int> days;  // the days it was done, ascending, each once
};

struct Data {
  std::vector<Habit> habits;  // in the user's order
};

inline bool DoneOn(const Habit& h, int day) { return std::binary_search(h.days.begin(), h.days.end(), day); }

inline void SetDone(Habit& h, int day, bool done) {
  const auto it = std::lower_bound(h.days.begin(), h.days.end(), day);
  const bool has = it != h.days.end() && *it == day;
  if (done && !has) h.days.insert(it, day);
  if (!done && has) h.days.erase(it);
}

// The days in a row up to today; while today isn't done yet, up to yesterday (the streak isn't
// broken before the day is over). Days after today don't count.
inline int CurrentStreak(const Habit& h, int today) {
  auto it = std::upper_bound(h.days.begin(), h.days.end(), today);
  if (it == h.days.begin()) return 0;
  int expect = *(it - 1);
  if (expect != today && expect != today - 1) return 0;
  int n = 0;
  while (it != h.days.begin() && *(it - 1) == expect) {
    --it;
    ++n;
    --expect;
  }
  return n;
}

inline int BestStreak(const Habit& h) {
  int best = 0, run = 0;
  for (size_t i = 0; i < h.days.size(); i++) {
    run = i && h.days[i] == h.days[i - 1] + 1 ? run + 1 : 1;
    best = std::max(best, run);
  }
  return best;
}

inline Habit* Find(Data& d, int id) {
  for (auto& h : d.habits)
    if (h.id == id) return &h;
  return nullptr;
}

inline int NextId(const Data& d) {
  int id = 0;
  for (const auto& h : d.habits) id = std::max(id, h.id);
  return id + 1;
}

// How many habits are done today.
inline int DoneToday(const Data& d, int today) {
  int n = 0;
  for (const auto& h : d.habits) n += DoneOn(h, today);
  return n;
}

// ---------- habits.txt ----------
// A "#" first line, then one line per habit in the user's order:
//   <id> TAB <#rrggbb> TAB <name> TAB <day> <day> ...    (days as YYYY-MM-DD, ascending)
// Reading skips what it can't make sense of: a line without an id, a repeated id, a bad day. A
// color 0-5 (as habits.txt had them before) is its kOldColors; a bad one is the first of those.
inline Data LoadData(std::string_view text) {
  Data d;
  while (!text.empty()) {
    const size_t nl = text.find('\n');
    std::string_view line = text.substr(0, nl);
    text = nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty() || line[0] == '#') continue;
    std::string_view id, color, name, days;
    int i = 0, old = 0;
    if (!Cut(line, '\t', id, line) || !ParseInt(id, i) || i <= 0 || Find(d, i)) continue;
    Habit h;
    h.id = i;
    if (Cut(line, '\t', color, line) && !ParseColor(color, h.color) && ParseInt(color, old) &&
        old < (int)std::size(kOldColors))
      h.color = kOldColors[old];
    if (!Cut(line, '\t', name, days)) {
      name = line;
      days = {};
    }
    h.name = CleanName(name);
    while (!days.empty()) {
      const size_t sp = days.find(' ');
      int day;
      if (ParseIso(days.substr(0, sp), day)) h.days.push_back(day);
      days = sp == std::string_view::npos ? std::string_view() : days.substr(sp + 1);
    }
    std::sort(h.days.begin(), h.days.end());
    h.days.erase(std::unique(h.days.begin(), h.days.end()), h.days.end());
    d.habits.push_back(std::move(h));
  }
  return d;
}

inline std::string SaveData(const Data& d) {
  std::string o = "# habit-tracker 2: id, color, name, days done\n";
  for (const auto& h : d.habits) {
    o += std::to_string(h.id) + '\t' + h.color + '\t' + h.name + '\t';
    for (size_t i = 0; i < h.days.size(); i++) {
      if (i) o += ' ';
      o += Iso(h.days[i]);
    }
    o += '\n';
  }
  return o;
}

// ---------- settings.txt ----------
// The page's look options (what each card shows, sizes, theme...): key=value pairs the page
// defines and checks; kept here as they come, sorted by key. Only "theme" means something here.
using Look = std::vector<std::pair<std::string, std::string>>;
constexpr size_t kMaxLook = 32;

struct Settings {
  std::string lang = "auto";  // auto (Windows' preferred language), en or zh-TW
  bool remind = true;         // the daily reminder
  int remindAt = 21 * 60;     // its time, minutes after midnight
  bool trayTipShown = false;  // the "still running in the tray" notification was shown once
  Look look;
};

inline bool IsLang(std::string_view v) { return v == "auto" || v == "en" || v == "zh-TW"; }

// A look key or value: 1 to 16 ASCII letters and digits.
inline bool IsLookWord(std::string_view s) {
  if (s.empty() || s.size() > 16) return false;
  for (const char c : s)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
  return true;
}

inline void SetLook(Look& l, std::string_view k, std::string_view v) {
  const auto it = std::lower_bound(l.begin(), l.end(), k,
                                   [](const auto& e, std::string_view key) { return std::string_view(e.first) < key; });
  if (it != l.end() && it->first == k) it->second = v;
  else l.insert(it, {std::string(k), std::string(v)});
}

// A look option's value; empty if it isn't set.
inline std::string_view LookOf(const Look& l, std::string_view k) {
  for (const auto& e : l)
    if (e.first == k) return e.second;
  return {};
}

// Whether the page's colors are light: look theme "light", or "auto" while Windows' apps are
// light; "dark" (the default) otherwise. The page decides the same way.
inline bool LightTheme(const Settings& s, bool windowsLight) {
  const std::string_view t = LookOf(s.look, "theme");
  return t == "light" || (t == "auto" && windowsLight);
}

// key=value lines; unknown keys and bad values are skipped (the default stays).
inline Settings LoadSettings(std::string_view text) {
  Settings s;
  while (!text.empty()) {
    const size_t nl = text.find('\n');
    std::string_view line = text.substr(0, nl);
    text = nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    std::string_view k, v;
    if (!Cut(line, '=', k, v)) continue;
    if (k == "lang" && IsLang(v)) s.lang = v;
    if (k == "remind" && (v == "0" || v == "1")) s.remind = v == "1";
    if (k == "remindAt") ParseTime(v, s.remindAt);
    if (k == "trayTip" && (v == "0" || v == "1")) s.trayTipShown = v == "1";
    if (k.starts_with("look.")) {  // look.<key>=<value>
      k.remove_prefix(5);
      if (IsLookWord(k) && IsLookWord(v) && (s.look.size() < kMaxLook || !LookOf(s.look, k).empty()))
        SetLook(s.look, k, v);
    }
  }
  return s;
}

inline std::string SaveSettings(const Settings& s) {
  std::string o = "lang=" + s.lang + "\nremind=" + (s.remind ? "1" : "0") + "\nremindAt=" + FormatTime(s.remindAt) +
                  "\ntrayTip=" + (s.trayTipShown ? "1" : "0") + "\n";
  for (const auto& [k, v] : s.look) o += "look." + k + '=' + v + '\n';
  return o;
}

// ---------- the page's messages ----------
// The edits of the habits (docs/PLAN.md lists them). True if `d` changed; false for a message
// that isn't one of these, or doesn't make sense (no such habit, a day after today...).
inline bool ApplyEdit(Data& d, std::string_view m, int today) {
  std::string_view verb, args, a, b, c;
  int id = 0, n = 0;
  if (!Cut(m, ':', verb, args)) return false;
  if (verb == "set") {  // set:<id>,<YYYY-MM-DD>,<1|0>
    int day;
    if (!Cut(args, ',', a, args) || !Cut(args, ',', b, c) || !ParseInt(a, id) || !ParseIso(b, day) || day > today ||
        (c != "1" && c != "0"))
      return false;
    Habit* h = Find(d, id);
    if (!h || DoneOn(*h, day) == (c == "1")) return false;
    SetDone(*h, day, c == "1");
    return true;
  }
  if (verb == "add") {  // add:<#rrggbb>,<name>
    Habit h;
    if (d.habits.size() >= kMaxHabits || !Cut(args, ',', a, b) || !ParseColor(a, h.color)) return false;
    h.name = CleanName(b);
    if (h.name.empty()) return false;
    h.id = NextId(d);
    d.habits.push_back(std::move(h));
    return true;
  }
  if (verb == "edit") {  // edit:<id>,<#rrggbb>,<name>
    std::string color;
    if (!Cut(args, ',', a, args) || !Cut(args, ',', b, c) || !ParseInt(a, id) || !ParseColor(b, color)) return false;
    Habit* h = Find(d, id);
    std::string name = CleanName(c);
    if (!h || name.empty()) return false;
    h->name = std::move(name);
    h->color = std::move(color);
    return true;
  }
  if (verb == "move") {  // move:<id>,<to>: to the place `to` (0: the top), the others closing up
    if (!Cut(args, ',', a, b) || !ParseInt(a, id) || !ParseInt(b, n)) return false;
    const auto it = std::find_if(d.habits.begin(), d.habits.end(), [&](const Habit& h) { return h.id == id; });
    if (it == d.habits.end() || n >= (int)d.habits.size()) return false;
    const auto to = d.habits.begin() + n;
    if (to == it) return false;
    if (to < it) std::rotate(to, it, it + 1);
    else std::rotate(it, it + 1, to + 1);
    return true;
  }
  if (verb == "delete") {  // delete:<id>
    if (!ParseInt(args, id)) return false;
    const auto it = std::find_if(d.habits.begin(), d.habits.end(), [&](const Habit& h) { return h.id == id; });
    if (it == d.habits.end()) return false;
    d.habits.erase(it);
    return true;
  }
  return false;
}

// The settings the page changes: lang:<auto|en|zh-TW>, remind:<1|0>,<HH:MM>,
// look:<key>=<value>,<key>=<value>... (all or none of them), look: (every look option back to
// the page's default). True if `s` changed.
inline bool ApplySetting(Settings& s, std::string_view m) {
  std::string_view verb, args, a, b;
  if (!Cut(m, ':', verb, args)) return false;
  if (verb == "look") {
    Look next;
    if (!args.empty()) {
      next = s.look;
      for (bool more = true; more;) {
        std::string_view pair = args, k, v;
        more = Cut(args, ',', pair, args);
        if (!Cut(pair, '=', k, v) || !IsLookWord(k) || !IsLookWord(v)) return false;
        SetLook(next, k, v);
      }
    }
    if (next.size() > kMaxLook || next == s.look) return false;
    s.look = std::move(next);
    return true;
  }
  if (verb == "lang") {
    if (!IsLang(args) || args == s.lang) return false;
    s.lang = args;
    return true;
  }
  if (verb == "remind") {
    int at;
    if (!Cut(args, ',', a, b) || (a != "1" && a != "0") || !ParseTime(b, at)) return false;
    if (s.remind == (a == "1") && s.remindAt == at) return false;
    s.remind = a == "1";
    s.remindAt = at;
    return true;
  }
  return false;
}

// Whether the daily reminder is due: on, its time reached, not yet shown today, something left.
inline bool RemindDue(const Settings& s, int minuteNow, bool shownToday, const Data& d, int today) {
  return s.remind && !shownToday && minuteNow >= s.remindAt && DoneToday(d, today) < (int)d.habits.size();
}

// ---------- the state sent to the page ----------
struct View {  // what StateJson takes besides the habits and settings
  int today;
  std::string_view version;
  std::string_view uiLang;  // the language the page speaks: en or zh-TW (lang "auto" resolved)
  bool autostart;
  bool light = false;       // LightTheme: the page's colors (theme "auto" resolved)
};

inline std::string StateJson(const Data& d, const Settings& s, const View& v) {
  std::string o = "{\"t\":\"state\",\"version\":";
  Json(o, v.version);
  o += ",\"today\":\"" + Iso(v.today) + "\",\"lang\":";
  Json(o, s.lang);
  o += ",\"uiLang\":";
  Json(o, v.uiLang);
  o += std::string(",\"remind\":") + (s.remind ? "true" : "false") + ",\"remindAt\":\"" + FormatTime(s.remindAt) +
       "\",\"autostart\":" + (v.autostart ? "true" : "false") + ",\"uiTheme\":\"" + (v.light ? "light" : "dark") +
       "\",\"look\":{";
  for (size_t i = 0; i < s.look.size(); i++) {
    if (i) o += ',';
    Json(o, s.look[i].first);
    o += ':';
    Json(o, s.look[i].second);
  }
  o += "},\"habits\":[";
  for (size_t i = 0; i < d.habits.size(); i++) {
    const Habit& h = d.habits[i];
    o += i ? ",{\"id\":" : "{\"id\":";
    o += std::to_string(h.id) + ",\"color\":";
    Json(o, h.color);
    o += ",\"name\":";
    Json(o, h.name);
    o += ",\"streak\":" + std::to_string(CurrentStreak(h, v.today)) + ",\"best\":" + std::to_string(BestStreak(h)) +
         ",\"total\":" + std::to_string(h.days.size()) + ",\"days\":[";
    for (size_t j = 0; j < h.days.size(); j++) {
      o += j ? ",\"" : "\"";
      o += Iso(h.days[j]) + '"';
    }
    o += "]}";
  }
  return o + "]}";
}

}  // namespace core
