#include "hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {
const Color kInk{38, 44, 56, 255}, kSoft{98, 108, 124, 255}, kPanel{255, 252, 245, 225}, kShadow{20, 30, 40, 50};
}

void Hud::load() {
  std::string path = std::string(TRAINER_ROOT) + "/assets/fonts/Fredoka.ttf";
  // Printable ASCII plus the middle dot and degree sign.
  int cps[97];
  int n = 0;
  for (int c = 32; c < 127; c++) cps[n++] = c;
  cps[n++] = 0xB7;
  cps[n++] = 0xB0;
  font_ = LoadFontEx(path.c_str(), 72, cps, n);
  SetTextureFilter(font_.texture, TEXTURE_FILTER_BILINEAR);
}

void Hud::unload() { UnloadFont(font_); }

Color Hud::gradeColour(float g) {
  if (g < 3) return {108, 191, 90, 255};
  if (g < 6) return {242, 194, 48, 255};
  if (g < 9) return {240, 138, 50, 255};
  if (g < 12) return {216, 67, 59, 255};
  return {107, 42, 58, 255};
}

void Hud::text(const char* s, float x, float y, float size, Color col, bool right) const {
  Vector2 m = MeasureTextEx(font_, s, size, 0);
  DrawTextEx(font_, s, {right ? x - m.x : x, y}, size, 0, col);
}

static void panel(Rectangle r, float k) {
  DrawRectangleRounded({r.x + 3 * k, r.y + 5 * k, r.width, r.height}, 0.28f, 8, kShadow);
  DrawRectangleRounded(r, 0.28f, 8, kPanel);
}

