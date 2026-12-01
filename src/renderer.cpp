#include "renderer.h"

#include <algorithm>
#include <string>
#include <utility>

#include "paths.h"
#include "raymath.h"
#include "rlgl.h"

namespace {

std::string shaderPath(const char* name) { return dataRoot() + "/shaders/" + name; }

RenderTexture2D loadShadowTarget(int size) {
  RenderTexture2D t{};
  t.id = rlLoadFramebuffer();
  rlEnableFramebuffer(t.id);
  // A small colour attachment as well as the depth, for drivers that won't
  // complete a depth-only framebuffer.
  t.texture.id = rlLoadTexture(nullptr, size, size, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE, 1);
  t.texture.width = t.texture.height = size;
  t.texture.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;
  t.texture.mipmaps = 1;
  t.depth.id = rlLoadTextureDepth(size, size, false);
  t.depth.width = t.depth.height = size;
  t.depth.format = 19;  // DEPTH_COMPONENT_24BIT
  t.depth.mipmaps = 1;
  rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
  rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
  if (!rlFramebufferComplete(t.id)) TraceLog(LOG_WARNING, "shadow framebuffer is not complete");
  rlDisableFramebuffer();
  return t;
}

void set3(Shader s, int loc, Vector3 v) { SetShaderValue(s, loc, &v, SHADER_UNIFORM_VEC3); }
void set1(Shader s, int loc, float v) { SetShaderValue(s, loc, &v, SHADER_UNIFORM_FLOAT); }
Vector3 rgb(Color c) { return {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f}; }

void setMatrixLocs(Shader& s) {
  s.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(s, "matModel");
  s.locs[SHADER_LOC_MATRIX_VIEW] = GetShaderLocation(s, "matView");
  s.locs[SHADER_LOC_MATRIX_PROJECTION] = GetShaderLocation(s, "matProjection");
}
}  // namespace

