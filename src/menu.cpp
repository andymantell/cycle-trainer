#include "menu.h"

#include "ftp.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <cstdlib>

#include "biome.h"
#include "hr_zones.h"
#include "camera.h"
#include "ftp.h"
#include "qrcodegen.hpp"
#include "paths.h"
#include "results.h"
#include "route.h"
#include "rewards.h"
#include "graphics.h"
#include "legible.h"
#include "sound_settings.h"
#include "strava.h"
#include "strava_login.h"

namespace {
float K() { return GetScreenHeight() / 1080.0f; }
bool pressed(int key) { return IsKeyPressed(key) || IsKeyPressedRepeat(key); }
const Color kCard{255, 252, 245, 235}, kCardOn{255, 255, 255, 250};
// The ride screen: where its cards start, under the two group tabs.
const float kCardsTop = 282;
}  // namespace

void Menu::title(const std::string& t, const std::string& sub) {
  float k = K(), W = float(GetScreenWidth());
  hud_.titleBand();
  hud_.textOnScene(t, W / 2, 70 * k, 84 * k, WHITE, 1);
  hud_.textOnScene(sub, W / 2, 170 * k, 30 * k, {255, 255, 255, 235}, 1);
}

void Menu::hint(const std::string& h) {
  float k = K(), W = float(GetScreenWidth()), H = float(GetScreenHeight());
  float w = hud_.measure(h, 24 * k) + 60 * k;
  hud_.panel({W / 2 - w / 2, H - 80 * k, w, 50 * k});
  hud_.text(h, W / 2, H - 68 * k, 24 * k, kSoft, 1);
}

bool Menu::typeInto(std::string& s, size_t max, bool digitsOnly) {
  bool changed = false;
  for (int ch = GetCharPressed(); ch > 0; ch = GetCharPressed()) {
    bool ok = ch >= 32 && ch < 127 && s.size() < max;
    if (digitsOnly) ok = ok && ((ch >= '0' && ch <= '9') || ch == '.');
    if (ok) s.push_back(char(ch)), changed = true;
  }
  if (pressed(KEY_BACKSPACE) && !s.empty()) s.pop_back(), changed = true;
  return changed;
}

MenuResult Menu::frame() {
  switch (screen_) {
    case Screen::Profiles: profilesScreen(); break;
    case Screen::Edit: editScreen(); break;
    case Screen::Strava: stravaScreen(); break;
    case Screen::Workout: return workoutScreen();
    case Screen::History: historyScreen(); break;
    case Screen::Sound: soundScreen(); break;
    case Screen::Calibrate: calibrateScreen(); break;
    case Screen::Graphics: graphicsScreen(); break;
    case Screen::Benchmark: benchmarkScreen(); break;
    case Screen::WhatsNew: whatsNewScreen(); break;
    case Screen::Power: powerScreen(); break;
  }
  if (benchAsked_) {
    benchAsked_ = false;
    MenuResult r;
    r.benchmark = true;
    return r;
  }
  return {};
}

void Menu::planToday() {
  const Profile& p = profile();
  std::vector<RideSummary> rides = p.id.empty() ? std::vector<RideSummary>{} : loadRides(profiles_.ridesDir(p));
  const char* fake = std::getenv("TRAINER_NOW");  // screenshots: a fixed "now"
  today_ = suggestRide(rides, fake ? std::atol(fake) : long(std::time(nullptr)), p.ftp, p.young());
}

void Menu::openWorkout() {
  screen_ = Screen::Workout;
  mode_ = profile().lastCard;
  cursor_ = 0;
  planToday();
}

void Menu::show(int screen) {
  screen_ = Screen(screen);
  rides_.clear();  // a ride may have been added since
  if (screen_ == Screen::Calibrate) startCalibration();
  newsAt_ = 0, newsScroll_ = 0;
  mode_ = profile().lastCard;
  cursor_ = 0;
  if (screen_ == Screen::Workout) planToday();
  if (screen_ == Screen::History) {
    const Profile& p = profile();
    history_ = p.id.empty() ? std::vector<RideSummary>{} : loadRides(profiles_.ridesDir(p));
    const char* fake = std::getenv("TRAINER_NOW");  // screenshots: a fixed "now"
    now_ = fake ? std::atol(fake) : long(std::time(nullptr));
    weekList_ = recentWeeks(history_, p.ftp, now_, 12, p.weeklyGoal);
    trend_ = trainingTrend(history_, p.ftp, now_, 84);
    streak_ = weekStreak(history_, now_, p.weeklyGoal);
    bests_ = p.id.empty() ? Bests{} : loadBests(profiles_.ridesDir(p));
    if (bests_.longest.value <= 0) seedBests(bests_, history_);
    std::reverse(history_.begin(), history_.end());
    tab_ = Weeks;
  }
}

namespace {
// A five-pointed star, for a week that met its goal.
void drawStar(Vector2 c, float r, Color col) {
  Vector2 pts[10];
  for (int i = 0; i < 10; i++) {
    float a = -PI / 2 + float(i) * PI / 5, rr = i % 2 ? r * 0.45f : r;
    pts[i] = {c.x + std::cos(a) * rr, c.y + std::sin(a) * rr};
  }
  for (int i = 0; i < 10; i++) DrawTriangle(c, pts[(i + 1) % 10], pts[i], col);
}
std::string hoursText(float seconds) {
  int m = int(std::lround(seconds / 60));
  char b[24];
  if (m < 60) std::snprintf(b, sizeof b, "%d min", m);
  else std::snprintf(b, sizeof b, "%dh%02d", m / 60, m % 60);
  return b;
}
const Color kFatigue{236, 120, 60, 255}, kBarOff{160, 176, 196, 255};
}  // namespace

void Menu::historyScreen() {
  float k = K(), W = float(GetScreenWidth());
  const Profile& p = profile();
  float total = 0, km = 0;
  for (auto& r : history_) total += r.seconds, km += r.distance / 1000;
  char sub[128];
  std::snprintf(sub, sizeof sub, "%zu ride%s  \xC2\xB7  %.0f km  \xC2\xB7  %s in the saddle", history_.size(),
                history_.size() == 1 ? "" : "s", double(km), clockText(total).c_str());
  title(p.name + "'s rides", history_.empty() ? "None yet: they appear here once ridden" : sub);

  // The tabs: the weeks, the list of rides, the personal bests, and (under
  // 14) the stickers.
  const int nt = p.young() ? 4 : 3;
  if (tab_ >= nt) tab_ = Weeks;
  if (IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_RIGHT)) tab_ = (tab_ + 1) % nt, cursor_ = 0;
  if (IsKeyPressed(KEY_LEFT)) tab_ = (tab_ + nt - 1) % nt, cursor_ = 0;
  const char* tabs[] = {"Weeks", "Rides", "Bests", "Stickers"};
  float tbw = 220 * k, tbh = 50 * k, ty = 216 * k, tx = W / 2 - (float(nt) * tbw + float(nt - 1) * 16 * k) / 2;
  Vector2 mouse = GetMousePosition();
  for (int i = 0; i < nt; i++) {
    Rectangle r{tx + float(i) * (tbw + 16 * k), ty, tbw, tbh};
    bool on = i == tab_;
    if (CheckCollisionPointRec(mouse, r) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) tab_ = i, cursor_ = 0;
    hud_.panel(r, on ? kAccent : kCard);
    hud_.text(tabs[i], r.x + tbw / 2, r.y + 9 * k, 30 * k, on ? WHITE : kInk, 1);
  }
  if (tab_ == Weeks) weeksView();
  else if (tab_ == Rides) ridesTable();
  else if (tab_ == BestsTab) bestsView();
  else stickersView();
  if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_R)) {
    screen_ = Screen::Profiles;
    cursor_ = profiles_.last;
  }
}

void Menu::weeksView() {
  float k = K(), W = float(GetScreenWidth());
  const Profile& p = profile();
  const bool young = p.young(), adult = !young;
  const int goal = p.weeklyGoal;
  const WeekSummary& wk = weekList_.back();
  const TrainingState& now = trend_.back();

  // The tiles: this week, the streak, then load numbers (adults) or this
  // week's time and distance (young riders).
  const int nt = adult ? 5 : 4;
  float tw = (adult ? 300 : 380) * k, th = 180 * k, gap = 24 * k;
  float x0 = W / 2 - (float(nt) * tw + float(nt - 1) * gap) / 2, y0 = 300 * k;
  auto tile = [&](int i, const std::string& big, const std::string& sub, const char* label, Color bigCol = kInk) {
    Rectangle r{x0 + float(i) * (tw + gap), y0, tw, th};
    hud_.panel(r);
    hud_.text(big, r.x + tw / 2, r.y + 18 * k, 60 * k, bigCol, 1);
    if (!sub.empty()) hud_.text(sub, r.x + tw / 2, r.y + 92 * k, 24 * k, kSoft, 1);
    hud_.text(label, r.x + tw / 2, r.y + 140 * k, 20 * k, kSoft, 1);
    return r;
  };
  {
    std::string big = goal > 0 ? std::to_string(wk.rides) + " of " + std::to_string(goal) : std::to_string(wk.rides);
    Rectangle r = tile(0, big, "", goal > 0 ? "RIDES THIS WEEK" : "RIDES THIS WEEK (NO GOAL SET)",
                       wk.goalMet ? kAccent : kInk);
    // A dot a day, Monday first, filled on the days ridden; today ringed.
    const char* letters = "MTWTFSS";
    int today = int((now_ - wk.start) / 86400);
    float dr = 15 * k, step = std::min(40 * k, (tw - 40 * k) / 7), dx0 = r.x + tw / 2 - step * 3;
    for (int d = 0; d < 7; d++) {
      Vector2 c{dx0 + float(d) * step, r.y + 108 * k};
      if (wk.days[d]) DrawCircleV(c, dr, kAccent);
      else DrawCircleV(c, dr, {0, 0, 0, 22});
      if (d == today) DrawRing(c, dr + 2 * k, dr + 5 * k, 0, 360, 24, kInk);
      std::string l(1, letters[d]);
      hud_.text(l, c.x, c.y - 10 * k, 18 * k, wk.days[d] ? WHITE : kSoft, 1);
    }
  }
  {
    std::string sub = goal <= 0 ? "Set a goal in Edit" : streak_ == 0 ? "Meet the goal to start one"
                                                    : streak_ == 1 ? "week" : "weeks in a row";
    Rectangle r = tile(1, std::to_string(streak_), sub, "WEEK STREAK");
    if (streak_ > 0) drawStar({r.x + tw / 2 + hud_.measure(std::to_string(streak_), 60 * k) / 2 + 30 * k, r.y + 52 * k},
                              20 * k, {245, 190, 40, 255});
  }
  if (adult) {
    char b[3][16];
    std::snprintf(b[0], 16, "%d", int(std::lround(now.fitness)));
    std::snprintf(b[1], 16, "%d", int(std::lround(now.fatigue)));
    const int form = int(std::lround(now.form()));
    std::snprintf(b[2], 16, form == 0 ? "%d" : "%+d", form);
    tile(2, b[0], "Load, last 6 weeks", "FITNESS", kAccent);
    tile(3, b[1], "Load, last week", "FATIGUE", kFatigue);
    tile(4, b[2], formWord(now.form()), "FORM");
  } else {
    char b[16];
    std::snprintf(b, 16, "%.1f km", double(wk.distance / 1000));
    tile(2, hoursText(wk.seconds), "", "TIME THIS WEEK");
    tile(3, b, "", "DISTANCE THIS WEEK");
  }

  // The charts: time each week, and (adults) fitness and fatigue by day.
  float full = float(nt) * tw + float(nt - 1) * gap, cy = 520 * k, ch = 400 * k;
  float bw = adult ? (full - gap) * 0.5f : full;
  {
    Rectangle pr{x0, cy, bw, ch};
    hud_.panel(pr);
    hud_.text("Time each week", pr.x + 24 * k, pr.y + 16 * k, 28 * k, kInk);
    if (goal > 0) {
      drawStar({pr.x + pr.width - 230 * k, pr.y + 32 * k}, 13 * k, {245, 190, 40, 255});
      hud_.text("goal met", pr.x + pr.width - 210 * k, pr.y + 18 * k, 22 * k, kSoft);
    }
    const int n = int(weekList_.size());
    float hi = 3600;
    for (auto& w : weekList_) hi = std::max(hi, w.seconds);
    float base = pr.y + ch - 50 * k, span = ch - 150 * k, slot = (pr.width - 48 * k) / float(n);
    for (int i = 0; i < n; i++) {
      const WeekSummary& w = weekList_[size_t(i)];
      float bx = pr.x + 24 * k + float(i) * slot, h = w.seconds / hi * span;
      Rectangle bar{bx + slot * 0.18f, base - h, slot * 0.64f, h};
      if (h > 0) DrawRectangleRec(bar, w.goalMet ? kAccent : kBarOff);
      else DrawRectangleRec({bar.x, base - 2 * k, bar.width, 2 * k}, kBarOff);
      if (w.seconds > 0) hud_.text(hoursText(w.seconds), bx + slot / 2, base - h - 26 * k, 18 * k, kSoft, 1);
      if (w.goalMet) drawStar({bx + slot / 2, base - h - 42 * k}, 11 * k, {245, 190, 40, 255});
      if (young || i % 2 == (n - 1) % 2) {
        char d[24] = "";
        std::time_t t = std::time_t(w.start);
        if (i == n - 1) std::snprintf(d, sizeof d, "This week");
        else if (std::tm* lt = std::localtime(&t)) std::strftime(d, sizeof d, "%e %b", lt);
        hud_.text(d, bx + slot / 2, base + 10 * k, 18 * k, i == n - 1 ? kInk : kSoft, 1);
      }
    }
  }
  if (adult) {
    Rectangle pr{x0 + bw + gap, cy, bw, ch};
    hud_.panel(pr);
    hud_.text("Fitness and fatigue", pr.x + 24 * k, pr.y + 16 * k, 28 * k, kInk);
    float lx = pr.x + pr.width - 300 * k;
    DrawRectangleRec({lx, pr.y + 30 * k, 24 * k, 6 * k}, kAccent);
    hud_.text("fitness", lx + 32 * k, pr.y + 18 * k, 22 * k, kSoft);
    DrawRectangleRec({lx + 140 * k, pr.y + 30 * k, 24 * k, 6 * k}, kFatigue);
    hud_.text("fatigue", lx + 172 * k, pr.y + 18 * k, 22 * k, kSoft);
    float hi = 30;
    for (auto& t : trend_) hi = std::max({hi, t.fitness, t.fatigue});
    hi *= 1.1f;
    float gx = pr.x + 60 * k, gw = pr.width - 84 * k, base = pr.y + ch - 50 * k, span = ch - 130 * k;
    for (float v : {0.0f, hi / 2, hi}) {
      float y = base - v / hi * span;
      DrawLineEx({gx, y}, {gx + gw, y}, 1 * k, {0, 0, 0, 30});
      hud_.text(std::to_string(int(std::lround(v))), gx - 10 * k, y - 11 * k, 18 * k, kSoft, -1);
    }
    const size_t n = trend_.size();
    auto pt = [&](size_t i, float v) { return Vector2{gx + gw * float(i) / float(n - 1), base - v / hi * span}; };
    for (size_t i = 1; i < n; i++) {
      DrawLineEx(pt(i - 1, trend_[i - 1].fatigue), pt(i, trend_[i].fatigue), 3 * k, kFatigue);
      DrawLineEx(pt(i - 1, trend_[i - 1].fitness), pt(i, trend_[i].fitness), 4 * k, kAccent);
    }
    hud_.text("12 weeks ago", gx, base + 10 * k, 18 * k, kSoft);
    hud_.text("Today", gx + gw, base + 10 * k, 18 * k, kSoft, -1);
  }
  hint("Tab: rides, then bests   Esc: back");
}

