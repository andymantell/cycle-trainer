// The trainer modes: what hills, ERG and resistance ask of the trainer
// through a workout, and FtmsTrainer carrying it out against the stand-in
// Zwift Hub. No Bluetooth needed.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <vector>

#include "control.h"
#include "course.h"
#include "ftms.h"
#include "mock_central.h"
#include "profile.h"
#include "ride.h"
#include "workout.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)
#define NEAR(a, b) CHECK(std::fabs((a) - (b)) < 0.01)

// The first stage of a workout as a course.
static Course firstStage(const WorkoutSpec& w, float metres = 4000) {
  WorkoutStream ws(w);
  return makeCourse("test", ws.nextStage(metres), 1000, 1);
}
// The distance into the middle of the first segment matching `pred`.
template <class F>
static float middleOf(const Course& c, F pred) {
  float at = 0;
  for (auto& s : c.segments) {
    if (pred(s)) return at + s.length / 2;
    at += s.length;
  }
  return -1;
}

static void hills() {
  WorkoutSpec w = defaultSpec(Mode::SweetSpot);
  Course c = firstStage(w);
  ControlInput in;
  in.course = &c;
  in.ftp = 200;
  in.difficulty = 0.5f;
  in.s = middleOf(c, [](const Segment& s) { return s.effort; });
  CHECK(in.s > 0);
  TrainerAsk a = trainerAsk(in);
  CHECK(a.kind == TrainerAsk::Grade);
  NEAR(a.grade, feltGrade(c.gradeAt(in.s), 0.5f));
  // Paused, or in the menus: a flat road.
  in.paused = true;
  a = trainerAsk(in);
  CHECK(a.kind == TrainerAsk::Grade && a.grade == 0);
  in.paused = false;
  in.course = nullptr;
  a = trainerAsk(in);
  CHECK(a.kind == TrainerAsk::Grade && a.grade == 0);
}

static void erg() {
  WorkoutSpec w = defaultSpec(Mode::SweetSpot);  // 3 x 10 min at 90%
  Course c = firstStage(w);
  ControlInput in;
  in.mode = TrainerMode::Erg;
  in.course = &c;
  in.ftp = 231;
  // An effort: 90% of 231 W to the nearest 5 W.
  in.s = middleOf(c, [](const Segment& s) { return s.effort; });
  TrainerAsk a = trainerAsk(in);
  CHECK(a.kind == TrainerAsk::Power && a.watts == 210);
  // The warm-up has targets too (60% then 70%).
  in.s = 10;
  a = trainerAsk(in);
  CHECK(a.kind == TrainerAsk::Power && a.watts == 140);
  // A rider under 14 never gets ERG, whatever the setting says.
  in.young = true;
  CHECK(trainerAsk(in).kind == TrainerAsk::Grade);
  in.young = false;
  // A trainer that can't hold a power rides the hills.
  in.ergSupported = false;
  CHECK(trainerAsk(in).kind == TrainerAsk::Grade);
  in.ergSupported = true;
  // Paused: the pedals turn freely, not against a target.
  in.paused = true;
  a = trainerAsk(in);
  CHECK(a.kind == TrainerAsk::Grade && a.grade == 0);
  in.paused = false;
  // Targets stay within what a trainer can hold.
  in.ftp = 20;
  CHECK(trainerAsk(in).watts == kErgMin);

  // Sprints are flat out, which ERG can't hold: those ride as hills.
  WorkoutSpec sp = defaultSpec(Mode::Sprints);
  sp.warmMin = 0;
  Course cs = firstStage(sp);
  ControlInput si;
  si.mode = TrainerMode::Erg;
  si.course = &cs;
  si.ftp = 200;
  si.s = middleOf(cs, [](const Segment& s) { return s.target < 0; });
  CHECK(si.s >= 0);
  CHECK(trainerAsk(si).kind == TrainerAsk::Grade);
  si.s = middleOf(cs, [](const Segment& s) { return s.label == "Easy"; });
  a = trainerAsk(si);
  CHECK(a.kind == TrainerAsk::Power && a.watts == 110);  // 55%

  // A ride with no targets (a free climb) rides as hills even in ERG.
  WorkoutSpec cl = defaultSpec(Mode::Climb);
  Course cc = firstStage(cl);
  ControlInput ci;
  ci.mode = TrainerMode::Erg;
  ci.course = &cc;
  ci.ftp = 200;
  ci.s = 500;
  CHECK(trainerAsk(ci).kind == TrainerAsk::Grade);
  CHECK(!hasTargets(Mode::Climb) && !hasTargets(Mode::Rolling) && !hasTargets(Mode::Random));
  CHECK(hasTargets(Mode::Intervals) && hasTargets(Mode::Pyramid) && hasTargets(Mode::ThirtyThirty));
}

// Every part of the plain intervals now has a target, warm-up to cool-down,
// so ERG holds the whole session.
static void intervalsHaveTargets() {
  WorkoutSpec w = defaultSpec(Mode::Intervals);
  WorkoutStream ws(w);
  int parts = 0;
  for (int i = 0; i < 50 && !ws.planDone(); i++)
    for (auto& s : ws.nextStage()) {
      if (ws.planDone() && s.label.empty()) continue;  // free ride after the plan
      if (s.label.empty()) continue;
      parts++;
      CHECK(s.target > 0);
      if (s.effort) CHECK(s.target == w.effortPct);
    }
  CHECK(parts > 0);
}

