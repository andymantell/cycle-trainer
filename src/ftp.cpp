#include "ftp.h"

#include <algorithm>
#include <cmath>

int rampTestFtp(const std::vector<RideSample>& samples, const WorkoutSpec& spec) {
  const float rampFrom = float(spec.warmMin) * 60;  // the warm-up comes first
  if (samples.empty() || samples.back().t < rampFrom + float(kRampMinSteps) * 60) return 0;
  return int(std::lround(kRampShare * bestPower(samples, 60)));
}

int twentyMinuteFtp(float best20) { return best20 > 0 ? int(std::lround(kTwentyShare * best20)) : 0; }

float rampExpectedMinutes(const WorkoutSpec& spec) {
  const float top = spec.ftp / kRampShare;  // the best minute an FTP like theirs means
  const float steps = std::max(float(kRampMinSteps), (top - float(spec.rampStart)) / float(std::max(5, spec.rampStep)) + 1);
  return float(spec.warmMin) + steps;
}

int recentFtpEstimate(const std::vector<RideSummary>& rides, long now, int days) {
  float best = 0;
  for (auto& r : rides)
    if (r.start >= now - long(days) * 86400) best = std::max(best, r.ftpEstimate);
  return int(std::lround(best));
}

FtpChange ftpAfterRide(float ftp, const RideSummary& s, const std::vector<RideSample>& samples, const WorkoutSpec& spec) {
  FtpChange c;
  c.from = c.to = int(std::lround(ftp));
  if (spec.mode == Mode::RampTest) {
    if (int r = rampTestFtp(samples, spec); r > 0) {
      c.ramp = true, c.found = c.to = std::clamp(r, 50, 600);  // the profile screen's range
      return c;
    }
  }
  c.found = twentyMinuteFtp(s.best20);
  if (c.found > c.from) c.to = std::min(c.found, 600);
  return c;
}

std::string FtpChange::line() const {
  const std::string was = " (was " + std::to_string(from) + " W)";
  if (ramp) return changed() ? "Ramp test: your FTP is now " + std::to_string(to) + " W" + was
                             : "Ramp test: your FTP stays at " + std::to_string(to) + " W";
  if (changed()) return "A strong ride! Your FTP goes up to " + std::to_string(to) + " W" + was;
  return "";
}
