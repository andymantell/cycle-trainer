#include "meshes.h"

#include <algorithm>
#include <array>
#include <set>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

#include "cgltf.h"
#include "paths.h"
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

static void grow(BoundingBox& b, const Soup& s) {
  for (auto& p : s.pos) {
    b.min = Vector3Min(b.min, p);
    b.max = Vector3Max(b.max, p);
  }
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
struct Part {
  Soup full, far, farFoliage;
  float size = 0;
};
std::map<std::string, Part> gParts;
}

void preloadParts() {
  // Every model in assets/models: the scenery of all the biomes.
  std::string dir = dataRoot() + "/assets/models";
  FilePathList files = LoadDirectoryFilesEx(dir.c_str(), ".glb", false);
  for (unsigned i = 0; i < files.count; i++) {
    std::string name = GetFileNameWithoutExt(files.paths[i]);
    Part& p = gParts[name];
    p.full = loadPart(name);
    p.far = simplify(p.full, kFarKeep);
    p.farFoliage = foliageStandIn(p.full);
    if (p.farFoliage.pos.size() >= p.far.pos.size()) p.farFoliage = p.far;
    BoundingBox b{{FLT_MAX, FLT_MAX, FLT_MAX}, {-FLT_MAX, -FLT_MAX, -FLT_MAX}};
    grow(b, p.full);
    Vector3 e = Vector3Subtract(b.max, b.min);
    p.size = std::max({e.x, e.y, e.z});
  }
  UnloadDirectoryFiles(files);
}

bool hasPart(const std::string& name) { return gParts.count(name) > 0; }

static const Part& findPart(const std::string& name) {
  auto it = gParts.find(name);
  if (it == gParts.end()) throw std::runtime_error("model not preloaded: " + name);
  return it->second;
}
const Soup& part(const std::string& name) { return findPart(name).full; }
const Soup& partFar(const std::string& name, bool foliage) {
  const Part& p = findPart(name);
  return foliage ? p.farFoliage : p.far;
}
float partSize(const std::string& name) { return findPart(name).size; }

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
  if (!nrm.empty() && nrm.size() == pos.size()) {
    m.normals = (float*)MemAlloc(unsigned(nrm.size() * 3 * sizeof(float)));
    std::memcpy(m.normals, nrm.data(), nrm.size() * sizeof(Vector3));
  }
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
  // Read with cgltf (built into raylib) rather than LoadModel, which
  // uploads to the GPU: this way loading needs no GL context, so it works
  // on any thread and in the tests. The same result as LoadModel: every
  // node's triangles in world space, each primitive coloured by its
  // material's base colour.
  std::string path = dataRoot() + "/assets/models/" + name + ".glb";
  cgltf_options opts{};
  cgltf_data* data = nullptr;
  if (cgltf_parse_file(&opts, path.c_str(), &data) != cgltf_result_success)
    throw std::runtime_error("cannot load model " + path);
  if (cgltf_load_buffers(&opts, data, path.c_str()) != cgltf_result_success) {
    cgltf_free(data);
    throw std::runtime_error("cannot load model buffers " + path);
  }
  Soup soup;
  for (cgltf_size i = 0; i < data->nodes_count; i++) {
    const cgltf_node* node = &data->nodes[i];
    if (!node->mesh) continue;
    float w[16];
    cgltf_node_transform_world(node, w);
    Matrix m{w[0], w[4], w[8], w[12], w[1], w[5], w[9], w[13], w[2], w[6], w[10], w[14], w[3], w[7], w[11], w[15]};
    for (cgltf_size p = 0; p < node->mesh->primitives_count; p++) {
      const cgltf_primitive& prim = node->mesh->primitives[p];
      if (prim.type != cgltf_primitive_type_triangles) continue;
      const cgltf_accessor* posAcc = nullptr;
      for (cgltf_size a = 0; a < prim.attributes_count; a++)
        if (prim.attributes[a].type == cgltf_attribute_type_position) posAcc = prim.attributes[a].data;
      if (!posAcc) continue;
      Color c{255, 255, 255, 255};
      if (prim.material && prim.material->has_pbr_metallic_roughness) {
        const float* f = prim.material->pbr_metallic_roughness.base_color_factor;
        c = {(unsigned char)(f[0] * 255), (unsigned char)(f[1] * 255), (unsigned char)(f[2] * 255), 255};
      }
      c = {toSrgb(c.r), toSrgb(c.g), toSrgb(c.b), 255};
      auto vert = [&](cgltf_size k) {
        float v[3] = {0, 0, 0};
        cgltf_accessor_read_float(posAcc, k, v, 3);
        return Vector3Transform({v[0], v[1], v[2]}, m);
      };
      cgltf_size n = prim.indices ? prim.indices->count : posAcc->count;
      auto idx = [&](cgltf_size k) { return prim.indices ? cgltf_accessor_read_index(prim.indices, k) : k; };
      for (cgltf_size k = 0; k + 2 < n; k += 3) soup.tri(vert(idx(k)), vert(idx(k + 1)), vert(idx(k + 2)), c);
    }
  }
  cgltf_free(data);
  return soup;
}


