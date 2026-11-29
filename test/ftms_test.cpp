// The FTMS protocol bytes, and FtmsTrainer driven through a stand-in
// Bluetooth central that plays a Zwift-Hub-like trainer. No Bluetooth needed.
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <set>

#include "ftms.h"
#include "mock_central.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)
#define NEAR(a, b) CHECK(std::fabs((a) - (b)) < 0.01)

static void protocol() {
  // Indoor Bike Data, as a trainer sends it: speed 36.00 km/h, cadence 90 rpm, power 250 W.
  ftms::BikeData d;
  CHECK(ftms::parseBikeData({0x44, 0x00, 0x10, 0x0e, 0xb4, 0x00, 0xfa, 0x00}, &d));
  CHECK(d.speedKmh && d.cadence && d.power && !d.heartRate && !d.avgSpeedKmh);
  NEAR(*d.speedKmh, 36.0f);
  NEAR(*d.cadence, 90.0f);
  CHECK(*d.power == 250);
  // More Data set: no speed. Then every optional field up to elapsed time.
  CHECK(ftms::parseBikeData({0x01, 0x00}, &d) && !d.speedKmh && !d.power);
  Bytes all{0xff, 0x0f,              // flags: bits 0..11 (bit 0: no speed)
            0x10, 0x0e,              // avg speed 36
            0xa0, 0x00,              // cadence 80
            0x96, 0x00,              // avg cadence 75
            0x10, 0x27, 0x00,        // distance 10000 m
            0x1e, 0x00,              // resistance 30
            0x2c, 0x01,              // power 300
            0xc8, 0x00,              // avg power 200
            0x01, 0x00, 0x02, 0x00, 0x03,  // energy
            0x8c,                    // heart rate 140
            0x0a,                    // MET
            0x3c, 0x00};             // elapsed 60 s
  CHECK(ftms::parseBikeData(all, &d));
  CHECK(!d.speedKmh && d.avgSpeedKmh && *d.distanceM == 10000 && *d.resistance == 30 && *d.power == 300);
  CHECK(*d.avgPower == 200 && *d.heartRate == 140 && *d.elapsedS == 60);
  NEAR(*d.cadence, 80.0f);
  NEAR(*d.avgCadence, 75.0f);
  // Negative power reads as such; too short is refused.
  CHECK(ftms::parseBikeData({0x41, 0x00, 0xff, 0xff}, &d) && *d.power == -1);
  CHECK(!ftms::parseBikeData({0x44, 0x00, 0x10, 0x0e, 0xb4}, &d));
  CHECK(!ftms::parseBikeData({0x00}, &d));

  // Simulation: grade 5.5% = 550 (0x0226), crr 0.004 = 40, cw 0.51 = 51.
  Bytes sim = ftms::simulation(5.5f, 0.004f, 0.51f, 0);
  CHECK((sim == Bytes{0x11, 0x00, 0x00, 0x26, 0x02, 40, 51}));
  // Downhill -2% = -200 = 0xff38; wind -1.5 m/s = -1500 = 0xfa24.
  CHECK((ftms::simulation(-2, 0.005f, 0.18f, -1.5f) == Bytes{0x11, 0x24, 0xfa, 0x38, 0xff, 50, 18}));
  CHECK((ftms::simulation(80) == ftms::simulation(40)));  // clamped
  CHECK((ftms::requestControl() == Bytes{0x00}));
  CHECK((ftms::startResume() == Bytes{0x07}));
  CHECK((ftms::targetPower(250) == Bytes{0x05, 0xfa, 0x00}));
  CHECK((ftms::resistance(12.5f) == Bytes{0x04, 125}));
  CHECK((ftms::resistance(60) == Bytes{0x04, 0x58, 0x02}));  // beyond a uint8: 600 as sint16

  ftms::Reply r;
  CHECK(ftms::parseReply({0x80, 0x11, 0x01}, &r) && r.op == 0x11 && r.result == ftms::Success);
  CHECK(!ftms::parseReply({0x11, 0x00, 0x00}, &r));
  CHECK(std::string(ftms::resultName(5)) == "control not permitted");

  ftms::Features f;
  CHECK(ftms::parseFeatures({0x86, 0x40, 0x00, 0x00, 0x0c, 0x20, 0x00, 0x00}, &f));
  CHECK(f.cadence() && f.power() && f.resistanceTarget() && f.powerTarget() && f.simulation());
  CHECK(!ftms::parseFeatures({0x00, 0x00, 0x00}, &f));
  ftms::ResistanceRange rr;
  CHECK(ftms::parseResistanceRange({0x00, 0x00, 0xe8, 0x03, 0x0a, 0x00}, &rr));
  NEAR(rr.min, 0.0f);
  NEAR(rr.max, 100.0f);
  NEAR(rr.step, 1.0f);

  CHECK(bleUuid("2AD2") == "00002ad2-0000-1000-8000-00805f9b34fb");
  CHECK(looksLikeTrainer({"x", "Zwift Hub", 0, {"00001826-0000-1000-8000-00805F9B34FB"}}));
  CHECK(!looksLikeTrainer({"x", "Headphones", 0, {bleUuid("110b")}}));
}

