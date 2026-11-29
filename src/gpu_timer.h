// How long the GPU takes to draw a frame, from OpenGL timer queries
// (GL_TIME_ELAPSED, core in GL 3.3). Results are read a few frames late so
// asking never stalls the pipeline. Needs the window's GL context.
#pragma once

class GpuTimer {
 public:
  bool init();  // false if the driver has no timer queries
  void begin();
  void end();
  // The latest finished frame's GPU time in ms; below 0 until there is one.
  float lastMs() const { return lastMs_; }
  bool available() const { return ok_; }
  void unload();

 private:
  static constexpr int kRing = 4;
  unsigned ids_[kRing] = {};
  bool pending_[kRing] = {};
  int at_ = 0;
  bool ok_ = false, open_ = false;
  float lastMs_ = -1;
};
