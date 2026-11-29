#include "menu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <cstdlib>

#include "qrcodegen.hpp"
#include "results.h"
#include "rewards.h"
#include "sound_settings.h"
#include "strava.h"
#include "strava_login.h"

namespace {
float K() { return GetScreenHeight() / 1080.0f; }
bool pressed(int key) { return IsKeyPressed(key) || IsKeyPressedRepeat(key); }
const Color kCard{255, 252, 245, 235}, kCardOn{255, 255, 255, 250};
}  // namespace

void Menu::title(const std::string& t, const std::string& sub) {
  float k = K(), W = float(GetScreenWidth());
  hud_.text(t, W / 2, 70 * k, 84 * k, WHITE, 1);
  hud_.text(sub, W / 2, 170 * k, 30 * k, {255, 255, 255, 220}, 1);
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
    case Screen::Stickers: stickersScreen(); break;
  }
  return {};
}

void Menu::show(int screen) {
  screen_ = Screen(screen);
  rides_.clear();  // a ride may have been added since
  mode_ = profile().lastCard;
  cursor_ = 0;
  if (screen_ == Screen::History) {
    history_ = profile().id.empty() ? std::vector<RideSummary>{} : loadRides(profiles_.ridesDir(profile()));
    std::reverse(history_.begin(), history_.end());
  }
}

void Menu::historyScreen() {
  float k = K(), W = float(GetScreenWidth());
  const Profile& p = profile();
  float total = 0, km = 0;
  for (auto& r : history_) total += r.seconds, km += r.distance / 1000;
  char sub[128];
  std::snprintf(sub, sizeof sub, "%zu ride%s  \xC2\xB7  %.0f km  \xC2\xB7  %s in the saddle", history_.size(),
                history_.size() == 1 ? "" : "s", double(km), clockText(total).c_str());
  title(p.name + "'s rides", history_.empty() ? "None yet: they appear here once ridden" : sub);
  const int shown = 12, n = int(history_.size());
  int maxTop = std::max(0, n - shown);
  if (pressed(KEY_DOWN)) cursor_ = std::min(maxTop, cursor_ + 1);
  if (pressed(KEY_UP)) cursor_ = std::max(0, cursor_ - 1);
  cursor_ = std::clamp(cursor_ - int(GetMouseWheelMove()), 0, maxTop);
  const char* heads[] = {"When", "Ride", "Time", "Distance", "Climbing", "Average", "Normalised", "Felt"};
  const float cols[] = {0, 290, 600, 760, 940, 1110, 1280, 1460};
  float tw = 1640 * k, x0 = W / 2 - tw / 2, y0 = 230 * k, rh = 54 * k;
  hud_.panel({x0 - 20 * k, y0 - 16 * k, tw + 40 * k, (std::min(n, shown) + 1) * rh + 30 * k}, kCard);
  for (int c = 0; c < 8; c++) hud_.text(heads[c], x0 + cols[c] * k + 16 * k, y0, 24 * k, kSoft);
  for (int i = 0; i < std::min(shown, n - cursor_); i++) {
    const RideSummary& r = history_[size_t(cursor_ + i)];
    float y = y0 + float(i + 1) * rh;
    char when[48] = "";
    std::time_t t = std::time_t(r.start);
    if (std::tm* lt = std::localtime(&t)) std::strftime(when, sizeof when, "%a %e %b %H:%M", lt);
    char v[6][32];
    std::snprintf(v[0], 32, "%s", clockText(r.seconds).c_str());
    std::snprintf(v[1], 32, "%.1f km", double(r.distance / 1000));
    std::snprintf(v[2], 32, "%d m", int(std::lround(r.climbed)));
    std::snprintf(v[3], 32, "%d W", int(std::lround(r.avgPower)));
    std::snprintf(v[4], 32, "%d W", int(std::lround(r.normPower)));
    std::snprintf(v[5], 32, "%s", feelName(r.feel));
    std::string cells[] = {when, r.workout, v[0], v[1], v[2], v[3], v[4], v[5]};
    for (int c = 0; c < 8; c++) hud_.text(cells[c], x0 + cols[c] * k + 16 * k, y + 6 * k, 28 * k, kInk);
  }
  hint(n > shown ? "Up/Down: scroll   Esc: back" : "Esc: back");
  if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_R)) {
    screen_ = Screen::Profiles;
    cursor_ = profiles_.last;
  }
}

