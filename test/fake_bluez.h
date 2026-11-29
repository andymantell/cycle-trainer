// A stand-in BlueZ for tests: owns org.bluez on a private D-Bus and shows
// one adapter, a pair of headphones, and a trainer that appears once
// discovery starts. The trainer has the FTMS service, answers the control
// point, and sends Indoor Bike Data while subscribed; or, as an older
// KICKR, Cycling Power with Wahoo's control characteristic.
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct _GMainContext;
struct _GMainLoop;
struct _GDBusConnection;

class FakeBlueZ {
 public:
  explicit FakeBlueZ(std::string busAddress) : addr_(std::move(busAddress)) {}
  ~FakeBlueZ() { stop(); }
  bool start();
  void stop();
  // The trainer drops its connection, as if switched off.
  void dropTrainer();
  // Control point writes so far.
  std::vector<std::vector<uint8_t>> writes();
  std::atomic<int> connects{0}, discoveries{0}, disconnects{0};
  std::atomic<bool> powered{false};
  bool kickr = false;  // an older KICKR (Wahoo's protocol) instead of a Zwift Hub; set before start()
  int watts = 200;
  float rpm = 90;

  // Internal, public for the C callbacks.
  struct Impl;
  Impl* impl = nullptr;

 private:
  std::string addr_;
  std::thread thread_;
};
