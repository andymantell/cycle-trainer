// The land round the road: a height grid built from the road's own
// heights, cut and filled where the road passes, with hills, lakes in the
// hollows and peaks beside a summit, coloured per triangle, and finished
// as a diorama block with layered earth sides on a wooden plinth.
//
// Building is CPU only and safe on a worker thread; upload() must run on
// the thread that owns the GL context.
#pragma once
#include <vector>

#include "course.h"
#include "meshes.h"
#include "road.h"

class Terrain {
 public:
  Terrain(const Course& c, const Road& road);
  void upload();
  void queueUpload(UploadQueue& q);  // the same, a tile at a time
  void unload();
  size_t vertexCount() const;

  float heightAt(float x, float z) const;    // bilinear on the grid
  float roadDistAt(float x, float z) const;  // metres from the road's centre line
  Vector3 normalAt(float x, float z) const;
  bool inside(float x, float z, float margin = 0) const;

  float minX, maxX, minZ, maxZ;  // the block's extent
  float baseY, peakY, waterY;
  float snowLine, treeLine;
  bool frozen = false;      // the lakes are ice
  std::vector<Tile> tiles;  // after upload()
  Mesh water{};             // after upload()

 private:
  int nx_, nz_;
  float cell_;
  std::vector<float> h_, d_;
  TiledSoup soup_{64};
  Soup waterSoup_;
  float sample(const std::vector<float>& v, float x, float z) const;
};