const std::vector<RideSummary>& Menu::ridesOf(const Profile& p) {
  auto it = rides_.find(p.id);
  if (it == rides_.end())
    it = rides_.emplace(p.id, p.id.empty() ? std::vector<RideSummary>{} : loadRides(profiles_.ridesDir(p))).first;
  return it->second;
}

void Menu::stickersScreen() {
  float k = K(), W = float(GetScreenWidth());
  const Profile& p = profile();
  const auto& rides = ridesOf(p);
  const Progress pr = progress(rides);
  const std::vector<int> got = earned(pr);
  const auto& all = allStickers();
  const int streak = currentStreak(rides, long(std::time(nullptr)));
  char sub[160];
  std::snprintf(sub, sizeof sub, "%zu of %zu  \xC2\xB7  for riding, not for going fast%s", got.size(), all.size(),
                streak > 1 ? ("  \xC2\xB7  " + std::to_string(streak) + " weeks in a row").c_str() : "");
  title(p.name + "'s stickers", sub);
  // A column for each kind, its stickers top to bottom, easiest first.
  const int kinds = 6;
  const float cw = 290 * k, gap = 20 * k, x0 = W / 2 - (kinds * cw + (kinds - 1) * gap) / 2, y0 = 236 * k, rh = 112 * k;
  for (int c = 0; c < kinds; c++) {
    float x = x0 + float(c) * (cw + gap);
    hud_.panel({x, y0, cw, 46 * k + 6 * rh}, kCard);
    hud_.text(kindName(StickerKind(c)), x + cw / 2, y0 + 10 * k, 28 * k, kSoft, 1);
    int row = 0;
    for (size_t i = 0; i < all.size(); i++) {
      if (int(all[i].kind) != c) continue;
      const bool have = std::find(got.begin(), got.end(), int(i)) != got.end();
      float y = y0 + 50 * k + float(row++) * rh;
      drawSticker(all[i], {x + 54 * k, y + rh / 2}, 40 * k, have, hud_);
      hud_.text(all[i].name, x + 106 * k, y + 26 * k, 28 * k, have ? kInk : kSoft);
      std::string how = all[i].how;
      if (!have && all[i].kind != StickerKind::Rides) {
        // How far along, for the ones counted in amounts.
        float v = pr.of(all[i].kind);
        char b[48];
        if (all[i].kind == StickerKind::Distance) std::snprintf(b, sizeof b, "%.0f of %.0f km", double(v), double(all[i].goal));
        else if (all[i].kind == StickerKind::Climbing) std::snprintf(b, sizeof b, "%d of %d m", int(v), int(all[i].goal));
        else if (all[i].kind == StickerKind::Hours) std::snprintf(b, sizeof b, "%.1f of %d hours", double(v), int(all[i].goal));
        else std::snprintf(b, sizeof b, "best so far: %d", int(v));
        how = b;
      } else if (!have) {
        how = std::to_string(pr.rides) + " of " + std::to_string(int(all[i].goal));
      }
      hud_.text(have ? "Got it!" : how, x + 106 * k, y + 62 * k, 20 * k, have ? kAccent : kSoft);
    }
  }
  hint("Esc: back");
  if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_T)) {
    screen_ = Screen::Profiles;
    cursor_ = profiles_.last;
  }
}

