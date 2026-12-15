// Checks src/core.h. Run: powershell -ExecutionPolicy Bypass -File build.ps1 -Test
#include <cstdio>
#include <string>

#include "../src/core.h"

namespace {

int g_failed = 0, g_passed = 0;

void Check(bool ok, const char* what, int line) {
  if (ok) {
    g_passed++;
  } else {
    g_failed++;
    std::printf("FAIL line %d: %s\n", line, what);
  }
}
#define CHECK(x) Check((x), #x, __LINE__)

int Day(const char* iso) {
  int d = -1;
  core::ParseIso(iso, d);
  return d;
}

core::Habit MakeHabit(int id, std::initializer_list<const char*> days) {
  core::Habit h;
  h.id = id;
  h.name = "h" + std::to_string(id);
  for (const char* d : days) core::SetDone(h, Day(d), true);
  return h;
}

void Days() {
  CHECK(core::DayNumber(1970, 1, 1) == 0);
  CHECK(core::DayNumber(2000, 1, 1) == 10957);
  CHECK(core::DayNumber(1969, 12, 31) == -1);
  for (int n = -800; n < 30000; n += 7) {  // round trips, leap days included
    const core::Ymd t = core::FromDayNumber(n);
    if (core::DayNumber(t.y, t.m, t.d) != n) {
      CHECK(!"round trip");
      break;
    }
  }
  CHECK(core::Iso(0) == "1970-01-01");
  CHECK(core::Iso(Day("2026-12-15")) == "2026-12-15");
  CHECK(Day("2026-12-15") - Day("2026-01-01") == 348);
  CHECK((Day("2026-12-15") + 4) % 7 == 2);  // a Tuesday (0 is Sunday; day 0 was a Thursday)
  int d = 7;
  CHECK(core::ParseIso("2024-02-29", d) && core::Iso(d) == "2024-02-29");
  CHECK(!core::ParseIso("2026-02-29", d));
  CHECK(!core::ParseIso("2026-13-01", d));
  CHECK(!core::ParseIso("2026-1-01", d));
  CHECK(!core::ParseIso("2026/01/01", d));
  CHECK(!core::ParseIso("1899-12-31", d));
  CHECK(!core::ParseIso("", d));

  int m = -1;
  CHECK(core::ParseTime("21:00", m) && m == 1260);
  CHECK(core::ParseTime("00:00", m) && m == 0);
  CHECK(core::ParseTime("23:59", m) && m == 1439);
  CHECK(!core::ParseTime("24:00", m));
  CHECK(!core::ParseTime("9:00", m));
  CHECK(!core::ParseTime("09:60", m));
  CHECK(core::FormatTime(1260) == "21:00");
  CHECK(core::FormatTime(65) == "01:05");
}

void Names() {
  CHECK(core::CleanName("  Read   20\tpages \n") == "Read 20 pages");
  CHECK(core::CleanName("") == "");
  CHECK(core::CleanName(" \t\r\n") == "");
  CHECK(core::CleanName("讀書") == "讀書");
  std::string longName;
  for (int i = 0; i < 70; i++) longName += "字";  // 3 bytes each
  const std::string cut = core::CleanName(longName);
  CHECK(cut.size() == core::kMaxName * 3);
  std::string spaced;  // the 60th character is followed by a space: no space at the end
  for (size_t i = 0; i < core::kMaxName; i++) spaced += "a";
  CHECK(core::CleanName(spaced + " b") == spaced);
}

void Streaks() {
  const int today = Day("2026-12-15");
  core::Habit h = MakeHabit(1, {"2026-12-13", "2026-12-14", "2026-12-15"});
  CHECK(core::CurrentStreak(h, today) == 3);
  core::SetDone(h, today, false);
  CHECK(core::CurrentStreak(h, today) == 2);  // today still open: up to yesterday
  CHECK(core::CurrentStreak(h, today + 1) == 0);  // yesterday missed: broken
  core::SetDone(h, Day("2026-12-11"), true);
  CHECK(core::CurrentStreak(h, today) == 2);
  CHECK(core::BestStreak(h) == 2);
  core::SetDone(h, Day("2026-12-12"), true);
  CHECK(core::BestStreak(h) == 4);
  CHECK(core::CurrentStreak(h, today) == 4);
  core::SetDone(h, Day("2026-12-20"), true);  // after today: no part of the current streak
  CHECK(core::CurrentStreak(h, today) == 4);
  CHECK(core::CurrentStreak(MakeHabit(2, {}), today) == 0);
  CHECK(core::BestStreak(MakeHabit(2, {})) == 0);

  core::SetDone(h, today, true);
  core::SetDone(h, today, true);  // twice: still once
  CHECK(h.days.size() == 6);
  CHECK(std::is_sorted(h.days.begin(), h.days.end()));
}

void Files() {
  const core::Data d = core::LoadData(
      "# habit-tracker 1\r\n"
      "3\t1\tRead\t2026-12-15 2026-12-13 bad 2026-12-13 2026-02-30\r\n"  // a color as habits.txt 1 kept it
      "\r\n"
      "x\t0\tno id\t\n"
      "0\t0\tzero id\t\n"
      "3\t0\trepeated id\t\n"
      "7\t9\tcolor out of range\n"
      "8\t#A0B1C2\t  spaces  \t\n"
      "9\t#a0b1c\tshort color\t\n");
  CHECK(d.habits.size() == 4);
  CHECK(d.habits[0].id == 3 && d.habits[0].color == "#58a6ff" && d.habits[0].name == "Read");
  CHECK(d.habits[0].days.size() == 2 && d.habits[0].days[0] == Day("2026-12-13"));
  CHECK(d.habits[1].id == 7 && d.habits[1].color == "#3fb950" && d.habits[1].name == "color out of range");
  CHECK(d.habits[1].days.empty());
  CHECK(d.habits[2].name == "spaces" && d.habits[2].color == "#a0b1c2");
  CHECK(d.habits[3].color == "#3fb950");
  CHECK(core::NextId(d) == 10);

  const std::string text = core::SaveData(d);
  CHECK(text.find("3\t#58a6ff\tRead\t2026-12-13 2026-12-15\n") != std::string::npos);
  const core::Data again = core::LoadData(text);
  CHECK(core::SaveData(again) == text);
  CHECK(core::LoadData("").habits.empty());

  core::Settings s = core::LoadSettings("lang=zh-TW\nremind=0\nremindAt=07:30\ntrayTip=1\nother=1\n");
  CHECK(s.lang == "zh-TW" && !s.remind && s.remindAt == 450 && s.trayTipShown);
  CHECK(core::LoadSettings(core::SaveSettings(s)).remindAt == 450);
  CHECK(core::SaveSettings(core::LoadSettings(core::SaveSettings(s))) == core::SaveSettings(s));
  s = core::LoadSettings("lang=fr\nremind=yes\nremindAt=25:00\n");
  CHECK(s.lang == "auto" && s.remind && s.remindAt == 21 * 60 && !s.trayTipShown && s.look.empty());

  // Look options: kept sorted by key, bad keys and values skipped.
  s = core::LoadSettings("look.theme=light\nlook.history=none\nlook.bad key=1\nlook.x=a-b\nlook.=1\nlook.y=\n");
  CHECK(s.look.size() == 2 && s.look[0].first == "history" && s.look[1].first == "theme");
  CHECK(core::LookOf(s.look, "history") == "none" && core::LookOf(s.look, "range").empty());
  CHECK(core::SaveSettings(s).ends_with("trayTip=0\nlook.history=none\nlook.theme=light\n"));
  CHECK(core::LoadSettings(core::SaveSettings(s)).look == s.look);
  std::string many;
  for (int i = 0; i < 40; i++) many += "look.k" + std::to_string(i) + "=1\n";
  CHECK(core::LoadSettings(many).look.size() == core::kMaxLook);
}

void Edits() {
  const int today = Day("2026-12-15");
  core::Data d;
  CHECK(core::ApplyEdit(d, "add:#F0883E,  Run  ", today));
  CHECK(d.habits.size() == 1 && d.habits[0].id == 1 && d.habits[0].color == "#f0883e" && d.habits[0].name == "Run");
  CHECK(core::ApplyEdit(d, "add:#3fb950,Read, then sleep", today));  // a comma in the name
  CHECK(d.habits[1].id == 2 && d.habits[1].name == "Read, then sleep");
  CHECK(!core::ApplyEdit(d, "add:#3fb950,   ", today));
  CHECK(!core::ApplyEdit(d, "add:x,Name", today));
  CHECK(!core::ApplyEdit(d, "add:2,Name", today));  // a color as habits.txt 1 kept it
  CHECK(!core::ApplyEdit(d, "add:#3fb95,Name", today));
  CHECK(!core::ApplyEdit(d, "add:3fb950,Name", today));
  CHECK(!core::ApplyEdit(d, "add:#3fb95g,Name", today));
  CHECK(d.habits.size() == 2);
  CHECK(core::ApplyEdit(d, "add:#000000,Black", today) && d.habits[2].color == "#000000");

  CHECK(core::ApplyEdit(d, "set:1,2026-12-15,1", today));
  CHECK(core::DoneOn(d.habits[0], today));
  CHECK(!core::ApplyEdit(d, "set:1,2026-12-15,1", today));  // already done: no change
  CHECK(core::ApplyEdit(d, "set:1,2026-12-01,1", today));   // a past day
  CHECK(!core::ApplyEdit(d, "set:1,2026-12-16,1", today));  // tomorrow
  CHECK(!core::ApplyEdit(d, "set:9,2026-12-15,1", today));  // no such habit
  CHECK(!core::ApplyEdit(d, "set:1,2026-12-15,2", today));
  CHECK(core::ApplyEdit(d, "set:1,2026-12-15,0", today));
  CHECK(!core::DoneOn(d.habits[0], today) && d.habits[0].days.size() == 1);

  CHECK(core::ApplyEdit(d, "edit:2,#F778BA,Read 20 pages", today));
  CHECK(d.habits[1].name == "Read 20 pages" && d.habits[1].color == "#f778ba");
  CHECK(!core::ApplyEdit(d, "edit:2,#f778ba,", today));
  CHECK(!core::ApplyEdit(d, "edit:5,#f778ba,Name", today));
  CHECK(!core::ApplyEdit(d, "edit:2,4,Name", today));
  CHECK(d.habits[1].name == "Read 20 pages" && d.habits[1].color == "#f778ba");

  const auto order = [&] {
    std::string s;
    for (const auto& h : d.habits) s += (char)('0' + h.id);
    return s;
  };
  CHECK(!core::ApplyEdit(d, "move:1,0", today));  // already there
  CHECK(core::ApplyEdit(d, "move:1,1", today) && order() == "213");
  CHECK(core::ApplyEdit(d, "move:2,2", today) && order() == "132");  // down two
  CHECK(core::ApplyEdit(d, "move:2,0", today) && order() == "213");  // up two
  CHECK(!core::ApplyEdit(d, "move:1,3", today));   // past the end
  CHECK(!core::ApplyEdit(d, "move:1,-1", today));
  CHECK(!core::ApplyEdit(d, "move:9,0", today));   // no such habit
  CHECK(!core::ApplyEdit(d, "move:1,", today));
  CHECK(core::ApplyEdit(d, "move:1,0", today) && order() == "123");

  CHECK(core::ApplyEdit(d, "delete:1", today) && d.habits.size() == 2);
  CHECK(!core::ApplyEdit(d, "delete:1", today));
  CHECK(core::ApplyEdit(d, "add:#3fb950,Again", today) && d.habits.back().id == 4);  // ids aren't reused while 3 is there

  while (d.habits.size() < core::kMaxHabits) CHECK(core::ApplyEdit(d, "add:#3fb950,More", today));
  CHECK(!core::ApplyEdit(d, "add:#3fb950,One too many", today));
  CHECK(!core::ApplyEdit(d, "ready", today));
  CHECK(!core::ApplyEdit(d, "lang:en", today));

  core::Settings s;
  CHECK(core::ApplySetting(s, "lang:zh-TW") && s.lang == "zh-TW");
  CHECK(!core::ApplySetting(s, "lang:zh-TW"));
  CHECK(!core::ApplySetting(s, "lang:de"));
  CHECK(core::ApplySetting(s, "remind:0,08:15") && !s.remind && s.remindAt == 495);
  CHECK(!core::ApplySetting(s, "remind:0,08:15"));
  CHECK(!core::ApplySetting(s, "remind:1,8:15"));
  CHECK(!core::ApplySetting(s, "set:1,2026-12-15,1"));

  CHECK(!core::ApplySetting(s, "look:"));  // nothing to clear
  CHECK(core::ApplySetting(s, "look:history=week") && core::LookOf(s.look, "history") == "week");
  CHECK(!core::ApplySetting(s, "look:history=week"));
  CHECK(core::ApplySetting(s, "look:history=none,overview=0,density=compact") && s.look.size() == 3);
  CHECK(core::LookOf(s.look, "history") == "none" && s.look[0].first == "density");
  CHECK(!core::ApplySetting(s, "look:theme=light,bad=a b"));  // all or nothing
  CHECK(core::LookOf(s.look, "theme").empty());
  CHECK(!core::ApplySetting(s, "look:theme"));
  CHECK(!core::ApplySetting(s, "look:theme="));
  CHECK(!core::ApplySetting(s, "look:theme=light,"));
  CHECK(!core::ApplySetting(s, "look:=light"));
  CHECK(!core::ApplySetting(s, "look:abcdefghijklmnopq=1"));  // 17 letters
  CHECK(core::ApplySetting(s, "look:") && s.look.empty());
  core::Settings full;
  for (int i = 0; i < (int)core::kMaxLook; i++) CHECK(core::ApplySetting(full, "look:k" + std::to_string(i) + "=1"));
  CHECK(!core::ApplySetting(full, "look:one=more"));
  CHECK(core::ApplySetting(full, "look:k0=2"));  // a key it has

  core::Settings t;
  CHECK(!core::LightTheme(t, true));  // dark unless asked
  CHECK(core::ApplySetting(t, "look:theme=light") && core::LightTheme(t, false));
  CHECK(core::ApplySetting(t, "look:theme=auto") && core::LightTheme(t, true) && !core::LightTheme(t, false));
  CHECK(core::ApplySetting(t, "look:theme=dark") && !core::LightTheme(t, true));
}

void Reminder() {
  const int today = Day("2026-12-15");
  core::Data d;
  core::Settings s;  // on, 21:00
  CHECK(!core::RemindDue(s, 22 * 60, false, d, today));  // no habits
  core::ApplyEdit(d, "add:#3fb950,A", today);
  core::ApplyEdit(d, "add:#3fb950,B", today);
  CHECK(!core::RemindDue(s, 20 * 60 + 59, false, d, today));
  CHECK(core::RemindDue(s, 21 * 60, false, d, today));
  CHECK(!core::RemindDue(s, 21 * 60, true, d, today));
  core::ApplyEdit(d, "set:1,2026-12-15,1", today);
  CHECK(core::RemindDue(s, 23 * 60, false, d, today));  // B is left
  core::ApplyEdit(d, "set:2,2026-12-15,1", today);
  CHECK(!core::RemindDue(s, 23 * 60, false, d, today));  // all done
  CHECK(core::DoneToday(d, today) == 2);
  core::ApplyEdit(d, "set:2,2026-12-15,0", today);
  s.remind = false;
  CHECK(!core::RemindDue(s, 23 * 60, false, d, today));
}

void State() {
  const int today = Day("2026-12-15");
  core::Data d;
  core::ApplyEdit(d, "add:#58a6ff,Say \"hi\" \\ there", today);
  core::ApplyEdit(d, "set:1,2026-12-14,1", today);
  core::ApplyEdit(d, "set:1,2026-12-15,1", today);
  core::Settings s;
  const std::string j = core::StateJson(d, s, {today, "0.1.0", "en", true});
  CHECK(j.starts_with("{\"t\":\"state\",\"version\":\"0.1.0\",\"today\":\"2026-12-15\",\"lang\":\"auto\",\"uiLang\":\"en\""));
  CHECK(j.find("\"remind\":true,\"remindAt\":\"21:00\",\"autostart\":true,\"uiTheme\":\"dark\",\"look\":{},\"habits\"") !=
        std::string::npos);
  core::ApplySetting(s, "look:theme=light,history=week");
  CHECK(core::StateJson(d, s, {today, "0.1.0", "en", true, true})
            .find("\"uiTheme\":\"light\",\"look\":{\"history\":\"week\",\"theme\":\"light\"},\"habits\"") !=
        std::string::npos);
  CHECK(j.find("{\"id\":1,\"color\":\"#58a6ff\",\"name\":\"Say \\\"hi\\\" \\\\ there\"") != std::string::npos);
  CHECK(j.find("\"streak\":2,\"best\":2,\"total\":2,\"days\":[\"2026-12-14\",\"2026-12-15\"]}]}") != std::string::npos);
  CHECK(core::StateJson({}, s, {today, "0.1.0", "zh-TW", false}).ends_with("\"habits\":[]}"));
  std::string esc;
  core::Json(esc, std::string_view("\x01\n", 2));
  CHECK(esc == "\"\\u0001\\n\"");
}

}  // namespace

int main() {
  Days();
  Names();
  Streaks();
  Files();
  Edits();
  Reminder();
  State();
  std::printf("%d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}
