#include "hud.h"

#include <cstdlib>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "hr_zones.h"
#include "legible.h"
#include "paths.h"

const Color kInk{38, 44, 56, 255}, kSoft{98, 108, 124, 255}, kAccent{31, 143, 214, 255};
static const Color kShadow{20, 30, 40, 50};

void Hud::load() {
  std::string path = dataRoot() + "/assets/fonts/Fredoka.ttf";
  // Printable ASCII plus the middle dot and degree sign.
  int cps[97];
  int n = 0;
  for (int c = 32; c < 127; c++) cps[n++] = c;
  cps[n++] = 0xB7;
  cps[n++] = 0xB0;
  font_ = LoadFontEx(path.c_str(), 72, cps, n);
  SetTextureFilter(font_.texture, TEXTURE_FILTER_BILINEAR);
  fontSmall_ = LoadFontEx(path.c_str(), 32, cps, n);
  SetTextureFilter(fontSmall_.texture, TEXTURE_FILTER_BILINEAR);
}

void Hud::unload() {
  UnloadFont(font_);
  UnloadFont(fontSmall_);
}

float hudK(float screenHeight) { return screenHeight / 1080.0f * kHudScale; }
float hudK() { return hudK(float(GetScreenHeight())); }

Rectangle hudProfileRect(float W, float H) {
  // As wide as before times the scale, kept in the middle.
  const float k = hudK(H), w = W * 0.64f * kHudScale;
  return {(W - w) / 2, H - 150 * k, w, 118 * k};
}

Color Hud::gradeColour(float g) {
  if (g < -1) return {90, 160, 210, 255};  // downhill: blue
  if (g < 3) return {108, 191, 90, 255};
  if (g < 6) return {242, 194, 48, 255};
  if (g < 9) return {240, 138, 50, 255};
  if (g < 12) return {216, 67, 59, 255};
  return {107, 42, 58, 255};
}

Color Hud::zoneColour(int z) {
  switch (z) {
    case 1: return {150, 156, 166, 255};  // recovery: grey
    case 2: return {52, 134, 214, 255};   // endurance: blue
    case 3: return {70, 170, 90, 255};    // tempo: green
    case 4: return {242, 194, 48, 255};   // threshold: yellow
    case 5: return {240, 138, 50, 255};   // VO2 max: orange
    case 6: return {216, 67, 59, 255};    // anaerobic: red
    case 7: return {140, 70, 170, 255};   // sprint: purple
    default: return kSoft;
  }
}

Color Hud::hrZoneColour(int z) {
  switch (z) {
    case 1: return {150, 156, 166, 255};  // recovery: grey
    case 2: return {52, 134, 214, 255};   // easy: blue
    case 3: return {70, 170, 90, 255};    // aerobic: green
    case 4: return {240, 138, 50, 255};   // threshold: orange
    case 5: return {216, 67, 59, 255};    // maximum: red
    default: return kSoft;
  }
}

float Hud::measure(const std::string& s, float size) const { return MeasureTextEx(fontFor(size), s.c_str(), size, 0).x; }

void Hud::text(const std::string& s, float x, float y, float size, Color col, int align) const {
  float w = measure(s, size);
  float px = align < 0 ? x - w : (align > 0 ? x - w / 2 : x);
  DrawTextEx(fontFor(size), s.c_str(), {px, y}, size, 0, col);
}

void Hud::textOnScene(const std::string& s, float x, float y, float size, Color col, int align) const {
  float w = measure(s, size);
  float px = align < 0 ? x - w : (align > 0 ? x - w / 2 : x);
  // Eight copies round the words, then one a little lower, in the halo
  // colour faded with the words; then the words. Nine more quads a glyph.
  float r = std::max(1.5f, size * 0.035f);
  Color h = legible::kHalo;
  h.a = (unsigned char)(int(h.a) * col.a / 255);
  Color soft = h;
  soft.a = (unsigned char)(h.a / 2);
  for (int i = 0; i < 8; i++) {
    float a = float(i) * PI / 4;
    DrawTextEx(fontFor(size), s.c_str(), {px + std::cos(a) * r, y + std::sin(a) * r}, size, 0, soft);
  }
  DrawTextEx(fontFor(size), s.c_str(), {px, y + size * 0.05f}, size, 0, h);
  DrawTextEx(fontFor(size), s.c_str(), {px, y}, size, 0, col);
}

void Hud::textOnPill(const std::string& s, float x, float y, float size, Color col) const {
  float w = measure(s, size) + size * 1.6f, h = size * 1.6f;
  DrawRectangleRounded({x - w / 2, y - size * 0.28f, w, h}, 0.5f, 8, legible::kPill);
  text(s, x, y, size, col, 1);
}

