// The mountain the road climbs: a height grid built round the road, cut
// and filled where the road passes, coloured per triangle (grass, rock,
// snow, gravel), and finished as a diorama block with layered earth sides
// on a wooden plinth.
#pragma once
#include <vector>

#include "course.h"
#include "meshes.h"
#include "road.h"

class Terrain {
 public:
  Terrain(const Course& c, const Road& road);

  float heightAt(float x, float z) const;    // bilinear on the grid
  float roadDistAt(float x, float z) const;  // metres from the road's centre line
  Vector3 normalAt(float x, float z) const;
  bool inside(float x, float z, float margin = 0) const;

  float minX, maxX, minZ, maxZ;  // the block's extent
  float baseY;                   // bottom of the block
  float peakY;                   // highest point
  float waterY() const { return waterY_; }
  std::vector<Tile> tiles;       // the drawable mesh

 private:
  int nx_, nz_;
  float cell_, waterY_ = 0;
  std::vector<float> h_, d_;
  float sample(const std::vector<float>& v, float x, float z) const;
};
