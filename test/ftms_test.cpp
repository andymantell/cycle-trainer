// The FTMS protocol bytes, and FtmsTrainer driven through a stand-in
// Bluetooth central that plays a Zwift-Hub-like trainer. No Bluetooth needed.
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <set>

#include "ftms.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)
#define NEAR(a, b) CHECK(std::fabs((a) - (b)) < 0.01)

// A central with one trainer in range. Work runs when the test pumps it,
// and time moves only when the test says.
struct MockCentral : BleCentral {
  struct Timer {
    int ms;
    std::function<void()> fn;
    double next;
  };
  double t = 100;
  std::deque<std::function<void()>> q;
  std::vector<Timer> timers;
  bool bluetooth = true, inRange = true, scanning = false, isConnected = false, autoReply = true;
  uint8_t replyResult = ftms::Success;
  std::set<std::string> chars{bleUuid("2ad2"), bleUuid("2ad9"), bleUuid("2ada"), bleUuid("2acc"), bleUuid("2ad6")};
  std::map<std::string, std::function<void(const Bytes&)>> subs;
  std::vector<Bytes> writes;  // to the control point
  std::function<void(const BleDevice&)> found;
  std::function<void()> lost;
  int connects = 0;
  BleDevice dev{"E0:11:22:33:44:55", "Zwift Hub", -60, {bleUuid("1826"), bleUuid("180a")}};

  bool start(std::string* err) override {
    if (!bluetooth) *err = "no Bluetooth adapter";
    return bluetooth;
  }
  void post(std::function<void()> fn) override { q.push_back(std::move(fn)); }
  void every(int ms, std::function<void()> fn) override { timers.push_back({ms, std::move(fn), t + ms / 1000.0}); }
  double now() const override { return t; }
  void scan(bool on, std::function<void(const BleDevice&)> f) override {
    scanning = on;
    found = f;
    if (on) {
      BleDevice other{"11:22:33:44:55:66", "Someone's headphones", -70, {bleUuid("110b")}};
      post([this, other] {
        if (found) found(other);
      });
      if (inRange)
        post([this] {
          if (found) found(dev);
        });
    }
  }
  void connect(const std::string& a, Done done) override {
    connects++;
    post([this, a, done] {
      isConnected = a == dev.address;
      done(isConnected, isConnected ? "" : "not found");
    });
  }
  void disconnect() override { isConnected = false; }
  void onDisconnect(std::function<void()> fn) override { lost = fn; }
  bool has(const std::string& u) const override { return chars.count(bleUuid(u)) > 0; }
  void read(const std::string& u, std::function<void(bool, const Bytes&)> done) override {
    Bytes b;
    if (bleUuid(u) == bleUuid("2acc")) b = {0x86, 0x40, 0x00, 0x00, 0x0c, 0x20, 0x00, 0x00};  // cadence, power; resistance, ERG, sim
    if (bleUuid(u) == bleUuid("2ad6")) b = {0x00, 0x00, 0xe8, 0x03, 0x0a, 0x00};              // 0 to 100 in steps of 1
    post([done, b] { done(true, b); });
  }
  void write(const std::string& u, const Bytes& v, Done done) override {
    if (bleUuid(u) == bleUuid("2ad9")) writes.push_back(v);
    post([done] { done(true, ""); });
    if (autoReply && bleUuid(u) == bleUuid("2ad9")) post([this, v] { indicate(v[0], replyResult); });
  }
  void subscribe(const std::string& u, std::function<void(const Bytes&)> fn, Done done) override {
    subs[bleUuid(u)] = fn;
    post([done] { done(true, ""); });
  }
  void stop() override {}

  // The trainer's side.
  void indicate(uint8_t op, uint8_t result) {
    if (auto it = subs.find(bleUuid("2ad9")); it != subs.end()) it->second({0x80, op, result});
  }
  void bikeData(int watts, float rpm) {
    // Flags: More Data clear (speed present), cadence, power.
    uint16_t c = uint16_t(std::lround(rpm * 2));
    Bytes b{0x44, 0x00, 0x10, 0x0e, uint8_t(c & 0xff), uint8_t(c >> 8), uint8_t(watts & 0xff), uint8_t(watts >> 8)};
    if (auto it = subs.find(bleUuid("2ad2")); it != subs.end()) it->second(b);
  }
  void drop() {
    isConnected = false;
    subs.clear();
    if (auto fn = lost) lost = nullptr, fn();
  }
  void run() {
    for (int i = 0; i < 1000 && !q.empty(); i++) {
      auto fn = std::move(q.front());
      q.pop_front();
      fn();
    }
  }
  // Moves the clock, firing timers and running whatever they post.
  void advance(double secs) {
    double end = t + secs;
    run();
    while (true) {
      double soonest = end;
      for (auto& tm : timers) soonest = std::min(soonest, tm.next);
      if (soonest >= end) break;
      t = soonest;
      for (auto& tm : timers)
        if (tm.next <= t) tm.next += tm.ms / 1000.0, tm.fn();
      run();
    }
    t = end;
    run();
  }
  int count(uint8_t op) const {
    int n = 0;
    for (auto& w : writes) n += !w.empty() && w[0] == op;
    return n;
  }
};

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
struct Rig {
  MockCentral* ble;
  std::unique_ptr<FtmsTrainer> t;
  explicit Rig(FtmsTrainer::Options o = {}) {
    auto m = std::make_unique<MockCentral>();
    ble = m.get();
    t = std::make_unique<FtmsTrainer>(std::move(m), o);
  }
};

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

int main() {
  protocol();
  connectsAndRides();
  gradesAreThrottled();
  oneCommandAtATime();
  retakesControl();
  resistanceUsesTheRange();
  reconnects();
  notATrainer();
  if (failures) return std::printf("%d failures\n", failures), 1;
  std::printf("ftms: all good\n");
  return 0;
}
