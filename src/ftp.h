// FTP (functional threshold power) from riding: a ramp test, or an
// estimate from any ride long enough to have a hard 20 minutes in it.
//   Ramp test   one-minute steps, 20 W more each, until the rider can't
//               hold it; FTP is 75% of the best minute's power. The usual
//               recipe (TrainerRoad's and Zwift's ramp tests work this
//               way). For adults only: it's a ride to failure.
//   From rides  95% of the best 20 minutes' average power, as from a
//               20-minute test. Only ever raises the profile's FTP, since
//               an easy ride says nothing about how hard one could go.
//               Every profile gets this, young riders too.
#pragma once
#include <string>
#include <vector>

#include "ride_log.h"
#include "workout.h"

constexpr float kRampShare = 0.75f;    // FTP as a share of the ramp test's best minute
constexpr float kTwentyShare = 0.95f;  // FTP as a share of the best 20 minutes
constexpr int kRampMinSteps = 3;       // fewer steps than this: no result
constexpr int kEstimateDays = 42;      // how far back the profile screen's estimate looks

// The ramp test's FTP from its samples, rounded to the watt; 0 if the
// rider stopped before finishing kRampMinSteps steps.
int rampTestFtp(const std::vector<RideSample>& samples, const WorkoutSpec& spec);
// The FTP a ride's best 20 minutes points to; 0 on a ride under 20 minutes.
int twentyMinuteFtp(float best20);
// Roughly how long the ramp test takes if the rider's FTP is what the
// profile says: warm-up plus the steps to about FTP / 0.75.
float rampExpectedMinutes(const WorkoutSpec& spec);
// The best FTP the profile's rides from the last `days` days show; 0 if none.
int recentFtpEstimate(const std::vector<RideSummary>& rides, long now, int days = kEstimateDays);

// What a finished ride does to the profile's FTP.
struct FtpChange {
  int from = 0, to = 0;  // W; to == from: unchanged
  int found = 0;         // what the ride showed, W; 0 if nothing
  bool ramp = false;     // from a ramp test (which may lower it too)
  bool changed() const { return to != from; }
  std::string line() const;  // for the results screen; empty if nothing to say
};
FtpChange ftpAfterRide(float ftp, const RideSummary& s, const std::vector<RideSample>& samples, const WorkoutSpec& spec);
