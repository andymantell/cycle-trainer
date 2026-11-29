// The frame-time panel (F1 while riding): how long each frame takes on the
// CPU and the GPU, against the screen's refresh budget, so there's a number
// for how much more the scenery could draw. Pure logic, no window or GL.
#pragma once
#include <deque>
#include <string>
#include <vector>

struct FrameSample {
  float frameMs = 0;   // start of one frame to the start of the next (vsync wait included)
  float cpuMs = 0;     // the game's own work: update and draw calls, before the swap
  float gpuMs = -1;    // the GPU drawing the frame; below 0 when not measured
  long shadowTris = 0, sceneTris = 0;
};

struct FrameSummary {
  int frames = 0;
  float fps = 0;
  float frameMs = 0, worstMs = 0;  // average and worst frame
  float cpuMs = 0, gpuMs = -1;     // averages; gpuMs below 0 when not measured
  float budgetMs = 1000.0f / 60;   // one refresh
  // The share of the budget still free: 1 - the busier of CPU and GPU over
  // the budget. Below 0 when the frame doesn't fit in one refresh.
  float headroom = 0;
  long shadowTris = 0, sceneTris = 0;  // per frame, averaged
};

class FrameStats {
 public:
  // window: how many seconds of frames the averages cover.
  explicit FrameStats(float window = 1.0f) : window_(window) {}
  void add(const FrameSample& s);
  void clear() { frames_.clear(), total_ = 0; }
  // refreshHz: the screen's refresh rate (60 if not known, 0 or less).
  FrameSummary summary(int refreshHz) const;

 private:
  float window_;
  std::deque<FrameSample> frames_;
  float total_ = 0;  // frameMs over frames_
};

// The panel's lines, e.g. "60 fps   16.7 ms (worst 18.0)",
// "CPU 4.2 ms   GPU 9.8 ms   of 16.7", "Headroom 41%", "Triangles 210k shadow, 1.2M scene".
std::vector<std::string> frameLines(const FrameSummary& s);

// "820", "210k", "1.2M"
std::string countText(long n);
