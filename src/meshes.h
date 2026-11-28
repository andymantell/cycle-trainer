// Geometry plumbing: triangle soups with a colour per vertex, the models
// made in Blender loaded as soups, and big static meshes merged from them
// in tiles so the renderer can skip tiles out of view.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "raylib.h"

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
  void append(const Soup& s, Matrix m, float tint = 1.0f);
  Mesh upload() const;  // to the GPU, no indices
};

// A .glb from assets/models, with each material's base colour baked into
// the vertices (as sRGB).
Soup loadPart(const std::string& name);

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

 private:
  float size_;
  std::map<std::pair<int, int>, Soup> tiles_;
};

Color shade(Color c, float f);  // brightness multiply, clamped
