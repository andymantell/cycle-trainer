#include "benchmark.h"

#include <algorithm>
#include <cstdio>

#include "stage.h"

const std::vector<BenchLeg>& benchTour() {
  // name, biome, bike, mode, stage, seed, seek, camera, overview
  static const std::vector<BenchLeg> kTour = {
      {"Alpine col: the summit crowd", BiomeId::Alpine, Bike::Road, Mode::Climb, 1, 7, Seek::Summit, CamMode::Diorama},
      {"Rainforest under the canopy", BiomeId::Rainforest, Bike::Road, Mode::Rolling, 0, 3, Seek::Woods, CamMode::Chase},
      {"Neon city streets at night", BiomeId::Neon, Bike::Road, Mode::Rolling, 0, 5, Seek::Village, CamMode::Chase},
      {"Canyon gorge", BiomeId::Canyon, Bike::Road, Mode::Rolling, 0, 2, Seek::Gorge, CamMode::Diorama},
      {"Lavender fields and a hill village", BiomeId::Provence, Bike::Road, Mode::Rolling, 0, 5, Seek::Village, CamMode::Diorama},
      {"Singletrack in the autumn woods", BiomeId::Autumn, Bike::Mtb, Mode::Rolling, 0, 3, Seek::Obstacle, CamMode::Chase},
      {"Trail bridge over a mountain stream", BiomeId::Alpine, Bike::Mtb, Mode::Rolling, 0, 6, Seek::Bridge, CamMode::Diorama},
      {"Fjord corniche", BiomeId::Fjord, Bike::Road, Mode::Rolling, 0, 2, Seek::Balcony, CamMode::Cockpit},
      {"Cherry blossom village", BiomeId::Sakura, Bike::Road, Mode::Rolling, 0, 3, Seek::Village, CamMode::Diorama},
      {"Volcanic island from above", BiomeId::Volcano, Bike::Road, Mode::Rolling, 0, 5, Seek::Anywhere, CamMode::Diorama, true},
  };
  return kTour;
}

float benchTourSeconds() {
  float t = 0;
  for (const BenchLeg& l : benchTour()) t += l.secs;
  return t;
}

WorkoutSpec benchSpec(const BenchLeg& leg) {
  WorkoutSpec s = defaultSpec(leg.mode);
  s.seed = leg.seed;
  s.bike = int(leg.bike);
  s.scenery = int(leg.biome) + 1;
  s.obstacles = 2;
  return s;
}

Course benchCourse(const BenchLeg& leg) {
  Journey j(benchSpec(leg), false);
  for (int i = 0; i < leg.stage; i++) j.nextCourse();
  return j.nextCourse();
}

namespace {
// Riding room: 15 s downhill on a road bike covers under 300 m.
constexpr float kRoom = 400, kFrom = 60;
}  // namespace

float benchPlace(const BenchLeg& leg, const Course& c, const Landform& form, bool* found) {
  float last = std::max(kFrom, c.length - kRoom);
  float s = -1;
  auto stretch = [&](Setting kind) {
    for (const Stretch& st : form.stretches)
      if (st.kind == kind && st.from + 30 >= kFrom && st.from + 30 <= last) return st.from + 30;
    return -1.0f;
  };
  switch (leg.seek) {
    case Seek::Anywhere: break;
    case Seek::Summit:
      // Up through the fans, the last few hundred metres to the top.
      if (c.isClimb()) s = c.summitAt() - 150;
      break;
    case Seek::Village: s = stretch(Setting::Village); break;
    case Seek::Gorge: s = stretch(Setting::Gorge); break;
    case Seek::Woods: s = stretch(Setting::Woods); break;
    case Seek::Balcony: s = stretch(Setting::Balcony); break;
    case Seek::Bridge:
      for (const Bridge& b : form.bridges)
        if (b.from - 60 >= kFrom && b.from - 60 <= last) {
          s = b.from - 60;
          break;
        }
      break;
    case Seek::Obstacle:
      // One in the woods if there is one: the trees right up to the trail.
      for (int pass = 0; pass < 2 && s < 0; pass++)
        for (const Obstacle& o : c.obstacles) {
          const Stretch* st = form.at(o.at);
          if ((pass == 1 || (st && st->kind == Setting::Woods)) && o.at - 50 >= kFrom && o.at - 50 <= last) {
            s = o.at - 50;
            break;
          }
        }
      break;
  }
  bool ok = s >= kFrom && s <= last;
  if (found) *found = ok && leg.seek != Seek::Anywhere;
  return ok ? s : std::clamp(c.length / 3, 0.0f, last);
}

BenchStats benchStats(std::vector<float> frameMs, std::vector<float> gpuMs) {
  BenchStats r;
  if (frameMs.empty()) return r;
  std::sort(frameMs.begin(), frameMs.end());
  double sum = 0;
  for (float x : frameMs) sum += x;
  r.frames = int(frameMs.size());
  r.avgMs = float(sum / double(frameMs.size()));
  r.fps = r.avgMs > 0 ? 1000 / r.avgMs : 0;
  r.medianMs = frameMs[frameMs.size() / 2];
  r.p95Ms = frameMs[std::min(frameMs.size() - 1, size_t(double(frameMs.size()) * 0.95))];
  r.worstMs = frameMs.back();
  if (!gpuMs.empty()) {
    std::sort(gpuMs.begin(), gpuMs.end());
    double g = 0;
    for (float x : gpuMs) g += x;
    r.gpuMs = float(g / double(gpuMs.size()));
    r.gpuP95Ms = gpuMs[std::min(gpuMs.size() - 1, size_t(double(gpuMs.size()) * 0.95))];
  }
  return r;
}

int BenchReport::slowest() const {
  int w = -1;
  for (size_t i = 0; i < legs.size(); i++)
    if (legs[i].stats.frames > 0 && (w < 0 || legs[i].stats.fps < legs[size_t(w)].stats.fps)) w = int(i);
  return w;
}

std::string benchLine(const BenchStats& s) {
  if (s.frames == 0) return "no frames timed";
  char b[160];
  int n = std::snprintf(b, sizeof b, "%.0f fps   %.1f ms average   95th %.1f ms   worst %.1f ms", s.fps, s.avgMs, s.p95Ms,
                        s.worstMs);
  if (s.gpuMs >= 0) std::snprintf(b + n, sizeof b - size_t(n), "   GPU %.1f ms", s.gpuMs);
  return b;
}

std::vector<std::string> benchText(const BenchReport& r) {
  std::vector<std::string> out;
  out.push_back(std::string("benchmark") + (r.finished ? "" : " (stopped part way)") + ": " + r.setup);
  for (const BenchLegResult& l : r.legs) out.push_back("  " + l.name + ": " + benchLine(l.stats));
  out.push_back("  all: " + benchLine(r.all));
  return out;
}
