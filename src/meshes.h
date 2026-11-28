// Geometry plumbing: triangle soups with a colour per vertex, the models
// made in Blender loaded as soups, and big static meshes merged from them
// in tiles so the renderer can skip tiles out of view.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "raylib.h"
#include "upload_queue.h"

struct Soup {
  std::vector<Vector3> pos;  // three per triangle
  std::vector<Color> col;    // one per vertex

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
// the vertices (as sRGB). Needs the GL context (raylib's loader uploads).
Soup loadPart(const std::string& name);

// Every model the scenery uses, loaded once on the main thread; part()
// is then safe from any thread.
void preloadParts();
const Soup& part(const std::string& name);
bool hasPart(const std::string& name);  // whether there is such a model

// Swap one baked colour for another (within a small tolerance).
void recolour(Soup& s, Color from, Color to);

struct Tile {
  Mesh mesh;
  BoundingBox box;
};

// Static geometry bucketed into square tiles of `size` metres.
class TiledSoup {
 public:
  explicit TiledSoup(float size) : size_(size) {}
  Soup& at(Vector3 p);  // the tile that holds p
  std::vector<Tile> upload() const;
  // Size `out` to one tile per non-empty soup now, and queue each tile's
  // upload. `out` must not be resized until the queue has run.
  void queueUpload(std::vector<Tile>& out, UploadQueue& q) const;
  size_t vertexCount() const;
  const std::map<std::pair<int, int>, Soup>& soups() const { return tiles_; }

 private:
  float size_;
  std::map<std::pair<int, int>, Soup> tiles_;
};

// Whether any of a box (grown by pad) could be on screen under a combined
// view-projection matrix (raymath's MatrixMultiply(view, projection)).
// Never says no to a box that is in view; it may say yes to one just out.
bool boxInView(const BoundingBox& box, const Matrix& viewProj, float pad = 0);

Color shade(Color c, float f);  // brightness multiply, clamped
