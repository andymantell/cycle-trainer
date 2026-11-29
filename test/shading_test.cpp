// Smooth terrain shading: the same land as the flat, faceted one (the same
// triangles in the same places), but with a normal per vertex that follows
// the ground, and colours that blend across triangles without seams. No
// window or GPU needed.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <tuple>
#include <vector>

#include "biome.h"
#include "course.h"
#include "road.h"
#include "terrain.h"
#include "workout.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

using Key = std::tuple<float, float, float>;
static Key keyOf(Vector3 p) { return {p.x, p.y, p.z}; }
static bool sameColour(Color a, Color b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }

static std::vector<const Soup*> allSoups(const Terrain& t) {
  std::vector<const Soup*> out = t.blockSoup().soups();
  for (const Soup* s : t.skirtSoup().soups()) out.push_back(s);
  return out;
}

int main() {
  std::vector<Segment> segs = {{800, 1, "", false}, {900, 5, "", false}, {700, -3, "", false}, {800, 0.5f, "", false}};
  for (BiomeId b : {BiomeId::Alpine, BiomeId::Canyon, BiomeId::Coast, BiomeId::Tuscany}) {
    Course c = makeCourse("t", segs, 0, 17);
    c.biome = b;
    Road r = buildRoad(c, 160, 160);
    Terrain flat(c, r), smooth(c, r, true);
    CHECK(!flat.smooth && smooth.smooth);

    // The same triangles, in the same places, the same number of them.
    CHECK(flat.vertexCount() == smooth.vertexCount());
    CHECK(flat.skirtVertexCount() == smooth.skirtVertexCount());
    auto fs = allSoups(flat), ss = allSoups(smooth);
    CHECK(fs.size() == ss.size());
    bool samePlaces = fs.size() == ss.size();
    for (size_t i = 0; samePlaces && i < fs.size(); i++)
      samePlaces = fs[i]->pos.size() == ss[i]->pos.size() &&
                   std::memcmp(fs[i]->pos.data(), ss[i]->pos.data(), fs[i]->pos.size() * sizeof(Vector3)) == 0;
    CHECK(samePlaces);

    // Flat: no normals (the shader takes each triangle's facing), and one
    // colour per triangle.
    bool noNormals = true, oneColourEach = true;
    for (const Soup* s : fs) {
      noNormals &= s->nrm.empty();
      for (size_t i = 0; i + 2 < s->col.size(); i += 3)
        oneColourEach &= sameColour(s->col[i], s->col[i + 1]) && sameColour(s->col[i], s->col[i + 2]);
    }
    CHECK(noNormals);
    CHECK(oneColourEach);

    // Smooth: a unit normal per vertex, facing up; one normal for every
    // copy of a vertex, block and skirt alike, so no seams of light; one
    // colour for every copy within the block (or within the skirt).
    std::map<Key, Vector3> normalAt;
    std::map<Key, Color> colourIn[2];
    bool everyVertex = true, unitUp = true, oneNormal = true, oneColour = true;
    size_t blended = 0, tris = 0;
    const size_t nBlock = smooth.blockSoup().soups().size();
    for (size_t k = 0; k < ss.size(); k++) {
      const Soup* s = ss[k];
      everyVertex &= s->nrm.size() == s->pos.size();
      if (s->nrm.size() != s->pos.size()) continue;
      for (size_t i = 0; i < s->pos.size(); i++) {
        Vector3 n = s->nrm[i];
        unitUp &= std::fabs(std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z) - 1) < 1e-3f && n.y > 0;
        auto [it, fresh] = normalAt.emplace(keyOf(s->pos[i]), n);
        if (!fresh) oneNormal &= std::memcmp(&it->second, &n, sizeof n) == 0;
        auto [ct, cfresh] = colourIn[k < nBlock ? 0 : 1].emplace(keyOf(s->pos[i]), s->col[i]);
        if (!cfresh) oneColour &= sameColour(ct->second, s->col[i]);
      }
      for (size_t i = 0; i + 2 < s->col.size(); i += 3, tris++)
        if (!sameColour(s->col[i], s->col[i + 1]) || !sameColour(s->col[i], s->col[i + 2])) blended++;
    }
    CHECK(everyVertex);
    CHECK(unitUp);
    CHECK(oneNormal);
    CHECK(oneColour);
    CHECK(blended > tris / 2);  // colour changes across most triangles: no hard steps at their edges

    // The normals follow the ground: close to the slope of the height grid
    // inside the block, away from the road's cuttings.
    double sum = 0;
    int n = 0;
    for (const Soup* s : smooth.blockSoup().soups())
      for (size_t i = 0; i < s->pos.size(); i += 7) {
        Vector3 p = s->pos[i];
        if (!smooth.inside(p.x, p.z, 30) || smooth.roadDistAt(p.x, p.z) < 25) continue;
        Vector3 g = smooth.normalAt(p.x, p.z), v = s->nrm[i];
        sum += g.x * v.x + g.y * v.y + g.z * v.z;
        n++;
      }
    CHECK(n > 1000);
    float meanDot = n ? float(sum / n) : 0;
    if (meanDot < 0.97f) std::printf("biome %d: smooth normals off the ground's slope, mean dot %.3f\n", int(b), meanDot);
    CHECK(meanDot > 0.97f);

    // The same palette: the land's average colour barely moves.
    auto mean = [](const std::vector<const Soup*>& soups) {
      double r = 0, g = 0, bl = 0, k = 0;
      for (const Soup* s : soups)
        for (Color c : s->col) r += c.r, g += c.g, bl += c.b, k++;
      return std::make_tuple(r / k, g / k, bl / k);
    };
    auto [fr, fg, fb] = mean(flat.blockSoup().soups());
    auto [sr, sg, sb] = mean(smooth.blockSoup().soups());
    float shift = float(std::fabs(fr - sr) + std::fabs(fg - sg) + std::fabs(fb - sb));
    if (shift > 24) std::printf("biome %d: smooth land's colour moved %.1f\n", int(b), shift);
    CHECK(shift < 24);
  }
  if (failures) std::printf("%d failure(s)\n", failures);
  else std::printf("shading: all passed\n");
  return failures ? 1 : 0;
}
