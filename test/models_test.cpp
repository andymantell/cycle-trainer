// Checks on the models in assets/models, read straight from the .glb
// files (no window needed): that every model the game loads is there,
// that each stays inside its triangle budget (the game is for an Intel
// HD 4000), that the parts the game puts together still fit the numbers
// in src/rider.cpp, and that the view test used to skip tiles is sound.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "cgltf.h"  // raylib's copy; its implementation is inside raylib
#include "meshes.h"
#include "profile.h"
#include "raymath.h"

namespace {
int failures = 0;
#define CHECK(cond, ...)                      \
  do {                                        \
    if (!(cond)) {                            \
      failures++;                             \
      std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      std::printf(__VA_ARGS__);               \
      std::printf("\n");                      \
    }                                         \
  } while (0)

struct ModelInfo {
  bool ok = false;
  int triangles = 0;
  Vector3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
  std::vector<Color> colours;  // each material's base colour, as sRGB
};

unsigned char toSrgb(float l) {
  float s = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1 / 2.4f) - 0.055f;
  return (unsigned char)std::lround(std::fmin(std::fmax(s, 0.0f), 1.0f) * 255);
}

ModelInfo readModel(const std::string& name) {
  ModelInfo info;
  std::string path = std::string(TRAINER_ROOT) + "/assets/models/" + name + ".glb";
  cgltf_options options{};
  cgltf_data* data = nullptr;
  if (cgltf_parse_file(&options, path.c_str(), &data) != cgltf_result_success) return info;
  if (cgltf_load_buffers(&options, data, path.c_str()) != cgltf_result_success) {
    cgltf_free(data);
    return info;
  }
  for (cgltf_size m = 0; m < data->meshes_count; m++)
    for (cgltf_size p = 0; p < data->meshes[m].primitives_count; p++) {
      const cgltf_primitive& prim = data->meshes[m].primitives[p];
      for (cgltf_size a = 0; a < prim.attributes_count; a++) {
        if (prim.attributes[a].type != cgltf_attribute_type_position) continue;
        const cgltf_accessor* acc = prim.attributes[a].data;
        info.triangles += int((prim.indices ? prim.indices->count : acc->count) / 3);
        for (cgltf_size i = 0; i < acc->count; i++) {
          float v[3];
          cgltf_accessor_read_float(acc, i, v, 3);
          info.lo = Vector3Min(info.lo, {v[0], v[1], v[2]});
          info.hi = Vector3Max(info.hi, {v[0], v[1], v[2]});
        }
      }
    }
  for (cgltf_size m = 0; m < data->materials_count; m++) {
    const float* c = data->materials[m].pbr_metallic_roughness.base_color_factor;
    info.colours.push_back({toSrgb(c[0]), toSrgb(c[1]), toSrgb(c[2]), 255});
  }
  // The game reads positions as they are in the file, so a model must not
  // lean on a node's transform.
  for (cgltf_size n = 0; n < data->nodes_count; n++) {
    const cgltf_node& node = data->nodes[n];
    bool moved = node.has_matrix || (node.has_translation && Vector3Length({node.translation[0], node.translation[1],
                                                                            node.translation[2]}) > 1e-5f) ||
                 (node.has_scale && std::fabs(node.scale[0] * node.scale[1] * node.scale[2] - 1) > 1e-5f) ||
                 (node.has_rotation && std::fabs(node.rotation[3]) < 0.99999f);
    CHECK(!moved, "%s: node %s carries a transform", name.c_str(), node.name ? node.name : "?");
  }
  info.ok = info.triangles > 0;
  cgltf_free(data);
  return info;
}

bool has(const ModelInfo& m, Color c, int tolerance = 6) {
  for (auto& k : m.colours)
    if (std::abs(k.r - c.r) <= tolerance && std::abs(k.g - c.g) <= tolerance && std::abs(k.b - c.b) <= tolerance)
      return true;
  return false;
}