void Menu::ridesTable() {
  float k = K(), W = float(GetScreenWidth());
  const bool load = !profile().young();
  const float ftp = profile().ftp;
  const int shown = 11, n = int(history_.size());
  int maxTop = std::max(0, n - shown);
  if (pressed(KEY_DOWN)) cursor_ = std::min(maxTop, cursor_ + 1);
  if (pressed(KEY_UP)) cursor_ = std::max(0, cursor_ - 1);
  cursor_ = std::clamp(cursor_ - int(GetMouseWheelMove()), 0, maxTop);
  std::vector<const char*> heads{"When", "Ride", "Time", "Distance", "Climbing", "Average", "Normalised", "Heart", "Felt"};
  std::vector<float> cols{0, 270, 560, 700, 860, 1010, 1160, 1320, 1470};
  if (load) {
    heads.insert(heads.end() - 2, "Load");
    cols = {0, 250, 520, 650, 800, 950, 1090, 1250, 1350, 1480};
  }
  const int nc = int(heads.size());
  float tw = 1640 * k, x0 = W / 2 - tw / 2, y0 = 300 * k, rh = 54 * k;
  hud_.panel({x0 - 20 * k, y0 - 16 * k, tw + 40 * k, (std::min(n, shown) + 1) * rh + 30 * k}, kCard);
  for (int c = 0; c < nc; c++) hud_.text(heads[size_t(c)], x0 + cols[size_t(c)] * k + 16 * k, y0, 24 * k, kSoft);
  for (int i = 0; i < std::min(shown, n - cursor_); i++) {
    const RideSummary& r = history_[size_t(cursor_ + i)];
    float y = y0 + float(i + 1) * rh;
    char when[48] = "";
    std::time_t t = std::time_t(r.start);
    if (std::tm* lt = std::localtime(&t)) std::strftime(when, sizeof when, "%a %e %b %H:%M", lt);
    char v[7][32];
    std::snprintf(v[0], 32, "%s", clockText(r.seconds).c_str());
    std::snprintf(v[1], 32, "%.1f km", double(r.distance / 1000));
    std::snprintf(v[2], 32, "%d m", int(std::lround(r.climbed)));
    std::snprintf(v[3], 32, "%d W", int(std::lround(r.avgPower)));
    std::snprintf(v[4], 32, "%d W", int(std::lround(r.normPower)));
    std::snprintf(v[5], 32, "%d", int(std::lround(rideLoad(r, ftp))));
    std::snprintf(v[6], 32, "%s", feelName(r.feel));
    char hr[32] = "-";
    if (r.avgHeartRate > 0) std::snprintf(hr, sizeof hr, "%d bpm", int(std::lround(r.avgHeartRate)));
    std::vector<std::string> cells{when, r.workout, v[0], v[1], v[2], v[3], v[4], hr, v[6]};
    if (load) cells.insert(cells.end() - 2, v[5]);
    for (int c = 0; c < nc; c++) hud_.text(cells[size_t(c)], x0 + cols[size_t(c)] * k + 16 * k, y + 6 * k, 28 * k, kInk);
  }
  hint(n > shown ? "Up/Down: scroll   Tab: bests   Esc: back" : "Tab: bests   Esc: back");
}

void Menu::bestsView() {
  float k = K(), W = float(GetScreenWidth());
  const Bests& b = bests_;
  auto day = [](long when) {
    char d[32] = "";
    std::time_t t = std::time_t(when);
    if (when > 0)
      if (std::tm* lt = std::localtime(&t)) std::strftime(d, sizeof d, "%e %b %Y", lt);
    return std::string(d);
  };
  // The numbers, as tiles: power over four lengths of time, the longest
  // ride and the most climbing.
  const float tw = 250 * k, th = 150 * k, gap = 20 * k, x0 = W / 2 - (6 * tw + 5 * gap) / 2, y0 = 296 * k;
  for (int i = 0; i < 6; i++) {
    const Best& v = i < kBestCount ? b.power[i] : i == 4 ? b.longest : b.climbed;
    char val[32] = "-";
    if (v.value > 0) {
      if (i < kBestCount) std::snprintf(val, sizeof val, "%d W", int(std::lround(v.value)));
      else if (i == 4) std::snprintf(val, sizeof val, "%.1f km", double(v.value / 1000));
      else std::snprintf(val, sizeof val, "%d m", int(std::lround(v.value)));
    }
    std::string label = i < kBestCount ? std::string(bestLabel(i)) + " POWER" : i == 4 ? "LONGEST RIDE" : "MOST CLIMBING";
    for (char& ch : label) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    Rectangle r{x0 + float(i) * (tw + gap), y0, tw, th};
    hud_.panel(r, kCard);
    hud_.text(val, r.x + tw / 2, r.y + 16 * k, 54 * k, kInk, 1);
    hud_.text(label, r.x + tw / 2, r.y + 82 * k, 20 * k, kSoft, 1);
    hud_.text(day(v.when), r.x + tw / 2, r.y + 110 * k, 20 * k, kSoft, 1);
  }
  // The fastest time up each climb, the latest ridden first.
  const int shown = 8, n = int(b.climbs.size());
  int maxTop = std::max(0, n - shown);
  if (pressed(KEY_DOWN)) cursor_ = std::min(maxTop, cursor_ + 1);
  if (pressed(KEY_UP)) cursor_ = std::max(0, cursor_ - 1);
  cursor_ = std::clamp(cursor_ - int(GetMouseWheelMove()), 0, maxTop);
  const float cw = 1560 * k, cx = W / 2 - cw / 2, cy = 486 * k, rh = 52 * k;
  hud_.panel({cx - 20 * k, cy - 16 * k, cw + 40 * k, (std::max(1, std::min(n, shown)) + 1) * rh + 30 * k}, kCard);
  const char* heads[] = {"Climb", "Best time", "Height gained", "Difficulty", "When"};
  const float cols[] = {0, 620, 860, 1100, 1300};
  for (int c = 0; c < 5; c++) hud_.text(heads[c], cx + cols[c] * k + 16 * k, cy, 24 * k, kSoft);
  if (n == 0) hud_.text("No climbs yet: reach a summit and its time goes here", cx + 16 * k, cy + rh + 6 * k, 28 * k, kSoft);
  for (int i = 0; i < std::min(shown, n - cursor_); i++) {
    const ClimbTime& c = b.climbs[size_t(n - 1 - cursor_ - i)];
    float y = cy + float(i + 1) * rh;
    std::string cells[] = {c.name, clockText(c.seconds), std::to_string(int(std::lround(c.metres))) + " m",
                           std::to_string(c.difficulty) + "%", day(c.when)};
    for (int col = 0; col < 5; col++) hud_.text(cells[col], cx + cols[col] * k + 16 * k, y + 6 * k, 28 * k, kInk);
  }
  hint(n > shown ? "Up/Down: scroll   Tab: weeks   Esc: back  \xC2\xB7  ride a route again to race your ghost"
                 : "Tab: weeks   Esc: back  \xC2\xB7  ride a route again to race your ghost");
}

const std::vector<RideSummary>& Menu::ridesOf(const Profile& p) {
  auto it = rides_.find(p.id);
  if (it == rides_.end())
    it = rides_.emplace(p.id, p.id.empty() ? std::vector<RideSummary>{} : loadRides(profiles_.ridesDir(p))).first;
  return it->second;
}

void Menu::stickersView() {
  float k = K(), W = float(GetScreenWidth());
  const Profile& p = profile();
  const auto& rides = ridesOf(p);
  const Progress pr = progress(rides, p.weeklyGoal);
  const std::vector<int> got = earned(pr);
  const auto& all = allStickers();
  char head[96];
  std::snprintf(head, sizeof head, "%zu of %zu stickers  \xC2\xB7  for riding, not for going fast", got.size(), all.size());
  hud_.textOnPill(head, W / 2, 282 * k, 24 * k);
  // A column for each kind, its stickers top to bottom, easiest first.
  const int kinds = 6;
  const float cw = 290 * k, gap = 20 * k, x0 = W / 2 - (kinds * cw + (kinds - 1) * gap) / 2, y0 = 324 * k, rh = 100 * k;
  for (int c = 0; c < kinds; c++) {
    float x = x0 + float(c) * (cw + gap);
    hud_.panel({x, y0, cw, 46 * k + 6 * rh}, kCard);
    hud_.text(kindName(StickerKind(c)), x + cw / 2, y0 + 10 * k, 28 * k, kSoft, 1);
    int row = 0;
    for (size_t i = 0; i < all.size(); i++) {
      if (int(all[i].kind) != c) continue;
      const bool have = std::find(got.begin(), got.end(), int(i)) != got.end();
      float y = y0 + 46 * k + float(row++) * rh;
      drawSticker(all[i], {x + 54 * k, y + rh / 2}, 38 * k, have, hud_);
      hud_.text(all[i].name, x + 106 * k, y + 22 * k, 28 * k, have ? kInk : kSoft);
      std::string how;
      if (!have) {
        // How far along.
        float v = pr.of(all[i].kind);
        char b[48];
        switch (all[i].kind) {
          case StickerKind::Rides: std::snprintf(b, sizeof b, "%d of %d", int(v), int(all[i].goal)); break;
          case StickerKind::Distance: std::snprintf(b, sizeof b, "%.0f of %.0f km", double(v), double(all[i].goal)); break;
          case StickerKind::Climbing: std::snprintf(b, sizeof b, "%d of %d m", int(v), int(all[i].goal)); break;
          case StickerKind::Hours: std::snprintf(b, sizeof b, "%.1f of %d hours", double(v), int(all[i].goal)); break;
          default: std::snprintf(b, sizeof b, "best so far: %d", int(v)); break;
        }
        how = b;
      }
      hud_.text(have ? "Got it!" : how, x + 106 * k, y + 58 * k, 20 * k, have ? kAccent : kSoft);
    }
  }
  hint(std::string("Tab: weeks   Esc: back   \xC2\xB7   ") + (p.weeklyGoal > 0 ? "Weeks in a row: meeting the weekly goal of " +
       std::to_string(p.weeklyGoal) + (p.weeklyGoal == 1 ? " ride" : " rides") : std::string("Weeks in a row: a ride each week")));
}

