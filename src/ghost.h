// The ghost: your fastest ride of a route, ridden again beside you. A
// route is the road a ride's settings make (the same seed, kind of ride,
// bike and scenery: "Route: Same as last" on the ride screen gives it
// again), and its ghost is the time that ride took to reach every 10 m.
// Ghosts are kept per profile in <rides dir>/ghosts/<route>.json; only the
// fastest ride of each route is kept, and only the most recently ridden
// routes (kMaxGhosts).
#pragma once
#include <string>
#include <vector>

#include "ride_log.h"
#include "workout.h"

struct GhostTrace {
  std::string route;
  long when = 0;          // unix seconds the ride started
  int difficulty = 100;   // what it was ridden at, to show
  float step = 10;        // metres between marks
  std::vector<float> times;  // seconds to reach each mark; times[0] is 0

  bool empty() const { return times.size() < 2; }
  float length() const { return empty() ? 0 : step * float(times.size() - 1); }
  float seconds() const { return empty() ? 0 : times.back(); }
  // When the ghost reached `d` metres; -1 past its end.
  float timeAt(float d) const;
  // Where the ghost was `t` seconds in (its end once it has finished).
  float distanceAt(float t) const;
  // Its speed then, m/s (0 once finished).
  float speedAt(float t) const;
};

// The route's key: everything that shapes the road, and nothing that
// doesn't (difficulty, trainer mode). A named route is one road, whatever else is set.
std::string routeKey(const WorkoutSpec& spec, bool classic);

// A ghost from a ride's 1-second samples, up to `maxDistance` if given.
GhostTrace traceFrom(const std::vector<RideSample>& samples, std::string route, long when, int difficulty,
                     float maxDistance = 0);

// Seconds the rider is ahead of the ghost, having reached `distance` at
// `t` seconds (negative: behind). Only while the ghost's ride covers that
// far; `ok` says if it does.
float aheadBy(const GhostTrace& g, float distance, float t, bool* ok = nullptr);

// Whether `now` should replace `old` as the route's ghost: there was no
// ghost, or `now` got at least as far and reached the ghost's end sooner.
bool faster(const GhostTrace& now, const GhostTrace& old);

constexpr int kMaxGhosts = 40;
GhostTrace loadGhost(const std::string& dir, const std::string& route);
bool saveGhost(const std::string& dir, const GhostTrace& g);  // and forgets all but the newest kMaxGhosts
// After riding a route: keeps `now` if it beat `old` (true), else marks the
// old ghost as just ridden so it isn't forgotten.
bool recordGhost(const std::string& dir, const GhostTrace& now, const GhostTrace& old);
