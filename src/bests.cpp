#include "bests.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using nlohmann::json;

const char* bestLabel(int i) {
  static const char* k[] = {"5 s", "1 min", "5 min", "20 min"};
  return i >= 0 && i < kBestCount ? k[i] : "";
}

float bestPower(const std::vector<RideSample>& samples, int secs) {
  const size_t n = samples.size(), w = size_t(std::max(1, secs));
  if (n < w) return 0;
  double run = 0, best = 0;
  for (size_t i = 0; i < n; i++) {
    run += samples[i].power;
    if (i >= w) run -= samples[i - w].power;
    if (i + 1 >= w) best = std::max(best, run / double(w));
  }
  return float(best);
}

std::string climbKey(const Course& c) {
  // FNV-1a over the road's shape: the bike, then each segment's length and grade.
  uint64_t h = 1469598103934665603ull;
  auto mix = [&](long v) {
    for (int i = 0; i < 8; i++) h = (h ^ uint64_t((v >> (i * 8)) & 0xff)) * 1099511628211ull;
  };
  mix(long(c.bike));
  for (auto& s : c.segments) mix(std::lround(s.length)), mix(std::lround(s.grade * 10));
  char b[24];
  std::snprintf(b, sizeof b, "c%016llx", (unsigned long long)h);
  return b;
}

float climbStartAt(const Course& c) {
  if (c.height.empty()) return 0;
  long top = long(c.summitAt());
  return float(std::min_element(c.height.begin(), c.height.begin() + top + 1) - c.height.begin());
}

const ClimbTime* Bests::climb(const std::string& key) const {
  for (auto& c : climbs)
    if (c.key == key) return &c;
  return nullptr;
}

namespace {
std::string clock(float seconds) {
  int t = int(std::lround(seconds));
  char b[32];
  if (t >= 3600) std::snprintf(b, sizeof b, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
  else std::snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60);
  return b;
}
std::string watts(float w) { return std::to_string(int(std::lround(w))) + " W"; }
std::string km(float m) {
  char b[32];
  std::snprintf(b, sizeof b, "%.1f km", double(m / 1000));
  return b;
}
std::string metres(float m) { return std::to_string(int(std::lround(m))) + " m"; }

json bestJson(const Best& b) { return {{"value", b.value}, {"when", b.when}}; }
Best bestFrom(const json& j) {
  Best b;
  if (!j.is_object()) return b;
  b.value = j.value("value", 0.0f);
  b.when = j.value("when", 0L);
  return b;
}
}  // namespace

Bests loadBests(const std::string& dir) {
  Bests b;
  std::ifstream in(dir + "/bests.json");
  if (!in) return b;
  try {
    json j;
    in >> j;
    auto p = j.value("power", json::object());
    for (int i = 0; i < kBestCount; i++) b.power[i] = bestFrom(p.value(std::to_string(kBestSecs[i]), json()));
    b.longest = bestFrom(j.value("longest_m", json()));
    b.climbed = bestFrom(j.value("climbed_m", json()));
    for (auto& c : j.value("climbs", json::array())) {
      ClimbTime t;
      t.key = c.value("key", "");
      t.name = c.value("name", "");
      t.seconds = c.value("seconds", 0.0f);
      t.metres = c.value("metres", 0.0f);
      t.difficulty = c.value("difficulty", 100);
      t.when = c.value("when", 0L);
      if (!t.key.empty() && t.seconds > 0) b.climbs.push_back(t);
    }
  } catch (const std::exception&) {
    return Bests{};
  }
  return b;
}

bool saveBests(const std::string& dir, const Bests& b) {
  json j;
  json p = json::object();
  for (int i = 0; i < kBestCount; i++) p[std::to_string(kBestSecs[i])] = bestJson(b.power[i]);
  j["power"] = p;
  j["longest_m"] = bestJson(b.longest);
  j["climbed_m"] = bestJson(b.climbed);
  j["climbs"] = json::array();
  for (auto& c : b.climbs)
    j["climbs"].push_back({{"key", c.key}, {"name", c.name}, {"seconds", c.seconds}, {"metres", c.metres},
                           {"difficulty", c.difficulty}, {"when", c.when}});
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  std::string path = dir + "/bests.json", tmp = path + ".tmp";
  {
    std::ofstream out(tmp);
    if (!out) return false;
    out << j.dump(1) << "\n";
    if (!out) return false;
  }
  std::filesystem::rename(tmp, path, ec);
  return !ec;
}

void seedBests(Bests& b, const std::vector<RideSummary>& rides) {
  for (auto& r : rides) {
    if (r.distance > b.longest.value) b.longest = {r.distance, r.start};
    if (r.climbed > b.climbed.value) b.climbed = {r.climbed, r.start};
  }
}

bool beatsClimb(const Bests& b, const ClimbTime& t, NewBest* out) {
  const ClimbTime* old = b.climb(t.key);
  // The first time up a climb sets its time but isn't a "best" yet.
  if (!old || t.seconds >= old->seconds - 0.5f) return false;
  if (out) *out = {t.name, clock(t.seconds), clock(old->seconds)};
  return true;
}

std::vector<NewBest> updateBests(Bests& b, const RideSummary& s, const std::vector<RideSample>& samples,
                                 const std::vector<ClimbTime>& climbs) {
  std::vector<NewBest> out;
  for (int i = 0; i < kBestCount; i++) {
    float w = bestPower(samples, kBestSecs[i]);
    if (w >= 1 && w > b.power[i].value + 0.5f) {
      out.push_back({std::string(bestLabel(i)) + " power", watts(w), b.power[i].value > 0 ? watts(b.power[i].value) : ""});
      b.power[i] = {w, s.start};
    }
  }
  if (s.distance > b.longest.value + 1) {
    out.push_back({"Longest ride", km(s.distance), b.longest.value > 0 ? km(b.longest.value) : ""});
    b.longest = {s.distance, s.start};
  }
  if (s.climbed >= 1 && s.climbed > b.climbed.value + 1) {
    out.push_back({"Most climbing", metres(s.climbed), b.climbed.value > 0 ? metres(b.climbed.value) : ""});
    b.climbed = {s.climbed, s.start};
  }
  for (const ClimbTime& t : climbs) {
    NewBest nb;
    if (beatsClimb(b, t, &nb)) out.push_back(nb);
    // Keep the faster of the two, moved to the end as the latest ridden.
    auto it = std::find_if(b.climbs.begin(), b.climbs.end(), [&](const ClimbTime& c) { return c.key == t.key; });
    ClimbTime keep = t;
    if (it != b.climbs.end()) {
      if (it->seconds <= t.seconds) keep = *it, keep.name = t.name;
      b.climbs.erase(it);
    }
    b.climbs.push_back(keep);
  }
  while (b.climbs.size() > Bests::kMaxClimbs) b.climbs.erase(b.climbs.begin());
  return out;
}