static void resistance() {
  WorkoutSpec w = defaultSpec(Mode::Climb);
  Course c = firstStage(w);
  ControlInput in;
  in.mode = TrainerMode::Resistance;
  in.course = &c;
  in.resistance = 0.35f;
  for (float s : {10.0f, 900.0f, 2000.0f}) {
    in.s = s;
    TrainerAsk a = trainerAsk(in);
    CHECK(a.kind == TrainerAsk::Level);
    NEAR(a.level, 0.35f);
  }
  in.resistance = 1.7f;
  NEAR(trainerAsk(in).level, 1.0f);
  in.young = true;
  CHECK(trainerAsk(in).kind == TrainerAsk::Grade);
}

static void differs() {
  TrainerAsk g, p, l;
  g.grade = 3;
  p.kind = TrainerAsk::Power, p.watts = 200;
  l.kind = TrainerAsk::Level, l.level = 0.3f;
  CHECK(g.differs(p) && p.differs(l) && l.differs(g));
  TrainerAsk g2 = g;
  g2.grade = 3.02f;
  CHECK(!g2.differs(g));
  g2.grade = 3.1f;
  CHECK(g2.differs(g));
  TrainerAsk p2 = p;
  CHECK(!p2.differs(p));
  p2.watts = 205;
  CHECK(p2.differs(p));
}

// The mode and resistance are kept with each ride card in profiles.json.
static void savedWithTheProfile() {
  std::string dir = std::string(TEST_TMP) + "/control_test_cfg";
  std::filesystem::remove_all(dir);
  setenv("XDG_CONFIG_HOME", dir.c_str(), 1);
  Profiles ps;
  ps.load();
  if (ps.list.empty()) ps.list.push_back(Profile{});
  ps.list[0].rides[5].control = 1;
  ps.list[0].rides[0].control = 2;
  ps.list[0].rides[0].resistance = 45;
  CHECK(!ps.list[0].gears);  // virtual gears start off
  ps.list[0].gears = true;
  ps.save();
  Profiles back;
  back.load();
  CHECK(!back.list.empty());
  if (back.list.empty()) return;
  CHECK(back.list[0].rides[5].control == 1);
  CHECK(back.list[0].rides[0].control == 2 && back.list[0].rides[0].resistance == 45);
  CHECK(back.list[0].rides[1].control == 0 && back.list[0].rides[1].resistance == 30);
  CHECK(back.list[0].gears);
}

// Virtual gears: about 10% a gear either side of the bike's own, on hills
// only; a shift is a change worth sending even on the same grade.
static void gears() {
  NEAR(gearFactor(kNeutralGear), 1.0f);
  NEAR(gearFactor(kNeutralGear + 1), 1.1f);
  NEAR(gearFactor(kNeutralGear - 1), 1 / 1.1f);
  CHECK(gearFactor(1) < gearFactor(2) && gearFactor(kGears - 1) < gearFactor(kGears));
  NEAR(gearFactor(0), gearFactor(1));  // out of range: the end gears
  NEAR(gearFactor(99), gearFactor(kGears));
  CHECK(gearFactor(1) > 0.5f && gearFactor(kGears) < 2.0f);

  WorkoutSpec w = defaultSpec(Mode::SweetSpot);
  Course c = firstStage(w);
  ControlInput in;
  in.course = &c;
  in.ftp = 200;
  in.s = middleOf(c, [](const Segment& s) { return s.effort; });
  // Gears off: the bike's own.
  NEAR(trainerAsk(in).gear, 1.0f);
  in.gear = 9;
  TrainerAsk hard = trainerAsk(in);
  CHECK(hard.kind == TrainerAsk::Grade);
  NEAR(hard.gear, gearFactor(9));
  NEAR(hard.grade, feltGrade(c.gradeAt(in.s), 1));  // the grade itself is untouched
  in.gear = 8;
  CHECK(trainerAsk(in).differs(hard));
  // Paused: a flat road and the bike's own gear, so the pedals turn freely.
  in.paused = true;
  NEAR(trainerAsk(in).gear, 1.0f);
  in.paused = false;
  // ERG holds the power whatever the gear; resistance is a fixed lever.
  in.mode = TrainerMode::Erg;
  CHECK(trainerAsk(in).kind == TrainerAsk::Power);
  in.s = middleOf(c, [](const Segment& s) { return !s.effort && s.target <= 0; });
  if (in.s > 0) NEAR(trainerAsk(in).gear, 1.0f);  // ERG's parts without a target
  in.mode = TrainerMode::Resistance;
  CHECK(trainerAsk(in).kind == TrainerAsk::Level);
  // Young riders ride hills, gears and all.
  in.mode = TrainerMode::Erg;
  in.young = true;
  in.gear = 4;
  NEAR(trainerAsk(in).gear, gearFactor(4));
}

