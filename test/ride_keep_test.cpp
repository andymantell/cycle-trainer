// A ride is written to disk as it is ridden, and a run that dies mid-ride
// (a crash, a power cut) doesn't lose it: the next start files it. Also
// where a finished ride's files go: beside the rides, or waiting for
// Strava only when a real trainer made the power.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include "profile.h"
#include "ride_keep.h"
#include "ride_log.h"
#include "strava_queue.h"

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

// Ride `secs` seconds at 200 W and 8 m/s, climbing 0.1 m a second.
static void rideFor(RideLog& log, Ride& r, int secs) {
  for (int i = 0; i < secs * 10; i++) {
    r.time += 0.1f;
    r.distance += 0.8f;
    r.power = 200;
    r.cadence = 85;
    r.v = 8;
    log.update(r, 1000 + r.time * 0.1f);
  }
}

static size_t fitsIn(const std::string& dir) {
  size_t n = 0;
  std::error_code ec;
  for (auto& e : fs::directory_iterator(dir, ec)) n += e.path().extension() == ".fit";
  return n;
}

int main() {
  std::string tmp = std::string(TEST_TMP) + "/ride_keep_test.tmp";  // not the test's own name: that is the executable
  fs::remove_all(tmp);
  setenv("XDG_CONFIG_HOME", tmp.c_str(), 1);
  Profiles ps;
  ps.load();
  ps.list.push_back(Profile{});
  ps.list[1].name = "Uploader";
  ps.list[1].strava.refreshToken = "r";
  ps.list[1].strava.enabled = true;
  ps.app.stravaClientId = "1", ps.app.stravaClientSecret = "s";
  ps.save();
  const Profile& a = ps.list[0];
  const Profile& up = ps.list[1];

  // A run that dies ten minutes in: the next start files the ride.
  {
    auto log = std::make_unique<RideLog>();
    log->start(1795900000, "Sweet spot");
    log->journal(journalPath(ps, a));
    Ride r;
    rideFor(*log, r, 600);
    CHECK(fs::exists(journalPath(ps, a)));
    // Readable while the ride is still going: that's what a crash leaves.
    JournalRide sofar;
    CHECK(readJournal(journalPath(ps, a), sofar));
    CHECK(sofar.samples.size() >= 600 && !sofar.fake);
    log.reset();  // no finish(): the run just stopped
    {
      std::ofstream cut(journalPath(ps, a), std::ios::app);
      cut << "601 4812.3 10";  // a last line the power cut caught half-written
    }
    CHECK(loadRides(ps.ridesDir(a)).empty());
    CHECK(recoverRides(ps) == 1);
    auto rides = loadRides(ps.ridesDir(a));
    CHECK(rides.size() == 1);
    if (rides.size() == 1) {
      CHECK(rides[0].start == 1795900000 && rides[0].workout == "Sweet spot");
      CHECK(std::fabs(rides[0].seconds - 600) <= 1);
      CHECK(std::fabs(rides[0].distance - 4800) < 20);
      CHECK(std::fabs(rides[0].avgPower - 200) < 1 && std::fabs(rides[0].normPower - 200) < 1);
      CHECK(std::fabs(rides[0].climbed - 60) < 2);
    }
    CHECK(fs::exists(ps.ridesDir(a) + "/1795900000.fit"));
    CHECK(!fs::exists(journalPath(ps, a)));
    CHECK(recoverRides(ps) == 0);  // once only
    CHECK(loadRides(ps.ridesDir(a)).size() == 1);
  }

  // A ride that was ended properly leaves no journal.
  {
    RideLog log;
    log.start(1795910000, "Random");
    log.journal(journalPath(ps, a));
    Ride r;
    rideFor(log, r, 120);
    log.finish();
    CHECK(!fs::exists(journalPath(ps, a)));
    CHECK(recoverRides(ps) == 0);
  }

  // Too short to count: thrown away, not filed.
  {
    auto log = std::make_unique<RideLog>();
    log->start(1795920000, "Random");
    log->journal(journalPath(ps, a));
    Ride r;
    rideFor(*log, r, 20);
    log.reset();
    CHECK(recoverRides(ps) == 0);
    CHECK(!fs::exists(journalPath(ps, a)));
    CHECK(loadRides(ps.ridesDir(a)).size() == 1);
  }

  // Already filed when the run died (between filing and removing the journal): not filed twice.
  {
    auto log = std::make_unique<RideLog>();
    log->start(1795930000, "Tempo");
    log->journal(journalPath(ps, a));
    Ride r;
    rideFor(*log, r, 300);
    CHECK(keepRide(ps, a, log->summary(r), log->samples(), true));
    log.reset();
    CHECK(recoverRides(ps) == 0);
    CHECK(loadRides(ps.ridesDir(a)).size() == 2);
  }

  // A profile that uploads: a recovered real ride waits for Strava; one
  // with fake-trainer time stays on this computer.
  {
    auto log = std::make_unique<RideLog>();
    log->start(1795940000, "Big climb");
    log->journal(journalPath(ps, up));
    Ride r;
    rideFor(*log, r, 300);
    log.reset();
    CHECK(recoverRides(ps) == 1);
    CHECK(fs::exists(pendingDir(ps, up) + "/1795940000.fit"));

    log = std::make_unique<RideLog>();
    log->start(1795950000, "Big climb");
    log->journal(journalPath(ps, up));
    Ride r2;
    rideFor(*log, r2, 100);
    log->markFake();
    rideFor(*log, r2, 200);
    log.reset();
    JournalRide jr;
    CHECK(readJournal(journalPath(ps, up), jr) && jr.fake);
    CHECK(recoverRides(ps) == 1);
    CHECK(!fs::exists(pendingDir(ps, up) + "/1795950000.fit"));
    CHECK(fs::exists(ps.ridesDir(up) + "/1795950000.fit"));
    CHECK(fitsIn(pendingDir(ps, up)) == 1);
    CHECK(loadRides(ps.ridesDir(up)).size() == 2);
  }

  // keepRide says whether the ride now waits for Strava.
  {
    RideLog log;
    log.start(1795960000, "Random");
    Ride r;
    rideFor(log, r, 200);
    bool queued = true;
    CHECK(keepRide(ps, a, log.summary(r), log.samples(), true, &queued) && !queued);  // not connected
    CHECK(keepRide(ps, up, log.summary(r), log.samples(), true, &queued) && queued);
    CHECK(keepRide(ps, up, log.summary(r), log.samples(), false, &queued) && !queued);  // fake power
  }

  // The time on the clock is kept with each second, so a pause shows in a
  // recovered ride too; a journal from before it was kept still reads.
  {
    RideLog log;
    log.start(1795990000, "Random", 200);
    log.journal(journalPath(ps, a));
    Ride r;
    for (int i = 0; i < 20; i++) {
      r.time = float(i), r.distance = i * 7.0f, r.power = 150;
      log.update(r, 1000, i < 10 ? i : i + 60);  // a minute's pause after ten seconds
    }
    JournalRide jr;
    CHECK(readJournal(journalPath(ps, a), jr) && jr.samples.size() == 20);
    CHECK(clockOf(jr.samples[9]) == 9 && clockOf(jr.samples[10]) == 70 && jr.samples[10].t == 10);
    log.finish();
    { std::ofstream old(journalPath(ps, a)); old << "ride 1 1795990000 200.0 Random\n0 0.00 1000.00 150.0 80.0 7.000\n1 7.00 1000.00 150.0 80.0 7.000\n"; }
    JournalRide before;
    CHECK(readJournal(journalPath(ps, a), before) && before.samples.size() == 2);
    CHECK(clockOf(before.samples[1]) == 1);
    fs::remove(journalPath(ps, a));
  }

  // Not a journal: left alone by the reader, cleared away by the recovery.
  {
    { std::ofstream junk(journalPath(ps, a)); junk << "hello\n"; }
    JournalRide jr;
    CHECK(!readJournal(journalPath(ps, a), jr));
    CHECK(recoverRides(ps) == 0);
    CHECK(!fs::exists(journalPath(ps, a)));
  }

  // Heart rate goes through the journal; a line from before it had one reads as none.
  {
    std::string jp = tmp + "/hr.journal";
    {
      std::ofstream j(jp);
      j << "ride 1 1795970000 220.0 Random\n";
      j << "0 0.00 1000.00 200.0 85.0 8.000\n";           // six columns, from before the clock and heart rate
      j << "1 8.00 1000.10 200.0 85.0 8.000 1 130\n";
      j << "2 16.00 1000.20 200.0 85.0 8.000 2 150\n";
      j << "3 24.00 1000.30 200.0 85.0 8.000 3 0\n";
    }
    JournalRide jr;
    CHECK(readJournal(jp, jr) && jr.samples.size() == 4);
    if (jr.samples.size() == 4) CHECK(jr.samples[0].heartRate == 0 && jr.samples[2].heartRate == 150);
    CHECK(std::fabs(jr.summary.avgHeartRate - 140) < 0.01f && jr.summary.maxHeartRate == 150);
    // And a log writes it.
    RideLog log;
    log.start(1795980000, "Random");
    log.journal(tmp + "/hr2.journal");
    Ride r;
    r.heartRate = 133;
    rideFor(log, r, 5);
    JournalRide back;
    CHECK(readJournal(tmp + "/hr2.journal", back) && !back.samples.empty() && back.samples.back().heartRate == 133);
  }

  fs::remove_all(tmp);
  if (failures) std::printf("%d check(s) failed\n", failures);
  else std::printf("ride_keep_test: all passed\n");
  return failures ? 1 : 0;
}
