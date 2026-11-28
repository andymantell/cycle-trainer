#include "meshes.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

#include "paths.h"
#include "raymath.h"

Color shade(Color c, float f) {
  auto ch = [f](unsigned char v) { return (unsigned char)std::clamp(int(std::lround(v * f)), 0, 255); };
  return {ch(c.r), ch(c.g), ch(c.b), c.a};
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

void preloadParts() {
  // Every model in assets/models: the scenery of all the biomes.
  std::string dir = dataRoot() + "/assets/models";
  FilePathList files = LoadDirectoryFilesEx(dir.c_str(), ".glb", false);
  for (unsigned i = 0; i < files.count; i++) {
    std::string name = GetFileNameWithoutExt(files.paths[i]);
    gParts[name] = loadPart(name);
  }
  UnloadDirectoryFiles(files);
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

void Soup::queueUpload(Mesh& out, UploadQueue& q) const {
  q.add(long(pos.size()), [this, &out] { out = upload(); });
}

static unsigned char toSrgb(unsigned char linear) {
  float l = linear / 255.0f;
  float s = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1 / 2.4f) - 0.055f;
  return (unsigned char)std::clamp(int(std::lround(s * 255)), 0, 255);
}

Soup loadPart(const std::string& name) {
  std::string path = dataRoot() + "/assets/models/" + name + ".glb";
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
  UploadQueue q;
  queueUpload(out, q);
  q.run(0);
  return out;
}

void TiledSoup::queueUpload(std::vector<Tile>& out, UploadQueue& q) const {
  size_t n = 0;
  for (auto& kv : tiles_) n += kv.second.pos.empty() ? 0 : 1;
  out.assign(n, Tile{});
  size_t i = 0;
  for (auto& kv : tiles_) {
    const Soup& soup = kv.second;
    if (soup.pos.empty()) continue;
    Tile* t = &out[i++];
    q.add(long(soup.pos.size()), [&soup, t] {
      BoundingBox b{{FLT_MAX, FLT_MAX, FLT_MAX}, {-FLT_MAX, -FLT_MAX, -FLT_MAX}};
      for (auto& p : soup.pos) {
        b.min = Vector3Min(b.min, p);
        b.max = Vector3Max(b.max, p);
      }
      *t = {soup.upload(), b};
    });
  }
}

size_t TiledSoup::vertexCount() const {
  size_t n = 0;
  for (auto& kv : tiles_) n += kv.second.pos.size();
  return n;
}
