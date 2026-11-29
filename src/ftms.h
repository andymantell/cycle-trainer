// A smart trainer over Bluetooth's Fitness Machine Service (FTMS), as the
// Zwift Hub and most current trainers speak it.
//
// The protocol (Bluetooth SIG, Fitness Machine Service 1.0):
//   0x1826  the service
//   0x2AD2  Indoor Bike Data, notified: power, cadence, speed...
//   0x2AD9  Control Point, written and indicated: take control, set a
//           grade (simulation), a resistance level or a power (ERG)
//   0x2ADA  Machine Status, notified: what the trainer changed
//   0x2ACC  Feature, read: what it can measure and be set to
//   0x2AD6  Supported Resistance Level Range, read
//
// Older Wahoo trainers (the KICKR before its 2021 firmware, the original
// KICKR SNAP and the like) don't have FTMS. They speak Wahoo's own
// extension to the Cycling Power service instead (namespace wahoo below),
// and FtmsTrainer speaks that to them. A KICKR on current firmware has FTMS
// and is ridden over FTMS like the Hub.
// Calibration is the spec's spin-down (Spin Down Control, 0x13): the app
// asks, the trainer answers with the speed range to reach, then says
// through Machine Status (Spin Down Status, 0x14) when to stop pedalling
// and whether it worked. Values from the FTMS spec as pyftms gives them.
//
// FtmsTrainer finds the trainer, connects, takes control and keeps the
// latest grade or resistance sent, one command at a time as the protocol
// asks, reconnecting if the trainer drops out.
#pragma once
#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "ble.h"
#include "trainer.h"

namespace ftms {

constexpr const char* kService = "1826";
constexpr const char* kBikeData = "2ad2";
constexpr const char* kControl = "2ad9";
constexpr const char* kStatus = "2ada";
constexpr const char* kFeature = "2acc";
constexpr const char* kResistanceRange = "2ad6";

// Control point op codes.
enum Op : uint8_t {
  RequestControl = 0x00,
  Reset = 0x01,
  SetResistance = 0x04,
  SetPower = 0x05,
  StartResume = 0x07,
  SetSimulation = 0x11,
  SpinDownControl = 0x13,
  Response = 0x80,
};
// Machine Status op codes this game listens for, and Spin Down Status's values.
enum StatusOp : uint8_t { SpinDownStatus = 0x14, ControlLost = 0xFF };
enum SpinDownCode : uint8_t { SpinDownRequested = 1, SpinDownSuccess = 2, SpinDownError = 3, StopPedalling = 4 };
enum Result : uint8_t { Success = 1, NotSupported = 2, InvalidParameter = 3, Failed = 4, NotPermitted = 5 };

// One Indoor Bike Data notification. Fields the trainer didn't send are empty.
struct BikeData {
  std::optional<float> speedKmh, avgSpeedKmh, cadence, avgCadence;
  std::optional<int> distanceM, resistance, power, avgPower, heartRate, elapsedS;
};
// False if the bytes are too short for the fields their flags claim.
bool parseBikeData(const Bytes& b, BikeData* out);

struct Features {
  uint32_t machine = 0, target = 0;
  bool cadence() const { return machine & (1u << 1); }
  bool power() const { return machine & (1u << 14); }
  bool resistanceTarget() const { return target & (1u << 2); }
  bool powerTarget() const { return target & (1u << 3); }
  bool simulation() const { return target & (1u << 13); }
  bool spinDown() const { return target & (1u << 15); }
};
bool parseFeatures(const Bytes& b, Features* out);

struct ResistanceRange {
  float min = 0, max = 100, step = 1;  // the spec's units of 0.1, already scaled
};
bool parseResistanceRange(const Bytes& b, ResistanceRange* out);

Bytes requestControl();
Bytes startResume();
Bytes reset();
// Simulation: wind m/s, grade %, rolling resistance coefficient, wind
// resistance kg/m (0.5 * air density * CdA).
Bytes simulation(float gradePct, float crr = 0.005f, float cw = 0.18f, float windMs = 0);
// The simulation that makes the trainer push `factor` times as hard as it
// would on this grade, for a virtual gear (see gearFactor in control.h):
// the grade and drag scaled, and the rolling resistance folded into the
// grade, so the gear is felt on the flat even by a trainer that ignores
// the coefficients. The trainer pushes about m g (grade + crr) + cw v^2.
struct Simulation {
  float grade, crr, cw;
};
Simulation gearedSimulation(float gradePct, float factor, float crr, float cw);
// A resistance level in the trainer's own units (see ResistanceRange).
// `wide`: as a sint16 rather than the uint8 the FTMS text gives.
Bytes resistance(float level, bool wide = false);
Bytes targetPower(int watts);
// Spin Down Control: start (or ignore one the trainer asked for).
Bytes spinDown(bool start);

// A control point indication: 0x80, the op code it answers, the result.
struct Reply {
  uint8_t op = 0, result = 0;
  Bytes params;  // what follows, for the few commands that answer with more
};
bool parseReply(const Bytes& b, Reply* out);
// A successful spin-down reply's params: the speed range to reach, km/h.
bool parseSpinDownSpeeds(const Bytes& params, float* low, float* high);

// Where a spin-down the game asked for has got to.
struct SpinDown {
  enum class Phase { Idle, Asking, SpeedUp, Coast, Done, Failed, Unsupported } phase = Phase::Idle;
  float lowKmh = 0, highKmh = 0;  // the trainer's speed range, once it says
  std::string why;                // Failed, Unsupported: what the trainer said
  bool active() const { return phase == Phase::Asking || phase == Phase::SpeedUp || phase == Phase::Coast; }
};
const char* resultName(uint8_t result);

}  // namespace ftms