void Hud::titleBand() const {
  // A few gradient quads following legible::bandAlpha down the screen.
  const float k = GetScreenHeight() / 1080.0f, W = float(GetScreenWidth()), step = 20;
  for (float y = 0; y < legible::kBandEnd; y += step) {
    Color a = legible::kBand, b = legible::kBand;
    a.a = (unsigned char)legible::bandAlpha(y);
    b.a = (unsigned char)legible::bandAlpha(y + step);
    int y0 = int(std::lround(y * k)), y1 = int(std::lround((y + step) * k));
    DrawRectangleGradientV(0, y0, int(W), y1 - y0, a, b);
  }
}

void Hud::textFit(const std::string& s, float x, float y, float size, float width, Color col, int align) const {
  float w = measure(s, size);
  float sz = w > width && w > 0 ? size * width / w : size;
  text(s, x, y + (size - sz) * 0.5f, sz, col, align);
}

void Hud::panel(Rectangle r, Color fill) const {
  float k = GetScreenHeight() / 1080.0f;
  DrawRectangleRounded({r.x + 3 * k, r.y + 5 * k, r.width, r.height}, 0.28f, 8, kShadow);
  DrawRectangleRounded(r, 0.28f, 8, fill);
}

void Hud::toast(const std::string& title, const std::string& sub, float secs) {
  if (std::getenv("TRAINER_NO_TOAST")) return;  // for pictures of the land
  toastTitle_ = title;
  toastSub_ = sub;
  toastLeft_ = toastTotal_ = secs;
}