Soup& TiledSoup::at(Vector3 p) {
  return tiles_[{int(std::floor(p.x / size_)), int(std::floor(p.z / size_))}].near;
}

Soup& TiledSoup::farAt(Vector3 p) {
  return tiles_[{int(std::floor(p.x / size_)), int(std::floor(p.z / size_))}].far;
}

std::vector<Tile> TiledSoup::upload() const {
  std::vector<Tile> out;
  UploadQueue q;
  queueUpload(out, q);
  q.run(0);
  return out;
}

void TiledSoup::queueUpload(std::vector<Tile>& out, UploadQueue& q, bool withNear) const {
  size_t n = 0;
  for (auto& kv : tiles_) n += kv.second.near.pos.empty() && kv.second.far.pos.empty() ? 0 : 1;
  Tile blank;
  blank.box = {{FLT_MAX, FLT_MAX, FLT_MAX}, {-FLT_MAX, -FLT_MAX, -FLT_MAX}};
  blank.lod = lod_;
  out.assign(n, blank);
  size_t i = 0;
  // A job per layer, so each stays inside a frame's upload budget.
  for (auto& kv : tiles_) {
    const Layers& l = kv.second;
    if (l.near.pos.empty() && l.far.pos.empty()) continue;
    Tile* t = &out[i++];
    if (!l.near.pos.empty()) t->nearSrc = &l.near;
    if (!l.near.pos.empty() && withNear)
      q.add(long(l.near.pos.size()), [&l, t] {
        grow(t->box, l.near);
        t->mesh = l.near.upload();
      });
    if (!l.far.pos.empty() || !withNear)
      q.add(long(l.far.pos.size()), [&l, t, withNear] {
        if (!withNear) grow(t->box, l.near);
        grow(t->box, l.far);
        if (!l.far.pos.empty()) t->far = l.far.upload();
      });
  }
}

std::vector<Tile> TiledSoup::layout() const {
  std::vector<Tile> out;
  for (auto& kv : tiles_) {
    const Layers& l = kv.second;
    if (l.near.pos.empty() && l.far.pos.empty()) continue;
    Tile t;
    t.box = {{FLT_MAX, FLT_MAX, FLT_MAX}, {-FLT_MAX, -FLT_MAX, -FLT_MAX}};
    grow(t.box, l.near);
    grow(t.box, l.far);
    t.lod = lod_;
    t.mesh.vertexCount = int(l.near.pos.size());
    t.far.vertexCount = int(l.far.pos.size());
    if (!l.near.pos.empty()) t.nearSrc = &l.near;
    out.push_back(t);
  }
  return out;
}

void unloadTiles(std::vector<Tile>& tiles) {
  for (auto& t : tiles) {
    if (t.mesh.vboId) UnloadMesh(t.mesh);
    if (t.far.vboId) UnloadMesh(t.far);
  }
  tiles.clear();
}

size_t TiledSoup::nearVertexCount() const {
  size_t n = 0;
  for (auto& kv : tiles_) n += kv.second.near.pos.size();
  return n;
}

size_t TiledSoup::farVertexCount() const {
  size_t n = 0;
  for (auto& kv : tiles_) n += kv.second.far.pos.size();
  return n;
}

