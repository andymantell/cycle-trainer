// A multisampled stand-in for the scene's render target: the lit scene is
// drawn into it, then resolved (each pixel's samples averaged) into the
// ordinary scene texture the blur and composite read. Smooths the edges
// that shimmer as the camera moves, which FXAA alone can't hold still.
// raylib's render textures can't be multisampled, so this is plain GL.
#pragma once
#include "raylib.h"

class MsaaTarget {
 public:
  // False (and nothing held) if the driver won't make one; samples 0 or 1
  // is "none" and also false.
  bool load(int width, int height, int samples);
  void unload();
  bool on() const { return fbo_ != 0; }
  int samples() const { return samples_; }  // what the driver actually gave
  // For BeginTextureMode: the framebuffer and its size (no texture of its own).
  RenderTexture2D target() const;
  // Average the samples into `dst` (a render texture of the same size).
  void resolve(const RenderTexture2D& dst) const;

 private:
  unsigned fbo_ = 0, color_ = 0, depth_ = 0;
  int w_ = 0, h_ = 0, samples_ = 0;
};
