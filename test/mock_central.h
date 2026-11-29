// A stand-in Bluetooth central that plays a Zwift-Hub-like trainer, for
// driving FtmsTrainer in tests. Work runs only when the test pumps it.
#pragma once
#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "ftms.h"

// A central with one trainer in range (a Zwift Hub, or with useWahoo() an
// older KICKR), and optionally a power meter that isn't a trainer. Work runs when the test pumps it,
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
  // If set, the result for each control point write (overrides replyResult).
  std::function<uint8_t(const Bytes&)> resultFor;
  std::map<uint8_t, uint8_t> resultForOp;  // a different result for these op codes
  std::map<uint8_t, Bytes> replyParams;    // and bytes after the result
  std::vector<uint8_t> silentFor;          // op codes it never answers
  std::set<std::string> chars{bleUuid("2ad2"), bleUuid("2ad9"), bleUuid("2ada"), bleUuid("2acc"), bleUuid("2ad6")};
  std::map<std::string, std::function<void(const Bytes&)>> subs;
  std::vector<Bytes> writes;  // to the control point
  std::function<void(const BleDevice&)> found;
  std::function<void()> lost;
  int connects = 0;
  BleDevice dev{"E0:11:22:33:44:55", "Zwift Hub", -60, {bleUuid("1826"), bleUuid("180a")}};
  bool wahoo = false, meter = false;  // the trainer speaks Wahoo's protocol; a power meter is about
  std::string connectedTo;
  BleDevice meterDev{"C0:FF:EE:00:00:01", "Power pedals", -50, {bleUuid("1818")}};

  void useWahoo() {
    wahoo = true;
    chars = {bleUuid("2a63"), bleUuid(wahoo::kControl), bleUuid("2a5d")};
    dev = {"F1:22:33:44:55:66", "KICKR 1A2B", -58, {bleUuid("1818")}};
  }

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
      if (meter)
        post([this] {
          if (found) found(meterDev);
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
      isConnected = a == dev.address || (meter && a == meterDev.address);
      connectedTo = isConnected ? a : "";
      done(isConnected, isConnected ? "" : "not found");
    });
  }
  void disconnect() override { isConnected = false, connectedTo.clear(); }
  void onDisconnect(std::function<void()> fn) override { lost = fn; }
  bool has(const std::string& u) const override {
    if (connectedTo == meterDev.address) return bleUuid(u) == bleUuid("2a63");  // power, but no control
    return chars.count(bleUuid(u)) > 0;
  }
  void read(const std::string& u, std::function<void(bool, const Bytes&)> done) override {
    Bytes b;
    if (bleUuid(u) == bleUuid("2acc")) b = {0x86, 0x40, 0x00, 0x00, 0x0c, 0x20, 0x00, 0x00};  // cadence, power; resistance, ERG, sim
    if (bleUuid(u) == bleUuid("2ad6")) b = {0x00, 0x00, 0xe8, 0x03, 0x0a, 0x00};              // 0 to 100 in steps of 1
    post([done, b] { done(true, b); });
  }
  void write(const std::string& u, const Bytes& v, Done done) override {
    bool ctl = bleUuid(u) == bleUuid("2ad9") || bleUuid(u) == bleUuid(wahoo::kControl);
    if (ctl) writes.push_back(v);
    post([done] { done(true, ""); });
    bool silent = std::find(silentFor.begin(), silentFor.end(), v[0]) != silentFor.end();
    if (autoReply && !silent && bleUuid(u) == bleUuid("2ad9"))
      post([this, v] { indicate(v[0], resultFor ? resultFor(v) : resultForOp.count(v[0]) ? resultForOp[v[0]] : replyResult); });
    if (autoReply && bleUuid(u) == bleUuid(wahoo::kControl)) post([this, v] { wahooAnswer(v[0]); });
  }
  bool controlNotifies = true;  // false: a Wahoo whose control characteristic can't be subscribed to
  void subscribe(const std::string& u, std::function<void(const Bytes&)> fn, Done done) override {
    if (!controlNotifies && bleUuid(u) == bleUuid(wahoo::kControl))
      return post([done] { done(false, "org.bluez.Error.NotSupported"); });
    subs[bleUuid(u)] = fn;
    post([done] { done(true, ""); });
  }
  void stop() override {}

  // The trainer's side.
  void indicate(uint8_t op, uint8_t result) {
    Bytes b{0x80, op, result};
    if (result == ftms::Success && replyParams.count(op)) b.insert(b.end(), replyParams[op].begin(), replyParams[op].end());
    if (auto it = subs.find(bleUuid("2ad9")); it != subs.end()) it->second(b);
  }
  void status(const Bytes& b) {
    if (auto it = subs.find(bleUuid("2ada")); it != subs.end()) it->second(b);
  }
  void wahooAnswer(uint8_t op) {
    if (auto it = subs.find(bleUuid(wahoo::kControl)); it != subs.end()) it->second({0x01, op, 0x01});
  }
  // Cycling Power Measurement: power, and crank data if revs >= 0.
  void powerData(int watts, int revs = -1, int time = 0) {
    Bytes b{uint8_t(revs >= 0 ? 0x20 : 0x00), 0x00, uint8_t(watts & 0xff), uint8_t(watts >> 8)};
    if (revs >= 0) b.insert(b.end(), {uint8_t(revs & 0xff), uint8_t(revs >> 8), uint8_t(time & 0xff), uint8_t(time >> 8)});
    if (auto it = subs.find(bleUuid("2a63")); it != subs.end()) it->second(b);
  }
  void bikeData(int watts, float rpm, float kmh = 36) {
    // Flags: More Data clear (speed present), cadence, power.
    uint16_t c = uint16_t(std::lround(rpm * 2)), v = uint16_t(std::lround(kmh * 100));
    Bytes b{0x44, 0x00, uint8_t(v & 0xff), uint8_t(v >> 8), uint8_t(c & 0xff), uint8_t(c >> 8), uint8_t(watts & 0xff), uint8_t(watts >> 8)};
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

struct Rig {
  MockCentral* ble;
  std::unique_ptr<FtmsTrainer> t;
  explicit Rig(FtmsTrainer::Options o = {}) {
    auto m = std::make_unique<MockCentral>();
    ble = m.get();
    t = std::make_unique<FtmsTrainer>(std::move(m), o);
  }
};