void Menu::weekStrip(float y) {
  float k = K(), W = float(GetScreenWidth());
  const char* fake = std::getenv("TRAINER_NOW");  // screenshots: a fixed "now"
  const WeekView v = thisWeek(ridesOf(profile()), fake ? std::atol(fake) : long(std::time(nullptr)), profile().weeklyGoal);
  const float pw = 1280 * k, ph = 150 * k, x0 = W / 2 - pw / 2;
  hud_.panel({x0, y, pw, ph}, kCard);
  static const char* names[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
  const float dw = 92 * k, dx0 = x0 + 30 * k;
  const Color ride = kJerseys[profile().jersey].colour, rest{120, 170, 220, 255};
  for (int i = 0; i < 7; i++) {
    float cx = dx0 + float(i) * dw + dw / 2, cy = y + 66 * k;
    DayMark m = v.days[i];
    bool today = m == DayMark::Today || m == DayMark::RestToday;
    hud_.text(names[i], cx, y + 10 * k, 22 * k, today ? kInk : kSoft, 1);
    if (m == DayMark::Ride) {
      DrawCircleV({cx, cy}, 26 * k, ride);
      // A tick.
      DrawLineEx({cx - 12 * k, cy}, {cx - 3 * k, cy + 10 * k}, 6 * k, WHITE);
      DrawLineEx({cx - 3 * k, cy + 10 * k}, {cx + 13 * k, cy - 10 * k}, 6 * k, WHITE);
    } else if (m == DayMark::Rest || m == DayMark::RestToday) {
      DrawCircleV({cx, cy}, 26 * k, rest);
      DrawCircleV({cx - 2 * k, cy}, 14 * k, WHITE);  // a little moon
      DrawCircleV({cx + 5 * k, cy - 4 * k}, 12 * k, rest);
    } else {
      DrawRing({cx, cy}, 23 * k, 26 * k, 0, 360, 40, {170, 176, 186, 255});
    }
    if (today) DrawRing({cx, cy}, 30 * k, 34 * k, 0, 360, 40, kAccent);
    const char* label = m == DayMark::Ride ? "Ride" : m == DayMark::Rest ? "Rest" : m == DayMark::RestToday ? "Rest day" : today ? "Today" : "";
    hud_.text(label, cx, y + 100 * k, 20 * k, kSoft, 1);
  }
  float tx = dx0 + 7 * dw + 30 * k;
  char b[64];
  std::snprintf(b, sizeof b, "This week: %d ride%s, %d rest day%s", v.rides, v.rides == 1 ? "" : "s", v.rests,
                v.rests == 1 ? "" : "s");
  hud_.text(b, tx, y + 26 * k, 30 * k, kInk);
  // The message can be long: split it at the first full stop or colon past halfway.
  std::string msg = v.message, more;
  if (hud_.measure(msg, 24 * k) > x0 + pw - tx - 20 * k) {
    size_t cut = msg.find_first_of(".:!", msg.size() / 3);
    if (cut != std::string::npos && cut + 2 < msg.size()) more = msg.substr(cut + 2), msg = msg.substr(0, cut + 1);
  }
  const bool restToday = std::find(std::begin(v.days), std::end(v.days), DayMark::RestToday) != std::end(v.days);
  hud_.text(msg, tx, y + 72 * k, 24 * k, restToday ? kInk : kSoft);
  if (!more.empty()) hud_.text(more, tx, y + 104 * k, 24 * k, kSoft);
}

void Menu::soundScreen() {
  if (!mix_) {
    screen_ = Screen::Profiles;
    return;
  }
  float k = K(), W = float(GetScreenWidth());
  title("Sound", "Every sound is made by the game itself as you ride");
  sfx::Mix& m = *mix_;
  enum { On, Master, Ambient, Bike, Game, Done, Count };
  if (pressed(KEY_DOWN) || pressed(KEY_TAB)) cursor_ = std::min(Count - 1, cursor_ + 1);
  if (pressed(KEY_UP)) cursor_ = std::max(0, cursor_ - 1);
  float* levels[] = {nullptr, &m.master, &m.ambient, &m.bike, &m.game};
  int dir = (pressed(KEY_RIGHT) ? 1 : 0) - (pressed(KEY_LEFT) ? 1 : 0);
  if (cursor_ == On && (dir != 0 || IsKeyPressed(KEY_SPACE))) m.muted = !m.muted;
  if (cursor_ >= Master && cursor_ <= Game && dir != 0) {
    float& v = *levels[cursor_];
    v = std::clamp(std::round(v * 10 + float(dir)) / 10, 0.0f, 1.0f);
  }
  const char* labels[] = {"Sound", "Volume", "Ambient", "Bike", "Game", ""};
  const char* about[] = {"", "", "wind, water, birds, animals", "tyres, chain, freewheel, gears",
                         "menus, interval beeps, summit, crowds", ""};
  float cw = 1000 * k, rh = 92 * k, x = W / 2 - cw / 2, y0 = 260 * k;
  hud_.panel({x - 20 * k, y0 - 20 * k, cw + 40 * k, Count * rh + 30 * k}, kCard);
  Vector2 mouse = GetMousePosition();
  for (int i = 0; i < Count; i++) {
    float y = y0 + float(i) * rh;
    Rectangle row{x, y, cw, rh - 10 * k};
    if (CheckCollisionPointRec(mouse, row) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) cursor_ = i;
    if (i == cursor_) DrawRectangleRounded(row, 0.3f, 8, {31, 143, 214, 40});
    hud_.text(labels[i], x + 24 * k, y + 12 * k, 34 * k, kInk);
    hud_.text(about[i], x + 24 * k, y + 52 * k, 22 * k, kSoft);
    if (i == On) {
      hud_.text(m.muted ? "<  Off  >" : "<  On  >", x + 420 * k, y + 18 * k, 36 * k, m.muted ? kSoft : kInk);
    } else if (i == Done) {
      hud_.text("Done", x + cw / 2, y + 18 * k, 36 * k, kAccent, 1);
    } else {
      float v = *levels[i];
      Rectangle bar{x + 420 * k, y + 28 * k, 420 * k, 26 * k};
      DrawRectangleRounded(bar, 0.5f, 8, {0, 0, 0, 30});
      if (v > 0) DrawRectangleRounded({bar.x, bar.y, bar.width * v, bar.height}, 0.5f, 8, m.muted ? Color{150, 150, 150, 255} : kAccent);
      hud_.text(std::to_string(int(std::lround(v * 100))) + "%", bar.x + bar.width + 30 * k, y + 16 * k, 34 * k, kInk);
    }
  }
  hint("Up/Down: choose   Left/Right: change   M: mute while riding   Esc: done");
  if (IsKeyPressed(KEY_ESCAPE) || (IsKeyPressed(KEY_ENTER) && cursor_ == Done)) {
    saveSoundSettings(soundDir_, m);
    screen_ = Screen::Profiles;
    cursor_ = profiles_.last;
  }
}

void Menu::graphicsScreen() {
  if (!graphics_) {
    if (overRide_) closeRideGraphics();
    else screen_ = Screen::Profiles;
    return;
  }
  float k = K(), W = float(GetScreenWidth());
  title("Graphics", overRide_ ? "For this computer  \xC2\xB7  your ride carries on behind" : "For this computer, whoever rides");
  Quality* quality_ = &graphics_->quality;
  const std::vector<GraphicsRow> rows = graphicsRows(overRide_);
  const int Count = int(rows.size());
  cursor_ = std::clamp(cursor_, 0, Count - 1);
  if (pressed(KEY_DOWN) || pressed(KEY_TAB)) cursor_ = std::min(Count - 1, cursor_ + 1);
  if (pressed(KEY_UP)) cursor_ = std::max(0, cursor_ - 1);
  GraphicsRow at = rows[size_t(cursor_)];
  int dir = (pressed(KEY_RIGHT) ? 1 : 0) - (pressed(KEY_LEFT) ? 1 : 0);
  if (at == GraphicsRow::Quality && dir != 0) *quality_ = Quality(std::clamp(int(*quality_) + dir, 0, kQualityCount - 1));
  if (at == GraphicsRow::Shading && dir != 0) graphics_->smooth = dir > 0;
  const char* about[] = {"For a computer that struggles: fewer pixels and trees", "For an older laptop, with light antialiasing",
                         "For a faster computer: sharper shadows, smoother edges, more detail"};
  float cw = 1000 * k, rh = 92 * k, x = W / 2 - cw / 2, y0 = 260 * k;
  hud_.panel({x - 20 * k, y0 - 20 * k, cw + 40 * k, float(Count) * rh + 80 * k}, kCard);
  Vector2 mouse = GetMousePosition();
  for (int i = 0; i < Count; i++) {
    float y = y0 + float(i) * rh;
    Rectangle row{x, y, cw, rh - 10 * k};
    if (CheckCollisionPointRec(mouse, row) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) cursor_ = i;
    if (i == cursor_) DrawRectangleRounded(row, 0.3f, 8, {31, 143, 214, 40});
    GraphicsRow r = rows[size_t(i)];
    if (r == GraphicsRow::Quality) {
      hud_.text("Quality", x + 24 * k, y + 12 * k, 34 * k, kInk);
      hud_.text(about[int(*quality_)], x + 24 * k, y + 52 * k, 22 * k, kSoft);
      hud_.text(std::string("<  ") + qualityName(*quality_) + "  >", x + 720 * k, y + 18 * k, 36 * k, kInk);
    } else if (r == GraphicsRow::Shading) {
      hud_.text("Hills", x + 24 * k, y + 12 * k, 34 * k, kInk);
      hud_.text(graphics_->smooth ? "Smooth, rolling land; trees and houses stay low-poly" : "Flat low-poly facets, as the game was made",
                x + 24 * k, y + 52 * k, 22 * k, kSoft);
      hud_.text(graphics_->smooth ? "<  Smooth  >" : "<  Flat  >", x + 720 * k, y + 18 * k, 36 * k, kInk);
    } else if (r == GraphicsRow::Benchmark) {
      hud_.text("Benchmark", x + 24 * k, y + 12 * k, 34 * k, kInk);
      hud_.text("A ride through the heaviest places, timing every frame: about " +
                    std::to_string(int(std::lround(benchTourSeconds() / 60 + 0.5f))) + " minutes",
                x + 24 * k, y + 52 * k, 22 * k, kSoft);
      hud_.text("Enter: run", x + 720 * k, y + 18 * k, 36 * k, i == cursor_ ? kAccent : kSoft);
    } else {
      hud_.text(overRide_ ? "Back to the ride" : "Done", x + cw / 2, y + 18 * k, 36 * k, kAccent, 1);
    }
  }
  hud_.text(graphicsNote(overRide_), W / 2, y0 + float(Count) * rh + 8 * k, 22 * k, kSoft, 1);
  at = rows[size_t(cursor_)];
  if (overRide_) hint("Left/Right: change   Up/Down: choose   Esc or G: back to the ride");
  else hint("Left/Right: change   Up/Down: choose   Enter: run the benchmark   Esc: done");
  bool enter = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
  // G toggles it mid-ride, but not on the frame whose G opened it.
  bool openedNow = rideOpening_;
  rideOpening_ = false;
  if (enter && at == GraphicsRow::Benchmark) {
    saveGraphicsSettings(graphicsDir_, *graphics_);
    benchAsked_ = true;
  } else if (IsKeyPressed(KEY_ESCAPE) || (enter && at == GraphicsRow::Done) || (overRide_ && !openedNow && IsKeyPressed(KEY_G))) {
    saveGraphicsSettings(graphicsDir_, *graphics_);
    if (overRide_) {
      closeRideGraphics();
    } else {
      screen_ = Screen::Profiles;
      cursor_ = profiles_.last;
    }
  }
}

void Menu::openRideGraphics() {
  if (!graphics_ || overRide_) return;
  overRide_ = true, rideOpening_ = true;
  menuScreen_ = screen_, menuCursor_ = cursor_;
  screen_ = Screen::Graphics;
  cursor_ = 0;
}

void Menu::closeRideGraphics() {
  if (!overRide_) return;
  overRide_ = false;
  screen_ = menuScreen_, cursor_ = menuCursor_;
}

void Menu::rideGraphicsFrame() {
  if (overRide_) graphicsScreen();
}

// The benchmark's results: each place, then the whole ride.
void Menu::benchmarkScreen() {
  float k = K(), W = float(GetScreenWidth());
  const BenchReport& r = bench_;
  title("Benchmark", r.setup + (r.finished ? "" : "  \xC2\xB7  stopped part way"));
  float cw = 1240 * k, rh = 50 * k, x = W / 2 - cw / 2, y0 = 240 * k;
  size_t n = std::max<size_t>(r.legs.size(), 1);
  hud_.panel({x - 20 * k, y0 - 20 * k, cw + 40 * k, float(n) * rh + 200 * k}, kCard);
  // Columns: the place, its average fps, then average / 95th / worst frame times.
  float cFps = x + 720 * k, cAvg = x + 880 * k, cP95 = x + 1030 * k, cWorst = x + 1220 * k;
  hud_.text("fps", cFps, y0 - 6 * k, 22 * k, kSoft, -1);
  hud_.text("average", cAvg, y0 - 6 * k, 22 * k, kSoft, -1);
  hud_.text("95th", cP95, y0 - 6 * k, 22 * k, kSoft, -1);
  hud_.text("worst frame", cWorst, y0 - 6 * k, 22 * k, kSoft, -1);
  auto ms = [](float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f ms", v);
    return std::string(b);
  };
  int slow = r.slowest();
  if (r.legs.empty()) hud_.text("Nothing timed", x + 24 * k, y0 + 26 * k, 30 * k, kSoft);
  for (size_t i = 0; i < r.legs.size(); i++) {
    const BenchStats& s = r.legs[i].stats;
    float y = y0 + 26 * k + float(i) * rh;
    Color col = int(i) == slow ? Color{196, 84, 40, 255} : kInk;
    hud_.text(r.legs[i].name, x + 24 * k, y, 30 * k, col);
    hud_.text(std::to_string(int(std::lround(s.fps))), cFps, y, 30 * k, col, -1);
    hud_.text(ms(s.avgMs), cAvg, y, 30 * k, col, -1);
    hud_.text(ms(s.p95Ms), cP95, y, 30 * k, col, -1);
    hud_.text(ms(s.worstMs), cWorst, y, 30 * k, col, -1);
  }
  float y = y0 + 40 * k + float(n) * rh;
  DrawRectangle(int(x), int(y), int(cw), std::max(1, int(2 * k)), {0, 0, 0, 40});
  const BenchStats& a = r.all;
  char big[96];
  std::snprintf(big, sizeof big, "%.0f fps on average", a.fps);
  hud_.text(a.frames ? big : "No frames timed", x + 24 * k, y + 20 * k, 48 * k, kAccent);
  if (a.frames) {
    char sub[200];
    int m = std::snprintf(sub, sizeof sub, "%.1f ms a frame   \xC2\xB7   95th %.1f ms   \xC2\xB7   worst %.1f ms", a.avgMs, a.p95Ms, a.worstMs);
    if (a.gpuMs >= 0) std::snprintf(sub + m, sizeof sub - size_t(m), "   \xC2\xB7   GPU %.1f ms", a.gpuMs);
    hud_.text(sub, x + 24 * k, y + 84 * k, 26 * k, kSoft);
    if (slow >= 0) hud_.text("Slowest: " + r.legs[size_t(slow)].name, x + cw - 24 * k, y + 32 * k, 26 * k, {196, 84, 40, 255}, -1);
  }
  hint("Enter: run it again   Esc: back to Graphics   Saved in benchmark.txt");
  if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
    benchAsked_ = true;
  } else if (IsKeyPressed(KEY_ESCAPE)) {
    show(7);
    cursor_ = 2;  // on Benchmark
  }
}

