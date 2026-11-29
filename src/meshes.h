// Geometry plumbing: triangle soups with a colour per vertex, the models
// made in Blender loaded as soups, and big static meshes merged from them
// in tiles so the renderer can skip tiles out of view.
#pragma once
#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "raylib.h"
#include "upload_queue.h"

struct Soup {
  std::vector<Vector3> pos;  // three per triangle
  std::vector<Color> col;    // one per vertex
  // A normal per vertex, or none (empty): then the shader takes each
  // triangle's own facing, for the flat low-poly look. Only the land has
  // them, and only with smooth shading on (see Terrain).
  std::vector<Vector3> nrm;

  void tri(Vector3 a, Vector3 b, Vector3 c, Color k) {
    pos.insert(pos.end(), {a, b, c});
    col.insert(col.end(), {k, k, k});
  }
  void quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color k) {
    tri(a, b, c, k);
    tri(a, c, d, k);
  }
  // Append a transformed copy. With sway, each vertex's alpha carries how
  // much the wind moves it (by its height in the model), for the shader.
  void append(const Soup& s, Matrix m, float tint = 1.0f, bool sway = false);
  Mesh upload() const;  // to the GPU, no indices
  // Queue the upload instead; `out` is filled when the job runs, so it must
  // stay put (and this soup alive) until then.
  void queueUpload(Mesh& out, UploadQueue& q) const;
};

// A .glb from assets/models, with each material's base colour baked into
// the vertices (as sRGB). Plain file reading: no GL context needed.
Soup loadPart(const std::string& name);

// A cheaper copy of a soup for seeing from far off: each colour's piece
// (trunk, canopy, roof...) is snapped to a coarse grid of its own and the
// triangles that collapse are dropped, so each piece keeps its rough
// shape and colour. `keep` is the share of triangles to aim for.
Soup simplify(const Soup& s, float keep);

// A cheaper stand-in still for trees and bushes seen from far off: each
// piece (colours close together count as one: a pine's tiers, a crown's
// shades) becomes a double pyramid filling its box, widest where the
// piece is widest, in the piece's main colour. Thin pieces (a trunk) are
// left out and the biggest piece tapers to the ground instead: a tree is
// 8 triangles.
Soup foliageStandIn(const Soup& s);

// Every model the scenery uses, loaded once before any stage is built;
// part() and partFar() are then safe from any thread.
void preloadParts();
const Soup& part(const std::string& name);
bool hasPart(const std::string& name);  // whether there is such a model
// The model's far stand-in: simplify(part, kFarKeep), or for foliage
// foliageStandIn (or the simplified one, if that's smaller). No sway.
const Soup& partFar(const std::string& name, bool foliage = false);
float partSize(const std::string& name);  // its largest dimension, metres

// Level of detail. Far stand-ins keep this share of a model's triangles;
// a placed model smaller than kFarMinSize gets none (a flower, a pebble:
// a pixel or less from where the far layer is seen). Tiles closer to the
// camera than kLodDistance draw full detail. The camera's field of view is
// narrow (18 degrees), so at 800 m a 10 m tree is still ~40 px tall on a
// 1080p screen; past that the stand-ins read the same.
constexpr float kFarKeep = 0.1f;
constexpr float kFarMinSize = 2.0f;
constexpr float kLodDistance = 800;

// Swap one baked colour for another (within a small tolerance).
void recolour(Soup& s, Color from, Color to);

struct Tile {
  Mesh mesh{};  // full detail; empty while it isn't streamed in, or where the budget left the tile far-only
  Mesh far{};   // the far stand-ins (scenery only)
  BoundingBox box{};  // round both layers
  bool lod = false;  // has a far layer; without one (the land) `mesh` serves every distance
  // Where `mesh` comes from when full detail is streamed in round the
  // rider rather than sent with the rest (see Stage::streamNear); null if
  // the tile has none.
  const Soup* nearSrc = nullptr;
  // What to draw, close up or from far off; null for nothing.
  const Mesh* pick(bool close) const {
    if (!lod) return mesh.vertexCount ? &mesh : nullptr;
    if (close && mesh.vertexCount) return &mesh;
    return far.vertexCount ? &far : nullptr;
  }
};

