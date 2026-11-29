#include "frame_stats.h"

#include <algorithm>
#include <cstdio>

void FrameStats::add(const FrameSample& s) {
  frames_.push_back(s);
  total_ += s.frameMs;
  // Keep a second's worth (at least a few frames, so slow frames still average).
  while (frames_.size() > 4 && total_ - frames_.front().frameMs >= window_ * 1000) {
    total_ -= frames_.front().frameMs;
    frames_.pop_front();
  }
}

FrameSummary FrameStats::summary(int refreshHz) const {
  FrameSummary r;
  r.budgetMs = 1000.0f / float(refreshHz > 0 ? refreshHz : 60);
  r.frames = int(frames_.size());
  if (frames_.empty()) return r;
  double cpu = 0, gpu = 0, shadow = 0, scene = 0;
  int gpuFrames = 0;
  for (const FrameSample& f : frames_) {
    r.worstMs = std::max(r.worstMs, f.frameMs);
    cpu += f.cpuMs;
    if (f.gpuMs >= 0) gpu += f.gpuMs, gpuFrames++;
    shadow += double(f.shadowTris), scene += double(f.sceneTris);
  }
  float n = float(frames_.size());
  r.frameMs = total_ / n;
  r.fps = r.frameMs > 0 ? 1000 / r.frameMs : 0;
  r.cpuMs = float(cpu / n);
  if (gpuFrames > 0) r.gpuMs = float(gpu / gpuFrames);
  r.shadowTris = long(shadow / n), r.sceneTris = long(scene / n);
  r.headroom = 1 - std::max(r.cpuMs, r.gpuMs) / r.budgetMs;
  return r;
}

std::string countText(long n) {
  char buf[32];
  if (n >= 1000000) std::snprintf(buf, sizeof buf, "%.1fM", double(n) / 1e6);
  else if (n >= 1000) std::snprintf(buf, sizeof buf, "%ldk", (n + 500) / 1000);
  else std::snprintf(buf, sizeof buf, "%ld", n);
  return buf;
}

std::vector<std::string> frameLines(const FrameSummary& s) {
  std::vector<std::string> out;
  char buf[128];
  std::snprintf(buf, sizeof buf, "%.0f fps   %.1f ms (worst %.1f)", double(s.fps), double(s.frameMs),
                double(s.worstMs));
  out.push_back(buf);
  if (s.gpuMs >= 0)
    std::snprintf(buf, sizeof buf, "CPU %.1f ms   GPU %.1f ms   of %.1f", double(s.cpuMs), double(s.gpuMs),
                  double(s.budgetMs));
  else
    std::snprintf(buf, sizeof buf, "CPU %.1f ms   GPU not measured   of %.1f", double(s.cpuMs), double(s.budgetMs));
  out.push_back(buf);
  if (s.headroom >= 0) std::snprintf(buf, sizeof buf, "Headroom %.0f%%", double(s.headroom * 100));
  else std::snprintf(buf, sizeof buf, "Over budget by %.0f%%", double(-s.headroom * 100));
  out.push_back(buf);
  out.push_back("Triangles " + countText(s.shadowTris) + " shadow, " + countText(s.sceneTris) + " scene");
  return out;
}
