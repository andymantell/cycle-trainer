#include "ble_tool.h"

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <map>
#include <mutex>
#include <thread>

#include "ble.h"
#include "ftms.h"
#include "profile.h"

namespace {

// Prints, and keeps a copy in the config folder to send on.
struct Out {
  FILE* f = nullptr;
  std::string path;
  explicit Out(const char* name) {
    std::string dir = Profiles{}.dir();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    path = dir + "/" + name;
    f = std::fopen(path.c_str(), "w");
  }
  ~Out() {
    if (f) std::fclose(f);
  }
  void operator()(const char* fmt, ...) {
    char buf[512];
    va_list a;
    va_start(a, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, a);
    va_end(a);
    std::fputs(buf, stdout);
    std::fflush(stdout);
    if (f) std::fputs(buf, f), std::fflush(f);
  }
};

void sleepS(double s) { std::this_thread::sleep_for(std::chrono::duration<double>(s)); }

}  // namespace

int bleScan(int secs) {
  Out say("ble-scan.txt");
  auto ble = makeBlueZ();
  std::string err;
  if (!ble->start(&err)) {
    say("Bluetooth isn't working: %s\n", err.c_str());
    say("Check: is there an adapter (bluetoothctl list), and is the service on (systemctl status bluetooth)?\n");
    return 1;
  }
  std::mutex m;
  std::map<std::string, BleDevice> seen;
  say("Scanning for %d s. Pedal so the trainer wakes up.\n", secs);
  ble->post([&] {
    ble->scan(true, [&](const BleDevice& d) {
      std::lock_guard<std::mutex> l(m);
      bool fresh = !seen.count(d.address);
      seen[d.address] = d;
      if (fresh)
        say("  %s  %-24s %4d dBm%s\n", d.address.c_str(), d.name.empty() ? "(no name)" : d.name.c_str(), d.rssi,
            looksLikeTrainer(d) ? "  <- FTMS trainer"
            : mightBeWahoo(d)   ? "  <- cycling power: an older Wahoo KICKR/SNAP, or a power meter"
                                : "");
    });
  });
  sleepS(secs);
  ble->post([&] { ble->scan(false, nullptr); });
  sleepS(0.3);
  ble->stop();
  int trainers = 0, power = 0;
  for (auto& [a, d] : seen) trainers += looksLikeTrainer(d), power += !looksLikeTrainer(d) && mightBeWahoo(d);
  say("Saw %zu devices: %d FTMS trainers, %d more with cycling power.\n", seen.size(), trainers, power);
  if (power > 0) say("(--ble-test tells an older KICKR from a power meter by connecting.)\n");
  if (trainers + power == 0)
    say("No trainer seen. Is it powered (light on), and not connected to Zwift or another app on another device?\n");
  else
    say("Next: trainer --ble-test\n");
  say("(Saved to %s)\n", say.path.c_str());
  return trainers + power > 0 ? 0 : 2;
}

int bleTest(const std::string& address) {
  Out say("ble-test.txt");
  FtmsTrainer::Options o;
  o.address = address;
  o.verbose = true;
  FtmsTrainer t(makeBlueZ(), o);
  auto flush = [&] {
    for (auto& s : t.takeLog()) say("  [ble] %s\n", s.c_str());
  };
  say("Looking for %s. Pedal so it wakes up.\n", address.empty() ? "a trainer" : address.c_str());
  t.start();
  double waited = 0;
  while (t.state() != FtmsTrainer::State::Ready && t.state() != FtmsTrainer::State::NoBluetooth && waited < 45)
    flush(), sleepS(0.5), waited += 0.5;
  flush();
  if (t.state() != FtmsTrainer::State::Ready) {
    say("FAIL: didn't get a trainer ready (%s).\n", t.status().c_str());
    say("Try: trainer --ble-scan, and check the trainer isn't connected to Zwift or another app on a phone or tablet.\n");
    say("(Saved to %s)\n", say.path.c_str());
    return 1;
  }

  struct Step {
    const char* what;
    float grade;  // < -90: resistance instead
    float resist;
    int secs;
  };
  const Step steps[] = {
      {"Flat road (0%). Pedal steadily.", 0, 0, 15},
      {"Grade 5%. It should get harder.", 5, 0, 15},
      {"Grade 10%. Harder again.", 10, 0, 15},
      {"Downhill -3%. Easier than flat.", -3, 0, 10},
      {"Resistance 20% (no simulation).", -99, 0.2f, 10},
      {"Resistance 60%. Much harder.", -99, 0.6f, 10},
      {"Back to flat (0%).", 0, 0, 5},
  };
  int samples = 0, withPower = 0, withCadence = 0;
  float maxPower = 0, maxCad = 0;
  for (const Step& s : steps) {
    say("\n%s\n", s.what);
    if (s.grade < -90) t.setResistance(s.resist);
    else t.setGrade(s.grade);
    for (int i = 0; i < s.secs; i++) {
      sleepS(1);
      flush();
      float p = t.power(), c = t.cadence();
      samples++;
      withPower += p > 0;
      withCadence += c > 0;
      maxPower = std::max(maxPower, p);
      maxCad = std::max(maxCad, c);
      say("  %3d W  %3.0f rpm%s\n", int(p), std::max(0.0f, c), t.live() ? "" : "   (no data from the trainer)");
    }
  }
  flush();
  say("\nSummary: %s at %s, %s\n", t.name().c_str(), t.address().c_str(),
      t.protocol() == FtmsTrainer::Protocol::Wahoo ? "over Wahoo's own protocol (an older KICKR or SNAP)" : "over FTMS");
  say("  power in %d of %d seconds (max %.0f W)\n", withPower, samples, maxPower);
  say("  cadence in %d of %d seconds (max %.0f rpm)\n", withCadence, samples, maxCad);
  say("  Did it get harder at 5%% and 10%%, and at 60%% resistance? That's the control working.\n");
  say("(Saved to %s)\n", say.path.c_str());
  return withPower > 0 ? 0 : 3;
}