// The most triangles a model may have. One of a kind can be rich; what
// stands in thousands has to be lean, and leanest of all far from the road.
int budget(const std::string& n) {
  auto starts = [&](const char* p) { return n.rfind(p, 0) == 0; };
  auto any = [&](std::initializer_list<const char*> ps) {
    for (auto p : ps)
      if (starts(p)) return true;
    return false;
  };
  bool far = n.size() > 4 && n.compare(n.size() - 4, 4, "_far") == 0;
  if (far) return 30;
  // Trees: a forest of them near the road.
  if (any({"pine_", "tree_", "autumn_", "birch_", "cactus_", "snowpine_", "palm_", "cypress_", "olive_", "hawthorn_", "datepalm_", "treefern_", "jungle_", "kapok_", "acacia_", "stonepine_", "sakura_", "cedar_", "bamboo_"}))
    return 240;
  // Rocks and ground cover, scattered in thousands.
  if (any({"rock_", "bush_", "flowers_", "redrock_", "scrub_", "heather_", "marram", "haybale_", "sledge", "toadstool", "sandrock_", "dunegrass_", "lavarock_", "hibiscus_", "mossrock_", "junglefern_", "kopje_", "savgrass_", "lupin_", "poppy_", "azalea_"}))
    return 190;
  // The undergrowth along a trail: thousands, right under the camera.
  if (any({"fern_", "bracken_", "tuft_", "drygrass_"})) return 40;
  if (starts("stump")) return 110;
  if (starts("fan_")) return 400;
  if (starts("barrier") || starts("bermboard") || starts("trailpost_") || starts("trail_warn")) return 130;
  if (starts("obst_")) return 700;  // a trail's obstacles: a dozen to a stage
  if (any({"marker_", "wall", "boardwalk", "hoodoo_", "standing_stone_", "log", "sheep", "boat_", "parasol_", "macaw", "mist", "termite", "fishrack", "lavender", "borie", "hives", "torii", "lantern", "streetlamp", "vending", "billboard"})) return 260;
  if (any({"cow", "marmot", "cloud_", "gantry_", "deer", "vines", "snowman", "beachhut_", "trailhead", "camel", "well", "tent", "vent", "stonehead", "plume", "outrigger", "zebra", "giraffe", "elephant", "gazelle", "baobab"})) return 600;
  return 2500;  // houses, the camper, the summit arch, bike and rider parts: a handful to a stage
}

// Parts the game assembles (they hang from a pivot, not the ground), and
// the few models that are meant to go below their origin: boats float,
// the boardwalk's posts go down into the wet, standing stones are set
// into the hillside, and so are a named route's stone circle, rock arch
// and temple steps, which stand on rough ground.
bool offTheGround(const std::string& n) {
  for (const char* p : {"cloud_", "bike_", "rider_", "mtb_", "boat_", "boardwalk", "standing_stone_", "stone_circle", "natural_arch", "lost_temple"})
    if (n.rfind(p, 0) == 0) return true;
  return false;
}

void testSceneryModels() {
  std::map<std::string, ModelInfo> models;
  // The game loads every .glb in the folder.
  std::vector<std::string> names;
  for (auto& e : std::filesystem::directory_iterator(std::string(TRAINER_ROOT) + "/assets/models"))
    if (e.path().extension() == ".glb") names.push_back(e.path().stem().string());
  CHECK(names.size() > 50, "only %zu models found", names.size());
  for (auto& n : names) {
    ModelInfo m = readModel(n);
    CHECK(m.ok, "%s.glb is missing or empty", n.c_str());
    if (!m.ok) continue;
    models[n] = m;
    CHECK(m.triangles <= budget(n), "%s has %d triangles, over its budget of %d", n.c_str(), m.triangles, budget(n));
    // Everything else stands on the ground at its origin.
    if (!offTheGround(n)) CHECK(m.lo.y > -0.12f && m.lo.y < 0.12f, "%s: lowest point is at %.2f m, not on the ground", n.c_str(), m.lo.y);
  }
  // A far model is the near one in a few triangles: much lighter, about the same size.
  for (auto& [n, far] : models) {
    if (n.size() < 4 || n.compare(n.size() - 4, 4, "_far") != 0) continue;
    auto it = models.find(n.substr(0, n.size() - 4));
    CHECK(it != models.end(), "%s has no full model", n.c_str());
    if (it == models.end()) continue;
    const ModelInfo& near = it->second;
    CHECK(far.triangles * 3 <= near.triangles, "%s (%d triangles) is not much lighter than the full model (%d)",
          n.c_str(), far.triangles, near.triangles);
    float hNear = near.hi.y - near.lo.y, hFar = far.hi.y - far.lo.y;
    CHECK(std::fabs(hFar - hNear) < 0.25f * hNear + 0.1f, "%s is %.2f m tall, the full model %.2f m", n.c_str(), hFar, hNear);
    float wNear = near.hi.x - near.lo.x, wFar = far.hi.x - far.lo.x;
    CHECK(std::fabs(wFar - wNear) < 0.4f * wNear + 0.1f, "%s is %.2f m wide, the full model %.2f m", n.c_str(), wFar, wNear);
  }
}

