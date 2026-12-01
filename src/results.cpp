#include "results.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <vector>

#include "hr_zones.h"

std::string clockText(float seconds) {
  int t = int(seconds);
  char b[32];
  if (t >= 3600) std::snprintf(b, sizeof b, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
  else std::snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60);
  return b;
}

void drawSticker(const Sticker& s, Vector2 c, float r, bool got, const Hud& hud) {
  static const Color kinds[] = {{31, 143, 214, 255}, {46, 160, 90, 255}, {226, 120, 40, 255},
                                {136, 84, 200, 255}, {214, 64, 70, 255},  {40, 150, 160, 255}};
  const Color col = kinds[int(s.kind)], grey{170, 176, 186, 255};
  if (got) {
    DrawCircleV(c, r, col);
    DrawCircleLinesV(c, r * 0.82f, {255, 255, 255, 200});
  } else {
    DrawCircleV(c, r, {255, 255, 255, 120});
    DrawRing(c, r * 0.9f, r, 0, 360, 48, grey);
  }
  const Color ink = got ? WHITE : grey;
  switch (s.kind) {
    case StickerKind::Climbing:  // a mountain with a snowy top
      DrawTriangle({c.x, c.y - r * 0.55f}, {c.x - r * 0.6f, c.y + r * 0.4f}, {c.x + r * 0.6f, c.y + r * 0.4f}, ink);
      break;
    case StickerKind::Rested:  // a crescent moon
      DrawCircleV({c.x - r * 0.08f, c.y}, r * 0.5f, ink);
      DrawCircleV({c.x + r * 0.14f, c.y - r * 0.12f}, r * 0.42f, got ? col : Color{255, 255, 255, 255});
      break;
    default: {
      std::string n = std::to_string(int(s.goal));
      float size = r * (n.size() > 2 ? 0.72f : 0.95f);
      hud.text(n, c.x, c.y - size * 0.55f, size, ink, 1);
    }
  }
}

void ResultsScreen::open(const RideSummary& s, std::vector<RideSample> samples, std::string rider, Adjust adjust,
                         int now, bool saved) {
  s_ = s;
  samples_ = std::move(samples);
  rider_ = std::move(rider);
  adjust_ = adjust;
  now_ = now;
  saved_ = saved;
  choice_ = 1;
  feel_ = Feel::Unsaid;
  week.clear();
  load = -1;
  young = false;
  stickers.clear();
  weekNote.clear();
  bests.clear();
  newBests = 0;
  maxHr = 0;
  hrYoung = false;
  hrNote.clear();
}

