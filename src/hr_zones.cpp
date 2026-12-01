#include "hr_zones.h"

#include <algorithm>
#include <cmath>

#include "profile.h"
#include "ride_log.h"

namespace {
constexpr float kStart[kHrZones] = {0.5f, 0.6f, 0.7f, 0.8f, 0.9f};
constexpr float kFault = 230;
}  // namespace

int estimateMaxHr(int age) {
  if (age <= 0) age = 35;
  return int(std::lround(208 - 0.7 * age));
}

MaxHr maxHrOf(const Profile& p) {
  if (p.maxHr > 0) return {p.maxHr, MaxHrFrom::Typed};
  int est = estimateMaxHr(p.age);
  if (p.seenMaxHr > est) return {p.seenMaxHr, MaxHrFrom::Rides};
  return {est, MaxHrFrom::Age};
}

int hrZone(float bpm, int maxHr) {
  if (bpm <= 0 || maxHr <= 0) return 0;
  float f = bpm / float(maxHr);
  int z = 1;
  for (int i = 1; i < kHrZones; i++)
    if (f >= kStart[i]) z = i + 1;
  return z;
}

std::array<int, kHrZones> hrZoneStarts(int maxHr) {
  std::array<int, kHrZones> s{};
  // The first whole bpm that is in the zone, as hrZone counts it.
  for (int i = 0; i < kHrZones; i++) s[size_t(i)] = int(std::ceil(kStart[i] * float(maxHr) - 1e-3f));
  return s;
}

const char* hrZoneName(int zone, bool young) {
  static const char* adult[] = {"", "Recovery", "Easy", "Aerobic", "Threshold", "Maximum"};
  static const char* kid[] = {"", "Gentle", "Easy", "Steady", "Hard", "Flat out"};
  zone = std::clamp(zone, 0, kHrZones);
  return young ? kid[zone] : adult[zone];
}

const char* hrZoneWhat(int zone, bool young) {
  static const char* adult[] = {"", "gentle spin", "fat burn", "builds fitness", "hard and steady", "short bursts only"};
  static const char* kid[] = {"", "warming up", "can chat easily", "breathing harder", "only a few words", "short bursts only"};
  zone = std::clamp(zone, 0, kHrZones);
  return young ? kid[zone] : adult[zone];
}

int HrZoneTracker::update(float bpm, int maxHr) {
  int now = hrZone(bpm, maxHr);
  if (now == zone || bpm <= 0 || maxHr <= 0 || zone == 0) return zone = now;
  // Only move once the rate is kMargin past the edge it crossed (or more
  // than one zone away).
  if (now > zone) {
    if (now > zone + 1 || bpm >= kStart[zone] * float(maxHr) + kMargin) zone = now;
  } else {
    if (now < zone - 1 || bpm < kStart[zone - 1] * float(maxHr) - kMargin) zone = now;
  }
  return zone;
}

std::array<float, kHrZones> timeInZones(const std::vector<RideSample>& samples, int maxHr) {
  std::array<float, kHrZones> t{};
  for (const RideSample& s : samples)
    if (int z = hrZone(s.heartRate, maxHr); z > 0) t[size_t(z - 1)] += 1;
  return t;
}

int heldPeakHr(const std::vector<RideSample>& samples, int secs) {
  if (secs < 1) secs = 1;
  int best = 0;
  for (size_t i = 0; i + size_t(secs) <= samples.size(); i++) {
    float lo = 1e9f;
    for (size_t j = i; j < i + size_t(secs); j++) {
      float hr = samples[j].heartRate;
      if (hr <= 0 || hr > kFault) {
        lo = 0;
        break;
      }
      lo = std::min(lo, hr);
    }
    best = std::max(best, int(std::lround(lo)));
  }
  return best;
}

int maxHrAfterRide(Profile& p, int heldPeak) {
  if (p.maxHr > 0 || heldPeak <= 0) return 0;
  if (heldPeak <= maxHrOf(p).bpm) return 0;
  p.seenMaxHr = heldPeak;
  return heldPeak;
}