void Hud::draw(const Course& c, const Ride& r, int stage, float difficulty, float ftp,
               const std::string& trainerNote, const HudGuide* guide) {
  const float W = float(GetScreenWidth()), H = float(GetScreenHeight()), k = hudK(H);
  char buf[96];
  const bool young = guide && guide->young;
  const float power = guide && guide->power >= 0 ? guide->power : r.power;
  float belowTarget = 0;  // where the target panel ends, when there is one

  // Stage and what part of the workout this is, top left.
  float into = 0, left = 0;
  const Segment* seg = c.segmentAt(r.s, &into, &left);
  panel({28 * k, 26 * k, 560 * k, 92 * k});
  text(c.name, 52 * k, 34 * k, 44 * k, kInk);
  std::string sub = "Stage " + std::to_string(stage + 1);
  if (seg && !seg->label.empty()) {
    std::snprintf(buf, sizeof buf, "  \xC2\xB7  %s  \xC2\xB7  %.1f km left", seg->label.c_str(), left / 1000);
    sub += buf;
  }
  text(sub, 52 * k, 80 * k, 24 * k, seg && seg->effort ? Color{200, 60, 50, 255} : kSoft);

  // The power this part of a structured workout asks for, under the
  // numbers: the target and how far off it the rider is, how long this
  // part has left, and what comes after it.
  if (seg && seg->target != 0 && (ftp > 0 || seg->target < 0)) {
    const StepInfo* st = guide && guide->step.valid ? &guide->step : nullptr;
    Rectangle tp{W - 28 * k - 600 * k, 186 * k, 300 * k, st ? (st->hasNext ? 178 * k : 116 * k) : 64 * k};
    panel(tp);
    belowTarget = tp.y + tp.height + 14 * k;
    if (seg->target < 0) {
      text("FLAT OUT!", tp.x + tp.width / 2, tp.y + 12 * k, 38 * k, Color{200, 60, 50, 255}, 1);
    } else {
      int want = int(std::lround(ftp * seg->target / 100 / 5) * 5);
      std::snprintf(buf, sizeof buf, "Ride %d W", want);
      bool close = std::fabs(power - float(want)) <= std::max(10.0f, want * 0.05f);
      text(buf, tp.x + 22 * k, tp.y + 12 * k, 38 * k, kInk);
      text(close ? "on target" : power < want ? "push on" : "ease off", tp.x + tp.width - 18 * k, tp.y + 22 * k,
           22 * k, close ? Color{46, 140, 84, 255} : kSoft, -1);
    }
    if (st) {
      // Time left, over a bar that fills as the part is ridden.
      text(countdownText(st->left) + " left", tp.x + 22 * k, tp.y + 56 * k, 32 * k, kInk);
      Rectangle bar{tp.x + 22 * k, tp.y + 96 * k, tp.width - 44 * k, 8 * k};
      DrawRectangleRounded(bar, 1, 6, {220, 214, 204, 255});
      if (st->progress > 0.01f)
        DrawRectangleRounded({bar.x, bar.y, bar.width * st->progress, bar.height}, 1, 6,
                             seg->effort ? Color{216, 67, 59, 255} : kAccent);
      if (st->hasNext) {
        // On two lines, so a long name ("Hard 3 of 10, set 1") stays readable.
        std::string nx = "Next: " + (st->nextLabel.empty() ? std::string("free ride") : st->nextLabel), how;
        if (st->nextTarget > 0 && ftp > 0 && !young) {
          std::snprintf(buf, sizeof buf, "%d W", int(std::lround(ftp * st->nextTarget / 100 / 5) * 5));
          if (st->nextLabel.find(buf) == std::string::npos) how = buf;  // a ramp step names its own
        } else if (st->nextTarget < 0) {
          how = "flat out";
        }
        if (st->nextTarget != 0) how += (how.empty() ? "" : "  \xC2\xB7  ") + std::string("about ") + countdownText(st->nextSecs);
        textFit(nx, tp.x + 22 * k, tp.y + 112 * k, 24 * k, tp.width - 40 * k, kSoft);
        if (!how.empty()) text(how, tp.x + 22 * k, tp.y + 142 * k, 22 * k, kSoft);
      }
    }
  }

  // Ride totals under it.
  panel({28 * k, 132 * k, 420 * k, 120 * k});
  int t = int(r.time);
  if (t >= 3600) std::snprintf(buf, sizeof buf, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
  else std::snprintf(buf, sizeof buf, "%d:%02d", t / 60, t % 60);
  text(buf, 52 * k, 140 * k, 58 * k, kInk);
  std::snprintf(buf, sizeof buf, "%.1f km  \xC2\xB7  %d m up  \xC2\xB7  %d W avg", r.distance / 1000,
                int(std::lround(r.climbed)), int(std::lround(r.avgPower())));
  text(buf, 52 * k, 202 * k, 24 * k, kSoft);

  // The numbers, top right: power big, then speed, cadence, grade.
  float px = W - 28 * k - 600 * k, py = 26 * k;
  panel({px, py, 600 * k, 150 * k});
  auto stat = [&](float x, const char* value, const char* unit, const char* label) {
    text(value, x, py + 14 * k, 70 * k, kInk);
    text(unit, x + measure(value, 70 * k) + 6 * k, py + 48 * k, 28 * k, kSoft);
    text(label, x, py + 98 * k, 22 * k, kSoft);
  };
  std::snprintf(buf, sizeof buf, "%d", int(std::lround(power)));
  if (guide && guide->zone > 0) {
    // The power's zone in place of the label: a chip in the zone's colour.
    text(buf, px + 28 * k, py + 14 * k, 70 * k, kInk);
    text("W", px + 28 * k + measure(buf, 70 * k) + 6 * k, py + 48 * k, 28 * k, kSoft);
    Color zc = zoneColour(guide->zone);
    std::string zl = young ? std::string(zoneName(guide->zone, true))
                           : "Z" + std::to_string(guide->zone) + " " + zoneName(guide->zone, false);
    float zw = std::min(180 * k, measure(zl, 20 * k) + 20 * k);
    DrawRectangleRounded({px + 24 * k, py + 96 * k, zw, 30 * k}, 0.5f, 6, zc);
    // Dark words on the light zones, white on the rest.
    bool light = zc.r * 0.299f + zc.g * 0.587f + zc.b * 0.114f > 160;
    textFit(zl, px + 24 * k + zw / 2, py + 100 * k, 20 * k, zw - 14 * k, light ? kInk : WHITE, 1);
  } else {
    stat(px + 28 * k, buf, "W", "POWER");
  }
  char b2[32];
  std::snprintf(b2, sizeof b2, "%.1f", r.v * 3.6f);
  stat(px + 220 * k, b2, "km/h", "SPEED");
  char b3[32];
  std::snprintf(b3, sizeof b3, "%d", int(std::lround(r.cadence)));
  stat(px + 440 * k, b3, "rpm", "CADENCE");

  // Heart rate, under the ride totals, when a strap is giving one: the
  // heart and a ladder of the five zones in the zone's colour, and the
  // zone's name and what it's for in a chip underneath.
  belowHeart_ = 0;
  if (r.heartRate > 0) {
    const int z = guide ? guide->hrZone : 0;
    const Color zc = z > 0 ? hrZoneColour(z) : Color{214, 58, 64, 255};
    std::string zl;
    if (z > 0) {
      zl = std::string(hrZoneName(z, young)) + "  \xC2\xB7  " + hrZoneWhat(z, young);
      if (!young) zl = "Z" + std::to_string(z) + " " + zl;
    }
    const float chipW = z > 0 ? measure(zl, 24 * k) + 28 * k : 0;
    Rectangle hr{28 * k, 266 * k, std::max(360 * k, chipW + 36 * k), z > 0 ? 130 * k : 84 * k};
    panel(hr);
    // A heart: two circles and a point.
    float hx = hr.x + 40 * k, hy = hr.y + 36 * k, rr = 10 * k;
    DrawCircleV({hx - rr * 0.95f, hy}, rr, zc);
    DrawCircleV({hx + rr * 0.95f, hy}, rr, zc);
    DrawTriangle({hx - rr * 1.9f, hy + rr * 0.35f}, {hx, hy + rr * 2.4f}, {hx + rr * 1.9f, hy + rr * 0.35f}, zc);
    std::snprintf(buf, sizeof buf, "%d", int(std::lround(r.heartRate)));
    text(buf, hr.x + 74 * k, hr.y + 8 * k, 64 * k, kInk);
    text("bpm", hr.x + 74 * k + measure(buf, 64 * k) + 6 * k, hr.y + 38 * k, 26 * k, kSoft);
    if (z > 0) {
      // Five bars rising left to right, this zone's lit.
      const float bw = 13 * k, gap = 5 * k, x0 = hr.x + hr.width - 22 * k - 5 * bw - 4 * gap, base = hr.y + 66 * k;
      for (int i = 1; i <= kHrZones; i++) {
        float h = (14 + 9 * float(i)) * k;
        Color c = i == z ? hrZoneColour(i) : ColorAlpha(hrZoneColour(i), 0.3f);
        DrawRectangleRounded({x0 + float(i - 1) * (bw + gap), base - h, bw, h}, 0.4f, 4, c);
      }
      Rectangle chip{hr.x + 18 * k, hr.y + 82 * k, hr.width - 36 * k, 36 * k};
      DrawRectangleRounded(chip, 0.5f, 6, zc);
      // Dark words on the light zones, white on the rest.
      bool light = zc.r * 0.299f + zc.g * 0.587f + zc.b * 0.114f > 160;
      textFit(zl, chip.x + chip.width / 2, chip.y + 5 * k, 24 * k, chip.width - 20 * k, light ? kInk : WHITE, 1);
    }
    belowHeart_ = hr.y + hr.height;
  }

  // Grade chip, coloured like a col's profile board.
  float g = c.gradeAt(r.s);
  Rectangle chip{W - 28 * k - 260 * k, py + 170 * k, 260 * k, 84 * k};
  DrawRectangleRounded({chip.x + 3 * k, chip.y + 5 * k, chip.width, chip.height}, 0.35f, 8, kShadow);
  DrawRectangleRounded(chip, 0.35f, 8, gradeColour(g));
  std::snprintf(buf, sizeof buf, "%.1f%%", g);
  text(buf, chip.x + chip.width - 22 * k, chip.y + 10 * k, 64 * k, WHITE, -1);
  text("GRADE", chip.x + 20 * k, chip.y + 30 * k, 22 * k, {255, 255, 255, 220});
  // What the trainer is doing, when it isn't simply making the hills.
  if (!trainerNote.empty()) {
    // As wide as the note needs, growing leftwards from the grade chip's edge.
    float w = std::max(chip.width + 40 * k, measure(trainerNote, 24 * k) + 40 * k);
    const float beside = chip.width + 30 * k;  // the room beside the target panel
    bool below = false;
    if (belowTarget > 0 && w > beside) {
      // A little too wide to sit beside the target panel: squeeze it (a
      // short note like ERG's); much too wide: under the panel instead.
      if (w < beside * 1.2f) w = beside;
      else below = true;
    }
    Rectangle d{chip.x + chip.width - w, chip.y + chip.height + 12 * k, w, 44 * k};
    if (below) d.y = belowTarget, belowTarget += d.height + 14 * k;
    panel(d);
    textFit(trainerNote, d.x + d.width / 2, d.y + 9 * k, 24 * k, d.width - 24 * k, kSoft, 1);
  } else if (std::fabs(difficulty - 1) > 0.01f) {
    // With the difficulty turned down (or up), what the legs feel.
    Rectangle d{chip.x - 40 * k, chip.y + chip.height + 12 * k, chip.width + 40 * k, 44 * k};
    panel(d);
    std::snprintf(buf, sizeof buf, "Difficulty %d%%  \xC2\xB7  feels %.1f%%", int(std::lround(difficulty * 100)),
                  feltGrade(g, difficulty));
    text(buf, d.x + d.width / 2, d.y + 9 * k, 24 * k, kSoft, 1);
  }

  // ERG and a low cadence: spin up before the trainer bogs the legs down.
  if (guide && guide->cadenceHint) {
    Rectangle d{px, std::max(378 * k, belowTarget), 600 * k, 52 * k};
    panel(d, {255, 226, 160, 235});
    std::snprintf(buf, sizeof buf, "Cadence %d: spin a little faster, 85 to 95 rpm", int(std::lround(r.cadence)));
    textFit(buf, d.x + d.width / 2, d.y + 11 * k, 28 * k, d.width - 30 * k, kInk, 1);
  }

  // The stage's profile along the bottom, coloured by grade, efforts
  // marked with a bar above, the rider's place on it.
  Rectangle pr = hudProfileRect(W, H);
  panel({pr.x - 20 * k, pr.y - 14 * k, pr.width + 40 * k, pr.height + 28 * k});
  float lo = *std::min_element(c.height.begin(), c.height.end()), hi = std::max(lo + 30, c.top());
  const int cols = 160;
  float base = pr.y + pr.height - 10 * k, span = pr.height - 34 * k;
  auto yAt = [&](float s) { return base - (c.heightAt(s) - lo) / (hi - lo) * span; };
  for (int i = 0; i < cols; i++) {
    float s0 = c.length * i / cols, s1 = c.length * (i + 1) / cols;
    float x0 = pr.x + pr.width * i / cols, x1 = pr.x + pr.width * (i + 1) / cols;
    Color col = gradeColour(c.gradeAt((s0 + s1) / 2));
    if (s1 > r.s) col = ColorAlpha(col, 0.55f);
    DrawTriangle({x0, yAt(s0)}, {x0, base}, {x1, base}, col);
    DrawTriangle({x0, yAt(s0)}, {x1, base}, {x1, yAt(s1)}, col);
  }
  {
    float a = 0;
    for (auto& sg : c.segments) {
      if (sg.effort) {
        float x0 = pr.x + pr.width * a / c.length, x1 = pr.x + pr.width * std::min(1.0f, (a + sg.length) / c.length);
        DrawRectangleRec({x0, pr.y - 4 * k, x1 - x0, 5 * k}, {216, 67, 59, 200});
      }
      a += sg.length;
    }
  }
  float sClamp = std::clamp(r.s, 0.0f, c.length);
  float fx = pr.x + pr.width * (sClamp / c.length), fy = yAt(sClamp);
  DrawCircleV({fx, fy}, 11 * k, WHITE);
  DrawCircleV({fx, fy}, 7.5f * k, kAccent);
  std::snprintf(buf, sizeof buf, "%d m", int(std::lround(c.startElevation + c.heightAt(sClamp))));
  bool flip = fx + 110 * k > pr.x + pr.width;
  text(buf, flip ? fx - 14 * k : fx + 14 * k, fy - 34 * k, 24 * k, kInk, flip ? -1 : 0);

  // Passing messages: a new interval, a summit.
  if (toastLeft_ > 0) {
    toastLeft_ -= GetFrameTime();
    float a = std::clamp(std::min(toastTotal_ - toastLeft_, toastLeft_) * 3.0f, 0.0f, 1.0f);
    float w = std::max(measure(toastTitle_, 84 * k), measure(toastSub_, 32 * k)) + 90 * k, top = H * 0.24f - (1 - a) * 30 * k;
    panel({W / 2 - w / 2, top - 14 * k, w, toastSub_.empty() ? 120 * k : 170 * k}, {255, 252, 245, (unsigned char)(230 * a)});
    text(toastTitle_, W / 2, top, 84 * k, ColorAlpha(kInk, a), 1);
    if (!toastSub_.empty()) text(toastSub_, W / 2, top + 104 * k, 32 * k, ColorAlpha(kSoft, a), 1);
  }
}

void Hud::framePanel(const std::vector<std::string>& lines) const {
  if (lines.empty()) return;
  float k = hudK(), size = 22 * k, gap = 28 * k, w = 0;
  for (const std::string& l : lines) w = std::max(w, measure(l, size));
  w += 28 * k;
  // Bottom right, clear of the stage profile along the bottom.
  float h = gap * float(lines.size()) + 18 * k, x = GetScreenWidth() - w - 20 * k, y = GetScreenHeight() - h - 180 * k;
  panel({x, y, w, h}, {30, 32, 36, 200});
  for (size_t i = 0; i < lines.size(); i++)
    text(lines[i], x + 14 * k, y + 10 * k + gap * float(i), size, {245, 245, 240, 255});
}