size_t TiledSoup::vertexCount() const { return nearVertexCount() + farVertexCount(); }

Soup foliageStandIn(const Soup& s) {
  // Pieces by colour, with near colours (a pine's tiers, a crown's light
  // and dark sides) merged into one: trunk and crown, mostly.
  struct Piece {
    std::vector<size_t> tris;
    Color col;  // the colour of the most triangle area
    float area = 0;
    std::map<unsigned, float> byColour;
  };
  std::vector<Piece> pieces;
  for (size_t i = 0; i + 2 < s.pos.size(); i += 3) {
    Color c = s.col[i];
    float a = Vector3Length(Vector3CrossProduct(Vector3Subtract(s.pos[i + 1], s.pos[i]), Vector3Subtract(s.pos[i + 2], s.pos[i]))) / 2;
    Piece* into = nullptr;
    for (auto& p : pieces) {
      // Distance to the piece's first colour, so a piece can't drift.
      Color k = p.col;
      int d = std::abs(c.r - k.r) + std::abs(c.g - k.g) + std::abs(c.b - k.b);
      if (d < 90) into = &p;
    }
    if (!into) {
      pieces.push_back({});
      into = &pieces.back();
      into->col = c;
    }
    into->tris.push_back(i);
    into->area += a;
    into->byColour[unsigned(c.r) << 16 | unsigned(c.g) << 8 | c.b] += a;
  }
  // Thin pieces (a trunk, a stalk) are dropped, and the biggest piece
  // reaches down to the ground in their place: from where the stand-in is
  // seen, a trunk is a pixel wide, and the taper reads as one.
  BoundingBox all{{FLT_MAX, FLT_MAX, FLT_MAX}, {-FLT_MAX, -FLT_MAX, -FLT_MAX}};
  grow(all, s);
  float wide = std::max(all.max.x - all.min.x, all.max.z - all.min.z);
  auto boxOf = [&](const Piece& p) {
    BoundingBox b{{FLT_MAX, FLT_MAX, FLT_MAX}, {-FLT_MAX, -FLT_MAX, -FLT_MAX}};
    for (size_t i : p.tris)
      for (int k = 0; k < 3; k++) b.min = Vector3Min(b.min, s.pos[i + k]), b.max = Vector3Max(b.max, s.pos[i + k]);
    return b;
  };
  auto thin = [&](const Piece& p) {
    BoundingBox b = boxOf(p);
    return std::max(b.max.x - b.min.x, b.max.z - b.min.z) < 0.25f * wide;
  };
  const Piece* biggest = nullptr;
  for (auto& p : pieces)
    if (!thin(p) && (!biggest || p.area > biggest->area)) biggest = &p;
  Soup out;
  for (auto& p : pieces) {
    if (biggest && thin(p)) continue;
    unsigned best = 0;
    float most = -1;
    for (auto& [k, a] : p.byColour)
      if (a > most) most = a, best = k;
    Color c{(unsigned char)(best >> 16), (unsigned char)(best >> 8), (unsigned char)best, 255};
    // A double pyramid in the piece's box, widest where the piece is.
    BoundingBox b{{FLT_MAX, FLT_MAX, FLT_MAX}, {-FLT_MAX, -FLT_MAX, -FLT_MAX}};
    for (size_t i : p.tris)
      for (int k = 0; k < 3; k++) b.min = Vector3Min(b.min, s.pos[i + k]), b.max = Vector3Max(b.max, s.pos[i + k]);
    float cx = (b.min.x + b.max.x) / 2, cz = (b.min.z + b.max.z) / 2, hx = (b.max.x - b.min.x) / 2, hz = (b.max.z - b.min.z) / 2;
    float wide = -1, ye = (b.min.y + b.max.y) / 2;
    for (size_t i : p.tris)
      for (int k = 0; k < 3; k++) {
        Vector3 v = s.pos[i + k];
        float r = std::max(hx > 0 ? std::fabs(v.x - cx) / hx : 0.0f, hz > 0 ? std::fabs(v.z - cz) / hz : 0.0f);
        if (r > wide + 1e-4f) wide = r, ye = v.y;
      }
    // Not right at the bottom or top, or it's a flat cone.
    float h = b.max.y - b.min.y;
    ye = std::clamp(ye, b.min.y + 0.15f * h, b.max.y - 0.15f * h);
    Vector3 top{cx, b.max.y, cz}, bottom{cx, &p == biggest ? all.min.y : b.min.y, cz};
    Vector3 ring[4] = {{cx + hx, ye, cz}, {cx, ye, cz + hz}, {cx - hx, ye, cz}, {cx, ye, cz - hz}};
    for (int k = 0; k < 4; k++) {
      out.tri(top, ring[k], ring[(k + 1) % 4], c);
      out.tri(bottom, ring[(k + 1) % 4], ring[k], c);
    }
  }
  return out;
}