void Menu::weekStrip(float y) {
  float k = K(), W = float(GetScreenWidth());
  const WeekView v = thisWeek(ridesOf(profile()), long(std::time(nullptr)));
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
        int got = int(earned(progress(rides)).size()), streak = currentStreak(rides, long(std::time(nullptr)));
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
  else if (cursor_ < n && list[size_t(cursor_)].young())
    hint("Enter: ride   R: rides   T: stickers   E: edit   N: new   S: sound   Delete: remove   Esc: quit");
  else hint("Enter: ride   R: rides   E: edit   N: new   S: sound   Delete: remove   Esc: quit");

  bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
               CheckCollisionPointRec(mouse, {x, y0 + cursor_ * (ch + 18 * k), cw, ch});
  if (IsKeyPressed(KEY_ESCAPE)) quit = true;
  if ((IsKeyPressed(KEY_ENTER) || click) && cursor_ < n) {
    profiles_.last = cursor_;
    profiles_.save();
    screen_ = Screen::Workout;
    mode_ = list[size_t(cursor_)].lastCard;
    cursor_ = 0;
    return;
  }
  if (IsKeyPressed(KEY_N) || ((IsKeyPressed(KEY_ENTER) || click) && cursor_ == n)) {
    draft_ = Profile{};
    draft_.name = "Rider " + std::to_string(n + 1);
    draft_.jersey = n % kJerseyCount;
    editing_ = -1;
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
  if (IsKeyPressed(KEY_T) && cursor_ < n && list[size_t(cursor_)].young()) {
    profiles_.last = cursor_;
    show(6);
    return;
  }
  if (IsKeyPressed(KEY_S) && mix_) {
    show(5);
    return;
  }
  if (IsKeyPressed(KEY_E) && cursor_ < n) {
    draft_ = list[size_t(cursor_)];
    editing_ = cursor_;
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
  enum { Name, Age, Rider, Bike, Ftp, Kit, Gears, Strava, Done, Count };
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
      default: field_.clear();
    }
  };
  if (pressed(KEY_DOWN) || pressed(KEY_TAB)) commit(), cursor_ = std::min(Count - 1, cursor_ + 1), load();
  if (pressed(KEY_UP)) commit(), cursor_ = std::max(0, cursor_ - 1), load();
  if (cursor_ <= Ftp) typeInto(field_, cursor_ == Name ? 24 : cursor_ == Age ? 3 : 5, cursor_ != Name);
  if (cursor_ == Kit) {
    if (pressed(KEY_RIGHT)) draft_.jersey = (draft_.jersey + 1) % kJerseyCount;
    if (pressed(KEY_LEFT)) draft_.jersey = (draft_.jersey + kJerseyCount - 1) % kJerseyCount;
  }
  if (cursor_ == Gears && (pressed(KEY_LEFT) || pressed(KEY_RIGHT) || IsKeyPressed(KEY_SPACE)))
    draft_.gears = !draft_.gears;
  if (cursor_ == Strava && draft_.strava.connected() &&
      (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_SPACE)))
    draft_.strava.enabled = !draft_.strava.enabled;
  if (cursor_ == Strava && draft_.strava.connected() && IsKeyPressed(KEY_D)) draft_.strava = StravaLink{};

  const char* labels[] = {"Name", "Age", "Rider weight (kg)", "Bike weight (kg)", "FTP (W)", "Kit", "Virtual gears", "Strava", ""};
  float cw = 900 * k, rh = 76 * k, x = W / 2 - cw / 2, y0 = 240 * k;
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
      case Ftp: value = on ? field_ + "_" : numberText(draft_.ftp); break;
      case Kit: {
        value = std::string("<  ") + kJerseys[draft_.jersey].name + "  >";
        DrawCircle(int(x + cw - 40 * k), int(y + rh / 2 - 4 * k), 22 * k, kJerseys[draft_.jersey].colour);
        DrawCircle(int(x + cw - 40 * k), int(y + rh / 2 - 4 * k), 9 * k, kJerseys[draft_.jersey].trim);
        break;
      }
      case Gears:
        value = draft_.gears ? "<  On  >   \xC2\xB7  Up/Down shift on hills rides" : "<  Off  >";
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
    cursor_ = 6;  // the Strava row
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
  title("What's the ride?", profile().name + "  \xC2\xB7  FTP " + std::to_string(int(profile().ftp)) + " W");
  const char* names[kRideCards] = {"Big climb", "Rolling hills", "Intervals", "Random", "Col des Marmottes",
                                   "Sweet spot", "Pyramid", "Over-unders", "30/30s", "Tempo", "Sprints", "Endurance", "Recovery"};
  const char* blurbs[kRideCards] = {
      "One long climb to a col, then down and away", "Ups and downs, with rests on the descents",
      "Steep efforts, easy road between", "Hills of every sort, with an easy stretch every few minutes",
      "The first course, as made", "Long steady climbs just under threshold (88 to 94% of FTP)",
      "Sweet spot blocks that shorten each time: 5, 4, 3, 2, 1 minutes",
      "2 minutes under threshold, 2 over, back and forth", "30 seconds hard up a kicker, 30 easy down it, in sets",
      "A long steady false flat at a pace you could hold for ages", "Flat-out sprints of about 10 seconds between gantries",
      "Long and steady on gentle road, at an easy chatting pace (56 to 75% of FTP)",
      "A short, very easy spin on flat road to loosen the legs (under 55% of FTP)"};
  // Young riders get the free-form rides, not the structured ones.
  const bool young = profile().young();
  std::vector<int> cards = young ? std::vector<int>{1, 3, 4} : std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  int at = int(std::find(cards.begin(), cards.end(), mode_) - cards.begin());
  if (at == int(cards.size())) at = 0, mode_ = cards[0];
  const int nc = int(cards.size());
  if (pressed(KEY_RIGHT) && cursor_ == 0) mode_ = cards[size_t((at + 1) % nc)];
  if (pressed(KEY_LEFT) && cursor_ == 0) mode_ = cards[size_t((at + nc - 1) % nc)];
  // Up to five cards in a row; more go in two smaller rows.
  const bool twoRows = nc > 5;
  const int perRow = twoRows ? (nc + 1) / 2 : nc;
  float cw = std::min((twoRows ? 280 : 330) * k, (W - 80 * k - float(perRow - 1) * (twoRows ? 16 : 24) * k) / float(perRow)), cardH = (twoRows ? 124 : 210) * k, gap = (twoRows ? 16 : 24) * k, y0 = 240 * k;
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
        {0.2f, 0.21f, 0.2f, 0.22f, 0.21f, 0.2f, 0.21f, 0.2f}};
    const float sketchH = (twoRows ? 40 : 70) * k, pad = (twoRows ? 24 : 30) * k;
    for (int j = 0; j < 7; j++) {
      float xa = r.x + pad + j * (cw - 2 * pad) / 7, xb = xa + (cw - 2 * pad) / 7, base = r.y + cardH - (twoRows ? 16 : 30) * k;
      float ya = base - shapes[i][j] * sketchH, yb = base - shapes[i][j + 1] * sketchH;
      Color c = Hud::gradeColour((shapes[i][j + 1] - shapes[i][j]) * 30);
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
  if (mode_ == 2 || mode_ > kClassicCard) {  // no length setting: say what the settings add up to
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
    default: break;
  }
  if (!young && mode_ > kClassicCard) {
    opts.push_back(num("Warm-up", &w.warmMin, 0, 20, 1, "min"));
    opts.push_back(num("Cool-down", &w.coolMin, 0, 20, 1, "min"));
  }
  static const char* const kBikes[] = {"Road", "Mountain bike"};
  static const char* const kScenery[] = {"Mixed", "Alpine", "Autumn woods", "Red rock canyon", "Winter",
                                         "Coast", "Tuscan hills", "Highland moor"};
  opts.push_back({"Bike", nullptr, &w.bike, 0, 1, 1, "", kBikes});
  opts.push_back({"Scenery", nullptr, &w.scenery, 0, 7, 1, "", kScenery});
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

  hint(std::string("Left/Right: choose   Up/Down: settings   +/-: ") +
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
  if (IsKeyPressed(KEY_ENTER) || clickStart) {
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