// Owns the trainer but lets the test reach the central it drives.

static void connectsAndRides() {
  Rig r;
  r.t->start();
  r.ble->advance(0.5);
  CHECK(r.t->state() == FtmsTrainer::State::Ready);
  CHECK(r.ble->connects == 1);  // the headphones were passed over
  CHECK(!r.ble->scanning);
  CHECK(r.t->name() == "Zwift Hub");
  CHECK(r.t->address() == "E0:11:22:33:44:55");
  CHECK(r.t->features().simulation());
  NEAR(r.t->resistanceRange().max, 100.0f);
  // Took control, then started, in that order.
  CHECK(r.ble->writes.size() >= 2 && r.ble->writes[0] == ftms::requestControl() && r.ble->writes[1] == ftms::startResume());
  // Ready but no data yet: not live, no power.
  CHECK(!r.t->live());
  r.ble->bikeData(210, 88);
  CHECK(r.t->live());
  NEAR(r.t->power(), 210.0f);
  NEAR(r.t->cadence(), 88.0f);
  CHECK(r.t->status() == "Zwift Hub: 210 W, 88 rpm");
  // Data stops: after a few seconds power reads as zero again.
  r.ble->advance(4);
  CHECK(!r.t->live());
  NEAR(r.t->power(), 0.0f);
}

static void gradesAreThrottled() {
  Rig r;
  r.t->start();
  r.ble->advance(0.5);
  r.ble->writes.clear();
  r.t->setGrade(4);
  r.ble->advance(2);
  CHECK(r.ble->writes.size() == 1 && r.ble->writes[0] == ftms::simulation(4));
  // The game sets a grade every frame; the trainer gets at most one a second.
  r.ble->writes.clear();
  for (int i = 1; i <= 120; i++) {
    r.t->setGrade(4.0f + i * 0.01f);
    r.ble->advance(1.0 / 60);
  }
  int sims = r.ble->count(ftms::SetSimulation);
  CHECK(sims >= 1 && sims <= 2);
  // Once it settles the last grade asked for is the one the trainer has.
  r.ble->advance(1.5);
  CHECK(r.ble->writes.back() == ftms::simulation(5.2f));
  // The same grade again, or one within 0.05%, sends nothing.
  r.ble->writes.clear();
  r.t->setGrade(5.2f);
  r.ble->advance(2);
  r.t->setGrade(5.23f);
  r.ble->advance(2);
  CHECK(r.ble->writes.empty());
}

// A virtual gear scales everything the trainer pushes against, and a shift
// goes straight away rather than waiting its turn behind the grade's
// once-a-second limit.
static void gearsShift() {
  ftms::Simulation same = ftms::gearedSimulation(4, 1, 0.005f, 0.18f);
  NEAR(same.grade, 4.0f);
  NEAR(same.crr, 0.005f);
  NEAR(same.cw, 0.18f);
  // Twice as hard: m g (grade + crr) and the drag both doubled.
  ftms::Simulation hard = ftms::gearedSimulation(4, 2, 0.005f, 0.18f);
  NEAR(hard.grade + hard.crr * 100, 2 * (4 + 0.5f));
  NEAR(hard.cw, 0.36f);
  // On the flat the gear is felt too, even through the grade alone.
  CHECK(ftms::gearedSimulation(0, 1.5f, 0.005f, 0.18f).grade > 0.2f);
  CHECK(ftms::gearedSimulation(0, 0.7f, 0.005f, 0.18f).grade < -0.1f);

  Rig r;
  r.t->start();
  r.ble->advance(0.5);
  r.t->setGrade(4);
  r.ble->advance(0.3);
  CHECK(r.ble->writes.back() == ftms::simulation(4));
  r.ble->writes.clear();
  r.t->setGrade(4, 1.21f);  // two gears up, well inside the second
  r.ble->advance(0.3);
  ftms::Simulation want = ftms::gearedSimulation(4, 1.21f, 0.005f, 0.18f);
  CHECK(r.ble->writes.size() == 1 && r.ble->writes[0] == ftms::simulation(want.grade, want.crr, want.cw));
  // The same gear again sends nothing new.
  r.t->setGrade(4, 1.21f);
  r.ble->advance(2);
  CHECK(r.ble->writes.size() == 1);
}

