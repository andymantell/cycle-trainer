// Things to ride up and over on a mountain bike trail: a web of roots, a
// pile of logs, a slab of rock to roll over, a timber ramp, a pair of dirt
// rollers. Each one is a short, sharp effort: the trail rides steeper for a
// few seconds as the rider reaches it (so in hills mode the trainer pushes
// back, and the rider on screen slows unless they push too), then a little
// easier as they roll off the far side. The rider and the cameras are
// lifted over it along the line its model is built to.
//
// Obstacles go only where the ride has no target power to hold (free
// riding: climbs, rolling hills, random rides), on straight trail away from
// switchbacks, bridges, villages, gantries and the summit. Riders under 14
// get the gentle level at most: the same things to ride over, half the push.
//
// Plain maths: no GL, safe on a worker thread.
#pragma once
#include <vector>

#include "course.h"
#include "landform.h"
#include "road.h"

constexpr int kObstacleKinds = 5;
enum ObstacleLevel { kObstaclesOff = 0, kObstaclesGentle = 1, kObstaclesFull = 2 };

const char* obstacleName(ObstacleKind k);   // "Log pile"
// The model laid on the trail (along X from its start), or "" for the
// rollers, which are heaped up out of the trail's own dirt in scenery.cpp.
const char* obstacleModel(ObstacleKind k);
float obstacleLength(ObstacleKind k);       // whole metres
float obstacleHeight(ObstacleKind k);       // the top of its riding line, m
// The extra grade at the full level, percent.
float obstacleBump(ObstacleKind k);
// How high the riding line is `x` metres into an obstacle: straight lines
// between heights a metre apart (the road is laid out a metre at a time),
// which is the shape its model is built to. 0 outside it.
float obstacleLift(ObstacleKind k, float x);
// How often each kind turns up in a biome, relative to the others.
float obstacleWeight(BiomeId biome, ObstacleKind k);

// The effort an obstacle asks for: how far before it the trail starts to
// steepen, and how far past its end the easier roll-off runs.
constexpr float kObstacleLead = 8, kObstacleRunOut = 13;
// The roll-off's grade, as a share of the bump (and the other way).
constexpr float kObstacleRollOff = 0.35f;
// The grade one obstacle adds at course distance s, percent.
float obstacleGrade(const Obstacle& o, float s);

// Where a stage's obstacles go, from its seed: one every few hundred
// metres where the trail allows. Empty for a road bike or level 0. Uses the
// course's grades as they are before any obstacle is added.
std::vector<Obstacle> planObstacles(const Course& c, const Road& road, const Landform& form);

// Adds the obstacles' efforts to the course's grade (not its height: the
// climbing is the same), and keeps them in c.obstacles.
void addObstacles(Course& c, std::vector<Obstacle> obstacles);
// Lifts the road's centre line over the course's obstacles. Call once the
// land and scenery have been built on the road as it was.
void liftRoad(Road& road, const Course& c);

// The obstacle covering s, give or take `pad` metres; null if none.
const Obstacle* obstacleAt(const Course& c, float s, float pad = 0);

// Which obstacles the rider has just reached, for a sound as the wheels
// hit: call each frame with the distance along the stage.
struct ObstacleWatch {
  size_t next = 0;
  float last = -1e9f;
  void newStage() { next = 0, last = -1e9f; }
  // The obstacle whose start was crossed since the last call, or null.
  const Obstacle* update(const Course& c, float s);
};
