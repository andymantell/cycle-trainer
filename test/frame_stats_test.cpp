// The frame-time panel's numbers: a second of frames averaged, headroom
// against one refresh, and the lines it shows.
#include <cmath>
#include <cstdio>
#include <string>

#include "frame_stats.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)
static bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

static FrameSample frame(float ms, float cpu, float gpu, long shadow = 0, long scene = 0) {
  FrameSample f;
  f.frameMs = ms, f.cpuMs = cpu, f.gpuMs = gpu, f.shadowTris = shadow, f.sceneTris = scene;
  return f;
}

int main() {
  // Nothing yet: zeros, the 60 Hz budget.
  {
    FrameStats st;
    FrameSummary s = st.summary(0);
    CHECK(s.frames == 0);
    CHECK(near(s.budgetMs, 16.667f, 0.01f));
  }
  // Vsync'd at 60: 60 fps whatever the work, headroom from the busier side.
  {
    FrameStats st;
    for (int i = 0; i < 120; i++) st.add(frame(1000.0f / 60, 4, 10, 200000, 1200000));
    FrameSummary s = st.summary(60);
    CHECK(near(s.fps, 60, 0.1f));
    CHECK(s.frames >= 59 && s.frames <= 61);  // a second's worth kept
    CHECK(near(s.cpuMs, 4, 0.01f));
    CHECK(near(s.gpuMs, 10, 0.01f));
    CHECK(near(s.headroom, 0.4f, 0.01f));  // 10 of 16.7 ms used
    CHECK(s.shadowTris == 200000 && s.sceneTris == 1200000);
    auto lines = frameLines(s);
    CHECK(lines.size() == 4);
    CHECK(lines[0] == "60 fps   16.7 ms (worst 16.7)");
    CHECK(lines[1] == "CPU 4.0 ms   GPU 10.0 ms   of 16.7");
    CHECK(lines[2] == "Headroom 40%");
    CHECK(lines[3] == "Triangles 200k shadow, 1.2M scene");
  }
  // The CPU the busier side; a 144 Hz screen has a smaller budget.
  {
    FrameStats st;
    for (int i = 0; i < 200; i++) st.add(frame(1000.0f / 144, 5, 2));
    FrameSummary s = st.summary(144);
    CHECK(near(s.budgetMs, 6.944f, 0.01f));
    CHECK(near(s.headroom, 1 - 5 / 6.944f, 0.01f));
  }
  // Too slow: 30 fps, over budget, and the worst frame stands out.
  {
    FrameStats st;
    for (int i = 0; i < 40; i++) st.add(frame(33.3f, 6, 25));
    st.add(frame(60, 6, 50));
    FrameSummary s = st.summary(60);
    CHECK(s.fps < 31 && s.fps > 28);
    CHECK(near(s.worstMs, 60, 0.01f));
    CHECK(s.headroom < 0);
    CHECK(frameLines(s)[2].rfind("Over budget by ", 0) == 0);
  }
  // Old frames leave the window: a slow patch a while ago doesn't linger.
  {
    FrameStats st;
    for (int i = 0; i < 30; i++) st.add(frame(100, 90, 90));  // 3 s slow
    for (int i = 0; i < 120; i++) st.add(frame(1000.0f / 60, 3, 3));
    FrameSummary s = st.summary(60);
    CHECK(near(s.worstMs, 16.667f, 0.01f));
    CHECK(near(s.cpuMs, 3, 0.01f));
  }
  // Very slow frames still keep a few to average.
  {
    FrameStats st;
    for (int i = 0; i < 10; i++) st.add(frame(2000, 10, 10));
    CHECK(st.summary(60).frames >= 4);
  }
  // No GPU timer: GPU left out, headroom from the CPU alone.
  {
    FrameStats st;
    for (int i = 0; i < 60; i++) st.add(frame(1000.0f / 60, 8, -1));
    FrameSummary s = st.summary(60);
    CHECK(s.gpuMs < 0);
    CHECK(near(s.headroom, 0.52f, 0.01f));
    CHECK(frameLines(s)[1] == "CPU 8.0 ms   GPU not measured   of 16.7");
  }
  // Clearing (panel shut) starts afresh.
  {
    FrameStats st;
    st.add(frame(50, 40, 40));
    st.clear();
    CHECK(st.summary(60).frames == 0);
  }
  CHECK(countText(820) == "820");
  CHECK(countText(1499) == "1k");
  CHECK(countText(210400) == "210k");
  CHECK(countText(16000000) == "16.0M");

  if (failures) std::printf("%d failures\n", failures);
  else std::printf("frame_stats: all passed\n");
  return failures ? 1 : 0;
}