bool Renderer::init(int width, int height, int shadowMap, float scale, int msaa) {
  problem_.clear();
  shadowSize_ = shadowMap;
  scale_ = scale;
  msaaWanted_ = msaa;
  worldShader_ = LoadShader(shaderPath("world.vs").c_str(), shaderPath("world.fs").c_str());
  depthShader_ = LoadShader(shaderPath("depth.vs").c_str(), shaderPath("depth.fs").c_str());
  blur_ = LoadShader(nullptr, shaderPath("blur.fs").c_str());
  comp_ = LoadShader(nullptr, shaderPath("composite.fs").c_str());
  // raylib hands back its own plain shader when one of ours won't compile
  // or link, and carries on; so would we, drawing nonsense.
  const std::pair<const char*, Shader> shaders[] = {
      {"world", worldShader_}, {"depth", depthShader_}, {"blur", blur_}, {"composite", comp_}};
  for (auto& [name, s] : shaders)
    if (s.id == 0 || s.id == rlGetShaderIdDefault()) problem_ += std::string(problem_.empty() ? "" : ", ") + "the " + name + " shader";
  if (!problem_.empty()) return false;
  setMatrixLocs(worldShader_);
  locLightVP_ = GetShaderLocation(worldShader_, "lightVP");
  locSunDir_ = GetShaderLocation(worldShader_, "sunDir");
  locSunColor_ = GetShaderLocation(worldShader_, "sunColor");
  locSky_ = GetShaderLocation(worldShader_, "skyColor");
  locGround_ = GetShaderLocation(worldShader_, "groundColor");
  locFog_ = GetShaderLocation(worldShader_, "fogColor");
  locFogStart_ = GetShaderLocation(worldShader_, "fogStart");
  locFogEnd_ = GetShaderLocation(worldShader_, "fogEnd");
  locCam_ = GetShaderLocation(worldShader_, "camPos");
  locShadowTexel_ = GetShaderLocation(worldShader_, "shadowTexel");
  locBias_ = GetShaderLocation(worldShader_, "biasUnit");
  locGlow_ = GetShaderLocation(worldShader_, "glow");
  locWater_ = GetShaderLocation(worldShader_, "water");
  locGhost_ = GetShaderLocation(worldShader_, "ghost");
  locPeek_ = GetShaderLocation(worldShader_, "peek");
  locSmooth_ = GetShaderLocation(worldShader_, "smoothShade");
  locTime_ = GetShaderLocation(worldShader_, "time");
  locHorizon_ = GetShaderLocation(worldShader_, "horizon");
  setHorizon({0, 0}, 1e9f, 2e9f);
  setMatrixLocs(depthShader_);
  locDepthTime_ = GetShaderLocation(depthShader_, "time");
  locStep_ = GetShaderLocation(blur_, "step");
  locTexel_ = GetShaderLocation(comp_, "texel");
  locFocus_ = GetShaderLocation(comp_, "focusY");
  locBand_ = GetShaderLocation(comp_, "bandHalf");
  locFade_ = GetShaderLocation(comp_, "fade");
  locBlurTex_ = GetShaderLocation(comp_, "blurTex");

  world = LoadMaterialDefault();
  world.shader = worldShader_;
  depth_ = LoadMaterialDefault();
  depth_.shader = depthShader_;
  shadow_ = loadShadowTarget(shadowSize_);
  int slot = 10;
  SetShaderValue(worldShader_, GetShaderLocation(worldShader_, "shadowMap"), &slot, SHADER_UNIFORM_INT);
  resize(width, height);

  rlEnableFramebuffer(shadow_.id);
  bool shadowOk = shadow_.id != 0 && rlFramebufferComplete(shadow_.id);
  rlDisableFramebuffer();
  if (!shadowOk) problem_ += std::string(problem_.empty() ? "" : ", ") + "the shadow map";
  if (scene_.id == 0 || halfA_.id == 0 || halfB_.id == 0) problem_ += std::string(problem_.empty() ? "" : ", ") + "the off-screen picture";
  return problem_.empty();
}