// Following the asks through a sweet spot session on the stand-in Hub, as
// the game's loop does: only changes are sent, and they arrive as the
// right control point commands.
static void drivesTheHub() {
  Rig r;
  r.t->start();
  r.ble->advance(0.5);
  CHECK(r.t->state() == FtmsTrainer::State::Ready);
  CHECK(r.t->features().powerTarget() && r.t->features().resistanceTarget());
  r.ble->writes.clear();

  WorkoutSpec w = defaultSpec(Mode::SweetSpot);
  w.warmMin = 2;
  Course c = firstStage(w, 9000);  // past the first recovery
  ControlInput in;
  in.mode = TrainerMode::Erg;
  in.course = &c;
  in.ftp = 250;
  TrainerAsk sent;
  bool have = false;
  auto send = [&](const TrainerAsk& a) {
    if (have && !a.differs(sent)) return;
    if (a.kind == TrainerAsk::Power) r.t->setTargetPower(a.watts);
    else if (a.kind == TrainerAsk::Level) r.t->setResistance(a.level);
    else r.t->setGrade(a.grade);
    sent = a, have = true;
  };
  // Ride the first stage at 5 m/s, 10 updates a second.
  for (in.s = 0; in.s < c.length; in.s += 0.5f) {
    send(trainerAsk(in));
    r.ble->advance(0.1);
  }
  r.ble->advance(1);
  // Warm-up at 60% and 70% (150, 175 W), the effort at 90% (225 W), and the
  // recovery at 40% and 55% (100, 140 W), each sent once, in order.
  std::vector<Bytes> want{ftms::targetPower(150), ftms::targetPower(175), ftms::targetPower(225),
                          ftms::targetPower(100), ftms::targetPower(140)};
  std::vector<Bytes> got;
  for (auto& b : r.ble->writes) got.push_back(b);
  CHECK(got.size() >= want.size());
  for (size_t i = 0; i < want.size() && i < got.size(); i++) CHECK(got[i] == want[i]);
  CHECK(r.ble->count(ftms::SetSimulation) == 0);

  // Paused mid-effort: back to a flat simulated road; then on again.
  r.ble->writes.clear();
  in.s = middleOf(c, [](const Segment& s) { return s.effort; });
  in.paused = true;
  send(trainerAsk(in));
  r.ble->advance(1.5);
  CHECK(r.ble->writes.size() == 1 && r.ble->writes[0] == ftms::simulation(0));
  in.paused = false;
  send(trainerAsk(in));
  r.ble->advance(0.2);
  CHECK(r.ble->writes.back() == ftms::targetPower(225));

  // Resistance mode: one level, in the Hub's range (0 to 100 here).
  r.ble->writes.clear();
  in.mode = TrainerMode::Resistance;
  in.resistance = 0.4f;
  for (int i = 0; i < 30; i++, in.s += 20) send(trainerAsk(in)), r.ble->advance(0.1);
  CHECK(r.ble->writes.size() == 1 && r.ble->writes[0] == ftms::resistance(40, true));

  // The Hub drops out and comes back: the game asks again (it resets what
  // it last sent when the trainer goes live), and the same level goes out.
  r.ble->drop();
  r.ble->advance(3);
  CHECK(r.t->state() == FtmsTrainer::State::Ready);
  r.ble->writes.clear();
  have = false;
  send(trainerAsk(in));
  r.ble->advance(0.2);
  CHECK(r.ble->count(ftms::SetResistance) == 1 && r.ble->writes.back() == ftms::resistance(40, true));
}

// The fake trainer rides a workout's targets, so ERG rides look right
// without a Hub too.
static void fakeTrainerRidesTargets() {
  WorkoutSpec w = defaultSpec(Mode::SweetSpot);
  Course c = firstStage(w);
  FakeTrainer f;
  f.ftp = 200;
  Ride r;
  r.s = middleOf(c, [](const Segment& s) { return s.effort; });
  float p = f.watts(c, r);
  CHECK(std::fabs(p - 180) <= 8.5f);
}

// The fake trainer only until a real one has been ridden, and its rides
// stay off Strava.
static void fakeOnlyUntilReal() {
  CHECK(powerSource(false, false) == PowerSource::Fake);    // no trainer yet: the fake one
  CHECK(powerSource(true, true) == PowerSource::Trainer);
  CHECK(powerSource(false, true) == PowerSource::None);     // dropped out: no power, not made-up power
  CHECK(powerSource(true, false) == PowerSource::Trainer);
  CHECK(realRide(0));
  CHECK(!realRide(0.02f));  // one frame of fake power is enough
  CHECK(!realRide(1800));
  // A --shot run's made-up ride is never written, however long it is.
  CHECK(storeRide(true, false));
  CHECK(!storeRide(true, true) && !storeRide(false, false) && !storeRide(false, true));
}

int main() {
  fakeOnlyUntilReal();
  hills();
  erg();
  intervalsHaveTargets();
  resistance();
  differs();
  savedWithTheProfile();
  gears();
  drivesTheHub();
  fakeTrainerRidesTargets();
  if (failures) std::printf("%d failures\n", failures);
  else std::printf("control: all passed\n");
  return failures ? 1 : 0;
}