// Lavender is a row of round bushes: grey-green leaves under violet
// flowers. The violet leans red: the sky's light blues it in the game,
// and on the laptop's screen a bluer one came out as plain blue.
void testLavender() {
  for (const char* name : {"lavender", "lavender_far"}) {
    ModelInfo m = readModel(name);
    CHECK(m.ok, "%s is missing", name);
    if (!m.ok) continue;
    bool far = std::string(name) != "lavender";
    int leaf = 0, flower = 0;
    for (Color c : m.colours) {
      if (c.g > c.r && c.g > c.b) {
        leaf++;
        continue;
      }
      flower++;
      CHECK(c.b > c.r && c.r > c.g + 20, "%s: a flower colour %d, %d, %d is not violet", name, c.r, c.g, c.b);
      CHECK(c.r * 100 >= c.b * 72, "%s: a flower colour %d, %d, %d is too blue", name, c.r, c.g, c.b);
    }
    CHECK((leaf > 0 || far) && flower > 0, "%s has %d leaf and %d flower colours", name, leaf, flower);
    // 6.4 m of row, bushes about a metre across and knee to waist high,
    // so the ground shows between rows 2.5 m apart.
    CHECK(m.hi.x - m.lo.x > 6.2f && m.hi.x - m.lo.x < 6.8f, "%s is %.2f m long", name, m.hi.x - m.lo.x);
    CHECK(m.hi.z - m.lo.z > 0.8f && m.hi.z - m.lo.z < 1.5f, "%s is %.2f m across", name, m.hi.z - m.lo.z);
    CHECK(m.hi.y > 0.5f && m.hi.y < 1.0f, "%s is %.2f m tall", name, m.hi.y);
  }
}

// The numbers src/rider.cpp builds a rider from (game axes: X forward, Y up).
struct BikeSpec {
  const char* frame, *wheel, *pedal, *body, *thigh, *shin, *foot;
  float wheelRadius, rearX, frontX, pedalTop, barsReach, bodyTop;
};

void testRiderParts(const BikeSpec& b) {
  ModelInfo wheel = readModel(b.wheel), frame = readModel(b.frame), crank = readModel("bike_crank"),
            pedal = readModel(b.pedal), body = readModel(b.body), thigh = readModel(b.thigh), shin = readModel(b.shin),
            foot = readModel(b.foot);
  for (auto* m : {&wheel, &frame, &crank, &pedal, &body, &thigh, &shin, &foot}) CHECK(m->ok, "a part of %s is missing", b.frame);
  if (failures) return;
  // The wheel turns about its origin and its axle sits one radius up, so the tyre must reach that far, no more.
  float r = b.wheelRadius;
  CHECK(std::fabs(wheel.hi.x - r) < 0.006f && std::fabs(wheel.lo.x + r) < 0.006f, "%s radius is %.3f m, not %.2f", b.wheel,
        wheel.hi.x, r);
  CHECK(std::fabs(wheel.hi.y - r) < 0.006f && std::fabs(wheel.lo.y + r) < 0.006f, "%s is not round about its axle", b.wheel);
  // Crank arms 0.17 m long, one down and one up, pedal axles just beyond.
  CHECK(crank.lo.y < -0.17f && crank.lo.y > -0.21f && crank.hi.y > 0.17f && crank.hi.y < 0.21f,
        "crank arms reach %.3f and %.3f m, not 0.17", crank.lo.y, crank.hi.y);
  // The frame stands on its wheels' ground line and holds both axles.
  CHECK(frame.lo.x < b.rearX && frame.hi.x > b.frontX, "%s does not span the axles", b.frame);
  CHECK(frame.lo.y > 0.1f, "%s reaches down to %.2f m, into the road", b.frame, frame.lo.y);
  // Thigh 0.44 m hip to knee, shin 0.45 m knee to ankle; both hang from their origin.
  CHECK(thigh.hi.y < 0.12f && thigh.lo.y < -0.44f && thigh.lo.y > -0.53f, "%s spans %.2f to %.2f m", b.thigh, thigh.lo.y, thigh.hi.y);
  CHECK(shin.hi.y < 0.08f && shin.lo.y < -0.44f && shin.lo.y > -0.48f, "%s spans %.2f to %.2f m", b.shin, shin.lo.y, shin.hi.y);
  // The foot is drawn level at the ankle with the pedal's axle 0.075 m below: the sole must come down to the
  // pedal's top and not through it.
  CHECK(pedal.hi.y < b.pedalTop, "%s top is %.3f m above its axle", b.pedal, pedal.hi.y);
  CHECK(foot.lo.y >= -0.075f + pedal.hi.y - 0.002f && foot.lo.y < -0.055f, "%s: sole is %.3f m below the ankle, pedal top %.3f",
        b.foot, -foot.lo.y, 0.075f - pedal.hi.y);
  // The frame's foremost point (the bars, the fork ends) must not be far ahead of the front axle.
  CHECK(frame.hi.x < b.barsReach, "%s reaches %.2f m forward", b.frame, frame.hi.x);
  // The body sits above the saddle.
  CHECK(body.lo.y > 0.8f && body.hi.y > 1.55f && body.hi.y < b.bodyTop, "%s spans %.2f to %.2f m", b.body, body.lo.y, body.hi.y);
  // The kit colours the game swaps for a profile's own, at full strength and shaded.
  for (float f : {1.0f, 0.86f}) {
    CHECK(has(body, shade(kJerseys[0].colour, f)), "%s has no jersey colour at %.2f", b.body, f);
    CHECK(has(body, shade(kJerseys[0].trim, f)), "%s has no trim colour at %.2f", b.body, f);
  }
  int total = frame.triangles + 2 * wheel.triangles + crank.triangles + 2 * pedal.triangles + body.triangles +
              2 * thigh.triangles + 2 * shin.triangles + 2 * foot.triangles;
  CHECK(total < 6000, "%s and rider are %d triangles", b.frame, total);
  std::printf("%s and rider: %d triangles\n", b.frame, total);
}