void Menu::startCalibration() {
  cal_ = Calibration{};
  calLogged_ = Calibration::Step::Failed;
  if (trainer_) trainer_->stopSpinDown();
  if (calLog_) std::fclose(calLog_);
  std::string dir = profiles_.dir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  calLog_ = std::fopen((dir + "/calibrate.txt").c_str(), "w");
  if (calLog_) std::fprintf(calLog_, "calibration, %s\n", trainer_ ? trainer_->status().c_str() : "no trainer (--fake)");
}

// The spin-down, step by step, with the speed and a bar for each step.
// Everything the trainer said goes to calibrate.txt too.
void Menu::calibrateScreen() {
  float k = K(), W = float(GetScreenWidth());
  title("Calibrate the trainer", "A spin-down: speed up, then coast to a stop. Best after 10 minutes' riding.");
  Calibration::Input in;
  in.t = GetTime();
  if (trainer_) {
    in.live = trainer_->live();
    in.speedKmh = trainer_->speedKmh();
    in.watts = trainer_->power();
    in.spin = trainer_->spinDown();
    if (cal_.update(in)) trainer_->startSpinDown();
    if (calLog_) {
      for (auto& line : trainer_->takeLog()) std::fprintf(calLog_, "%8.1f  [ble] %s\n", in.t, line.c_str());
    }
  }
  const bool none = !trainer_;
  const Calibration::Step st = cal_.step();
  if (calLog_ && st != calLogged_) {
    std::fprintf(calLog_, "%8.1f  %s: %s (speed %.1f km/h, %.0f W)\n", in.t, cal_.title().c_str(), cal_.detail().c_str(),
                 in.speedKmh, in.watts);
    std::fflush(calLog_);
    calLogged_ = st;
  }
  const bool over = none || st == Calibration::Step::Done || st == Calibration::Step::Failed;
  float cw = 1100 * k, x = W / 2 - cw / 2, y0 = 270 * k, h = 470 * k;
  hud_.panel({x, y0, cw, h}, kCard);
  hud_.text(none ? "No trainer" : cal_.title(), W / 2, y0 + 40 * k, 60 * k,
            st == Calibration::Step::Coast ? Color{214, 60, 40, 255} : kInk, 1);
  hud_.text(none ? "The game was started with --fake, so there's no trainer to calibrate." : cal_.detail(), W / 2,
            y0 + 130 * k, 30 * k, kSoft, 1);
  if (!over) {
    char buf[64];
    if (cal_.speedKmh() >= 0) std::snprintf(buf, sizeof buf, "%.1f km/h", cal_.speedKmh());
    else std::snprintf(buf, sizeof buf, "-- km/h");
    hud_.text(buf, W / 2, y0 + 200 * k, 110 * k, kInk, 1);
    if (st == Calibration::Step::SpeedUp) {
      std::snprintf(buf, sizeof buf, "target %.0f km/h", cal_.targetKmh());
      hud_.text(buf, W / 2, y0 + 330 * k, 28 * k, kSoft, 1);
    }
    Rectangle bar{x + 150 * k, y0 + 390 * k, cw - 300 * k, 30 * k};
    DrawRectangleRounded(bar, 0.5f, 8, {0, 0, 0, 30});
    if (cal_.progress() > 0) DrawRectangleRounded({bar.x, bar.y, bar.width * cal_.progress(), bar.height}, 0.5f, 8, kAccent);
  } else if (!none) {
    hud_.text("Saved to " + profiles_.dir() + "/calibrate.txt", W / 2, y0 + 330 * k, 24 * k, kSoft, 1);
  }
  hint(over && !none ? "Enter: try again   Esc: back" : "Esc: back");
  if (over && !none && IsKeyPressed(KEY_ENTER)) startCalibration();
  if (IsKeyPressed(KEY_ESCAPE)) {
    if (trainer_) trainer_->stopSpinDown();
    if (calLog_) std::fclose(calLog_), calLog_ = nullptr;
    screen_ = Screen::Profiles;
    cursor_ = profiles_.last;
  }
}

// Shut down, restart or close the game (the kiosk only: setPower). Nothing
// is mid-ride here, and profiles and settings are saved as they change, so
// the game can close straight away; main then asks logind.
void Menu::powerScreen() {
  float k = K(), W = float(GetScreenWidth());
  title("Switch off?", "Everything is saved");
  struct Row {
    const char* name;
    const char* sub;
  };
  const Row rows[] = {{"Shut down", "Turn the laptop off"},
                      {"Restart", "Turn it off and on again"},
                      {"Close the game", "Leave it on, at the text screen"}};
  const int n = 3;
  if (pressed(KEY_DOWN)) cursor_ = std::min(n - 1, cursor_ + 1);
  if (pressed(KEY_UP)) cursor_ = std::max(0, cursor_ - 1);
  float cw = 760 * k, ch = 104 * k, x = W / 2 - cw / 2, y0 = 250 * k;
  Vector2 mouse = GetMousePosition();
  bool click = false;
  for (int i = 0; i < n; i++) {
    Rectangle r{x, y0 + i * (ch + 18 * k), cw, ch};
    bool hover = CheckCollisionPointRec(mouse, r);
    if (hover && (GetMouseDelta().x != 0 || GetMouseDelta().y != 0)) cursor_ = i;
    if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) cursor_ = i, click = true;
    bool on = i == cursor_;
    hud_.panel(r, on ? kCardOn : kCard);
    if (on) DrawRectangleRoundedLinesEx(r, 0.28f, 8, 4 * k, kAccent);
    hud_.text(rows[i].name, r.x + 36 * k, r.y + 14 * k, 44 * k, i == 0 ? kAccent : kInk);
    hud_.text(rows[i].sub, r.x + 36 * k, r.y + 64 * k, 24 * k, kSoft);
  }
  hint("Enter: choose   Esc: back");
  if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || click) {
    power = cursor_ == 0 ? PowerAction::ShutDown : cursor_ == 1 ? PowerAction::Restart : PowerAction::None;
    quit = true;
  } else if (IsKeyPressed(KEY_ESCAPE)) {
    screen_ = Screen::Profiles;
    cursor_ = powerBack_;
  }
}

