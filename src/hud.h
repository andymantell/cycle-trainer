// On-screen numbers, the stage profile and passing messages, drawn over
// the finished frame; and the text helpers the menus share.
#pragma once
#include <string>

#include "course.h"
#include "raylib.h"
#include "ride.h"

class Hud {
 public:
  void load();
  void unload();
  void draw(const Course& c, const Ride& r, int stage, float fps, float difficulty = 1, float ftp = 0,
            const std::string& trainerNote = "");
  void toast(const std::string& title, const std::string& sub, float secs = 5);
  static Color gradeColour(float grade);

  const Font& font() const { return font_; }
  void text(const std::string& s, float x, float y, float size, Color col, int align = 0) const;  // -1 right, 0 left, 1 centre
  float measure(const std::string& s, float size) const;
  void panel(Rectangle r, Color fill = {255, 252, 245, 225}) const;

 private:
  Font font_{};
  std::string toastTitle_, toastSub_;
  float toastLeft_ = 0, toastTotal_ = 1;
};

extern const Color kInk, kSoft, kAccent;
