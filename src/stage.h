// A stage: one diorama block of the ride, about 4 km of road with its
// land and scenery. Stages are built on a worker thread from the workout
// stream, one ahead of the rider, and uploaded when they're needed.
#pragma once
#include <future>
#include <memory>

#include "course.h"
#include "road.h"
#include "scenery.h"
#include "terrain.h"

struct Stage {
  int index = 0;
  Course course;
  Road road;
  std::unique_ptr<Terrain> terrain;
  Scenery scenery;
  bool uploaded = false;
  float buildMs = 0;

  void upload();
  void unload();
};

// CPU only; call preloadParts() first.
std::unique_ptr<Stage> buildStage(Course course, int index);
std::future<std::unique_ptr<Stage>> buildStageAsync(Course course, int index);

// A made-up col name for a climb, from its seed.
std::string colName(unsigned seed);