void Menu::profilesScreen() {
  auto& list = profiles_.list;
  float k = K(), W = float(GetScreenWidth());
  title("Who's riding?", "Pick a profile");
  int n = int(list.size());
  if (cursor_ > n) cursor_ = n;
  if (pressed(KEY_DOWN)) cursor_ = std::min(n, cursor_ + 1), confirmDelete_ = false;
  if (pressed(KEY_UP)) cursor_ = std::max(0, cursor_ - 1), confirmDelete_ = false;

  float cw = 760 * k, ch = 104 * k, x = W / 2 - cw / 2, y0 = 250 * k;
  Vector2 mouse = GetMousePosition();
  for (int i = 0; i <= n; i++) {
    Rectangle r{x, y0 + i * (ch + 18 * k), cw, ch};
    bool hover = CheckCollisionPointRec(mouse, r);
    if (hover && (GetMouseDelta().x != 0 || GetMouseDelta().y != 0)) cursor_ = i;
    bool on = i == cursor_;
    hud_.panel(r, on ? kCardOn : kCard);
    if (on) DrawRectangleRoundedLinesEx(r, 0.28f, 8, 4 * k, kAccent);
    if (i == n) {
      hud_.text("+  New profile", r.x + 36 * k, r.y + 30 * k, 40 * k, kAccent);
    } else {
      const Profile& p = list[size_t(i)];
      DrawCircle(int(r.x + 58 * k), int(r.y + ch / 2), 30 * k, kJerseys[p.jersey].colour);
      DrawCircle(int(r.x + 58 * k), int(r.y + ch / 2), 12 * k, kJerseys[p.jersey].trim);
      hud_.text(p.name, r.x + 110 * k, r.y + 14 * k, 44 * k, kInk);
      char buf[160];
      if (p.young()) {
        // Stickers and the week streak instead of FTP and weight.
        const auto& rides = ridesOf(p);
        int got = int(earned(progress(rides, p.weeklyGoal)).size());
        int streak = weekStreak(rides, long(std::time(nullptr)), streakGoal(p.weeklyGoal));
        std::snprintf(buf, sizeof buf, "%d sticker%s  \xC2\xB7  %s  \xC2\xB7  Strava: %s", got, got == 1 ? "" : "s",
                      streak > 0 ? (std::to_string(streak) + (streak == 1 ? " week" : " weeks") + " in a row").c_str() : "no streak yet",
                      p.strava.connected() ? (p.strava.enabled ? "uploading" : "connected, off") : "not connected");
      } else {
        std::snprintf(buf, sizeof buf, "FTP %d W  \xC2\xB7  %.0f kg  \xC2\xB7  Strava: %s", int(p.ftp), p.riderKg,
                      p.strava.connected() ? (p.strava.enabled ? "uploading" : "connected, off") : "not connected");
      }
      hud_.text(buf, r.x + 110 * k, r.y + 64 * k, 24 * k, kSoft);
    }
    if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) cursor_ = i, confirmDelete_ = false;
  }
  if (confirmDelete_) hint("Press Delete again to remove " + list[size_t(cursor_)].name);
  else hint(std::string("Enter: ride   R: rides   E: edit   N: new   S: sound   G: graphics   C: calibrate   W: what's new   Delete: remove   ") +
            (powerOffered_ ? "Esc: switch off" : "Esc: quit"));

  bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
               CheckCollisionPointRec(mouse, {x, y0 + cursor_ * (ch + 18 * k), cw, ch});
  if (IsKeyPressed(KEY_ESCAPE)) {
    if (!powerOffered_) {
      quit = true;
    } else {
      // In the kiosk, closing the game leaves a text console: ask first,
      // and offer to switch the laptop off instead.
      powerBack_ = cursor_;
      screen_ = Screen::Power;
      cursor_ = 0;
      return;
    }
  }
  if ((IsKeyPressed(KEY_ENTER) || click) && cursor_ < n) {
    profiles_.last = cursor_;
    profiles_.save();
    openWorkout();
    return;
  }
  if (IsKeyPressed(KEY_N) || ((IsKeyPressed(KEY_ENTER) || click) && cursor_ == n)) {
    draft_ = Profile{};
    draft_.name = "Rider " + std::to_string(n + 1);
    draft_.jersey = n % kJerseyCount;
    editing_ = -1;
    estimate_ = 0;
    screen_ = Screen::Edit;
    cursor_ = 0;
    field_ = draft_.name;
    GetCharPressed();
    return;
  }
  if (IsKeyPressed(KEY_R) && cursor_ < n) {
    profiles_.last = cursor_;
    show(4);
    return;
  }
  if (IsKeyPressed(KEY_S) && mix_) {
    show(5);
    return;
  }
  if (IsKeyPressed(KEY_C)) {
    show(6);
    return;
  }
  if (IsKeyPressed(KEY_G) && graphics_) {
    show(7);
    return;
  }
  if (IsKeyPressed(KEY_W)) {
    show(9);
    return;
  }
  if (IsKeyPressed(KEY_E) && cursor_ < n) {
    draft_ = list[size_t(cursor_)];
    editing_ = cursor_;
    estimate_ = draft_.id.empty() ? 0 : recentFtpEstimate(loadRides(profiles_.ridesDir(draft_)), long(std::time(nullptr)));
    screen_ = Screen::Edit;
    cursor_ = 0;
    field_ = draft_.name;
    return;
  }
  if (IsKeyPressed(KEY_DELETE) && cursor_ < n && n > 1) {
    if (confirmDelete_) {
      list.erase(list.begin() + cursor_);
      profiles_.last = 0;
      profiles_.save();
      cursor_ = std::min(cursor_, int(list.size()) - 1);
      confirmDelete_ = false;
    } else {
      confirmDelete_ = true;
    }
  }
}

void Menu::editScreen() {
  float k = K(), W = float(GetScreenWidth());
  title(editing_ < 0 ? "New profile" : "Edit profile", "Type to change a field; Left/Right for choices");
  enum { Name, Age, Rider, Bike, Ftp, HrMax, Kit, Gears, Camera, Goal, Strava, Done, Count };
  auto numberText = [](float v) {
    char b[16];
    std::snprintf(b, sizeof b, "%g", double(v));
    return std::string(b);
  };
  auto commit = [&]() {
    // Write the text being typed back into the draft.
    float v = field_.empty() ? 0 : std::strtof(field_.c_str(), nullptr);
    switch (cursor_) {
      case Name: if (!field_.empty()) draft_.name = field_; break;
      case Age: if (v >= 0 && v <= 110) draft_.age = int(v); break;  // blank = not given
      case Rider: if (v >= 30 && v <= 200) draft_.riderKg = v; break;
      case Bike: if (v >= 3 && v <= 30) draft_.bikeKg = v; break;
      case Ftp: if (v >= 50 && v <= 600) draft_.ftp = v; break;
      case HrMax: if (v == 0 || (v >= 120 && v <= 230)) draft_.maxHr = int(v); break;  // blank = automatic
      default: break;
    }
  };
  auto load = [&]() {
    switch (cursor_) {
      case Name: field_ = draft_.name; break;
      case Age: field_ = draft_.age > 0 ? std::to_string(draft_.age) : ""; break;
      case Rider: field_ = numberText(draft_.riderKg); break;
      case Bike: field_ = numberText(draft_.bikeKg); break;
      case Ftp: field_ = numberText(draft_.ftp); break;
      case HrMax: field_ = draft_.maxHr > 0 ? std::to_string(draft_.maxHr) : ""; break;
      default: field_.clear();
    }
  };
  if (pressed(KEY_DOWN) || pressed(KEY_TAB)) commit(), cursor_ = std::min(Count - 1, cursor_ + 1), load();
  if (pressed(KEY_UP)) commit(), cursor_ = std::max(0, cursor_ - 1), load();
  if (cursor_ <= HrMax) typeInto(field_, cursor_ == Name ? 24 : cursor_ == Age || cursor_ == HrMax ? 3 : 5, cursor_ != Name);
  // E on the FTP row: take what the last few weeks' rides say.
  if (cursor_ == Ftp && estimate_ > 0 && IsKeyPressed(KEY_E)) field_ = std::to_string(estimate_);
  if (cursor_ == Kit) {
    if (pressed(KEY_RIGHT)) draft_.jersey = (draft_.jersey + 1) % kJerseyCount;
    if (pressed(KEY_LEFT)) draft_.jersey = (draft_.jersey + kJerseyCount - 1) % kJerseyCount;
  }
  if (cursor_ == Gears && (pressed(KEY_LEFT) || pressed(KEY_RIGHT) || IsKeyPressed(KEY_SPACE)))
    draft_.gears = !draft_.gears;
  if (cursor_ == Camera && (pressed(KEY_LEFT) || pressed(KEY_RIGHT) || IsKeyPressed(KEY_SPACE))) {
    int step = pressed(KEY_LEFT) ? kCamModes - 1 : 1;
    draft_.camera = (std::clamp(draft_.camera, 0, kCamModes - 1) + step) % kCamModes;
  }
  if (cursor_ == Goal) {
    if (pressed(KEY_RIGHT)) draft_.weeklyGoal = std::min(7, draft_.weeklyGoal + 1);
    if (pressed(KEY_LEFT)) draft_.weeklyGoal = std::max(0, draft_.weeklyGoal - 1);
  }
  if (cursor_ == Strava && draft_.strava.connected() &&
      (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_SPACE)))
    draft_.strava.enabled = !draft_.strava.enabled;
  if (cursor_ == Strava && draft_.strava.connected() && IsKeyPressed(KEY_D)) draft_.strava = StravaLink{};

  const char* labels[] = {"Name", "Age", "Rider weight (kg)", "Bike weight (kg)", "FTP (W)", "Max heart rate", "Kit", "Virtual gears", "Camera", "Weekly goal", "Strava", ""};
  float cw = 900 * k, rh = 60 * k, x = W / 2 - cw / 2, y0 = 240 * k;
  hud_.panel({x - 20 * k, y0 - 20 * k, cw + 40 * k, Count * rh + 30 * k}, kCard);
  for (int i = 0; i < Count; i++) {
    float y = y0 + i * rh;
    bool on = i == cursor_;
    if (on) DrawRectangleRounded({x, y, cw, rh - 8 * k}, 0.3f, 8, {31, 143, 214, 40});
    hud_.text(labels[i], x + 24 * k, y + 18 * k, 30 * k, kSoft);
    std::string value;
    switch (i) {
      case Name: value = on ? field_ + "_" : draft_.name; break;
      case Age:
        value = on ? field_ + "_" : draft_.age > 0 ? std::to_string(draft_.age) : "Not given (adult)";
        if (int a = on ? std::atoi(field_.c_str()) : draft_.age; a > 0 && a < 14) value += "   \xC2\xB7  young rider: free rides only";
        break;
      case Rider: value = on ? field_ + "_" : numberText(draft_.riderKg); break;
      case Bike: value = on ? field_ + "_" : numberText(draft_.bikeKg); break;
      case Ftp:
        value = on ? field_ + "_" : numberText(draft_.ftp);
        if (estimate_ > 0) value += "   \xC2\xB7  your rides say " + std::to_string(estimate_) + " W";
        break;
      case HrMax: {
        // Blank: automatic, from the age or the rides.
        Profile auto_ = draft_;
        auto_.maxHr = 0;
        const MaxHr m = maxHrOf(auto_);
        const std::string how = std::to_string(m.bpm) + (m.from == MaxHrFrom::Rides ? " bpm, from your rides" : " bpm, from your age");
        if (on) value = field_ + "_" + (field_.empty() ? "   \xC2\xB7  blank: " + how : "");
        else value = draft_.maxHr > 0 ? std::to_string(draft_.maxHr) + " bpm" : "Auto: " + how;
        break;
      }
      case Kit: {
        value = std::string("<  ") + kJerseys[draft_.jersey].name + "  >";
        DrawCircle(int(x + cw - 40 * k), int(y + rh / 2 - 4 * k), 22 * k, kJerseys[draft_.jersey].colour);
        DrawCircle(int(x + cw - 40 * k), int(y + rh / 2 - 4 * k), 9 * k, kJerseys[draft_.jersey].trim);
        break;
      }
      case Gears:
        value = draft_.gears ? "<  On  >   \xC2\xB7  Up/Down shift on hills rides" : "<  Off  >";
        break;
      case Camera:
        value = std::string("<  ") + camName(CamMode(std::clamp(draft_.camera, 0, kCamModes - 1))) +
                "  >   \xC2\xB7  C while riding";
        break;
      case Goal:
        value = draft_.weeklyGoal == 0 ? "<  None  >"
                : "<  " + std::to_string(draft_.weeklyGoal) + (draft_.weeklyGoal == 1 ? " ride" : " rides") + " a week  >";
        break;
      case Strava:
        if (!draft_.strava.connected()) value = "Not connected  (Enter to connect)";
        else value = draft_.strava.athlete + (draft_.strava.enabled ? "  \xC2\xB7  upload rides: on" : "  \xC2\xB7  upload rides: off");
        break;
      case Done: value = "Save"; break;
    }
    hud_.text(value, x + (i == Done ? cw / 2 : 360 * k), y + 14 * k, 36 * k, i == Done ? kAccent : kInk, i == Done ? 1 : 0);
  }
  hint(cursor_ == Strava && draft_.strava.connected() ? "Space: upload on/off   D: disconnect   Esc: cancel"
       : cursor_ == Ftp && estimate_ > 0              ? "E: use your rides' FTP   Up/Down: field   Enter: save   Esc: cancel"
                                                       : "Up/Down: field   Enter: save   Esc: cancel");
  if (IsKeyPressed(KEY_ESCAPE)) {
    screen_ = Screen::Profiles;
    cursor_ = std::max(0, editing_);
    return;
  }
  if (IsKeyPressed(KEY_ENTER)) {
    commit();
    if (cursor_ == Strava && !draft_.strava.connected()) {
      screen_ = Screen::Strava;
      code_.clear();
      stravaMsg_.clear();
      return;
    }
    if (editing_ < 0) profiles_.list.push_back(draft_), editing_ = int(profiles_.list.size()) - 1;
    else profiles_.list[size_t(editing_)] = draft_;
    profiles_.save();
    screen_ = Screen::Profiles;
    cursor_ = editing_;
  }
}