void Renderer::resize(int width, int height) {
  int w = std::max(2, int(float(width) * scale_ + 0.5f)), h = std::max(2, int(float(height) * scale_ + 0.5f));
  screenW_ = width;
  screenH_ = height;
  if (w == w_ && h == h_) return;
  // A card that can't multisample (or not this big) goes without: FXAA alone.
  if (msaaWanted_ > 1) msaa_.load(w, h, msaaWanted_);
  if (w_ > 0) {
    UnloadRenderTexture(scene_);
    UnloadRenderTexture(halfA_);
    UnloadRenderTexture(halfB_);
  }
  w_ = w;
  h_ = h;
  scene_ = LoadRenderTexture(w_, h_);
  halfA_ = LoadRenderTexture(w_ / 2, h_ / 2);
  halfB_ = LoadRenderTexture(w_ / 2, h_ / 2);
  for (auto* t : {&scene_, &halfA_, &halfB_}) {
    SetTextureFilter(t->texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(t->texture, TEXTURE_WRAP_CLAMP);
  }
}

bool Renderer::setQuality(int shadowMap, float scale, int msaa) {
  bool ok = true;
  if (msaa != msaaWanted_) {
    msaaWanted_ = msaa;
    if (msaa > 1 && w_ > 0) msaa_.load(w_, h_, msaa);
    else msaa_.unload();
  }
  if (shadowMap != shadowSize_) {
    RenderTexture2D t = loadShadowTarget(shadowMap);
    rlEnableFramebuffer(t.id);
    ok = t.id != 0 && rlFramebufferComplete(t.id);
    rlDisableFramebuffer();
    if (ok) {
      rlUnloadFramebuffer(shadow_.id);
      rlUnloadTexture(shadow_.texture.id);
      rlUnloadTexture(shadow_.depth.id);
      shadow_ = t;
      shadowSize_ = shadowMap;
    } else {
      rlUnloadFramebuffer(t.id);
      rlUnloadTexture(t.texture.id);
      rlUnloadTexture(t.depth.id);
    }
  }
  if (scale != scale_) {
    scale_ = scale;
    resize(screenW_, screenH_);
  }
  return ok;
}

void Renderer::unload() {
  msaa_.unload();
  UnloadRenderTexture(scene_);
  UnloadRenderTexture(halfA_);
  UnloadRenderTexture(halfB_);
  rlUnloadFramebuffer(shadow_.id);
  rlUnloadTexture(shadow_.texture.id);
  rlUnloadTexture(shadow_.depth.id);
  for (Shader s : {worldShader_, depthShader_, blur_, comp_}) UnloadShader(s);
}

void Renderer::setWater(bool on) { set1(worldShader_, locWater_, on ? 1.0f : 0.0f); }
void Renderer::setSmooth(bool on) { set1(worldShader_, locSmooth_, on ? 1.0f : 0.0f); }
void Renderer::setGhost(float alpha) { set1(worldShader_, locGhost_, alpha); }
void Renderer::setPeek(Vector3 at, float radius) {
  float v[4] = {at.x, at.y, at.z, radius};
  SetShaderValue(worldShader_, locPeek_, v, SHADER_UNIFORM_VEC4);
}

void Renderer::setHorizon(Vector2 centre, float start, float end) {
  float v[4] = {centre.x, centre.y, start, end};
  SetShaderValue(worldShader_, locHorizon_, v, SHADER_UNIFORM_VEC4);
}

void Renderer::frame(const Camera3D& cam, Vector3 centre, float extent, const Light& light, const Lens& lens,
                     float time, const std::function<void(Material&, Pass)>& draw) {
  rlDisableBackfaceCulling();
  set1(worldShader_, locTime_, time);
  set1(depthShader_, locDepthTime_, time);

  // 1. Shadow map, from an orthographic camera looking down the sun.
  Camera3D sun{};
  Vector3 dir = Vector3Normalize(light.sunDir);
  sun.target = centre;
  // Far enough back, and deep enough, to take in everything the extent covers.
  float back = std::max(700.0f, extent * 1.2f);
  double shadowFar = back * 2.2;
  sun.position = Vector3Add(centre, Vector3Scale(dir, back));
  sun.up = {0, 1, 0};
  sun.fovy = extent;
  sun.projection = CAMERA_ORTHOGRAPHIC;
  BeginTextureMode(shadow_);
  ClearBackground(WHITE);
  rlSetClipPlanes(1.0, shadowFar);
  BeginMode3D(sun);
  Matrix lightVP = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
  draw(depth_, Pass::Shadow);
  EndMode3D();
  EndTextureMode();
  DepthRange depth = lens.depth.fogEnd > 0 ? lens.depth : dioramaDepth(Vector3Distance(cam.position, cam.target));
  rlSetClipPlanes(depth.nearPlane, depth.farPlane);

  // 2. The lit scene.
  SetShaderValueMatrix(worldShader_, locLightVP_, lightVP);
  set3(worldShader_, locSunDir_, dir);
  set3(worldShader_, locSunColor_, light.sunColor);
  set3(worldShader_, locSky_, light.skyColor);
  set3(worldShader_, locGround_, light.groundColor);
  set3(worldShader_, locFog_, rgb(light.skyHorizon));
  const float haze = std::max(0.1f, light.haze);
  set1(worldShader_, locFogStart_, depth.fogStart / haze);
  set1(worldShader_, locFogEnd_, depth.fogEnd / haze);
  set3(worldShader_, locCam_, cam.position);
  set1(worldShader_, locShadowTexel_, 1.0f / float(shadowSize_));
  set1(worldShader_, locBias_, 1.0f / float(shadowFar));
  set1(worldShader_, locGlow_, light.glow);
  setWater(false);
  setSmooth(false);
  setGhost(0);

  // Into the multisampled target when antialiasing, resolved into scene_
  // after; straight into scene_ otherwise.
  BeginTextureMode(msaa_.on() ? msaa_.target() : scene_);
  // The sky: deepest overhead, pale at the true horizon (where the haze
  // has the land), and the haze's colour below it.
  ClearBackground(light.skyTop);
  {
    Vector3 fwd = Vector3Subtract(cam.target, cam.position);
    Vector3 flat = Vector3Normalize({fwd.x, 0, fwd.z});
    Vector3 far = Vector3Add(cam.position, Vector3Scale(flat, 1e5f));
    float hy = std::clamp(GetWorldToScreenEx(far, cam, w_, h_).y, -float(h_), 2.0f * float(h_));
    DrawRectangleGradientV(0, int(hy) - h_, w_, h_, light.skyTop, light.skyHorizon);
    if (hy < float(h_)) DrawRectangle(0, int(hy), w_, h_ - int(hy) + 1, light.skyHorizon);
  }
  BeginMode3D(cam);
  rlActiveTextureSlot(10);
  rlEnableTexture(shadow_.depth.id);
  rlActiveTextureSlot(0);
  draw(world, Pass::Scene);
  rlActiveTextureSlot(10);
  rlDisableTexture();
  rlActiveTextureSlot(0);
  EndMode3D();
  EndTextureMode();
  msaa_.resolve(scene_);

  // 3. Blur at half resolution: across into halfA_, down into halfB_.
  // Not with the lens off (the cameras on the road): the composite then
  // uses none of it, and the Dell saves two full-screen passes.
  float radius = lens.radius * float(h_) / 1080.0f;  // full-res pixels
  Rectangle full{0, 0, float(w_), -float(h_)}, half{0, 0, float(w_ / 2), -float(h_ / 2)};
  if (lens.radius > 0.05f) {
    BeginTextureMode(halfA_);
    BeginShaderMode(blur_);
    Vector2 step{radius / 6.0f / float(w_), 0};
    SetShaderValue(blur_, locStep_, &step, SHADER_UNIFORM_VEC2);
    DrawTexturePro(scene_.texture, full, {0, 0, float(w_ / 2), float(h_ / 2)}, {0, 0}, 0, WHITE);
    EndShaderMode();
    EndTextureMode();
    BeginTextureMode(halfB_);
    BeginShaderMode(blur_);
    step = {0, radius / 6.0f / float(h_)};
    SetShaderValue(blur_, locStep_, &step, SHADER_UNIFORM_VEC2);
    DrawTextureRec(halfA_.texture, half, {0, 0}, WHITE);
    EndShaderMode();
    EndTextureMode();
  }

  // 4. Composite onto the screen.
  BeginShaderMode(comp_);
  Vector2 texel{1.0f / float(w_), 1.0f / float(h_)};
  float focus = 1.0f - lens.focusY;  // texture coordinates run bottom up
  SetShaderValue(comp_, locTexel_, &texel, SHADER_UNIFORM_VEC2);
  SetShaderValue(comp_, locFocus_, &focus, SHADER_UNIFORM_FLOAT);
  float band = lens.radius > 0.05f ? lens.bandHalf : 2.0f;  // no blur: all of the frame sharp
  SetShaderValue(comp_, locBand_, &band, SHADER_UNIFORM_FLOAT);
  SetShaderValue(comp_, locFade_, &lens.fade, SHADER_UNIFORM_FLOAT);
  SetShaderValueTexture(comp_, locBlurTex_, halfB_.texture);
  // Scaled up to the screen when the 3D is drawn smaller (Low quality).
  DrawTexturePro(scene_.texture, full, {0, 0, float(screenW_), float(screenH_)}, {0, 0}, 0, WHITE);
  EndShaderMode();
}
