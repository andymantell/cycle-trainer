// The land round the road: a height grid built from the road's own
// heights, cut and filled where the road passes, with hills, lakes in the
// hollows and peaks beside a summit, coloured per triangle. Round the
// block, rings of ever coarser land carry it on out to the horizon, where
// the biome's distant mountains (or the sea) fade into the haze.
//
// Building is CPU only and safe on a worker thread; upload() must run on
// the thread that owns the GL context.
#pragma once
#include <vector>

#include "course.h"
#include "landform.h"
#include "meshes.h"
#include "road.h"

class Terrain {
 public:
  Terrain(const Course& c, const Road& road);
  void upload();
  void queueUpload(UploadQueue& q);  // the same, a tile at a time
  void unload();
  std::vector<Tile> layout() const { return soup_.layout(); }  // the tiles, without the GPU
  size_t vertexCount() const;
  size_t skirtVertexCount() const;
  size_t waterVertexCount() const { return waterSoup_.pos.size(); }  // the lakes' sheet (6) and the streams
  const TiledSoup& skirtSoup() const { return skirt_; }  // CPU side, for tests

  float heightAt(float x, float z) const;    // bilinear on the grid
  float roadDistAt(float x, float z) const;  // metres from the road's centre line
  float roadSAt(float x, float z) const;     // course distance of the nearest bit of road
  float gullyAt(float x, float z) const;     // 0..1: how far down a stream's gully this is
  Vector3 normalAt(float x, float z) const;
  bool inside(float x, float z, float margin = 0) const;
  float cell() const { return cell_; }  // the grid's spacing

  Landform form;  // what the road passes through: see landform.h
  float minX, maxX, minZ, maxZ;  // the block's extent
  float baseY, peakY, waterY;
  float snowLine, treeLine;
  bool frozen = false;      // the lakes are ice
  std::vector<Tile> tiles;  // after upload()
  std::vector<Tile> skirt;  // the land beyond the block, after upload()
  // How far the land goes on past the block's edges, and the haze that
  // hides where it stops: by distance from the block's centre, the land
  // starts to fade at horizonStart and is gone by horizonEnd.
  float reach = 0, horizonStart = 0, horizonEnd = 0, centreX = 0, centreZ = 0;
  Mesh water{};             // after upload()

 private:
  int nx_, nz_;
  float cell_;
  std::vector<float> h_, d_, s_, g_;
  TiledSoup soup_{64};
  TiledSoup skirt_{1024};
  Soup waterSoup_;
  float sample(const std::vector<float>& v, float x, float z) const;
};
