// A stage: one block of land of the ride, about 4 km of road with its
// land and scenery. Stages are built on a worker thread from the workout
// stream, one ahead of the rider, then sent to the GPU a slice per frame
// while the rider is still on the stage before, so the swap itself
// uploads nothing.
#pragma once
#include <future>
#include <memory>

#include "course.h"
#include "road.h"
#include "scenery.h"
#include "terrain.h"
#include "upload_queue.h"

struct Stage {
  int index = 0;
  Course course;
  Road road;
  std::unique_ptr<Terrain> terrain;
  Scenery scenery;
  bool uploaded = false;  // all of it on the GPU, ready to draw
  float buildMs = 0;
  // How the upload went: frames it took, the vertices sent, and the
  // longest any one frame's slice took.
  int uploadFrames = 0;
  long uploadVerts = 0;
  float uploadWorstMs = 0;

  void upload();  // all at once (or whatever is left), e.g. behind a loading screen
  // Up to `budget` vertices' worth of meshes this frame; true once it's all up.
  bool uploadSome(long budget);
  void unload();  // also safe part way through an upload

 private:
  UploadQueue queue_;
  bool queued_ = false;
  void queueAll();
};


// CPU only; call preloadParts() first.
std::unique_ptr<Stage> buildStage(Course course, int index);
std::future<std::unique_ptr<Stage>> buildStageAsync(Course course, int index);

// A made-up col name for a climb, from its seed.
std::string colName(unsigned seed);
