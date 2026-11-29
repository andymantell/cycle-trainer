// Calibration (spin-down): the guided coast step by step, the trainer's
// own spin-down followed through, and the ways either stops short. The
// last part drives a stand-in Hub end to end.
#include <cmath>
#include <cstdio>

#include "calibrate.h"
#include "mock_central.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

using Step = Calibration::Step;
using P = ftms::SpinDown::Phase;

// Feeds the same input for `secs`, ten times a second.
static void hold(Calibration& c, Calibration::Input& in, double secs) {
  for (double end = in.t + secs; in.t < end - 1e-9; in.t += 0.1) c.update(in);
}

static void guided() {
  Calibration c;
  Calibration::Input in;
  in.t = 10;
  CHECK(!c.update(in));
  CHECK(c.step() == Step::Waiting);
  in.live = true, in.speedKmh = 20, in.watts = 120;
  CHECK(c.update(in));  // asks the trainer once
  CHECK(c.step() == Step::Asking);
  CHECK(!c.update(in));
  in.spin.phase = P::Asking;
  hold(c, in, 1);
  in.spin.phase = P::Unsupported;
  c.update(in);
  CHECK(c.guided());
  CHECK(c.step() == Step::Ride);
  // A minute's riding first (time stopped pedalling doesn't count).
  hold(c, in, 30);
  CHECK(c.step() == Step::Ride && c.progress() > 0.4f && c.progress() < 0.6f);
  in.watts = 0;
  hold(c, in, 40);
  CHECK(c.step() == Step::Ride);
  in.watts = 120;
  hold(c, in, 31);
  CHECK(c.step() == Step::SpeedUp);
  // Not fast enough; then fast enough, but it has to be held.
  hold(c, in, 5);
  CHECK(c.step() == Step::SpeedUp && c.progress() == 0);
  in.speedKmh = 34, in.watts = 260;
  hold(c, in, 1.5);
  CHECK(c.step() == Step::SpeedUp && c.progress() > 0.3f);
  in.speedKmh = 30;  // dipped: start the hold again
  hold(c, in, 0.5);
  in.speedKmh = 34;
  hold(c, in, 2);
  CHECK(c.step() == Step::SpeedUp);
  hold(c, in, 1.5);
  CHECK(c.step() == Step::Coast);
  // Pedalling during the coast sends the rider back to speed up.
  in.watts = 0, in.speedKmh = 28;
  hold(c, in, 3);
  in.watts = 150;
  hold(c, in, 0.2);
  CHECK(c.step() == Step::SpeedUp && c.detail().find("pedalling") != std::string::npos);
  in.speedKmh = 35;
  hold(c, in, 3.5);
  CHECK(c.step() == Step::Coast);
  in.watts = 0;
  for (float v = 35; v > 0; v -= 1) {
    in.speedKmh = v;
    hold(c, in, 0.5);
  }
  CHECK(c.step() == Step::Done);
  CHECK(c.detail().find("Zwift Hub") != std::string::npos);
  // Over: nothing more happens.
  in.live = false;
  CHECK(!c.update(in));
  CHECK(c.step() == Step::Done);
}

static void guidedStopsShort() {
  {  // No answer from the trainer at all: guided, after a while.
    Calibration c;
    Calibration::Input in;
    in.live = true, in.speedKmh = 0;
    c.update(in);
    hold(c, in, Calibration::kAskTimeout + 1);
    CHECK(c.guided());
  }
  {  // No speed from the trainer: nothing to time.
    Calibration c;
    Calibration::Input in;
    in.live = true, in.watts = 150, in.speedKmh = -1;
    c.update(in);
    in.spin.phase = P::Unsupported;
    hold(c, in, 62);
    CHECK(c.step() == Step::Failed && c.detail().find("speed") != std::string::npos);
  }
  {  // The trainer drops out.
    Calibration c;
    Calibration::Input in;
    in.live = true;
    c.update(in);
    in.live = false;
    c.update(in);
    CHECK(c.step() == Step::Failed && c.detail().find("disconnected") != std::string::npos);
  }
}

static void trainersOwn() {
  Calibration c;
  Calibration::Input in;
  in.live = true, in.speedKmh = 25, in.watts = 150;
  CHECK(c.update(in));
  in.spin.phase = P::SpeedUp, in.spin.lowKmh = 30, in.spin.highKmh = 35.5f;
  c.update(in);
  CHECK(!c.guided() && c.step() == Step::SpeedUp && c.targetKmh() == 30);
  in.speedKmh = 15;
  c.update(in);
  CHECK(c.progress() > 0.49f && c.progress() < 0.51f);
  in.spin.phase = P::Coast;
  c.update(in);
  CHECK(c.step() == Step::Coast);
  in.spin.phase = P::Done;
  c.update(in);
  CHECK(c.step() == Step::Done && c.detail().find("trainer") != std::string::npos);

  Calibration f;
  in.spin = {};
  f.update(in);
  in.spin.phase = P::SpeedUp;
  f.update(in);
  in.spin.phase = P::Failed, in.spin.why = "the trainer said the spin-down failed";
  f.update(in);
  CHECK(f.step() == Step::Failed && f.detail().find("failed") != std::string::npos);

  Calibration slow;  // never finishes
  in.spin = {};
  slow.update(in);
  in.spin.phase = P::SpeedUp;
  hold(slow, in, Calibration::kSpinTimeout + 1);
  CHECK(slow.step() == Step::Failed);
}

// End to end against the stand-in Hub, which runs its own spin-down.
static void withTheHub() {
  Rig r;
  r.ble->replyParams[0x13] = {0xb8, 0x0b, 0xde, 0x0d};  // 30 to 35.5 km/h
  r.t->start();
  r.ble->advance(0.5);
  Calibration c;
  auto frame = [&](int watts, float kmh) {
    r.ble->bikeData(watts, 85, kmh);
    Calibration::Input in;
    in.t = r.ble->now();
    in.live = r.t->live(), in.speedKmh = r.t->speedKmh(), in.watts = r.t->power(), in.spin = r.t->spinDown();
    if (c.update(in)) r.t->startSpinDown();
    r.ble->advance(0.1);
  };
  frame(150, 25);
  frame(150, 25);
  frame(150, 25);
  CHECK(r.ble->count(0x13) == 1);
  CHECK(c.step() == Step::SpeedUp && c.targetKmh() == 30);
  frame(300, 33);
  r.ble->status({0x14, 0x04});
  frame(0, 33);
  CHECK(c.step() == Step::Coast);
  r.ble->status({0x14, 0x02});
  frame(0, 0);
  CHECK(c.step() == Step::Done);
}

int main() {
  guided();
  guidedStopsShort();
  trainersOwn();
  withTheHub();
  if (failures) return std::printf("%d failures\n", failures), 1;
  std::printf("calibrate: all good\n");
  return 0;
}