void Menu::stravaScreen() {
  float k = K(), W = float(GetScreenWidth());
  title("Connect to Strava", draft_.name);
  const AppConfig& app = profiles_.app;
  Rectangle box{W / 2 - 700 * k, 230 * k, 1400 * k, 640 * k};
  hud_.panel(box, kCard);
  auto back = [&]() {
    login_.cancel();
    restoreWindow();
    screen_ = Screen::Edit;
    cursor_ = 10;  // the Strava row
  };
  if (!app.stravaReady()) {
    float y = box.y + 50 * k;
    for (const char* line : {"This install needs its own Strava API app first:",
                             "1. On any computer, sign in at strava.com/settings/api and create an app.",
                             "    Set its Authorization Callback Domain to  localhost",
                             "2. Put its Client ID and Client Secret in",
                             "    ~/.config/cycle-trainer/config.json   as",
                             "    {\"strava_client_id\": \"...\", \"strava_client_secret\": \"...\"}",
                             "3. Come back here."}) {
      hud_.text(line, box.x + 60 * k, y, 32 * k, kInk);
      y += 64 * k;
    }
    hint("Esc: back");
    if (IsKeyPressed(KEY_ESCAPE)) back();
    return;
  }

  // Swapping a code for tokens, from either route.
  bool busy = exchange_.valid() && exchange_.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
  auto exchange = [&](const std::string& code) {
    pending_ = StravaLink{};
    AppConfig a = app;
    exchange_ = std::async(std::launch::async, [this, a, code] { return stravaExchangeCode(a, code, pending_, exchangeErr_); });
  };
  if (exchange_.valid() && !busy) {
    if (exchange_.get()) {
      draft_.strava = pending_;
      stravaMsg_.clear();
      back();
      return;
    }
    stravaMsg_ = "That didn't work: " + exchangeErr_;
  }

  if (!phone_) {
    // On this laptop: a browser window, and Strava's redirect comes back to us.
    auto st = login_.state();
    if (st == LoopbackLogin::State::GotCode) {
      restoreWindow();
      exchange(login_.code());
      login_.cancel();
    } else if (st == LoopbackLogin::State::Failed) {
      restoreWindow();
      stravaMsg_ = login_.error();
      login_.cancel();
    }
    float y = box.y + 70 * k;
    bool waiting = st == LoopbackLogin::State::Waiting;
    const char* lines[] = {waiting ? "A Strava window is open on this laptop." : "Press Enter to open Strava's sign-in in a window here.",
                           waiting ? "Sign in there and allow uploads; it comes straight back here." : "Sign in, allow uploads, and it comes straight back here.",
                           "", "No keyboard handy? Press P to use your phone instead."};
    for (const char* line : lines) {
      hud_.text(line, box.x + 60 * k, y, 36 * k, kInk);
      y += 70 * k;
    }
    hud_.text(busy ? "Talking to Strava..." : stravaMsg_, box.x + 60 * k, y + 30 * k, 30 * k, kSoft);
    hint(waiting ? "Esc: cancel" : "Enter: open sign-in   P: use my phone   Esc: back");
    if (IsKeyPressed(KEY_ESCAPE) && !busy) back();
    if (IsKeyPressed(KEY_P) && !waiting && !busy) phone_ = true, code_.clear(), GetCharPressed();
    if (IsKeyPressed(KEY_ENTER) && !waiting && !busy) {
      stravaMsg_.clear();
      if (login_.start(app, app.browser)) {
        // Get out of the browser's way until Strava sends us back.
        wasFullscreen_ = IsWindowFullscreen();
        if (wasFullscreen_) ToggleFullscreen();
        MinimizeWindow();
        minimised_ = true;
      } else {
        stravaMsg_ = login_.error() + " - press P to use your phone instead";
        login_.cancel();
      }
    }
    return;
  }

  // With a phone: the sign-in page as a QR code; the phone lands on a
  // localhost page that won't load, and its address holds the code.
  std::string url = stravaAuthorizeUrl(app);
  auto qr = qrcodegen::QrCode::encodeText(url.c_str(), qrcodegen::QrCode::Ecc::LOW);
  int n = qr.getSize();
  float cell = std::floor(500 * k / float(n + 8)), qx = box.x + 50 * k, qy = box.y + 60 * k;
  DrawRectangleRec({qx, qy, cell * float(n + 8), cell * float(n + 8)}, WHITE);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++)
      if (qr.getModule(x, y)) DrawRectangleRec({qx + cell * float(x + 4), qy + cell * float(y + 4), cell, cell}, BLACK);
  float tx = qx + cell * float(n + 8) + 60 * k, y = box.y + 70 * k;
  for (const char* line : {"1. Scan this with your phone and approve.", "2. Your phone then opens a page that won't load.",
                           "    That's expected: its address ends with", "    ...&code=SOMETHING&scope=...",
                           "3. Type the SOMETHING part here:"}) {
    hud_.text(line, tx, y, 30 * k, kInk);
    y += 56 * k;
  }
  if (!busy) typeInto(code_, 64, false);
  Rectangle field{tx, y + 10 * k, box.x + box.width - tx - 60 * k, 70 * k};
  DrawRectangleRounded(field, 0.3f, 8, WHITE);
  DrawRectangleRoundedLinesEx(field, 0.3f, 8, 3 * k, kAccent);
  hud_.text(code_ + (busy ? "" : "_"), field.x + 20 * k, field.y + 16 * k, 36 * k, kInk);
  hud_.text(busy ? "Talking to Strava..." : stravaMsg_, tx, field.y + 100 * k, 28 * k, kSoft);
  hint("Enter: connect   Esc: back");
  if (IsKeyPressed(KEY_ESCAPE) && !busy) phone_ = false;
  if (IsKeyPressed(KEY_ENTER) && !busy && !code_.empty()) exchange(code_);
}

void Menu::restoreWindow() {
  if (!minimised_) return;
  RestoreWindow();
  if (wasFullscreen_ && !IsWindowFullscreen()) ToggleFullscreen();
  minimised_ = false;
}