static void oneCommandAtATime() {
  Rig r;
  r.ble->autoReply = false;
  r.t->start();
  r.ble->advance(0.5);
  // Request Control is out and unanswered: nothing else goes yet.
  CHECK(r.ble->writes.size() == 1);
  r.t->setGrade(3);
  r.ble->advance(1.5);
  CHECK(r.ble->writes.size() == 1);
  r.ble->indicate(ftms::RequestControl, ftms::Success);
  r.ble->run();
  CHECK(r.ble->writes.size() == 2 && r.ble->writes[1] == ftms::startResume());
  r.ble->indicate(ftms::StartResume, ftms::Success);
  r.ble->run();
  CHECK(r.ble->writes.size() == 3 && r.ble->writes[2] == ftms::simulation(3));
  // No reply at all: it gives up waiting and carries on.
  r.t->setGrade(6);
  r.ble->advance(4.5);
  CHECK(r.ble->writes.size() == 4 && r.ble->writes[3] == ftms::simulation(6));
  // Older settings waiting behind a slow one are dropped for the newest.
  r.t->setGrade(7);
  r.ble->advance(1.1);
  r.t->setResistance(0.5f);
  r.ble->advance(0.1);
  r.t->setTargetPower(200);
  r.ble->advance(0.1);
  r.ble->indicate(ftms::SetSimulation, ftms::Success);
  r.ble->run();
  CHECK(r.ble->writes.back() == ftms::targetPower(200));
  CHECK(r.ble->count(ftms::SetResistance) == 0);
}

static void retakesControl() {
  Rig r;
  r.t->start();
  r.ble->advance(0.5);
  r.ble->writes.clear();
  // The trainer forgot we had control: ask again, then resend the grade.
  r.ble->replyResult = ftms::NotPermitted;
  r.ble->autoReply = false;
  r.t->setGrade(5);
  r.ble->advance(1.1);
  CHECK(r.ble->writes.size() == 1);
  r.ble->indicate(ftms::SetSimulation, ftms::NotPermitted);
  r.ble->run();
  CHECK(r.ble->writes.size() == 2 && r.ble->writes[1] == ftms::requestControl());
  r.ble->indicate(ftms::RequestControl, ftms::Success);
  r.ble->run();
  CHECK(r.ble->writes.size() == 3 && r.ble->writes[2] == ftms::simulation(5));
}

static void resistanceUsesTheRange() {
  Rig r;
  r.t->start();
  r.ble->advance(0.5);
  r.ble->writes.clear();
  r.t->setResistance(0.25f);
  r.ble->advance(0.1);
  CHECK(r.ble->writes.size() == 1 && r.ble->writes[0] == ftms::resistance(25));
  // Leaving resistance for a grade goes back to simulation.
  r.t->setGrade(2);
  r.ble->advance(1.1);
  CHECK(r.ble->writes.back() == ftms::simulation(2));
}

static void reconnects() {
  Rig r;
  r.ble->inRange = false;
  r.t->start();
  r.ble->advance(1);
  CHECK(r.t->state() == FtmsTrainer::State::Scanning);
  // It shows up later.
  r.ble->inRange = true;
  r.ble->found(r.ble->dev);
  r.ble->advance(0.5);
  CHECK(r.t->state() == FtmsTrainer::State::Ready);
  r.ble->bikeData(150, 80);
  CHECK(r.t->live());
  // It drops out: zero power at once, a new scan a couple of seconds on.
  r.ble->drop();
  CHECK(!r.t->live());
  NEAR(r.t->power(), 0.0f);
  r.ble->advance(3);
  CHECK(r.t->state() == FtmsTrainer::State::Ready);
  CHECK(r.ble->connects == 2);
  // And the grade it wanted is sent again on the new connection.
  r.t->setGrade(8);
  r.ble->advance(1.5);
  CHECK(r.ble->writes.back() == ftms::simulation(8));
}

static void notATrainer() {
  // No Bluetooth at all.
  {
    Rig r;
    r.ble->bluetooth = false;
    r.t->start();
    r.ble->advance(1);
    CHECK(r.t->state() == FtmsTrainer::State::NoBluetooth);
    CHECK(!r.t->live());
  }
  // A device by that address, but without FTMS: let go and try later.
  {
    FtmsTrainer::Options o;
    o.address = "E0:11:22:33:44:55";
    Rig r(o);
    r.ble->chars.clear();
    r.t->start();
    r.ble->advance(0.5);
    CHECK(r.t->state() == FtmsTrainer::State::Off);
    CHECK(!r.ble->isConnected);
  }
}