// Cycling Power Measurement (0x2A63), which the older Wahoo trainers send
// their power in, and crank revolutions when they have a cadence sensor.
struct PowerData {
  int power = 0;
  std::optional<uint16_t> crankRevs, crankTime;  // cumulative; time in 1/1024 s
};
bool parsePowerMeasurement(const Bytes& b, PowerData* out);
// Cadence from two crank readings, rpm; empty if no new revolution between them.
std::optional<float> crankCadence(uint16_t revs0, uint16_t time0, uint16_t revs1, uint16_t time1);

// Wahoo's trainer control, written to one characteristic in the Cycling
// Power service. Not published by Wahoo: these are the encodings open
// trainer apps use (GoldenCheetah, qdomyos-zwift, wattroom's notes).
// Little-endian; each command is unlocked once per connection first.
namespace wahoo {
constexpr const char* kPowerService = "1818";
constexpr const char* kPowerMeasurement = "2a63";
constexpr const char* kControl = "a026e005-0a7d-4ab3-97fa-f1500f9feb8b";
enum Op : uint8_t {
  Unlock = 0x20,
  Resistance = 0x40,
  Erg = 0x42,
  Sim = 0x43,
  Grade = 0x46,
  WindSpeed = 0x47,
};
Bytes unlock();
Bytes erg(int watts);
// Rider and bike kg, rolling resistance coefficient, wind resistance kg/m.
Bytes sim(float massKg, float crr, float cw);
// -100..100 %, as (grade / 100 + 1) * 32768.
Bytes grade(float pct);
// 0 (none) to 1 (most), as (1 - level) * 16383.
Bytes resistance(float level);
// Replies come back on the same characteristic: 0x01, the op code, then
// more that isn't documented.
struct Reply {
  uint8_t op = 0;
  Bytes rest;
};
bool parseReply(const Bytes& b, Reply* out);
}  // namespace wahoo

// Whether a device seen in a scan is an FTMS trainer.
bool looksLikeTrainer(const BleDevice& d);
// Whether it might be an older Wahoo trainer: it offers Cycling Power,
// which power meters do too, so only connecting tells.
bool mightBeWahoo(const BleDevice& d);

class FtmsTrainer : public Trainer {
 public:
  enum class State { Off, NoBluetooth, Scanning, Connecting, Setup, Ready };
  enum class Protocol { None, Ftms, Wahoo };
  struct Options {
    std::string address;      // connect to this one; empty: the first trainer seen
    // The trainer used last time: with two in range, wait for this one
    // rather than take whichever is seen first. If it hasn't shown after
    // preferFor seconds of looking, another is taken after all.
    std::string prefer;
    double preferFor = 15;
    float crr = 0.005f;       // sent with each grade
    float cw = 0.18f;         // kg/m
    float mass = 80;          // rider and bike, kg (Wahoo's simulation wants it)
    double minGap = 1.0;      // s between grade updates
    double replyTimeout = 3;  // s to wait for a control point reply
    double staleAfter = 3;    // s without data before power reads as zero
    double hrStaleAfter = 5;  // s without a heart rate before it reads as none
    bool verbose = false;     // log every reply, not just failures (the --ble-test tool)
  };

