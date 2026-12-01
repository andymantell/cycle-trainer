#include "ghost.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using nlohmann::json;
namespace fs = std::filesystem;

float GhostTrace::timeAt(float d) const {
  if (empty() || d < 0 || d > length()) return -1;
  float f = d / step;
  size_t i = std::min(size_t(f), times.size() - 2);
  float u = f - float(i);
  return times[i] + (times[i + 1] - times[i]) * u;
}

float GhostTrace::distanceAt(float t) const {
  if (empty() || t <= 0) return 0;
  if (t >= times.back()) return length();
  // The first mark reached after t.
  size_t i = size_t(std::upper_bound(times.begin(), times.end(), t) - times.begin());
  i = std::clamp(i, size_t(1), times.size() - 1);
  float t0 = times[i - 1], t1 = times[i];
  float u = t1 > t0 ? (t - t0) / (t1 - t0) : 1;
  return step * (float(i - 1) + u);
}

float GhostTrace::speedAt(float t) const {
  if (empty() || t >= times.back()) return 0;
  float a = distanceAt(std::max(0.0f, t - 1)), b = distanceAt(t + 1);
  return (b - a) / (t + 1 - std::max(0.0f, t - 1));
}

std::string routeKey(const WorkoutSpec& w, bool classic) {
  char b[512];
  if (classic) {
    std::snprintf(b, sizeof b, "route %s bike %d", w.route.c_str(), w.bike);
  } else {
    std::snprintf(b, sizeof b,
                  "mode %d min %d reps %d work %d rest %d eff %.1f under %.1f set %d egrade %.2f grades %.2f %.2f "
                  "hill %.2f warm %d cool %d bike %d scenery %d ftp %.0f mass %.1f seed %u",
                  int(w.mode), w.minutes, w.reps, w.workMin, w.restMin, w.effortPct, w.underPct, w.setReps,
                  w.effortGrade, w.minGrade, w.maxGrade, w.hillGrade, w.warmMin, w.coolMin, w.bike, w.scenery,
                  w.ftp, w.mass, w.seed);
  }
  uint64_t h = 1469598103934665603ull;  // FNV-1a
  for (const char* p = b; *p; p++) h = (h ^ uint64_t(uint8_t(*p))) * 1099511628211ull;
  char out[24];
  std::snprintf(out, sizeof out, "r%016llx", (unsigned long long)h);
  return out;
}

GhostTrace traceFrom(const std::vector<RideSample>& samples, std::string route, long when, int difficulty,
                     float maxDistance) {
  GhostTrace g;
  g.route = std::move(route);
  g.when = when;
  g.difficulty = difficulty;
  if (samples.size() < 2) return g;
  float end = samples.back().distance;
  if (maxDistance > 0) end = std::min(end, maxDistance);
  g.times.push_back(0);
  size_t j = 0;
  for (int i = 1; float(i) * g.step <= end; i++) {
    float d = float(i) * g.step;
    while (j + 1 < samples.size() && samples[j + 1].distance < d) j++;
    if (j + 1 >= samples.size()) break;
    const RideSample &a = samples[j], &b = samples[j + 1];
    float u = b.distance > a.distance ? (d - a.distance) / (b.distance - a.distance) : 1;
    g.times.push_back(std::max(g.times.back(), a.t + (b.t - a.t) * std::clamp(u, 0.0f, 1.0f)));
  }
  if (g.times.size() < 2) g.times.clear();
  return g;
}

float aheadBy(const GhostTrace& g, float distance, float t, bool* ok) {
  float gt = g.timeAt(distance);
  if (ok) *ok = gt >= 0;
  return gt >= 0 ? gt - t : 0;
}

bool faster(const GhostTrace& now, const GhostTrace& old) {
  if (now.empty()) return false;
  if (old.empty()) return true;
  if (now.length() < old.length() - now.step / 2) return false;
  float t = now.timeAt(std::min(old.length(), now.length()));
  return t >= 0 && t < old.seconds();
}

namespace {
std::string ghostDir(const std::string& dir) { return dir + "/ghosts"; }
}  // namespace

GhostTrace loadGhost(const std::string& dir, const std::string& route) {
  GhostTrace g;
  std::ifstream in(ghostDir(dir) + "/" + route + ".json");
  if (!in) return g;
  try {
    json j;
    in >> j;
    g.route = j.value("route", route);
    g.when = j.value("when", 0L);
    g.difficulty = j.value("difficulty", 100);
    g.step = j.value("step_m", 10.0f);
    // Kept as tenths of a second, which is plenty and keeps the file small.
    for (auto& v : j.value("tenths", json::array())) g.times.push_back(v.get<float>() / 10);
    if (g.step <= 0 || g.route != route) return GhostTrace{};
    for (size_t i = 1; i < g.times.size(); i++)
      if (g.times[i] < g.times[i - 1]) return GhostTrace{};
  } catch (const std::exception&) {
    return GhostTrace{};
  }
  return g;
}

bool saveGhost(const std::string& dir, const GhostTrace& g) {
  if (g.empty() || g.route.empty()) return false;
  json j = {{"route", g.route}, {"when", g.when}, {"difficulty", g.difficulty}, {"step_m", g.step}};
  json t = json::array();
  for (float s : g.times) t.push_back(std::lround(s * 10));
  j["tenths"] = t;
  std::error_code ec;
  fs::create_directories(ghostDir(dir), ec);
  std::string path = ghostDir(dir) + "/" + g.route + ".json", tmp = path + ".tmp";
  {
    std::ofstream out(tmp);
    if (!out) return false;
    out << j.dump() << "\n";
    if (!out) return false;
  }
  fs::rename(tmp, path, ec);
  if (ec) return false;
  // Forget the routes ridden longest ago.
  std::vector<std::pair<fs::file_time_type, fs::path>> files;
  for (auto& e : fs::directory_iterator(ghostDir(dir), ec))
    if (e.path().extension() == ".json") files.push_back({e.last_write_time(ec), e.path()});
  if (files.size() > size_t(kMaxGhosts)) {
    std::sort(files.begin(), files.end());
    for (size_t i = 0; i + size_t(kMaxGhosts) < files.size(); i++) fs::remove(files[i].second, ec);
  }
  return true;
}

bool recordGhost(const std::string& dir, const GhostTrace& now, const GhostTrace& old) {
  if (faster(now, old)) return saveGhost(dir, now);
  std::error_code ec;
  if (!old.empty()) fs::last_write_time(ghostDir(dir) + "/" + old.route + ".json", fs::file_time_type::clock::now(), ec);
  return false;
}
