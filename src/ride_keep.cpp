#include "ride_keep.h"

#include <cstdio>
#include <filesystem>

#include "fit.h"
#include "strava_queue.h"

namespace fs = std::filesystem;

std::string journalPath(const Profiles& ps, const Profile& p) { return ps.ridesDir(p) + "/in-progress.ride"; }

bool keepRide(const Profiles& ps, const Profile& p, const RideSummary& s, const std::vector<RideSample>& samples,
              bool real, bool* queued) {
  const std::string rides = ps.ridesDir(p);
  bool ok = saveRide(rides, s);
  if (!ok) std::printf("couldn't save the ride to %s\n", rides.c_str());
  // The FIT file: beside the rides, or waiting for Strava if this rider uploads.
  bool upload = real && p.strava.connected() && p.strava.enabled && ps.app.stravaReady();
  std::string dir = upload ? pendingDir(ps, p) : rides;
  std::error_code ec;
  fs::create_directories(dir, ec);
  std::string fit = dir + "/" + std::to_string(s.start) + ".fit";
  if (!writeFit(fit, samples, s)) std::printf("couldn't write %s\n", fit.c_str()), upload = false;
  if (queued) *queued = upload;
  return ok;
}

int recoverRides(const Profiles& ps) {
  int kept = 0;
  for (auto& p : ps.list) {
    if (p.id.empty()) continue;
    const std::string path = journalPath(ps, p);
    std::error_code ec;
    if (!fs::exists(path, ec)) continue;
    JournalRide r;
    if (readJournal(path, r) && worthKeeping(r.summary)) {
      // Unless it was already filed (the run died between filing it and
      // removing the journal).
      bool have = false;
      for (auto& old : loadRides(ps.ridesDir(p))) have = have || old.start == r.summary.start;
      if (!have && keepRide(ps, p, r.summary, r.samples, !r.fake)) {
        kept++;
        std::printf("recovered a ride of %.0f s for %s from %s\n", double(r.summary.seconds), p.name.c_str(), path.c_str());
      }
    }
    fs::remove(path, ec);
  }
  return kept;
}
