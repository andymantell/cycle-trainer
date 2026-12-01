// The command line (args.h): defaults, each option read, and the
// shorthands (--low, a bare --bench). No window.
#include <cstdio>
#include <string>
#include <vector>

#include "args.h"

static int failures = 0;
#define CHECK(cond, ...)                               \
  do {                                                 \
    if (!(cond)) {                                     \
      failures++;                                      \
      std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      std::printf(__VA_ARGS__);                        \
      std::printf("\n");                               \
    }                                                  \
  } while (0)

namespace {

Args parse(std::vector<std::string> words) {
  std::vector<char*> argv;
  static std::string name = "trainer";
  argv.push_back(name.data());
  for (auto& w : words) argv.push_back(w.data());
  return parseArgs(int(argv.size()), argv.data());
}

void testDefaults() {
  Args a = parse({});
  CHECK(a.shot.empty() && a.mode == "climb" && a.view == "follow", "a plain run rides, no shot");
  CHECK(a.bike == "road" && a.biome == "mixed" && a.lod == "auto" && a.trainerMode == "hills", "road bike, mixed, hills");
  CHECK(a.camera.empty() && a.quality.empty(), "camera and quality come from the profile and the machine");
  CHECK(a.secs == 0 && a.zoom == 1 && a.bench == 0 && a.at < 0 && a.difficulty == 100, "numbers default");
  CHECK(a.seed == 0 && a.w == 0 && a.h == 0 && a.screen == 0, "no seed, size or screen");
  CHECK(!a.windowed && !a.noUpdate && !a.fps && !a.fake && !a.noSound && !a.ghost, "no switches on");
}

void testShot() {
  Args a = parse({"--shot", "out.png", "--secs", "12.5", "--mode", "sweetspot", "--seed", "42", "--bike", "mtb",
                  "--biome", "coast", "--view", "results", "--camera", "chase", "--zoom", "0.5", "--size", "800x600",
                  "--at", "900", "--difficulty", "80", "--trainer-mode", "erg", "--lod", "far", "--screen", "3"});
  CHECK(a.shot == "out.png", "shot %s", a.shot.c_str());
  CHECK(a.secs == 12.5f && a.at == 900 && a.zoom == 0.5f, "secs %.1f at %.0f zoom %.2f", a.secs, a.at, a.zoom);
  CHECK(a.mode == "sweetspot" && a.seed == 42 && a.bike == "mtb" && a.biome == "coast", "ride options");
  CHECK(a.view == "results" && a.camera == "chase" && a.lod == "far" && a.screen == 3, "view options");
  CHECK(a.w == 800 && a.h == 600, "size %dx%d", a.w, a.h);
  CHECK(a.difficulty == 80 && a.trainerMode == "erg", "difficulty %d, %s", a.difficulty, a.trainerMode.c_str());
}

void testSwitches() {
  Args a = parse({"--windowed", "--no-update", "--fps", "--fake", "--no-sound", "--ghost"});
  CHECK(a.windowed && a.noUpdate && a.fps && a.fake && a.noSound && a.ghost, "every switch on");
  CHECK(parse({"--low"}).quality == "low", "--low is --quality low");
  CHECK(parse({"--quality", "high"}).quality == "high", "--quality high");
  CHECK(parse({"--low", "--quality", "high"}).quality == "high", "the last one given wins");
  CHECK(parse({}).shading.empty(), "shading comes from the machine");
  CHECK(parse({"--shading", "smooth"}).shading == "smooth", "--shading smooth");
  CHECK(parse({}).msaa == -1, "antialiasing comes from the quality");
  CHECK(parse({"--msaa", "0"}).msaa == 0, "--msaa 0 turns it off");
  CHECK(parse({"--msaa", "4"}).msaa == 4, "--msaa 4");
  CHECK(parse({"--msaa", "-3"}).msaa == 0, "below 0 is off");
}

void testBench() {
  CHECK(parse({"--bench"}).bench == 30, "a bare --bench is 30 s");
  CHECK(parse({"--bench", "8"}).bench == 8, "--bench 8");
  Args a = parse({"--bench", "--windowed"});
  CHECK(a.bench == 30 && a.windowed, "--bench then a switch: 30 s, and the switch read");
  CHECK(!a.benchTour && !parse({"--bench", "8"}).benchTour, "a timed --bench is no tour");
  a = parse({"--bench", "tour", "--quality", "low"});
  CHECK(a.bench > 0 && a.benchTour && a.quality == "low", "--bench tour, and what follows read");
}

void testModels() {
  Args a = parse({"--view", "models", "--model", "rider", "--yaw", "40", "--pitch", "10"});
  CHECK(a.view == "models" && a.model == "rider" && a.yaw == 40 && a.pitch == 10, "model sheet options");
  Args d = parse({"--view", "models"});
  CHECK(d.model.empty() && d.yaw == 25 && d.pitch == 24, "all models, the usual angle");
}

void testMissingValue() {
  // An option at the very end with no value reads as empty, not past argv.
  CHECK(parse({"--shot"}).shot.empty(), "--shot with nothing after it");
  CHECK(parse({"--mode"}).mode.empty(), "--mode with nothing after it");
}

}  // namespace

int main() {
  testDefaults();
  testShot();
  testSwitches();
  testBench();
  testModels();
  testMissingValue();
  if (failures) std::printf("%d failure(s)\n", failures);
  else std::printf("args: all passed\n");
  return failures ? 1 : 0;
}