MenuResult Menu::workoutScreen() {
  float k = K(), W = float(GetScreenWidth());
  title("What's the ride?", "");
  // The subtitle: who's riding, and what today's ride might be. T (or a
  // click) picks the suggested card and sets it up.
  std::string sub = profile().name + "  \xC2\xB7  FTP " + std::to_string(int(profile().ftp)) + " W  \xC2\xB7  Today: " +
                    today_.what + " (" + today_.why + ")" + (today_.card >= 0 ? "   [T]" : "");
  float sw = hud_.measure(sub, 28 * k) + 50 * k;
  Rectangle chip{W / 2 - sw / 2, 164 * k, sw, 46 * k};
  hud_.panel(chip, {38, 44, 56, 170});
  hud_.text(sub, W / 2, 172 * k, 28 * k, today_.kind == Suggestion::Hard ? Color{255, 210, 150, 255} : Color{200, 235, 255, 255}, 1);
  if (today_.card >= 0 && (IsKeyPressed(KEY_T) || (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), chip)))) {
    mode_ = today_.card, cursor_ = 0;
    WorkoutSpec& t = profile().rides[size_t(mode_)];
    if (today_.minutes > 0) t.minutes = today_.minutes;
    if (today_.difficulty > 0) t.difficulty = today_.difficulty, t.control = 0;  // difficulty is a hills setting
    if (mode_ == kClassicCard) t.route = kFirstRoute;
  }
  // Two groups: the rides made afresh each time, and the named routes
  // (routeScreen). Tab, or a click, goes between them.
  const bool toRoutes = groupTabs(mode_ == kClassicCard);
  if (toRoutes && mode_ == kClassicCard) mode_ = madeCard_, cursor_ = 0;
  else if (toRoutes) madeCard_ = mode_, mode_ = kClassicCard, cursor_ = 0;
  if (mode_ == kClassicCard) return routeScreen();
  const char* names[kRideCards] = {"Big climb", "Rolling hills", "Intervals", "Random", "Col des Marmottes",
                                   "Sweet spot", "Pyramid", "Over-unders", "30/30s", "Tempo", "Sprints", "Endurance", "Recovery",
                                   "FTP ramp test"};
  const char* blurbs[kRideCards] = {
      "One long climb to a col, then down and away", "Ups and downs, with rests on the descents",
      "Steep efforts, easy road between", "Hills of every sort, with an easy stretch every few minutes",
      "The first course, as made", "Long steady climbs just under threshold (88 to 94% of FTP)",
      "Sweet spot blocks that shorten each time: 5, 4, 3, 2, 1 minutes",
      "2 minutes under threshold, 2 over, back and forth", "30 seconds hard up a kicker, 30 easy down it, in sets",
      "A long steady false flat at a pace you could hold for ages", "Flat-out sprints of about 10 seconds between gantries",
      "Long and steady on gentle road, at an easy chatting pace (56 to 75% of FTP)",
      "A short, very easy spin on flat road to loosen the legs (under 55% of FTP)",
      "A minute at each step, harder each time, until you can't hold it: sets your FTP"};
  // Young riders get the free-form rides, not the structured ones.
  const bool young = profile().young();
  std::vector<int> cards = young ? std::vector<int>{1, 3} : std::vector<int>{0, 1, 2, 3, 5, 6, 7, 8, 9, 10, 11, 12, 13};
  int at = int(std::find(cards.begin(), cards.end(), mode_) - cards.begin());
  if (at == int(cards.size())) at = 0, mode_ = cards[0];
  const int nc = int(cards.size());
  if (pressed(KEY_RIGHT) && cursor_ == 0) mode_ = cards[size_t((at + 1) % nc)];
  if (pressed(KEY_LEFT) && cursor_ == 0) mode_ = cards[size_t((at + nc - 1) % nc)];
  // Up to five cards in a row; more go in two smaller rows.
  const bool twoRows = nc > 5;
  const int perRow = twoRows ? (nc + 1) / 2 : nc;
  float cw = std::min((twoRows ? 280 : 330) * k, (W - 80 * k - float(perRow - 1) * (twoRows ? 16 : 24) * k) / float(perRow)), cardH = (twoRows ? 124 : 210) * k, gap = (twoRows ? 16 : 24) * k, y0 = kCardsTop * k;
  float ch = twoRows ? 2 * cardH + gap : cardH;  // the whole block of cards
  Vector2 mouse = GetMousePosition();
  for (int ci = 0; ci < nc; ci++) {
    const int i = cards[size_t(ci)];
    const int row = ci / perRow, inRow = row == 0 ? std::min(perRow, nc) : nc - perRow;
    const float x0 = W / 2 - (float(inRow) * cw + float(inRow - 1) * gap) / 2;
    Rectangle r{x0 + float(ci % perRow) * (cw + gap), y0 + float(row) * (cardH + gap), cw, cardH};
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, r)) mode_ = i, cursor_ = 0;
    bool on = i == mode_;
    hud_.panel(r, on ? kCardOn : kCard);
    if (on) DrawRectangleRoundedLinesEx(r, 0.2f, 8, (cursor_ == 0 ? 5 : 3) * k, kAccent);
    float nameSize = (twoRows ? 30 : 36) * k;  // smaller where a long name would overrun a narrow card
    nameSize = std::min(nameSize, nameSize * (cw - 24 * k) / std::max(1.0f, hud_.measure(names[i], nameSize)));
    hud_.text(names[i], r.x + cw / 2, r.y + (twoRows ? 16 : 40) * k, nameSize, on ? kInk : kSoft, 1);
    // A little profile sketch for each.
    const float shapes[kRideCards][8] = {
        {0, 0.05f, 0.2f, 0.45f, 0.7f, 0.95f, 0.6f, 0.3f},     {0.2f, 0.5f, 0.3f, 0.6f, 0.35f, 0.55f, 0.25f, 0.45f},
        {0.1f, 0.15f, 0.6f, 0.3f, 0.75f, 0.45f, 0.9f, 0.4f},  {0.3f, 0.6f, 0.2f, 0.8f, 0.5f, 0.4f, 0.7f, 0.2f},
        {0, 0.08f, 0.25f, 0.4f, 0.6f, 0.8f, 0.95f, 1.0f},     {0.1f, 0.4f, 0.3f, 0.6f, 0.5f, 0.8f, 0.7f, 0.6f},
        {0.1f, 0.6f, 0.4f, 0.75f, 0.6f, 0.8f, 0.72f, 0.78f},  {0.2f, 0.35f, 0.6f, 0.7f, 0.95f, 0.6f, 0.4f, 0.3f},
        {0.3f, 0.6f, 0.3f, 0.6f, 0.3f, 0.6f, 0.3f, 0.6f},     {0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f},
        {0.3f, 0.3f, 0.32f, 0.3f, 0.3f, 0.32f, 0.3f, 0.3f},  {0.2f, 0.26f, 0.3f, 0.27f, 0.33f, 0.38f, 0.34f, 0.3f},
        {0.2f, 0.21f, 0.2f, 0.22f, 0.21f, 0.2f, 0.21f, 0.2f},
        {0.05f, 0.08f, 0.2f, 0.32f, 0.45f, 0.6f, 0.78f, 0.95f}};
    const float* shape = shapes[i];
    const float sketchH = (twoRows ? 40 : 70) * k, pad = (twoRows ? 24 : 30) * k;
    for (int j = 0; j < 7; j++) {
      float xa = r.x + pad + j * (cw - 2 * pad) / 7, xb = xa + (cw - 2 * pad) / 7, base = r.y + cardH - (twoRows ? 16 : 30) * k;
      float ya = base - shape[j] * sketchH, yb = base - shape[j + 1] * sketchH;
      Color c = Hud::gradeColour((shape[j + 1] - shape[j]) * 30);
      DrawTriangle({xa, ya}, {xa, base}, {xb, base}, c);
      DrawTriangle({xa, ya}, {xb, base}, {xb, yb}, c);
    }
  }
  // Every setting for the chosen card, kept on the profile so each rider
  // finds the ride as they left it.
  Profile& p = profile();
  WorkoutSpec& w = p.rides[size_t(mode_)];
  w.mode = cardMode(mode_);
  w.ftp = p.ftp;
  w.mass = p.mass();

  std::string blurb = blurbs[mode_];
  if (mode_ == kRampCard) {
    // It ends when the rider does: say how long that should be at their FTP.
    blurb += "  \xC2\xB7  about " + std::to_string(int(std::lround(rampExpectedMinutes(w)))) + " min";
  } else if (mode_ == 2 || mode_ > kClassicCard) {  // no length setting: say what the settings add up to
    WorkoutStream plan(w);
    blurb += "  \xC2\xB7  about " + std::to_string(int(std::lround(plan.plannedMinutes()))) + " min";
  }
  float bw = hud_.measure(blurb, 30 * k) + 60 * k;
  hud_.panel({W / 2 - bw / 2, y0 + ch + 16 * k, bw, 54 * k}, {38, 44, 56, 170});
  hud_.text(blurb, W / 2, y0 + ch + 24 * k, 30 * k, WHITE, 1);

  struct Opt {
    const char* label;
    float* f;  // one of f or i
    int* i;
    float lo, hi, step;
    const char* unit;
    const char* const* names = nullptr;  // words for 0, 1, ... instead of numbers
  };
  static const char* const kRoute[] = {"New", "Same as last"};
  static int sameRoute;  // the bool, as a number to step
  sameRoute = w.sameRoute ? 1 : 0;
  auto num = [](const char* l, int* v, float lo, float hi, float st, const char* u) { return Opt{l, nullptr, v, lo, hi, st, u}; };
  auto real = [](const char* l, float* v, float lo, float hi, float st, const char* u) { return Opt{l, v, nullptr, lo, hi, st, u}; };
  std::vector<Opt> opts;
  if (young) {
    // Fewer, simpler settings, and shorter rides.
    if (mode_ < 4) opts.push_back(num("Length", &w.minutes, 10, 90, 5, "min"));
    if (mode_ == 1) opts.push_back(real("Steepest hill", &w.hillGrade, 2, 12, 0.5f, "%"));
    if (mode_ == 3) opts.push_back(real("Steepest hill", &w.maxGrade, 2, 14, 1, "%"));
  } else switch (mode_) {
    case 0:
      opts.push_back(num("Length", &w.minutes, 15, 180, 5, "min"));
      opts.push_back(real("Easiest ramp", &w.minGrade, 2, 12, 0.5f, "%"));
      opts.push_back(real("Steepest ramp", &w.maxGrade, 3, 15, 0.5f, "%"));
      break;
    case 1:
      opts.push_back(num("Length", &w.minutes, 15, 180, 5, "min"));
      opts.push_back(real("Steepest hill", &w.hillGrade, 2, 12, 0.5f, "%"));
      opts.push_back(num("Warm-up", &w.warmMin, 0, 20, 1, "min"));
      break;
    case 2:
      opts.push_back(num("Efforts", &w.reps, 1, 12, 1, ""));
      opts.push_back(num("Each effort", &w.workMin, 1, 20, 1, "min"));
      opts.push_back(num("Recovery", &w.restMin, 1, 10, 1, "min"));
      opts.push_back(real("Effort power", &w.effortPct, 80, 150, 5, "% FTP"));
      opts.push_back(real("Effort grade", &w.effortGrade, 0, 12, 0.5f, "%"));
      opts.push_back(num("Warm-up", &w.warmMin, 0, 20, 1, "min"));
      opts.push_back(num("Cool-down", &w.coolMin, 0, 20, 1, "min"));
      break;
    case 3:
      opts.push_back(num("Length", &w.minutes, 15, 180, 5, "min"));
      opts.push_back(real("Easiest grade", &w.minGrade, -8, 0, 1, "%"));
      opts.push_back(real("Steepest grade", &w.maxGrade, 2, 14, 1, "%"));
      opts.push_back(num("Hilly stretches", &w.workMin, 1, 20, 1, "min"));
      opts.push_back(num("Easy stretches", &w.restMin, 0, 10, 1, "min"));
      opts.push_back(num("Warm-up", &w.warmMin, 0, 20, 1, "min"));
      break;
    case 5:  // sweet spot
    case 9:  // tempo
      opts.push_back(num("Blocks", &w.reps, 1, 6, 1, ""));
      opts.push_back(num("Each block", &w.workMin, 5, mode_ == 9 ? 120 : 40, 5, "min"));
      opts.push_back(num("Recovery", &w.restMin, 1, 15, 1, "min"));
      opts.push_back(real("Power", &w.effortPct, mode_ == 9 ? 70 : 84, mode_ == 9 ? 92 : 97, 1, "% FTP"));
      opts.push_back(real("Grade", &w.effortGrade, 0, 12, 0.5f, "%"));
      break;
    case 6:  // pyramid
      opts.push_back(num("Longest block", &w.workMin, 2, 10, 1, "min"));
      opts.push_back(real("Power", &w.effortPct, 84, 97, 1, "% FTP"));
      opts.push_back(real("Grade", &w.effortGrade, 0, 12, 0.5f, "%"));
      break;
    case 7:  // over-unders
      opts.push_back(num("Sets", &w.reps, 1, 6, 1, ""));
      opts.push_back(num("Each set", &w.workMin, 4, 24, 2, "min"));
      opts.push_back(num("Recovery", &w.restMin, 1, 15, 1, "min"));
      opts.push_back(real("Under", &w.underPct, 85, 100, 1, "% FTP"));
      opts.push_back(real("Over", &w.effortPct, 100, 120, 1, "% FTP"));
      opts.push_back(real("Grade", &w.effortGrade, 0, 12, 0.5f, "%"));
      break;
    case 8:  // 30/30s
      opts.push_back(num("Sets", &w.reps, 1, 6, 1, ""));
      opts.push_back(num("Efforts a set", &w.setReps, 4, 15, 1, ""));
      opts.push_back(num("Between sets", &w.restMin, 1, 15, 1, "min"));
      opts.push_back(real("Power", &w.effortPct, 100, 150, 5, "% FTP"));
      opts.push_back(real("Kicker grade", &w.effortGrade, 2, 14, 0.5f, "%"));
      break;
    case 10:  // sprints
      opts.push_back(num("Sprints", &w.reps, 2, 15, 1, ""));
      opts.push_back(num("Between", &w.restMin, 1, 10, 1, "min"));
      break;
    case 11:  // endurance
      opts.push_back(num("Length", &w.workMin, 20, 240, 5, "min"));
      opts.push_back(real("Power", &w.effortPct, 56, 75, 1, "% FTP"));
      opts.push_back(real("Grade", &w.effortGrade, 0, 5, 0.5f, "%"));
      break;
    case 12:  // recovery
      opts.push_back(num("Length", &w.workMin, 10, 60, 5, "min"));
      opts.push_back(real("Power", &w.effortPct, 40, 55, 1, "% FTP"));
      break;
    case kRampCard:
      opts.push_back(num("First step", &w.rampStart, 50, 200, 10, "W"));
      opts.push_back(num("Each minute", &w.rampStep, 10, 30, 5, "W more"));
      break;
    default: break;
  }
  if (!young && mode_ > kClassicCard) {
    opts.push_back(num("Warm-up", &w.warmMin, 0, 20, 1, "min"));
    opts.push_back(num("Cool-down", &w.coolMin, 0, 20, 1, "min"));
  }
  static const char* const kBikes[] = {"Road", "Mountain bike"};
  static const char* kScenery[kBiomeCount + 1] = {"Mixed"};  // then every biome by its name
  for (int k = 0; k < kBiomeCount; k++) kScenery[k + 1] = biome(BiomeId(k)).name;
  opts.push_back({"Bike", nullptr, &w.bike, 0, 1, 1, "", kBikes});
  opts.push_back({"Scenery", nullptr, &w.scenery, 0, float(kBiomeCount), 1, "", kScenery});
  // Things to ride over on a trail (obstacle.h): only where the ride has
  // no target powers to hold. Riders under 14 get the gentle ones at most.
  static const char* const kObstacles[] = {"None", "Gentle", "Full"};
  if (young) w.obstacles = std::min(w.obstacles, 1);
  if (w.bike == 1 && !hasTargets(cardMode(mode_)))
    opts.push_back({"Obstacles", nullptr, &w.obstacles, 0, young ? 1.0f : 2.0f, 1, "", kObstacles});
  // How the trainer is used (control.h): hills for everyone; ERG where the
  // ride has target powers; a fixed resistance on any adult ride.
  static const char* const kControlAll[] = {"Hills", "ERG: holds the power", "Fixed resistance"};
  static const char* const kControlNoErg[] = {"Hills", "Fixed resistance"};
  static int control;  // the setting as a step on the row shown
  const bool ergHere = hasTargets(cardMode(mode_));
  if (young) w.control = 0;
  if (!ergHere && w.control == 1) w.control = 0;
  control = ergHere ? w.control : (w.control == 2 ? 1 : 0);
  if (!young) opts.push_back({"Trainer", nullptr, &control, 0, ergHere ? 2.0f : 1.0f, 1, "", ergHere ? kControlAll : kControlNoErg});
  if (w.control == 2) opts.push_back(num("Resistance", &w.resistance, 0, 100, 5, "%"));
  // Difficulty scales the hills, which only hills mode sends to the trainer.
  if (w.control == 0) opts.push_back(num("Difficulty", &w.difficulty, 0, 150, 10, "%"));
  // Intensity scales a session's efforts, whichever way the trainer is used;
  // "too easy" and "too hard" after the ride step it.
  if (hasIntensity(cardMode(mode_))) opts.push_back(num("Intensity", &w.intensity, kMinIntensity, kMaxIntensity, 5, "%"));
  if (mode_ != kClassicCard) opts.push_back({"Route", nullptr, &sameRoute, 0, 1, 1, "", kRoute});

  const int n = int(opts.size()), cols = n > 4 ? 2 : 1, perCol = (n + cols - 1) / cols;
  if (pressed(KEY_DOWN)) cursor_ = std::min(n + 1, cursor_ + 1);
  if (pressed(KEY_UP)) cursor_ = std::max(0, cursor_ - 1);
  float cw2 = cols == 2 ? 640 * k : 760 * k, cgap = 40 * k, rh = (perCol > 5 || twoRows ? 52 : 60) * k;
  float tw = cols * cw2 + (cols - 1) * cgap, ox = W / 2 - tw / 2, oy = y0 + ch + 90 * k;
  hud_.panel({ox - 20 * k, oy - 16 * k, tw + 40 * k, (perCol + 1) * rh + 24 * k}, kCard);
  for (int i = 0; i <= n; i++) {
    bool start = i == n;
    float x = start ? ox : ox + float(i / perCol) * (cw2 + cgap), y = oy + float(start ? perCol : i % perCol) * rh;
    float rw = start ? tw : cw2;
    Rectangle row{x, y, rw, rh - 8 * k};
    bool hover = CheckCollisionPointRec(mouse, row);
    if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) cursor_ = i + 1;
    bool on = cursor_ == i + 1;
    if (on) DrawRectangleRounded(row, 0.3f, 8, {31, 143, 214, 40});
    if (start) {
      hud_.text("Start riding", x + rw / 2, y + 8 * k, 38 * k, kAccent, 1);
      continue;
    }
    Opt& o = opts[size_t(i)];
    float v = o.f ? *o.f : float(*o.i);
    float dv = (on && pressed(KEY_RIGHT) ? o.step : 0) - (on && pressed(KEY_LEFT) ? o.step : 0);
    // A click on the value's left half steps down, on its right half up.
    if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && mouse.x > x + rw * 0.55f)
      dv = mouse.x < x + rw * 0.78f ? -o.step : o.step;
    v = std::clamp(v + dv, o.lo, o.hi);
    if (o.f) *o.f = v;
    else *o.i = int(std::lround(v));
    char val[48];
    if (o.names) std::snprintf(val, sizeof val, "%s", o.names[int(v)]);
    else if (o.f && std::fmod(o.step, 1.0f) != 0) std::snprintf(val, sizeof val, "%.1f%s%s", v, *o.unit == '%' ? "" : " ", o.unit);
    else std::snprintf(val, sizeof val, "%d%s%s", int(std::lround(v)), *o.unit == '%' || !*o.unit ? "" : " ", o.unit);
    hud_.text(o.label, x + 24 * k, y + 13 * k, 28 * k, kSoft);
    hud_.text(std::string("<  ") + val + "  >", x + rw - 24 * k, y + 9 * k, 34 * k, kInk, -1);
  }
  if (young) weekStrip(oy + float(perCol + 1) * rh + 36 * k);
  w.sameRoute = sameRoute == 1;
  if (!young) w.control = ergHere ? control : (control == 1 ? 2 : 0);
  if (young) w.minutes = std::min(w.minutes, 90);
  // Keep a range a range.
  if (mode_ == 0 && w.maxGrade < w.minGrade + 1) w.maxGrade = std::min(15.0f, w.minGrade + 1), w.minGrade = std::min(w.minGrade, w.maxGrade - 1);
  if (mode_ == 3 && w.maxGrade < w.minGrade + 2) w.maxGrade = w.minGrade + 2;

  hint(std::string(today_.card >= 0 ? "T: today's ride   " : "") + "Tab: named routes   Left/Right: choose   Up/Down: settings   +/-: " +
       (w.control == 1 ? "target power" : w.control == 2 ? "resistance" : "difficulty") +
       " while riding   Enter: start   Esc: back");
  if (IsKeyPressed(KEY_ESCAPE)) {
    profiles_.save();
    screen_ = Screen::Profiles;
    cursor_ = profiles_.last;
    return {};
  }
  bool clickStart = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                    CheckCollisionPointRec(mouse, {ox, oy + float(perCol) * rh, tw, rh - 8 * k});
  if ((IsKeyPressed(KEY_ENTER) || clickStart)) {
    if (!w.sameRoute || w.seed <= 1) w.seed = unsigned(GetRandomValue(2, 1 << 30));
    p.lastCard = mode_;
    profiles_.save();
    MenuResult r;
    r.start = true;
    r.classic = mode_ == kClassicCard;
    r.card = mode_;
    r.spec = w;
    return r;
  }
  return {};
}

