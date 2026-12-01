// What's new: a release's notes on a card, Left/Right for older and newer
// releases, Up/Down (or the wheel) to read down a long one. Opens by
// itself the first time a new version starts (see Game::open), and with W
// on the profiles screen.
#include <algorithm>
#include <cmath>

#include "menu.h"

namespace {
float K() { return GetScreenHeight() / 1080.0f; }
bool pressed(int key) { return IsKeyPressed(key) || IsKeyPressedRepeat(key); }
const Color kCard{255, 252, 245, 235};
}  // namespace

void Menu::whatsNewScreen() {
  float k = K(), W = float(GetScreenWidth()), H = float(GetScreenHeight());
  size_t n = news_.size();
  if (newsAt_ >= n) newsAt_ = n ? n - 1 : 0;
  const news::Version* v = n ? &news_[newsAt_] : nullptr;
  if (v) title("What's new", "Version " + v->tag + (v->date.empty() ? "" : "  \xC2\xB7  " + v->date));
  else title("What's new", "Notes on each version of the game");

  float cw = std::min(1300 * k, W - 80 * k), x = W / 2 - cw / 2, y0 = 240 * k, bottom = H - 110 * k;
  Rectangle card{x, y0, cw, bottom - y0};
  hud_.panel(card, kCard);
  float pad = 44 * k, textX = x + pad, width = cw - 2 * pad;
  float body = 30 * k, head = 38 * k;

  // Lay the notes out, then draw the part in view.
  struct Row {
    std::string text;
    float y, size, indent;
    bool bullet, heading;
  };
  std::vector<Row> rows;
  float y = 0;
  std::vector<news::Line> notes;
  if (!v) notes.push_back({news::Line::Text, "No notes came with this build. Each release of the game brings notes on what it changed."});
  else if (v->lines.empty()) notes.push_back({news::Line::Text, "No notes for this version."});
  else notes = v->lines;
  {
    float bulletIndent = 34 * k;
    for (const news::Line& l : notes) {
      if (l.kind == news::Line::Gap) {
        y += body * 0.6f;
        continue;
      }
      bool heading = l.kind == news::Line::Heading, bullet = l.kind == news::Line::Bullet;
      float size = heading ? head : body, indent = bullet ? bulletIndent : 0;
      auto lines = news::wrap(l.text, width - indent, [&](const std::string& s) { return hud_.measure(s, size); });
      for (size_t i = 0; i < lines.size(); i++) {
        rows.push_back({lines[i], y, size, indent, bullet && i == 0, heading});
        y += size * 1.3f;
      }
      if (heading) y += 6 * k;
    }
  }
  float viewH = card.height - 2 * pad, contentH = y;
  float maxScroll = std::max(0.0f, contentH - viewH) / k;
  float step = 60;
  if (pressed(KEY_DOWN)) newsScroll_ += step;
  if (pressed(KEY_UP)) newsScroll_ -= step;
  if (pressed(KEY_PAGE_DOWN) || pressed(KEY_SPACE)) newsScroll_ += viewH / k - step;
  if (pressed(KEY_PAGE_UP)) newsScroll_ -= viewH / k - step;
  newsScroll_ -= GetMouseWheelMove() * step;
  newsScroll_ = std::clamp(newsScroll_, 0.0f, maxScroll);
  if (n > 1 && pressed(KEY_RIGHT) && newsAt_ + 1 < n) newsAt_++, newsScroll_ = 0;  // older
  if (n > 1 && pressed(KEY_LEFT) && newsAt_ > 0) newsAt_--, newsScroll_ = 0;       // newer

  float top = y0 + pad - newsScroll_ * k;
  // Only whole lines: one cut through the middle reads as a mistake.
  float clipTop = y0 + pad * 0.5f, clipBottom = bottom - pad * 0.5f;
  for (const Row& r : rows) {
    float ry = top + r.y;
    if (ry < clipTop || ry + r.size * 1.15f > clipBottom) continue;
    if (r.bullet) DrawCircle(int(textX + 10 * k), int(ry + r.size * 0.55f), 6 * k, kAccent);
    hud_.text(r.text, textX + r.indent, ry, r.size, r.heading ? kAccent : kInk);
  }
  // A bar down the side when there's more than fits.
  if (maxScroll > 0) {
    float trackH = card.height - 2 * pad, barH = std::max(40 * k, trackH * viewH / contentH);
    float barY = y0 + pad + (trackH - barH) * (newsScroll_ / maxScroll);
    DrawRectangleRounded({x + cw - 18 * k, barY, 8 * k, barH}, 1, 6, {0, 0, 0, 60});
  }

  std::string keys;
  if (newsAt_ + 1 < n) keys += "Right: older (" + news_[newsAt_ + 1].tag + ")   ";
  if (newsAt_ > 0) keys += "Left: newer (" + news_[newsAt_ - 1].tag + ")   ";
  if (maxScroll > 0) keys += "Up/Down: read on   ";
  hint(keys + "Esc: back");
  if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER)) {
    screen_ = Screen::Profiles;
    cursor_ = profiles_.last;
  }
}
