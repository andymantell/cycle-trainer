#include "ride_log.h"

#include <unistd.h>

#include <cstdio>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#include "workout.h"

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

int nextIntensity(int intensity, Feel feel) {
  // From the nearest 5%, so a ride whose targets were nudged mid-ride lands on a step.
  int i = int(std::lround(intensity / 5.0)) * 5 + (feel == Feel::TooEasy ? 5 : feel == Feel::TooHard ? -5 : 0);
  return std::clamp(i, kMinIntensity, kMaxIntensity);
}

std::string nextTimeNote(Adjust what, int now, Feel feel) {
  if (feel == Feel::Unsaid || what == Adjust::Nothing) return "";
  const bool hills = what == Adjust::Difficulty;
  const int next = hills ? nextDifficulty(now, feel) : nextIntensity(now, feel);
  if (next == now) return feel == Feel::AboutRight ? "Next time: the same" : "Next time: the same (that's the limit)";
  const char* way = next < now ? "easier" : "harder";
  if (hills) return std::string("Next time this ride's hills will feel ") + way + " (difficulty " + std::to_string(next) + "%)";
  return std::string("Next time this session's efforts will be ") + way + " (intensity " + std::to_string(next) + "%)";
}

namespace {
// The clock (seventh) and heart rate (eighth) columns came later; readJournal
// takes lines without them.
void writeSample(std::FILE* f, const RideSample& s) {
  std::fprintf(f, "%.0f %.2f %.2f %.1f %.1f %.3f %.0f %.0f\n", double(s.t), double(s.distance), double(s.elevation),
               double(s.power), double(s.cadence), double(s.speed), double(clockOf(s)), double(s.heartRate));
}
// Average and max heart rate over the seconds that had one.
void heartRates(const std::vector<RideSample>& samples, RideSummary& s) {
  double sum = 0;
  int n = 0;
  for (auto& x : samples)
    if (x.heartRate > 0) sum += x.heartRate, n++, s.maxHeartRate = std::max(s.maxHeartRate, x.heartRate);
  if (n > 0) s.avgHeartRate = float(sum / n);
}
}  // namespace

RideLog::~RideLog() { closeJournal(); }

void RideLog::closeJournal() {
  if (file_) std::fclose(file_);
  file_ = nullptr;
}

void RideLog::journal(const std::string& path) {
  closeJournal();
  path_ = path;
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
  file_ = std::fopen(path.c_str(), "w");
  if (!file_) return;
  std::fprintf(file_, "ride 1 %ld %.1f %s\n", start_, double(ftp_), workout_.c_str());
  if (fake_) std::fputs("fake\n", file_);
  for (auto& s : samples_) writeSample(file_, s);
  std::fflush(file_);
}

void RideLog::markFake() {
  if (fake_) return;
  fake_ = true;
  if (file_) std::fputs("fake\n", file_), std::fflush(file_);
}

void RideLog::finish() {
  closeJournal();
  std::error_code ec;
  if (!path_.empty()) std::filesystem::remove(path_, ec);
  path_.clear();
}

void RideLog::start(long unixTime, std::string workout, float ftp) {
  closeJournal();
  path_.clear();
  fake_ = false;
  samples_.clear();
  ftp_ = ftp;
  start_ = unixTime;
  began_ = std::chrono::steady_clock::now();
  workout_ = std::move(workout);
}

void RideLog::update(const Ride& r, float elevation, double wall) {
  if (wall < 0) wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - began_).count();
  // One sample at each whole second the ride passes (several if a frame
  // was long), each taking the ride as it is now.
  while (float(samples_.size()) <= r.time) {
    const float t = float(samples_.size());
    samples_.push_back({t, r.distance, elevation, r.power, r.cadence, r.v, std::max(t, float(wall)), r.heartRate});
    if (file_) {
      // To the file each second, and through to the disk every 15, so a
      // power cut costs a quarter of a minute at most.
      writeSample(file_, samples_.back());
      std::fflush(file_);
      if (samples_.size() % 15 == 0) fsync(fileno(file_));
    }
  }
}

float RideLog::normalisedPower() const { return ::normalisedPower(samples_); }

float normalisedPower(const std::vector<RideSample>& samples_) {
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
  heartRates(samples_, s);
  s.best20 = bestPower(samples_, 20 * 60);
  return s;
}

RideSummary summarise(long start, const std::string& workout, float ftp, const std::vector<RideSample>& samples) {
  RideSummary s;
  s.start = start;
  s.workout = workout;
  s.ftp = ftp;
  if (samples.empty()) return s;
  s.seconds = samples.back().t;
  s.distance = samples.back().distance;
  double sum = 0;
  for (size_t i = 0; i < samples.size(); i++) {
    sum += samples[i].power;
    s.maxPower = std::max(s.maxPower, samples[i].power);
    if (i > 0) s.climbed += std::max(0.0f, samples[i].elevation - samples[i - 1].elevation);
  }
  s.avgPower = float(sum / double(samples.size()));
  s.normPower = normalisedPower(samples);
  s.best20 = bestPower(samples, 20 * 60);
  heartRates(samples, s);
  return s;
}

bool readJournal(const std::string& path, JournalRide& out) {
  std::ifstream in(path);
  std::string line;
  if (!in || !std::getline(in, line)) return false;
  long start = 0;
  float ftp = 0;
  int version = 0, used = 0;
  if (std::sscanf(line.c_str(), "ride %d %ld %f %n", &version, &start, &ftp, &used) < 3 || version != 1) return false;
  JournalRide r;
  std::string workout = used > 0 && size_t(used) <= line.size() ? line.substr(size_t(used)) : "";
  while (std::getline(in, line)) {
    if (in.eof()) break;  // no newline after it: a line cut short
    if (line == "fake") {
      r.fake = true;
      continue;
    }
    RideSample s;
    // The seventh number (the time on the clock) and the eighth (heart rate)
    // came later: a line without them is still good.
    if (std::sscanf(line.c_str(), "%f %f %f %f %f %f %f %f", &s.t, &s.distance, &s.elevation, &s.power, &s.cadence,
                    &s.speed, &s.clock, &s.heartRate) >= 6)
      r.samples.push_back(s);
  }
  r.summary = summarise(start, workout, ftp, r.samples);
  out = std::move(r);
  return true;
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