void testBoxInView() {
  // A camera at the origin looking down -Z, as raylib sets one up.
  Matrix view = MatrixLookAt({0, 0, 0}, {0, 0, -1}, {0, 1, 0});
  Matrix proj = MatrixPerspective(40 * DEG2RAD, 16.0 / 9.0, 1.0, 1000.0);
  Matrix vp = MatrixMultiply(view, proj);
  auto box = [](Vector3 c, float r) { return BoundingBox{{c.x - r, c.y - r, c.z - r}, {c.x + r, c.y + r, c.z + r}}; };
  CHECK(boxInView(box({0, 0, -50}, 5), vp), "a box straight ahead is in view");
  CHECK(!boxInView(box({0, 0, 50}, 5), vp), "a box behind the camera is not");
  CHECK(!boxInView(box({200, 0, -50}, 5), vp), "a box far off to the side is not");
  CHECK(!boxInView(box({0, 0, -2000}, 5), vp), "a box beyond the far plane is not");
  CHECK(boxInView(box({0, 0, 0}, 5), vp), "a box round the camera is in view");
  CHECK(boxInView(box({0, 0, -50}, 500), vp), "a box bigger than the view is in view");
  // Just out of sight to the right at 50 m (the view is about 32 m wide there), and the pad brings it in.
  CHECK(!boxInView(box({45, 0, -50}, 5), vp), "a box just off the side is not in view");
  CHECK(boxInView(box({45, 0, -50}, 5), vp, 12), "padding a box brings it into view");
  // The sun's flat view for shadows.
  Matrix ortho = MatrixMultiply(MatrixLookAt({0, 100, 0}, {0, 0, 0}, {0, 0, -1}), MatrixOrtho(-90, 90, -90, 90, 1, 300));
  CHECK(boxInView(box({80, 0, 0}, 5), ortho), "a box inside the shadow box is in");
  CHECK(!boxInView(box({120, 0, 0}, 5), ortho), "a box outside the shadow box is out");
}
}  // namespace

int main() {
  testSceneryModels();
  testLavender();
  testRiderParts({"bike_frame", "bike_wheel", "bike_pedal", "rider_body", "rider_thigh", "rider_shin", "rider_foot", 0.34f, -0.5f,
                  0.5f, 0.0125f, 0.62f, 1.8f});
  testRiderParts({"mtb_frame", "mtb_wheel", "mtb_pedal", "mtb_body", "mtb_thigh", "mtb_shin", "mtb_foot", 0.36f, -0.54f, 0.56f,
                  0.0165f, 0.66f, 1.85f});
  testBoxInView();
  if (failures) {
    std::printf("%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("models: all checks passed\n");
  return 0;
}
