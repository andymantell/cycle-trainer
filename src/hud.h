// On-screen numbers and the course profile, drawn over the finished frame.
#pragma once
#include "course.h"
#include "raylib.h"
#include "ride.h"

class Hud {
 public:
  void load();
  void unload();
  void draw(const Course& c, const Ride& r, float fps) const;
  static Color gradeColour(float grade);

 private:
  Font font_{};
  void text(const char* s, float x, float y, float size, Color col, bool right = false) const;
};
