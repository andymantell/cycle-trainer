// The render quality presets (graphics.h): Low below Medium below High on
// everything they change, the names, and graphics.json read back. No window.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "graphics.h"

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

void testOrder() {
  GraphicsPreset l = presetFor(Quality::Low), m = presetFor(Quality::Medium), h = presetFor(Quality::High);
  CHECK(l.shadowMap < m.shadowMap && m.shadowMap < h.shadowMap, "shadow map %d < %d < %d", l.shadowMap, m.shadowMap, h.shadowMap);
  CHECK(l.renderScale < m.renderScale && m.renderScale == 1 && h.renderScale == 1, "only Low draws below the screen's resolution");
  CHECK(l.renderScale >= 0.5f, "Low isn't blurry past use (%.2f)", l.renderScale);
  CHECK(l.lodScale < m.lodScale && m.lodScale < h.lodScale, "full detail distance goes up");
  CHECK(h.streamScale >= h.lodScale && m.streamScale == 1 && l.streamScale == 1,
        "High keeps full detail on the GPU at least as far out as it draws it");
  CHECK(l.roadSceneryReach < m.roadSceneryReach && m.roadSceneryReach < h.roadSceneryReach, "scenery reach goes up");
  CHECK(h.roadSceneryReach <= h.roadFogEnd, "High draws scenery no further than the haze");
  CHECK(l.roadFogEnd < m.roadFogEnd && m.roadFogEnd == h.roadFogEnd, "only Low brings the haze in");
  // Low's scenery stops inside the haze about as deep as Medium's does.
  CHECK(l.roadSceneryReach / l.roadFogEnd <= m.roadSceneryReach / m.roadFogEnd + 0.01f, "Low's cut-off is as hidden as Medium's");
  CHECK(l.farShadowDistance < m.farShadowDistance && m.farShadowDistance < h.farShadowDistance, "far shadows go further");
  CHECK(l.treeDensity < 1 && m.treeDensity == 1 && h.treeDensity > 1, "tree density");
  CHECK(l.msaa == 0, "Low leaves antialiasing to FXAA (%d)", l.msaa);
  CHECK(m.msaa == 2, "Medium has light antialiasing, 2x (%d)", m.msaa);
  CHECK(h.msaa > m.msaa && h.msaa <= 8, "High smooths more (%d)", h.msaa);
}

void testMsaaSamples() {
  CHECK(msaaSamples(0, 8) == 0 && msaaSamples(1, 8) == 0, "0 or 1 sample is none");
  CHECK(msaaSamples(2, 8) == 2 && msaaSamples(4, 8) == 4, "what's asked for when the card can");
  CHECK(msaaSamples(8, 4) == 4, "no more than the card can do");
  CHECK(msaaSamples(4, 0) == 0 && msaaSamples(4, 1) == 0, "a card that can't multisample: none");
}

void testNames() {
  for (int i = 0; i < kQualityCount; i++) {
    Quality q = Quality::Medium;
    std::string n = qualityName(Quality(i));
    CHECK(parseQuality(n, q) && q == Quality(i), "%s reads back", n.c_str());
  }
  Quality q = Quality::Medium;
  CHECK(parseQuality("low", q) && q == Quality::Low, "lower case");
  CHECK(parseQuality("HIGH", q) && q == Quality::High, "upper case");
  CHECK(!parseQuality("ultra", q) && q == Quality::High, "no such quality: left as it was");
}

void testFile() {
  std::string dir = std::string(TEST_TMP) + "/graphics_settings";
  std::filesystem::remove_all(dir);
  CHECK(loadGraphicsSettings(dir).quality == Quality::Medium, "no file: Medium");
  for (int i = 0; i < kQualityCount; i++) {
    CHECK(saveGraphicsSettings(dir, {Quality(i), false}), "saved %s", qualityName(Quality(i)));
    CHECK(loadGraphicsSettings(dir).quality == Quality(i), "%s read back", qualityName(Quality(i)));
  }
  CHECK(!loadGraphicsSettings(dir).smooth, "flat unless set");
  CHECK(saveGraphicsSettings(dir, {Quality::Low, true}), "saved smooth");
  {
    GraphicsSettings g = loadGraphicsSettings(dir);
    CHECK(g.smooth && g.quality == Quality::Low, "smooth read back, with its quality");
  }
  auto write = [&](const char* text) { std::ofstream(dir + "/graphics.json") << text; };
  write("{ not json");
  CHECK(loadGraphicsSettings(dir).quality == Quality::Medium, "damaged file: Medium");
  write("{\"quality\": \"ultra\"}");
  CHECK(loadGraphicsSettings(dir).quality == Quality::Medium, "unknown quality: Medium");
  write("{\"quality\": 2}");
  CHECK(loadGraphicsSettings(dir).quality == Quality::Medium, "not a name: Medium");
  write("{\"quality\": \"high\"}");
  CHECK(!loadGraphicsSettings(dir).smooth, "a file from before shading: flat");
  write("{\"quality\": \"high\", \"shading\": \"bumpy\"}");
  CHECK(!loadGraphicsSettings(dir).smooth && loadGraphicsSettings(dir).quality == Quality::High, "unknown shading: flat");
  write("[\"low\"]");
  CHECK(loadGraphicsSettings(dir).quality == Quality::Medium, "not an object: Medium");
  std::filesystem::remove_all(dir);
}

// The Graphics screen over a ride (G while riding) offers everything but
// the benchmark, which would end the ride; from the menus, all of it.
void testRows() {
  std::vector<GraphicsRow> menu = graphicsRows(false), ride = graphicsRows(true);
  auto has = [](const std::vector<GraphicsRow>& v, GraphicsRow r) { return std::find(v.begin(), v.end(), r) != v.end(); };
  CHECK(has(menu, GraphicsRow::Benchmark), "the menus' Graphics screen runs the benchmark");
  CHECK(!has(ride, GraphicsRow::Benchmark), "no benchmark mid-ride");
  for (const auto* v : {&menu, &ride}) {
    CHECK(!v->empty() && v->front() == GraphicsRow::Quality, "quality first");
    CHECK(has(*v, GraphicsRow::Shading), "hills on both");
    CHECK(!v->empty() && v->back() == GraphicsRow::Done, "done (back to the ride) last");
  }
  // The benchmark results screen's Esc lands on the Benchmark row by index.
  CHECK(menu.size() > 2 && menu[2] == GraphicsRow::Benchmark, "Benchmark is the menus' third row");
  CHECK(std::string(graphicsNote(true)).find("next ride") == std::string::npos, "mid-ride: not 'from the next ride'");
  CHECK(std::string(graphicsNote(false)).find("next ride") != std::string::npos, "menus: from the next ride");
}

}  // namespace

int main() {
  testRows();
  testOrder();
  testNames();
  testMsaaSamples();
  testFile();
  if (failures) return std::printf("%d failure(s)\n", failures), 1;
  std::printf("graphics: all passed\n");
  return 0;
}
