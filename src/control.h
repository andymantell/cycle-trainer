// What the game asks the trainer to do, frame by frame, in each of the
// ways a ride can use it:
//   Hills       simulation: the trainer makes the road's grade (felt
//               through the difficulty), as the game always has
//   ERG         the trainer holds each part of a structured workout's
//               target power, whatever the gear or cadence; parts without
//               a target (and sprints, which are flat out) ride as hills
//   Resistance  one fixed brake level the rider picks, like a turbo's
//               resistance lever; the road's shape doesn't change it
// Riders under 14 only ever get hills (see Profile::young).
//
// Virtual gears (a profile setting) work on hills only: Up/Down shift, and
// each gear scales the whole push the trainer makes, as a bigger or
// smaller real gear would at the same cadence. The game's speed comes from
// the rider's power, so the gear changes how the pedals feel, not how fast
// a given power rides.
#pragma once
#include "course.h"

enum class TrainerMode { Hills = 0, Erg = 1, Resistance = 2 };
const char* trainerModeName(TrainerMode m);

// One thing to send: a grade, a power or a resistance level.
struct TrainerAsk {
  enum Kind { Grade, Power, Level } kind = Grade;
  float grade = 0;    // %, already scaled by the difficulty
  int watts = 0;      // ERG target
  float level = 0;    // 0..1 of the trainer's range
  float gear = 1;     // grade: the virtual gear's factor (see gearFactor)
  // Whether this is worth sending after `last`: a different kind, or the
  // value has moved enough to matter.
  bool differs(const TrainerAsk& last) const;
};

struct ControlInput {
  TrainerMode mode = TrainerMode::Hills;
  const Course* course = nullptr;  // null: not riding (menus, loading)
  float s = 0;                     // distance along it, m
  float difficulty = 1;            // hills: the share of each uphill felt
  float ftp = 0;                   // ERG: W the targets are a share of
  float resistance = 0.3f;         // resistance: 0..1
  bool paused = false;             // paused, or asking whether to end
  bool young = false;              // under 14: hills only
  bool ergSupported = true;        // the trainer says it can hold a power
  int gear = 0;                    // hills: the virtual gear, 1..kGears; 0 none
};
TrainerAsk trainerAsk(const ControlInput& in);

// ERG targets stay within what a trainer can sensibly hold.
constexpr int kErgMin = 50, kErgMax = 1000;

// Virtual gears: 1 the easiest to kGears the hardest. kNeutralGear rides
// as the bike's own gear would, and every ride starts in it.
constexpr int kGears = 12, kNeutralGear = 6;
// How much harder (above 1) or easier the trainer pushes in a gear: about
// 10% a gear, as a road cassette steps.
float gearFactor(int gear);

// What a gear sends to the trainer: see ftms::gearedSimulation.

// Where the rider's power comes from this frame. The fake trainer stands
// in only until a real one has been ridden: once the game has had a real
// trainer, a dropout (or a trainer that goes quiet when the pedals stop)
// reads as no power, so the rider on screen coasts rather than riding on
// with watts nobody made.
enum class PowerSource { Trainer, Fake, None };
inline PowerSource powerSource(bool live, bool everLive) {
  return live ? PowerSource::Trainer : everLive ? PowerSource::None : PowerSource::Fake;
}
// A ride goes to Strava only if a real trainer made all of its power:
// any time ridden on the fake trainer keeps it on this computer.
inline bool realRide(float fakeSeconds) { return fakeSeconds <= 0; }

// Whether the end of a ride writes anything: the ride and its FIT file,
// the Strava queue, a new FTP. Not a --shot run, whose "ride" is made up
// for the picture: it must not land in the rider's history or on Strava.
inline bool storeRide(bool worthKeeping, bool shot) { return worthKeeping && !shot; }
