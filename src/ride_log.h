// What a ride did, second by second, and the rides a profile has done.
// The log feeds the results screen and (later) the FIT file for Strava;
// a summary of each finished ride is kept per profile in
// <config>/rides/<profile id>/rides.json, newest last.
#pragma once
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
  float heartRate = 0;  // bpm, 0: none
};

// How the rider said the ride felt.
enum class Feel { Unsaid = 0, TooEasy, AboutRight, TooHard };
const char* feelName(Feel f);
// The difficulty to use next time, given how this one felt: 10% either way.
int nextDifficulty(int difficulty, Feel feel);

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

class RideLog {
 public:
  void start(long unixTime, std::string workout, float ftp = 0);
  // Call each frame after the ride steps: keeps a sample per whole second.
  void update(const Ride& r, float elevation);
  const std::vector<RideSample>& samples() const { return samples_; }
  long startTime() const { return start_; }
  // Normalised power: the 30 s rolling average to the fourth power,
  // averaged, then the fourth root. The plain average under 30 s.
  float normalisedPower() const;
  RideSummary summary(const Ride& r) const;

 private:
  std::vector<RideSample> samples_;
  long start_ = 0;
  std::string workout_;
  float ftp_ = 0;
};

// The profile's saved rides, oldest first. `dir` is the profile's ride folder.
std::vector<RideSummary> loadRides(const std::string& dir);
// Adds a ride (or, with replaceLast, rewrites the newest one) and saves.
bool saveRide(const std::string& dir, const RideSummary& s, bool replaceLast = false);
// A ride worth keeping: long enough to count.
inline bool worthKeeping(const RideSummary& s) { return s.seconds >= 60 && s.distance >= 100; }
