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

void Soup::append(const Soup& s, Matrix m, float tint) {
  pos.reserve(pos.size() + s.pos.size());
  for (auto& p : s.pos) pos.push_back(Vector3Transform(p, m));
  for (auto& c : s.col) col.push_back(tint == 1.0f ? c : shade(c, tint));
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