static void spinDownProtocol() {
  CHECK((ftms::spinDown(true) == Bytes{0x13, 0x01}));
  CHECK((ftms::spinDown(false) == Bytes{0x13, 0x02}));
  ftms::Reply r;
  // Success with the speed range: 30.00 to 35.50 km/h.
  CHECK(ftms::parseReply({0x80, 0x13, 0x01, 0xb8, 0x0b, 0xde, 0x0d}, &r) && r.op == 0x13 && r.params.size() == 4);
  float lo = 0, hi = 0;
  CHECK(ftms::parseSpinDownSpeeds(r.params, &lo, &hi));
  NEAR(lo, 30.0f);
  NEAR(hi, 35.5f);
  CHECK(!ftms::parseSpinDownSpeeds({0xb8, 0x0b, 0xde}, &lo, &hi));
  ftms::Features f;
  CHECK(ftms::parseFeatures({0, 0, 0, 0, 0x00, 0x80, 0, 0}, &f) && f.spinDown() && !f.simulation());
}

// A trainer that runs its own spin-down: asked, gives the speeds, says
// when to stop pedalling, says it worked. No grades go meanwhile.
static void spinDownRuns() {
  Rig r;
  r.ble->replyParams[0x13] = {0xb8, 0x0b, 0xde, 0x0d};
  r.t->start();
  r.ble->advance(0.5);
  r.ble->bikeData(150, 85, 28.5f);
  NEAR(r.t->speedKmh(), 28.5f);
  r.t->setGrade(3);
  r.ble->advance(1.5);
  r.ble->writes.clear();
  r.t->startSpinDown();
  r.ble->run();
  CHECK(r.ble->count(0x13) == 1 && r.ble->writes.back() == ftms::spinDown(true));
  ftms::SpinDown sd = r.t->spinDown();
  CHECK(sd.phase == ftms::SpinDown::Phase::SpeedUp);
  NEAR(sd.lowKmh, 30.0f);
  NEAR(sd.highKmh, 35.5f);
  r.t->setGrade(6);
  r.ble->advance(3);
  CHECK(r.ble->count(0x11) == 0);
  r.ble->status({0x14, 0x04});
  CHECK(r.t->spinDown().phase == ftms::SpinDown::Phase::Coast);
  r.ble->status({0x14, 0x02});
  CHECK(r.t->spinDown().phase == ftms::SpinDown::Phase::Done);
  // Over: the grade goes again.
  r.ble->advance(1.5);
  CHECK(r.ble->count(0x11) == 1 && r.ble->writes.back() == ftms::simulation(6));
  // Statuses after it's over change nothing.
  r.ble->status({0x14, 0x03});
  CHECK(r.t->spinDown().phase == ftms::SpinDown::Phase::Done);
}

static void spinDownRefusedOrFails() {
  {  // Not supported.
    Rig r;
    r.ble->resultFor[0x13] = ftms::NotSupported;
    r.t->start();
    r.ble->advance(0.5);
    r.t->startSpinDown();
    r.ble->run();
    CHECK(r.t->spinDown().phase == ftms::SpinDown::Phase::Unsupported);
  }
  {  // No answer at all.
    Rig r;
    r.ble->silentFor = {0x13};
    r.t->start();
    r.ble->advance(0.5);
    r.t->startSpinDown();
    r.ble->advance(4);
    CHECK(r.t->spinDown().phase == ftms::SpinDown::Phase::Unsupported);
  }
  {  // The trainer says it failed.
    Rig r;
    r.t->start();
    r.ble->advance(0.5);
    r.t->startSpinDown();
    r.ble->run();
    r.ble->status({0x14, 0x03});
    CHECK(r.t->spinDown().phase == ftms::SpinDown::Phase::Failed);
  }
  {  // It drops out halfway; and the rider giving up stops it too.
    Rig r;
    r.t->start();
    r.ble->advance(0.5);
    r.t->startSpinDown();
    r.ble->run();
    r.ble->drop();
    CHECK(r.t->spinDown().phase == ftms::SpinDown::Phase::Failed);
    r.t->stopSpinDown();
    r.ble->run();
    CHECK(r.t->spinDown().phase == ftms::SpinDown::Phase::Idle);
  }
  {  // Not connected yet.
    Rig r;
    r.t->startSpinDown();
    r.ble->run();
    CHECK(r.t->spinDown().phase == ftms::SpinDown::Phase::Failed);
  }
  {  // Control lost mid-way through: asked for again.
    Rig r;
    r.t->start();
    r.ble->advance(0.5);
    r.ble->writes.clear();
    r.ble->status({0xff});
    r.ble->run();
    CHECK(r.ble->count(0x00) == 1);
  }
}

int main() {
  protocol();
  spinDownProtocol();
  spinDownRuns();
  spinDownRefusedOrFails();
  connectsAndRides();
  gradesAreThrottled();
  gearsShift();
  oneCommandAtATime();
  retakesControl();
  resistanceUsesTheRange();
  reconnects();
  notATrainer();
  if (failures) return std::printf("%d failures\n", failures), 1;
  std::printf("ftms: all good\n");
  return 0;
}
