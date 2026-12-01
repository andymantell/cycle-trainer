// The benchmark (Graphics screen, or --bench tour): an unattended tour of
// the heaviest places the game draws, timing every frame. Each leg is a
// stage of its own (a biome, a bike, a camera) with the rider put just
// before what the leg is there to show: the top of a col, a neon street,
// singletrack through woods with things to ride over, a gorge, a bridge,
// the whole block from above. The next leg's stage is built and sent to
// the GPU while this one is ridden, as on a real ride.
//
// Here: the tour, where on each stage to ride, and the sums. Plain logic,
// no window or GL; the game rides it (game_bench.cpp).
#pragma once
#include <string>
#include <vector>

#include "camera.h"
#include "course.h"
#include "landform.h"
#include "workout.h"

// What a leg rides past.
// Obstacle: something to ride over on a trail, in the woods if one is.
enum class Seek { Anywhere, Summit, Village, Gorge, Woods, Balcony, Bridge, Obstacle };

struct BenchLeg {
  const char* name;  // what it shows, for the screen and the report
  BiomeId biome = BiomeId::Alpine;
  Bike bike = Bike::Road;
  Mode mode = Mode::Rolling;
  int stage = 0;      // which stage of that ride (a climb's col is its second)
  unsigned seed = 1;  // fixed, so each run rides the same roads
  Seek seek = Seek::Anywhere;
  CamMode camera = CamMode::Diorama;
  bool overview = false;  // zoomed out over the whole block (O while riding)
  float secs = 15;        // timed, after the first second
};

const std::vector<BenchLeg>& benchTour();
float benchTourSeconds();  // all the legs' riding

// The ride a leg's stage comes from, and that stage's course.
WorkoutSpec benchSpec(const BenchLeg& leg);
Course benchCourse(const BenchLeg& leg);

// Where on the stage to put the rider: a little before the leg's feature
// (found: there was one), else a third of the way along. Always leaves
// the leg's riding before the end of the stage.
float benchPlace(const BenchLeg& leg, const Course& c, const Landform& form, bool* found = nullptr);

// Frame times, summed up.
struct BenchStats {
  int frames = 0;
  float avgMs = 0, fps = 0, medianMs = 0, p95Ms = 0, worstMs = 0;
  float gpuMs = -1, gpuP95Ms = -1;  // below 0: not measured
};
BenchStats benchStats(std::vector<float> frameMs, std::vector<float> gpuMs);

struct BenchLegResult {
  std::string name;
  BenchStats stats;
};

struct BenchReport {
  std::vector<BenchLegResult> legs;
  BenchStats all;          // every timed frame of every leg
  std::string setup;       // "Medium quality, flat hills, 2x MSAA + FXAA, 1920x1080"
  bool finished = false;   // false: stopped part way
  int slowest() const;     // the leg with the lowest average fps, -1 if none
};

// "47 fps   21.3 ms average   95th 26.0 ms   worst 41.2 ms   GPU 18.0 ms"
std::string benchLine(const BenchStats& s);
// The whole report as text, for the terminal and benchmark.txt.
std::vector<std::string> benchText(const BenchReport& r);
