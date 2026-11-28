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
};
TrainerAsk trainerAsk(const ControlInput& in);

// ERG targets stay within what a trainer can sensibly hold.
constexpr int kErgMin = 50, kErgMax = 1000;
