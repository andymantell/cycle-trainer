// What a ride did, second by second, and the rides a profile has done.
// The log feeds the results screen and (later) the FIT file for Strava;
// a summary of each finished ride is kept per profile in
// <config>/rides/<profile id>/rides.json, newest last.
#pragma once
#include <chrono>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

#include "ride.h"

struct RideSample {
  float t = 0;          // s since the start
  float distance = 0;   // m, whole ride
  float elevation = 0;  // m above sea level
  float power = 0;      // W
  float cadence = 0;    // rpm
  float speed = 0;      // m/s
  // s on the clock since the start, pauses included; never less than t
  // (0 in a sample made without one: read it with clockOf).
  float clock = 0;
  float heartRate = 0;  // bpm, 0: none
};
inline float clockOf(const RideSample& s) { return s.clock > s.t ? s.clock : s.t; }

// How the rider said the ride felt.
enum class Feel { Unsaid = 0, TooEasy, AboutRight, TooHard };
const char* feelName(Feel f);
// The difficulty to use next time, given how this one felt: 10% either way.
int nextDifficulty(int difficulty, Feel feel);
// A session with target powers: the intensity to use next time, 5% either
// way, between kMinIntensity and kMaxIntensity (workout.h).
int nextIntensity(int intensity, Feel feel);

// What the "how did that feel?" answer changes for next time.
enum class Adjust { Nothing, Difficulty, Intensity };
// The line under the answers: what next time will be like. `now` is the
// difficulty or intensity this ride had.
std::string nextTimeNote(Adjust what, int now, Feel feel);

struct RideSummary {
  long start = 0;       // unix seconds
  std::string workout;  // e.g. "Random", "Sweet spot"
  float seconds = 0, distance = 0, climbed = 0;
  float avgPower = 0, normPower = 0, maxPower = 0;
  float ftp = 0;        // W, the rider's FTP when they rode it (0: not kept)
  float best20 = 0;       // best 20 minutes' average power, W; 0 on a shorter ride
  float ftpEstimate = 0;  // the FTP this ride shows, W (see ftp.h); 0 if none
  float avgHeartRate = 0, maxHeartRate = 0;  // bpm over the seconds with one; 0: no strap
  Feel feel = Feel::Unsaid;
};

// The best average power over any `seconds` in a row, W; 0 if the ride is
// shorter than that.
float bestPower(const std::vector<RideSample>& samples, int seconds);

// Normalised power of a ride's samples (see RideLog::normalisedPower).
float normalisedPower(const std::vector<RideSample>& samples);
// A ride's totals from its samples alone, for a ride picked up from its journal.
RideSummary summarise(long start, const std::string& workout, float ftp, const std::vector<RideSample>& samples);

class RideLog {
 public:
  RideLog() = default;
  RideLog(const RideLog&) = delete;
  RideLog& operator=(const RideLog&) = delete;
  ~RideLog();
  void start(long unixTime, std::string workout, float ftp = 0);
  // The journal: from now on each sample is also written to this file as
  // it is taken, so a ride that never gets ended (a crash, a power cut, the
  // window closed) can be picked up at the next start (readJournal, and
  // recoverRides in ride_keep.h). Call after start(). The file is a line of
  // text a second.
  void journal(const std::string& path);
  // Note in the journal that some of the ride was on the fake trainer.
  void markFake();
  // The ride is over and filed (or thrown away): remove the journal.
  void finish();
  // Call each frame after the ride steps: keeps a sample per whole second.
  // `wall` is the time on the clock since start(), s (pauses included), so
  // the ride file can show when each second really was; left out, the log
  // keeps its own clock.
  void update(const Ride& r, float elevation, double wall = -1);
  const std::vector<RideSample>& samples() const { return samples_; }
  long startTime() const { return start_; }
  // Normalised power: the 30 s rolling average to the fourth power,
  // averaged, then the fourth root. The plain average under 30 s.
  float normalisedPower() const;
  RideSummary summary(const Ride& r) const;

 private:
  std::vector<RideSample> samples_;
  long start_ = 0;
  std::chrono::steady_clock::time_point began_;  // when start() was called
  std::string workout_;
  float ftp_ = 0;
  std::FILE* file_ = nullptr;  // the journal, while there is one
  std::string path_;
  bool fake_ = false;
  void closeJournal();
};

// A ride read back from a journal.
struct JournalRide {
  RideSummary summary;
  std::vector<RideSample> samples;
  bool fake = false;  // some of it was on the fake trainer
};
// False if the file isn't a journal. A last line cut short is left out.
bool readJournal(const std::string& path, JournalRide& out);

// The profile's saved rides, oldest first. `dir` is the profile's ride folder.
std::vector<RideSummary> loadRides(const std::string& dir);
// Adds a ride (or, with replaceLast, rewrites the newest one) and saves.
bool saveRide(const std::string& dir, const RideSummary& s, bool replaceLast = false);
// A ride worth keeping: long enough to count.
inline bool worthKeeping(const RideSummary& s) { return s.seconds >= 60 && s.distance >= 100; }
