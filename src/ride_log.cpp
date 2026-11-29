#include "ride_log.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using nlohmann::json;

const char* feelName(Feel f) {
  switch (f) {
    case Feel::TooEasy: return "Too easy";
    case Feel::AboutRight: return "About right";
    case Feel::TooHard: return "Too hard";
    default: return "";
  }
}

int nextDifficulty(int difficulty, Feel feel) {
  int d = difficulty + (feel == Feel::TooEasy ? 10 : feel == Feel::TooHard ? -10 : 0);
  return std::clamp(d, 0, 150);
}

void RideLog::start(long unixTime, std::string workout, float ftp) {
  samples_.clear();
  ftp_ = ftp;
  start_ = unixTime;
  workout_ = std::move(workout);
}

void RideLog::update(const Ride& r, float elevation) {
  // One sample at each whole second the ride passes (several if a frame
  // was long), each taking the ride as it is now.
  while (float(samples_.size()) <= r.time) {
    samples_.push_back({float(samples_.size()), r.distance, elevation, r.power, r.cadence, r.v, r.heartRate});
  }
}

float RideLog::normalisedPower() const {
  const size_t n = samples_.size();
  if (n == 0) return 0;
  if (n < 30) {
    float sum = 0;
    for (auto& s : samples_) sum += s.power;
    return sum / float(n);
  }
  double run = 0, sum4 = 0;
  for (size_t i = 0; i < n; i++) {
    run += samples_[i].power;
    if (i >= 30) run -= samples_[i - 30].power;
    if (i >= 29) sum4 += std::pow(run / 30.0, 4.0);
  }
  return float(std::pow(sum4 / double(n - 29), 0.25));
}

float bestPower(const std::vector<RideSample>& samples, int seconds) {
  const size_t n = samples.size(), w = size_t(std::max(1, seconds));
  if (n < w) return 0;
  double run = 0, best = 0;
  for (size_t i = 0; i < n; i++) {
    run += samples[i].power;
    if (i >= w) run -= samples[i - w].power;
    if (i + 1 >= w) best = std::max(best, run);
  }
  return float(best / double(w));
}

RideSummary RideLog::summary(const Ride& r) const {
  RideSummary s;
  s.start = start_;
  s.workout = workout_;
  s.seconds = r.time;
  s.distance = r.distance;
  s.climbed = r.climbed;
  s.ftp = ftp_;
  s.avgPower = r.avgPower();
  s.normPower = normalisedPower();
  for (auto& x : samples_) s.maxPower = std::max(s.maxPower, x.power);
  double hrSum = 0;
  int hrN = 0;
  for (auto& x : samples_)
    if (x.heartRate > 0) hrSum += x.heartRate, hrN++, s.maxHeartRate = std::max(s.maxHeartRate, x.heartRate);
  if (hrN > 0) s.avgHeartRate = float(hrSum / hrN);
  s.best20 = bestPower(samples_, 20 * 60);
  return s;
}

namespace {
json toJson(const RideSummary& s) {
  json j = {{"start", s.start},         {"workout", s.workout},     {"seconds", s.seconds},
            {"distance_m", s.distance}, {"climbed_m", s.climbed},   {"avg_power", s.avgPower},
            {"norm_power", s.normPower}, {"max_power", s.maxPower}, {"ftp", s.ftp}, {"best_20min", s.best20},
            {"ftp_estimate", s.ftpEstimate},
            {"feel", int(s.feel)}};
  if (s.avgHeartRate > 0) j["avg_hr"] = s.avgHeartRate, j["max_hr"] = s.maxHeartRate;
  return j;
}
RideSummary fromJson(const json& j) {
  RideSummary s;
  s.start = j.value("start", 0L);
  s.workout = j.value("workout", "");
  s.seconds = j.value("seconds", 0.0f);
  s.distance = j.value("distance_m", 0.0f);
  s.climbed = j.value("climbed_m", 0.0f);
  s.avgPower = j.value("avg_power", 0.0f);
  s.normPower = j.value("norm_power", 0.0f);
  s.maxPower = j.value("max_power", 0.0f);
  s.ftp = j.value("ftp", 0.0f);
  s.best20 = j.value("best_20min", 0.0f);
  s.ftpEstimate = j.value("ftp_estimate", 0.0f);
  s.feel = Feel(std::clamp(j.value("feel", 0), 0, 3));
  s.avgHeartRate = j.value("avg_hr", 0.0f);
  s.maxHeartRate = j.value("max_hr", 0.0f);
  return s;
}
}  // namespace

std::vector<RideSummary> loadRides(const std::string& dir) {
  std::vector<RideSummary> out;
  std::ifstream in(dir + "/rides.json");
  if (!in) return out;
  try {
    json j;
    in >> j;
    for (auto& r : j.value("rides", json::array())) out.push_back(fromJson(r));
  } catch (const std::exception&) {
    out.clear();
  }
  return out;
}

bool saveRide(const std::string& dir, const RideSummary& s, bool replaceLast) {
  auto rides = loadRides(dir);
  if (replaceLast && !rides.empty()) rides.back() = s;
  else rides.push_back(s);
  json j;
  j["rides"] = json::array();
  for (auto& r : rides) j["rides"].push_back(toJson(r));
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  std::string path = dir + "/rides.json", tmp = path + ".tmp";
  {
    std::ofstream out(tmp);
    if (!out) return false;
    out << j.dump(1) << "\n";
  }
  std::filesystem::rename(tmp, path, ec);
  return !ec;
}