void Hud::draw(const Course& c, const Ride& r, float fps) const {
  const float W = float(GetScreenWidth()), H = float(GetScreenHeight()), k = H / 1080.0f;
  char buf[64];

  // Course title, top left.
  panel({28 * k, 26 * k, 520 * k, 92 * k}, k);
  text(c.name.c_str(), 52 * k, 34 * k, 46 * k, kInk);
  std::snprintf(buf, sizeof buf, "%.1f km  ·  %d m climbing  ·  summit %d m", c.length / 1000, int(std::lround(c.gain())),
                int(std::lround(c.startElevation + c.gain())));
  text(buf, 52 * k, 80 * k, 24 * k, kSoft);

  // The numbers, top right: power big, then speed, cadence, grade.
  float px = W - 28 * k - 600 * k, py = 26 * k;
  panel({px, py, 600 * k, 150 * k}, k);
  auto stat = [&](float x, const char* value, const char* unit, const char* label) {
    text(value, x, py + 14 * k, 70 * k, kInk);
    Vector2 m = MeasureTextEx(font_, value, 70 * k, 0);
    text(unit, x + m.x + 6 * k, py + 48 * k, 28 * k, kSoft);
    text(label, x, py + 98 * k, 22 * k, kSoft);
  };
  std::snprintf(buf, sizeof buf, "%d", int(std::lround(r.power)));
  stat(px + 28 * k, buf, "W", "POWER");
  std::snprintf(buf, sizeof buf, "%.1f", r.v * 3.6f);
  stat(px + 220 * k, buf, "km/h", "SPEED");
  std::snprintf(buf, sizeof buf, "%d", int(std::lround(r.cadence)));
  stat(px + 440 * k, buf, "rpm", "CADENCE");

  // Grade chip, coloured like a col's profile board.
  float g = c.gradeAt(r.s);
  Rectangle chip{W - 28 * k - 260 * k, py + 170 * k, 260 * k, 84 * k};
  DrawRectangleRounded({chip.x + 3 * k, chip.y + 5 * k, chip.width, chip.height}, 0.35f, 8, kShadow);
  DrawRectangleRounded(chip, 0.35f, 8, r.finished ? Color{31, 143, 214, 255} : gradeColour(g));
  if (r.finished) std::snprintf(buf, sizeof buf, "Top");
  else std::snprintf(buf, sizeof buf, "%.1f%%", g);
  text(buf, chip.x + chip.width - 22 * k, chip.y + 10 * k, 64 * k, WHITE, true);
  text("GRADE", chip.x + 20 * k, chip.y + 30 * k, 22 * k, {255, 255, 255, 220});

  // Time and distance to go, under the title.
  panel({28 * k, 132 * k, 360 * k, 120 * k}, k);
  int t = int(r.time);
  std::snprintf(buf, sizeof buf, "%d:%02d", t / 60, t % 60);
  text(buf, 52 * k, 140 * k, 58 * k, kInk);
  float togo = std::max(0.0f, c.length - r.s);
  std::snprintf(buf, sizeof buf, "%.2f km to the summit", togo / 1000);
  text(buf, 52 * k, 202 * k, 26 * k, kSoft);

  // Profile strip along the bottom: the climb's shape, coloured by grade,
  // with the rider's place on it.
  Rectangle pr{W * 0.18f, H - 150 * k, W * 0.64f, 118 * k};
  panel({pr.x - 20 * k, pr.y - 14 * k, pr.width + 40 * k, pr.height + 28 * k}, k);
  float maxH = std::max(1.0f, c.gain());
  const int cols = 160;
  for (int i = 0; i < cols; i++) {
    float s0 = c.length * i / cols, s1 = c.length * (i + 1) / cols;
    float h0 = c.heightAt(s0) / maxH, h1 = c.heightAt(s1) / maxH;
    float x0 = pr.x + pr.width * i / cols, x1 = pr.x + pr.width * (i + 1) / cols;
    float base = pr.y + pr.height - 10 * k, top = pr.height - 30 * k;
    Color col = gradeColour(c.gradeAt((s0 + s1) / 2));
    if (s1 > r.s) col = ColorAlpha(col, 0.55f);
    DrawTriangle({x0, base - h0 * top}, {x0, base}, {x1, base}, col);
    DrawTriangle({x0, base - h0 * top}, {x1, base}, {x1, base - h1 * top}, col);
  }
  float fx = pr.x + pr.width * std::min(1.0f, r.s / c.length);
  float fy = pr.y + pr.height - 10 * k - (c.heightAt(r.s) / maxH) * (pr.height - 30 * k);
  DrawCircleV({fx, fy}, 11 * k, WHITE);
  DrawCircleV({fx, fy}, 7.5f * k, {31, 143, 214, 255});
  std::snprintf(buf, sizeof buf, "%d m", int(std::lround(c.startElevation + c.heightAt(r.s))));
  bool flip = fx + 110 * k > pr.x + pr.width;
  text(buf, flip ? fx - 14 * k : fx + 14 * k, fy - 34 * k, 24 * k, kInk, flip);

  if (r.finished) {
    const char* msg = "Summit!";
    Vector2 m = MeasureTextEx(font_, msg, 110 * k, 0);
    float pw = std::max(m.x, 520 * k) + 80 * k, top = H * 0.26f;
    panel({W / 2 - pw / 2, top - 16 * k, pw, 220 * k}, k);
    text(msg, W / 2 - m.x / 2, top, 110 * k, kInk);
    int ft = int(r.time);
    std::snprintf(buf, sizeof buf, "%d:%02d  \xC2\xB7  %d W average  \xC2\xB7  %.0f m/h", ft / 60, ft % 60,
                  int(std::lround(r.time > 0 ? r.work / r.time : 0)), r.time > 0 ? c.gain() / (r.time / 3600) : 0.0f);
    Vector2 m2 = MeasureTextEx(font_, buf, 34 * k, 0);
    text(buf, W / 2 - m2.x / 2, top + 132 * k, 34 * k, kSoft);
  }
  if (fps > 0) {
    std::snprintf(buf, sizeof buf, "%d fps", int(fps));
    text(buf, W - 20 * k, H - 36 * k, 20 * k, {255, 255, 255, 180}, true);
  }
}