  FtmsTrainer(std::unique_ptr<BleCentral> ble, Options o);
  ~FtmsTrainer() override;
  // Starts looking for the trainer in the background.
  void start();

  // Trainer.
  std::string name() const override;
  float watts(const Course&, const Ride&) override { return power(); }
  float cadence() const override;
  int heartRate() const override;
  void setGrade(float pct, float gear = 1) override;
  void setResistance(float level) override;

  // Also callable from any thread.
  void setTargetPower(int watts);
  // Calibration: asks the trainer to run its spin-down. Grades wait
  // until it's over or stopSpinDown is called.
  void startSpinDown();
  void stopSpinDown();
  ftms::SpinDown spinDown() const;
  float power() const;
  float speedKmh() const;  // below zero if the trainer hasn't said
  bool live() const { return state() == State::Ready && fresh(); }
  State state() const { return state_.load(); }
  std::string address() const;
  Protocol protocol() const { return proto_.load(); }
  ftms::Features features() const;
  ftms::ResistanceRange resistanceRange() const;
  // Where the heart rate comes from: "bike data", "heart rate service" or "".
  std::string heartRateSource() const;
  // A short line for logs and the HUD: "Zwift Hub: 182 W 88 rpm".
  std::string status() const;
  // The last few things that happened, for the --ble-test tool.
  std::vector<std::string> takeLog();

 private:
  struct Command {
    enum Kind { Control, Start, Grade, Resistance, Power, SpinDown } kind;
    Bytes bytes;
  };
  // All of these run on the central's thread.
  void scan();
  void found(const BleDevice& d);
  void connected(bool ok, const std::string& err);
  void setup(int step);
  void setupWahoo(int step);
  void onPower(const Bytes& b);
  void wahooReply(const Bytes& b);
  void done();
  void dropped();
  void tick();
  void pump();
  void reply(const Bytes& b);
  void machineStatus(const Bytes& b);
  void setSpinDown(ftms::SpinDown::Phase p, const std::string& why = "");
  void enqueue(Command c);
  void log(const std::string& s);
  bool fresh() const;

  std::unique_ptr<BleCentral> ble_;
  Options opt_;
  std::atomic<State> state_{State::Off};
  std::atomic<Protocol> proto_{Protocol::None};
  std::vector<std::string> notTrainers_;  // power meters already tried
  bool ackByWrite_ = false;               // a Wahoo that never replies: a write is done when written
  std::optional<uint16_t> crankRevs_, crankTime_;
  double crankAt_ = -1e9;
  bool scanning_ = false, inFlight_ = false, haveControl_ = false;
  double sentAt_ = 0, lastGradeAt_ = -1e9, retryAt_ = 0;
  std::deque<Command> queue_;
  std::optional<float> wantGrade_, sentGrade_;
  float wantGear_ = 1, sentGear_ = 1;
  int controlTries_ = 0;

  mutable std::mutex m_;  // guards what other threads read
  std::string name_, address_;
  float power_ = 0, cadence_ = -1, speed_ = -1;
  ftms::SpinDown spin_;
  double dataAt_ = -1e9;
  int hr_ = 0;
  double hrAt_ = -1e9;
  std::string hrSource_;
  ftms::Features features_;
  ftms::ResistanceRange range_;
  // Looking (central's thread): when it began, and a trainer seen while
  // waiting for the preferred one.
  double scanStart_ = 0;
  std::optional<BleDevice> candidate_;
  void connectTo(const BleDevice& d);
  // Resistance levels (central's thread): sent as a sint16 rather than a
  // uint8, the last level asked for, and whether the other size has been
  // tried for this trainer after it refused one.
  bool wideResistance_ = false, triedOtherSize_ = false;
  float lastLevel_ = 0;
  std::vector<std::string> log_;
};