// The ride screen's two groups, as tabs under the title: true when the
// rider asks for the other one (Tab, or a click on it).
bool Menu::groupTabs(bool routesOn) {
  float k = K(), W = float(GetScreenWidth());
  const char* labels[2] = {"Workouts and free rides", "Named routes"};
  const float size = 30 * k, h = 50 * k, gap = 14 * k, y = 222 * k;
  float w[2] = {hud_.measure(labels[0], size) + 56 * k, hud_.measure(labels[1], size) + 56 * k};
  float x = W / 2 - (w[0] + w[1] + gap) / 2;
  bool other = IsKeyPressed(KEY_TAB);
  for (int i = 0; i < 2; i++) {
    Rectangle r{x, y, w[i], h};
    const bool on = (i == 1) == routesOn;
    hud_.panel(r, on ? kCardOn : Color{38, 44, 56, 190});
    if (on) DrawRectangleRoundedLinesEx(r, 0.4f, 8, 3 * k, kAccent);
    hud_.text(labels[i], x + w[i] / 2, y + 10 * k, size, on ? kInk : WHITE, 1);
    if (!on && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), r)) other = true;
    x += w[i] + gap;
  }
  return other;
}

// The named routes (route.h): a card each with its real profile, what it
// is and where, then the few settings a fixed road leaves: how the trainer
// is used and how hard the hills feel.
MenuResult Menu::routeScreen() {
  float k = K(), W = float(GetScreenWidth());
  Profile& p = profile();
  const bool young = p.young();
  WorkoutSpec& w = p.rides[size_t(kClassicCard)];
  const std::vector<Route>& all = routes();
  if (all.empty()) {
    hud_.text("No routes found in " + dataRoot() + "/courses", W / 2, 400 * k, 34 * k, WHITE, 1);
    hint("Tab: workouts and free rides   Esc: back");
    if (IsKeyPressed(KEY_ESCAPE)) profiles_.save(), screen_ = Screen::Profiles, cursor_ = profiles_.last;
    return {};
  }
  // The one last picked; a young rider who hasn't picked starts on a gentle one.
  int at = -1;
  for (size_t i = 0; i < all.size(); i++)
    if (all[i].id == w.route) at = int(i);
  for (size_t i = 0; i < all.size() && at < 0 && young; i++)
    if (all[i].gentle) at = int(i);
  if (at < 0) at = 0;
  const int nc = int(all.size());
  if (pressed(KEY_RIGHT) && cursor_ == 0) at = (at + 1) % nc;
  if (pressed(KEY_LEFT) && cursor_ == 0) at = (at + nc - 1) % nc;

  // Up to five cards in a row; more go in two rows.
  const int perRow = nc > 5 ? (nc + 1) / 2 : nc, rows = nc > 5 ? 2 : 1;
  const float gap = 16 * k, cardH = (rows == 2 ? 150 : 210) * k, y0 = kCardsTop * k;
  const float cw = std::min(340 * k, (W - 80 * k - float(perRow - 1) * gap) / float(perRow));
  const float ch = float(rows) * cardH + float(rows - 1) * gap;
  Vector2 mouse = GetMousePosition();
  for (int i = 0; i < nc; i++) {
    const Route& r = all[size_t(i)];
    const int row = i / perRow, inRow = row == 0 ? perRow : nc - perRow;
    const float x0 = W / 2 - (float(inRow) * cw + float(inRow - 1) * gap) / 2;
    Rectangle rc{x0 + float(i % perRow) * (cw + gap), y0 + float(row) * (cardH + gap), cw, cardH};
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, rc)) at = i, cursor_ = 0;
    const bool on = i == at;
    hud_.panel(rc, on ? kCardOn : kCard);
    if (on) DrawRectangleRoundedLinesEx(rc, 0.2f, 8, (cursor_ == 0 ? 5 : 3) * k, kAccent);
    hud_.textFit(r.name, rc.x + cw / 2, rc.y + 12 * k, 30 * k, cw - 24 * k, on ? kInk : kSoft, 1);
    char line[96];
    std::snprintf(line, sizeof line, "%s  \xC2\xB7  %.1f km  \xC2\xB7  +%d m", r.bike == Bike::Mtb ? "MTB" : "Road", r.length() / 1000,
                  int(std::lround(r.gain() / 10) * 10));
    hud_.textFit(line, rc.x + cw / 2, rc.y + 48 * k, 22 * k, cw - 24 * k, kSoft, 1);
    // The route's own profile, coloured by how steep each part is.
    const int n = 28;
    std::vector<float> sk = r.sketch(n + 1);
    const float pad = 22 * k, base = rc.y + cardH - 14 * k, sketchH = cardH - 100 * k, sw = (cw - 2 * pad) / float(n);
    const float metres = std::max(60.0f, r.gain()), run = r.length() / float(n);
    for (int j = 0; j < n; j++) {
      float xa = rc.x + pad + float(j) * sw, xb = xa + sw;
      float ya = base - 4 * k - sk[size_t(j)] * sketchH, yb = base - 4 * k - sk[size_t(j) + 1] * sketchH;
      Color c = Hud::gradeColour((sk[size_t(j) + 1] - sk[size_t(j)]) * metres / run * 100);
      DrawTriangle({xa, ya}, {xa, base}, {xb, base}, c);
      DrawTriangle({xa, ya}, {xb, base}, {xb, yb}, c);
    }
    if (r.gentle) {
      float tw = hud_.measure("Gentle", 20 * k) + 20 * k;
      hud_.panel({rc.x + cw - tw - 8 * k, rc.y + cardH - 40 * k, tw, 30 * k}, {96, 170, 110, 235});
      hud_.text("Gentle", rc.x + cw - tw / 2 - 8 * k, rc.y + cardH - 36 * k, 20 * k, WHITE, 1);
    }
  }
  const Route& r = all[size_t(at)];
  w.route = r.id;
  w.mode = Mode::Rolling;
  w.ftp = p.ftp;
  w.mass = p.mass();
  w.bike = int(r.bike);

  std::string blurb = std::string(biome(r.biome()).name) + "  \xC2\xB7  " + r.blurb;
  float bw = std::min(W - 60 * k, hud_.measure(blurb, 28 * k) + 60 * k);
  hud_.panel({W / 2 - bw / 2, y0 + ch + 16 * k, bw, 54 * k}, {38, 44, 56, 170});
  hud_.textFit(blurb, W / 2, y0 + ch + 25 * k, 28 * k, bw - 40 * k, WHITE, 1);

  struct Opt {
    const char* label;
    int* v;
    int lo, hi, step;
    const char* unit;
    const char* const* names;
  };
  static const char* const kObstacles[] = {"None", "Gentle", "Full"};
  static const char* const kControl[] = {"Hills", "Fixed resistance"};
  static int control;
  if (young) w.control = 0, w.obstacles = std::min(w.obstacles, 1);
  if (w.control == 1) w.control = 0;  // no targets to hold on a route
  control = w.control == 2 ? 1 : 0;
  std::vector<Opt> opts;
  if (r.bike == Bike::Mtb) opts.push_back({"Obstacles", &w.obstacles, 0, young ? 1 : 2, 1, "", kObstacles});
  if (!young) opts.push_back({"Trainer", &control, 0, 1, 1, "", kControl});
  if (w.control == 2) opts.push_back({"Resistance", &w.resistance, 0, 100, 5, "%", nullptr});
  if (w.control == 0) opts.push_back({"Difficulty", &w.difficulty, 0, 150, 10, "%", nullptr});

  const int n = int(opts.size());
  if (pressed(KEY_DOWN)) cursor_ = std::min(n + 1, cursor_ + 1);
  if (pressed(KEY_UP)) cursor_ = std::max(0, cursor_ - 1);
  cursor_ = std::min(cursor_, n + 1);
  const float rw = 760 * k, rh = 60 * k, ox = W / 2 - rw / 2, oy = y0 + ch + 90 * k;
  hud_.panel({ox - 20 * k, oy - 16 * k, rw + 40 * k, float(n + 1) * rh + 24 * k}, kCard);
  for (int i = 0; i <= n; i++) {
    const bool start = i == n;
    const float y = oy + float(i) * rh;
    Rectangle row{ox, y, rw, rh - 8 * k};
    const bool hover = CheckCollisionPointRec(mouse, row);
    if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) cursor_ = i + 1;
    const bool on = cursor_ == i + 1;
    if (on) DrawRectangleRounded(row, 0.3f, 8, {31, 143, 214, 40});
    if (start) {
      hud_.text("Start riding", ox + rw / 2, y + 8 * k, 38 * k, kAccent, 1);
      continue;
    }
    Opt& o = opts[size_t(i)];
    int dv = (on && pressed(KEY_RIGHT) ? o.step : 0) - (on && pressed(KEY_LEFT) ? o.step : 0);
    if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && mouse.x > ox + rw * 0.55f) dv = mouse.x < ox + rw * 0.78f ? -o.step : o.step;
    *o.v = std::clamp(*o.v + dv, o.lo, o.hi);
    char val[48];
    if (o.names) std::snprintf(val, sizeof val, "%s", o.names[*o.v]);
    else std::snprintf(val, sizeof val, "%d%s", *o.v, o.unit);
    hud_.text(o.label, ox + 24 * k, y + 13 * k, 28 * k, kSoft);
    hud_.text(std::string("<  ") + val + "  >", ox + rw - 24 * k, y + 9 * k, 34 * k, kInk, -1);
  }
  if (!young) w.control = control == 1 ? 2 : 0;
  if (young) weekStrip(oy + float(n + 1) * rh + 36 * k);

  hint(std::string(today_.card >= 0 ? "T: today's ride   " : "") + "Tab: workouts and free rides   Left/Right: choose   Up/Down: settings   +/-: " +
       (w.control == 2 ? "resistance" : "difficulty") + " while riding   Enter: start   Esc: back");
  if (IsKeyPressed(KEY_ESCAPE)) {
    profiles_.save();
    screen_ = Screen::Profiles;
    cursor_ = profiles_.last;
    return {};
  }
  const bool clickStart = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, {ox, oy + float(n) * rh, rw, rh - 8 * k});
  if (IsKeyPressed(KEY_ENTER) || clickStart) {
    p.lastCard = kClassicCard;
    profiles_.save();
    MenuResult res;
    res.start = true;
    res.classic = true;
    res.card = kClassicCard;
    res.spec = w;
    return res;
  }
  return {};
}
