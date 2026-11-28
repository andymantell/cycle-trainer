#include "meshes.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

#include "raymath.h"

Color shade(Color c, float f) {
  auto ch = [f](unsigned char v) { return (unsigned char)std::clamp(int(std::lround(v * f)), 0, 255); };
  return {ch(c.r), ch(c.g), ch(c.b), c.a};
}

bool boxInView(const BoundingBox& b, const Matrix& m, float pad) {
  // Clip-space corners; the box is out only if all eight are beyond one
  // of the six planes.
  int out[6] = {0, 0, 0, 0, 0, 0};
  for (int i = 0; i < 8; i++) {
    float x = (i & 1) ? b.max.x + pad : b.min.x - pad, y = (i & 2) ? b.max.y + pad : b.min.y - pad,
          z = (i & 4) ? b.max.z + pad : b.min.z - pad;
    float cx = m.m0 * x + m.m4 * y + m.m8 * z + m.m12, cy = m.m1 * x + m.m5 * y + m.m9 * z + m.m13,
          cz = m.m2 * x + m.m6 * y + m.m10 * z + m.m14, cw = m.m3 * x + m.m7 * y + m.m11 * z + m.m15;
    out[0] += cx < -cw, out[1] += cx > cw, out[2] += cy < -cw, out[3] += cy > cw, out[4] += cz < -cw, out[5] += cz > cw;
  }
  for (int k : out)
    if (k == 8) return false;
  return true;
}

void Soup::append(const Soup& s, Matrix m, float tint, bool sway) {
  pos.reserve(pos.size() + s.pos.size());
  col.reserve(col.size() + s.col.size());
  for (size_t i = 0; i < s.pos.size(); i++) {
    pos.push_back(Vector3Transform(s.pos[i], m));
    Color c = tint == 1.0f ? s.col[i] : shade(s.col[i], tint);
    if (sway) c.a = (unsigned char)(255 - std::clamp(int((s.pos[i].y - 0.8f) * 45), 0, 200));
    col.push_back(c);
  }
}

namespace {
std::map<std::string, Soup> gParts;
}

std::vector<std::string> partNames() {
  std::vector<std::string> names = {"barrier", "chalet", "cloud_0", "cloud_1", "cow", "marmot",
                                    "summit_arch", "camper", "gantry_red", "gantry_blue"};
  for (const char* n : {"pine_0", "pine_1", "pine_2", "tree_0", "tree_1", "tree_2", "rock_0", "rock_1", "rock_2", "bush_0",
                        "bush_1", "flowers_0", "flowers_1"}) {
    names.push_back(n);
    names.push_back(std::string(n) + "_far");
  }
  for (int i = 1; i <= 9; i++) names.push_back("marker_" + std::to_string(i));
  for (int i = 0; i < 6; i++) names.push_back("fan_" + std::to_string(i));
  return names;
}

void preloadParts() {
  for (auto& n : partNames()) gParts[n] = loadPart(n);
}

const Soup& part(const std::string& name) {
  auto it = gParts.find(name);
  if (it == gParts.end()) throw std::runtime_error("model not preloaded: " + name);
  return it->second;
}

void recolour(Soup& s, Color from, Color to) {
  for (auto& c : s.col)
    if (std::abs(c.r - from.r) < 8 && std::abs(c.g - from.g) < 8 && std::abs(c.b - from.b) < 8) c = {to.r, to.g, to.b, c.a};
}

Mesh Soup::upload() const {
  Mesh m{};
  m.vertexCount = int(pos.size());
  m.triangleCount = m.vertexCount / 3;
  m.vertices = (float*)MemAlloc(unsigned(pos.size() * 3 * sizeof(float)));
  m.colors = (unsigned char*)MemAlloc(unsigned(col.size() * 4));
  std::memcpy(m.vertices, pos.data(), pos.size() * sizeof(Vector3));
  std::memcpy(m.colors, col.data(), col.size() * 4);
  UploadMesh(&m, false);
  return m;
}

static unsigned char toSrgb(unsigned char linear) {
  float l = linear / 255.0f;
  float s = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1 / 2.4f) - 0.055f;
  return (unsigned char)std::clamp(int(std::lround(s * 255)), 0, 255);
}

Soup loadPart(const std::string& name) {
  std::string path = std::string(TRAINER_ROOT) + "/assets/models/" + name + ".glb";
  Model model = LoadModel(path.c_str());
  if (model.meshCount == 0) throw std::runtime_error("cannot load model " + path);
  Soup soup;
  for (int i = 0; i < model.meshCount; i++) {
    const Mesh& mesh = model.meshes[i];
    Color c = model.materials[model.meshMaterial[i]].maps[MATERIAL_MAP_ALBEDO].color;
    c = {toSrgb(c.r), toSrgb(c.g), toSrgb(c.b), 255};
    auto vert = [&](int k) {
      return Vector3{mesh.vertices[3 * k], mesh.vertices[3 * k + 1], mesh.vertices[3 * k + 2]};
    };
    int n = mesh.indices ? mesh.triangleCount * 3 : mesh.vertexCount;
    for (int k = 0; k + 2 < n; k += 3) {
      int a = mesh.indices ? mesh.indices[k] : k, b = mesh.indices ? mesh.indices[k + 1] : k + 1,
          d = mesh.indices ? mesh.indices[k + 2] : k + 2;
      soup.tri(vert(a), vert(b), vert(d), c);
    }
  }
  UnloadModel(model);
  return soup;
}

Soup& TiledSoup::at(Vector3 p) {
  return tiles_[{int(std::floor(p.x / size_)), int(std::floor(p.z / size_))}];
}

std::vector<Tile> TiledSoup::upload() const {
  std::vector<Tile> out;
  for (auto& [key, soup] : tiles_) {
    if (soup.pos.empty()) continue;
    BoundingBox b{{FLT_MAX, FLT_MAX, FLT_MAX}, {-FLT_MAX, -FLT_MAX, -FLT_MAX}};
    for (auto& p : soup.pos) {
      b.min = Vector3Min(b.min, p);
      b.max = Vector3Max(b.max, p);
    }
    out.push_back({soup.upload(), b});
  }
  return out;
}