bool ResultsScreen::frame() {
  const float W = float(GetScreenWidth()), H = float(GetScreenHeight()), k = H / 1080.0f;
  hud_.titleBand();
  hud_.textOnScene("Ride done", W / 2, 60 * k, 84 * k, WHITE, 1);
  char when[64] = "";
  std::time_t t = std::time_t(s_.start);
  if (std::tm* lt = std::localtime(&t)) std::strftime(when, sizeof when, "%a %e %b, %H:%M", lt);
  hud_.textOnScene(rider_ + "  \xC2\xB7  " + s_.workout + "  \xC2\xB7  " + when, W / 2, 160 * k, 30 * k, {255, 255, 255, 220}, 1);

  // The numbers, as tiles: training load and heart rate too when there are.
  const bool hr = s_.avgHeartRate > 0;
  char b[8][32];
  char sub[48] = "";
  std::snprintf(b[0], 32, "%s", clockText(s_.seconds).c_str());
  std::snprintf(b[1], 32, "%.1f km", s_.distance / 1000);
  std::snprintf(b[2], 32, "%d m", int(std::lround(s_.climbed)));
  std::snprintf(b[3], 32, "%d W", int(std::lround(s_.avgPower)));
  std::snprintf(b[4], 32, "%d W", int(std::lround(s_.normPower)));
  std::snprintf(b[5], 32, "%d W", int(std::lround(s_.maxPower)));
  std::snprintf(b[6], 32, "%d", int(std::lround(load)));
  std::snprintf(b[7], 32, "%d bpm", int(std::lround(s_.avgHeartRate)));
  std::vector<const char*> labels{"TIME", "DISTANCE", "CLIMBING", "AVERAGE POWER", "NORMALISED POWER", "MAX POWER"};
  std::vector<int> which{0, 1, 2, 3, 4, 5};
  if (load >= 0) labels.push_back("TRAINING LOAD"), which.push_back(6);
  if (hr) {
    std::snprintf(sub, sizeof sub, "%s  \xC2\xB7  MAX %d", load >= 0 ? "AVG HR" : "HEART RATE", int(std::lround(s_.maxHeartRate)));
    labels.push_back(sub), which.push_back(7);
  }
  const int nt = int(which.size());
  float tw = (nt == 8 ? 204 : nt == 7 ? 236 : 260) * k, th = 130 * k, gap = (nt == 8 ? 12 : 20) * k,
        x0 = W / 2 - (float(nt) * tw + float(nt - 1) * gap) / 2, y0 = 230 * k;
  for (int i = 0; i < nt; i++) {
    Rectangle r{x0 + float(i) * (tw + gap), y0, tw, th};
    hud_.panel(r);
    hud_.text(b[which[size_t(i)]], r.x + tw / 2, r.y + 18 * k, (nt == 8 ? 48 : 56) * k, kInk, 1);
    hud_.text(labels[size_t(i)], r.x + tw / 2, r.y + 90 * k, 20 * k, kSoft, 1);
  }

  // The road's profile, distance along and height up, coloured by grade.
  // Personal bests and the ghost go in a line or two in gold under it.
  std::vector<std::string> bestLines;
  const float bestSize = 28 * k;
  for (auto& b : bests) {
    if (bestLines.empty()) {
      bestLines.push_back(b);
      continue;
    }
    std::string with = bestLines.back() + "   \xC2\xB7   " + b;
    if (hud_.measure(with, bestSize) > 1560 * k) bestLines.push_back(b);
    else bestLines.back() = with;
  }
  if (bestLines.size() > 2) bestLines.resize(2);
  const float bestsH = bestLines.empty() ? 0 : (bestLines.size() == 1 ? 54 : 86) * k;
  // Time in each heart rate zone, as a strip of pills in the zones' colours.
  const std::array<float, kHrZones> inZone = timeInZones(samples_, maxHr);
  float zoned = 0;
  for (float t : inZone) zoned += t;
  const float hrH = zoned >= 1 ? 58 * k : 0;
  // A line about the FTP takes room from the road's profile, as do the bests
  // and a young rider's stickers; with all of them the profile goes.
  const float lift = ftp.empty() ? 0 : 40 * k, youngH = young ? 90 * k : 0;
  float roadH = 250 * k - lift - (bestsH > 0 ? bestsH + 20 * k : 0) - (young ? youngH + 20 * k : 0) - (hrH > 0 ? hrH + 20 * k : 0);
  const bool road = roadH >= 80 * k;
  Rectangle pr{W / 2 - 800 * k, 400 * k, 1600 * k, road ? roadH : 0};
  if (road) hud_.panel({pr.x - 20 * k, pr.y - 16 * k, pr.width + 40 * k, pr.height + 32 * k});
  // The strips under it start here.
  const float below = road ? pr.y + pr.height + 28 * k : pr.y - 16 * k;
  if (road && samples_.size() >= 2 && samples_.back().distance > 10) {
    float lo = samples_[0].elevation, hi = lo;
    for (auto& s : samples_) lo = std::min(lo, s.elevation), hi = std::max(hi, s.elevation);
    hi = std::max(hi, lo + 30);
    const float dist = samples_.back().distance, base = pr.y + pr.height - 30 * k, span = pr.height - 60 * k;
    const int cols = 200;
    size_t j = 0;
    auto elevAt = [&](float d) {
      while (j + 1 < samples_.size() && samples_[j + 1].distance < d) j++;
      const RideSample &a = samples_[j], &c = samples_[std::min(j + 1, samples_.size() - 1)];
      float f = c.distance > a.distance ? std::clamp((d - a.distance) / (c.distance - a.distance), 0.0f, 1.0f) : 0;
      return a.elevation + (c.elevation - a.elevation) * f;
    };
    float prevE = elevAt(0);
    for (int i = 0; i < cols; i++) {
      float d1 = dist * float(i + 1) / cols, e1 = elevAt(d1);
      float grade = (e1 - prevE) / (dist / cols) * 100;
      float xa = pr.x + pr.width * float(i) / cols, xb = pr.x + pr.width * float(i + 1) / cols;
      float ya = base - (prevE - lo) / (hi - lo) * span, yb = base - (e1 - lo) / (hi - lo) * span;
      Color c = Hud::gradeColour(grade);
      DrawTriangle({xa, ya}, {xa, base}, {xb, base}, c);
      DrawTriangle({xa, ya}, {xb, base}, {xb, yb}, c);
      prevE = e1;
    }
    std::snprintf(b[0], 32, "%d m", int(std::lround(hi)));
    hud_.text(b[0], pr.x + 8 * k, pr.y + 4 * k, 22 * k, kSoft);
    std::snprintf(b[0], 32, "%.1f km", dist / 1000);
    hud_.text(b[0], pr.x + pr.width - 8 * k, base + 4 * k, 22 * k, kSoft, -1);
  } else if (road) {
    hud_.text("Too short a ride to draw", pr.x + pr.width / 2, pr.y + pr.height / 2 - 16 * k, 30 * k, kSoft, 1);
  }

  if (!bestLines.empty()) {
    Rectangle br{pr.x - 20 * k, below, pr.width + 40 * k, bestsH};
    hud_.panel(br, Color{255, 236, 170, 240});
    for (size_t i = 0; i < bestLines.size(); i++)
      hud_.text((i == 0 && newBests > 0 ? (newBests == 1 ? "New best!   " : "New bests!   ") : "") + bestLines[i], W / 2,
                br.y + (10 + 34 * float(i)) * k, bestSize, kInk, 1);
  }
  if (hrH > 0) {
    Rectangle zr{pr.x - 20 * k, below + (bestsH > 0 ? bestsH + 20 * k : 0), pr.width + 40 * k, hrH};
    hud_.panel(zr);
    float x = zr.x + 26 * k;
    hud_.text("Heart rate", x, zr.y + 13 * k, 28 * k, kSoft);
    x += hud_.measure("Heart rate", 28 * k) + 24 * k;
    for (int z = 1; z <= kHrZones; z++) {
      float t = inZone[size_t(z - 1)];
      if (t < 1) continue;
      std::string l = std::string(hrZoneName(z, hrYoung)) + " " + clockText(t);
      float w = hud_.measure(l, 26 * k) + 30 * k;
      Color c = Hud::hrZoneColour(z);
      DrawRectangleRounded({x, zr.y + 9 * k, w, 40 * k}, 0.5f, 6, c);
      hud_.text(l, x + w / 2, zr.y + 15 * k, 26 * k, WHITE, 1);
      x += w + 12 * k;
    }
    if (!hrNote.empty()) hud_.text(hrNote, zr.x + zr.width - 26 * k, zr.y + 15 * k, 26 * k, kInk, -1);
  }
  if (young) {
    // What this ride earned, for turning up; then the week, or a rest day.
    Rectangle sr{pr.x - 20 * k, below + (bestsH > 0 ? bestsH + 20 * k : 0) + (hrH > 0 ? hrH + 20 * k : 0), pr.width + 40 * k, youngH};
    hud_.panel(sr);
    if (stickers.empty()) {
      hud_.text(weekNote.empty() ? "Every ride counts towards your next sticker" : weekNote, W / 2, sr.y + 26 * k,
                34 * k, kInk, 1);
    } else {
      std::string head = stickers.size() == 1 ? "New sticker!" : "New stickers!";
      float x = sr.x + 30 * k;
      hud_.text(head, x, sr.y + 10 * k, 34 * k, kAccent);
      if (!weekNote.empty()) hud_.text(weekNote, x, sr.y + 54 * k, 22 * k, kSoft);
      x += std::max(hud_.measure(head, 34 * k), weekNote.empty() ? 0.0f : hud_.measure(weekNote, 22 * k)) + 40 * k;
      for (size_t i = 0; i < stickers.size() && x < sr.x + sr.width - 200 * k; i++) {
        const Sticker& st = allStickers()[size_t(stickers[i])];
        drawSticker(st, {x + 38 * k, sr.y + sr.height / 2}, 36 * k, true, hud_);
        hud_.text(st.name, x + 86 * k, sr.y + 30 * k, 30 * k, kInk);
        x += 86 * k + hud_.measure(st.name, 30 * k) + 36 * k;
      }
    }
  }

  // How did it feel? The answer sets next time's difficulty or intensity for this ride.
  hud_.textOnPill("How did that feel?", W / 2, 700 * k - lift, 40 * k);
  const char* answers[] = {"Too easy", "About right", "Too hard"};
  float bw = 300 * k, bh = 84 * k, bx0 = W / 2 - (3 * bw + 2 * 30 * k) / 2, by = 770 * k - lift;
  Vector2 mouse = GetMousePosition();
  if (feel_ == Feel::Unsaid) {
    if (IsKeyPressed(KEY_LEFT)) choice_ = std::max(0, choice_ - 1);
    if (IsKeyPressed(KEY_RIGHT)) choice_ = std::min(2, choice_ + 1);
  }
  bool picked = false;
  for (int i = 0; i < 3; i++) {
    Rectangle r{bx0 + float(i) * (bw + 30 * k), by, bw, bh};
    bool hover = CheckCollisionPointRec(mouse, r);
    if (feel_ == Feel::Unsaid && hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) choice_ = i, picked = true;
    bool on = i == choice_;
    bool chosen = feel_ != Feel::Unsaid && int(feel_) - 1 == i;
    hud_.panel(r, chosen ? Color{31, 143, 214, 255} : on ? Color{255, 255, 255, 250} : Color{255, 252, 245, 200});
    if (on && feel_ == Feel::Unsaid) DrawRectangleRoundedLinesEx(r, 0.28f, 8, 4 * k, kAccent);
    hud_.text(answers[i], r.x + bw / 2, r.y + 22 * k, 38 * k, chosen ? WHITE : kInk, 1);
  }
  bool enter = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
  if (feel_ == Feel::Unsaid && (picked || enter)) {
    feel_ = Feel(choice_ + 1);
    enter = false;  // this press answered; the next one leaves
  }
  std::string note = nextTimeNote(adjust_, now_, feel_);
  if (!saved_) note += note.empty() ? "Too short to save" : "  \xC2\xB7  too short to save";
  if (!note.empty()) hud_.textOnPill(note, W / 2, by + bh + 22 * k, 26 * k);
  // Then, in turn: what the ride did to the FTP, the Strava upload, the week.
  float line = by + bh + 76 * k;
  if (!ftp.empty()) {
    const float fw = hud_.measure(ftp, 28 * k) + 60 * k;
    hud_.panel({W / 2 - fw / 2, line - 6 * k, fw, 44 * k}, {31, 143, 214, 235});
    hud_.text(ftp, W / 2, line, 28 * k, WHITE, 1);
    line += 48 * k;
  }
  if (!strava.empty()) hud_.textOnPill(strava, W / 2, line, 24 * k), line += 46 * k;
  if (!week.empty()) hud_.textOnPill(week, W / 2, line, 26 * k);

  const char* hint = feel_ == Feel::Unsaid ? "Left/Right: choose   Enter: answer   Esc: skip" : "Enter: back to the rides";
  float hw = hud_.measure(hint, 24 * k) + 60 * k;
  hud_.panel({W / 2 - hw / 2, H - 80 * k, hw, 50 * k});
  hud_.text(hint, W / 2, H - 68 * k, 24 * k, kSoft, 1);
  return (feel_ != Feel::Unsaid && (enter || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))) || IsKeyPressed(KEY_ESCAPE);
}