// Static geometry bucketed into square tiles of `size` metres.
//
// With lod on, each tile has two layers: full detail (at) and the far
// stand-ins (farAt), and trimNear() can drop the full detail of the tiles
// furthest from the road to keep a stage inside a vertex budget.
class TiledSoup {
 public:
  explicit TiledSoup(float size, bool lod = false) : size_(size), lod_(lod) {}
  Soup& at(Vector3 p);     // the tile that holds p
  Soup& farAt(Vector3 p);  // its far layer (lod only)
  // Keep full detail for the tiles nearest the road, nearest first: all
  // of those within minDist metres of it (by roadDist(x, z)), then more
  // while each is within maxDist and the full detail kept stays within
  // `budget` vertices; drop it from the rest. Returns the distance from
  // the road within which every tile kept its full detail.
  template <class F>
  float trimNear(long budget, float minDist, float maxDist, F roadDist);
  std::vector<Tile> upload() const;
  // Size `out` to one tile per non-empty soup now, and queue each tile's
  // upload. `out` must not be resized until the queue has run. withNear
  // false leaves full detail out (each tile's nearSrc says where it is),
  // for streaming in later.
  void queueUpload(std::vector<Tile>& out, UploadQueue& q, bool withNear = true) const;
  // The tiles as upload() would make them, with their boxes and vertex
  // counts but nothing on the GPU: for counting what a view would draw.
  std::vector<Tile> layout() const;
  size_t vertexCount() const;      // both layers
  size_t nearVertexCount() const;  // full detail only
  size_t farVertexCount() const;
  // Each tile's full-detail soup (the only layer, without lod).
  std::vector<const Soup*> soups() const {
    std::vector<const Soup*> out;
    for (auto& kv : tiles_) out.push_back(&kv.second.near);
    return out;
  }
  std::vector<Soup*> soups() {
    std::vector<Soup*> out;
    for (auto& kv : tiles_) out.push_back(&kv.second.near);
    return out;
  }

 private:
  struct Layers {
    Soup near, far;
  };
  float size_;
  bool lod_;
  std::map<std::pair<int, int>, Layers> tiles_;
};

// Whether any of a box (grown by pad) could be on screen under a combined
// view-projection matrix (raymath's MatrixMultiply(view, projection)).
// Never says no to a box that is in view; it may say yes to one just out.
bool boxInView(const BoundingBox& box, const Matrix& viewProj, float pad = 0);

template <class F>
float TiledSoup::trimNear(long budget, float minDist, float maxDist, F roadDist) {
  // Each tile's distance from the road: the nearest of a few points across it.
  std::vector<std::pair<float, Soup*>> order;
  for (auto& [key, l] : tiles_) {
    if (l.near.pos.empty()) continue;
    float d = 1e9f;
    for (int i = 0; i <= 4; i++)
      for (int j = 0; j <= 4; j++) d = std::min(d, float(roadDist((float(key.first) + i / 4.0f) * size_, (float(key.second) + j / 4.0f) * size_)));
    order.push_back({d, &l.near});
  }
  std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.first < b.first; });
  long kept = 0;
  float reach = maxDist;  // where the first tile without full detail is
  bool full = false;
  for (auto& [d, soup] : order) {
    long n = long(soup->pos.size());
    if (d <= minDist || (!full && d <= maxDist && kept + n <= budget)) {
      kept += n;
      continue;
    }
    if (!full) reach = std::min(d, maxDist);
    full = true;  // past this tile, none: full detail is one unbroken patch round the road
    *soup = Soup{};
  }
  return reach;
}

void unloadTiles(std::vector<Tile>& tiles);  // frees both layers, empties the list

Color shade(Color c, float f);  // brightness multiply, clamped
