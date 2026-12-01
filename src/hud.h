// On-screen numbers, the stage profile and passing messages, drawn over
// the finished frame; and the text helpers the menus share.
#pragma once
#include <string>
#include <vector>

#include "course.h"
#include "guidance.h"
#include "raylib.h"
#include "ride.h"

// How big the riding HUD is: 1 draws it as first laid out (in 1080p
// pixels), less shrinks every panel, number and gap with it. One place to
// change, so new HUD parts follow it: lay them out in 1080p pixels times
// hudK().
constexpr float kHudScale = 0.66f;
// Screen pixels per HUD layout pixel at this window's height.
float hudK();
float hudK(float screenHeight);

// Where the stage profile sits along the bottom (the ghost's dot is drawn
// on it too).
Rectangle hudProfileRect(float screenW, float screenH);

// The mid-workout guidance the HUD shows (see guidance.h), worked out in
// main each frame.
struct HudGuide {
  float power = -1;     // 3 s power, W; below zero: show the ride's own
  int zone = 0;         // powerZone; 0 none
  bool young = false;   // under 14: plain words, fewer numbers
  StepInfo step;        // structured workouts: time left, what's next
  bool cadenceHint = false;
  int hrZone = 0;       // heart rate zone (hr_zones.h); 0 none
};

class Hud {
 public:
  void load();
  void unload();
  void draw(const Course& c, const Ride& r, int stage, float difficulty = 1, float ftp = 0,
            const std::string& trainerNote = "", const HudGuide* guide = nullptr);
  // F1's frame-time panel (see frame_stats.h), one line each.
  void framePanel(const std::vector<std::string>& lines) const;
  void toast(const std::string& title, const std::string& sub, float secs = 5);
  static Color gradeColour(float grade);
  static Color zoneColour(int zone);
  static Color hrZoneColour(int zone);  // 1 grey, 2 blue, 3 green, 4 orange, 5 red
  // Where the left column's heart rate panel ends (px), after draw; 0
  // when none was drawn. The ghost chip goes under it.
  float belowHeart() const { return belowHeart_; }
  bool toastShowing() const { return toastLeft_ > 0; }

  const Font& font() const { return font_; }
  void text(const std::string& s, float x, float y, float size, Color col, int align = 0) const;  // -1 right, 0 left, 1 centre
  // As text, with a soft dark halo so it reads on any scene (legible.h):
  // for words drawn straight on the ride behind the menus, not on a panel.
  void textOnScene(const std::string& s, float x, float y, float size, Color col, int align = 0) const;
  // Centred words on a dark see-through pill: for words in the middle of
  // the screen, below the title band, over the scene.
  void textOnPill(const std::string& s, float x, float y, float size, Color col = WHITE) const;
  // A soft dark band down from the top of the screen, under a menu's
  // title and subtitle, so they read over snow or sand (legible.h).
  void titleBand() const;
  // As text, shrunk (never grown) to fit `width`.
  void textFit(const std::string& s, float x, float y, float size, float width, Color col, int align = 0) const;
  float measure(const std::string& s, float size) const;
  void panel(Rectangle r, Color fill = {255, 252, 245, 225}) const;

 private:
  // Which atlas draws text this big: small text from a small one, so it
  // isn't squeezed fivefold from the big one and loses its thin strokes.
  const Font& fontFor(float size) const { return size < kSmallFontBelow && fontSmall_.texture.id ? fontSmall_ : font_; }
  static constexpr float kSmallFontBelow = 30;
  Font font_{}, fontSmall_{};
  std::string toastTitle_, toastSub_;
  float toastLeft_ = 0, toastTotal_ = 1;
  float belowHeart_ = 0;
};

extern const Color kInk, kSoft, kAccent;