Soup simplify(const Soup& s, float keep) {
  // Group the triangles by colour: each group is one piece of the model.
  std::map<unsigned, std::vector<size_t>> groups;
  for (size_t i = 0; i + 2 < s.pos.size(); i += 3) {
    Color c = s.col[i];
    groups[unsigned(c.r) << 16 | unsigned(c.g) << 8 | c.b].push_back(i);
  }
  auto pieces = [](const Soup& x) {
    std::set<unsigned> c;
    for (auto& k : x.col) c.insert(unsigned(k.r) << 16 | unsigned(k.g) << 8 | k.b);
    return c.size();
  };
  size_t want = std::max<size_t>(1, size_t(std::lround(float(s.pos.size() / 3) * keep)));
  // Snap each piece to a grid of g cells across its own box, the finest g
  // that brings the whole model within `want` triangles.
  auto build = [&](int g) {
    Soup out;
    for (auto& [key, tris] : groups) {
      BoundingBox b{{FLT_MAX, FLT_MAX, FLT_MAX}, {-FLT_MAX, -FLT_MAX, -FLT_MAX}};
      for (size_t i : tris)
        for (int k = 0; k < 3; k++) b.min = Vector3Min(b.min, s.pos[i + k]), b.max = Vector3Max(b.max, s.pos[i + k]);
      Vector3 ext = Vector3Subtract(b.max, b.min);
      auto cellOf = [&](Vector3 p) {
        auto axis = [g](float v, float lo, float e) { return e <= 1e-6f ? 0 : std::min(g - 1, int((v - lo) / e * float(g))); };
        return std::array<int, 3>{axis(p.x, b.min.x, ext.x), axis(p.y, b.min.y, ext.y), axis(p.z, b.min.z, ext.z)};
      };
      // Each cell's vertex is the mean of the corners that fall in it.
      std::map<std::array<int, 3>, std::pair<Vector3, int>> cells;
      for (size_t i : tris)
        for (int k = 0; k < 3; k++) {
          auto& c = cells[cellOf(s.pos[i + k])];
          c.first = Vector3Add(c.first, s.pos[i + k]);
          c.second++;
        }
      auto at = [&](const std::array<int, 3>& c) {
        auto& v = cells[c];
        return Vector3Scale(v.first, 1.0f / float(v.second));
      };
      std::set<std::array<std::array<int, 3>, 3>> seen;
      for (size_t i : tris) {
        std::array<std::array<int, 3>, 3> t{cellOf(s.pos[i]), cellOf(s.pos[i + 1]), cellOf(s.pos[i + 2])};
        if (t[0] == t[1] || t[1] == t[2] || t[0] == t[2]) continue;  // collapsed
        auto key3 = t;
        std::sort(key3.begin(), key3.end());
        if (!seen.insert(key3).second) continue;  // the same triangle again
        Color c = s.col[i];
        c.a = 255;
        out.tri(at(t[0]), at(t[1]), at(t[2]), c);
      }
    }
    return out;
  };
  // Coarser grids until it's small enough, but never so coarse that a
  // piece vanishes altogether: then the grid before it.
  Soup best = build(12);
  for (int g = 11; g >= 1 && best.pos.size() / 3 > want; g--) {
    Soup next = build(g);
    if (pieces(next) < groups.size()) break;
    best = std::move(next);
  }
  return best;
}
