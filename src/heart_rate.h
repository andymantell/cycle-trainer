// Heart rate, from a Bluetooth chest strap (or armband) over the standard
// Heart Rate Service, or relayed by the trainer.
//
// The protocol (Bluetooth SIG, Heart Rate Service 1.0):
//   0x180D  the service
//   0x2A37  Heart Rate Measurement, notified: flags, then the rate as a
//           uint8 or uint16, then (optionally) energy and RR intervals
//
// A Zwift Hub can be paired with a strap in the Zwift Companion app and
// passes the rate on. How it passes it on isn't written down anywhere we
// could find, so FtmsTrainer takes it from either place it could be: the
// heart rate field of Indoor Bike Data, or a Heart Rate Measurement of its
// own. HeartRateMonitor is for a strap the computer connects to itself.
#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "ble.h"

namespace hrs {

constexpr const char* kService = "180d";
constexpr const char* kMeasurement = "2a37";

struct Measurement {
  int bpm = 0;
  // Whether the strap says it's touching skin: empty if it doesn't say.
  std::optional<bool> contact;
  std::vector<float> rr;  // beat-to-beat intervals, s
};
// False if the bytes are too short for the fields their flags claim.
bool parse(const Bytes& b, Measurement* out);
// The rate worth showing from a measurement: 0 when there's none, or the
// strap says it isn't on, or the number can't be a person's.
int usable(const Measurement& m);

}  // namespace hrs

// Whether a device seen in a scan looks like a heart rate strap (and not a
// trainer that also offers heart rate: FtmsTrainer reads that one).
bool looksLikeHeartRate(const BleDevice& d);

// The heart rate to use: a strap's own connection first, then whatever the
// trainer relays. 0: none.
inline int pickHeartRate(int strap, int trainer) { return strap > 0 ? strap : trainer > 0 ? trainer : 0; }

class HeartRateMonitor {
 public:
  enum class State { Off, NoBluetooth, Scanning, Connecting, Ready };
  struct Options {
    std::string address;     // connect to this one; empty: the first strap seen
    double staleAfter = 5;   // s without a reading before the rate reads as none
  };

  HeartRateMonitor(std::unique_ptr<BleCentral> ble, Options o);
  ~HeartRateMonitor();
  // Starts looking for a strap in the background.
  void start();

  // Callable from any thread.
  int bpm() const;  // 0: none
  bool live() const { return state() == State::Ready && bpm() > 0; }
  State state() const { return state_.load(); }
  std::string name() const;
  std::string address() const;
  std::string status() const;  // "Polar H10: 132 bpm"
  std::vector<std::string> takeLog();

 private:
  void scan();
  void found(const BleDevice& d);
  void connected(bool ok, const std::string& err);
  void dropped();
  void tick();
  void log(const std::string& s);

  std::unique_ptr<BleCentral> ble_;
  Options opt_;
  std::atomic<State> state_{State::Off};
  bool scanning_ = false;
  double retryAt_ = 0;

  mutable std::mutex m_;
  std::string name_, address_;
  int bpm_ = 0;
  double at_ = -1e9;
  std::vector<std::string> log_;
};
