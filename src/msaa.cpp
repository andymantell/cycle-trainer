#include "msaa.h"

#include "graphics.h"

#include "rlgl.h"

// raylib's bundled GLFW finds the GL entry points; rlgl doesn't expose these.
extern "C" void* glfwGetProcAddress(const char* name);

namespace {
using GLuint = unsigned;
using GLenum = unsigned;
using GLint = int;
using GLsizei = int;
constexpr GLenum kRenderbuffer = 0x8D41, kFramebuffer = 0x8D40, kColor0 = 0x8CE0, kDepthAttachment = 0x8D00,
                 kRgba8 = 0x8058, kDepth24 = 0x81A6, kMaxSamples = 0x8D57, kRenderbufferSamples = 0x8CAB,
                 kColorBufferBit = 0x4000;
void (*genRenderbuffers)(GLsizei, GLuint*) = nullptr;
void (*deleteRenderbuffers)(GLsizei, const GLuint*) = nullptr;
void (*bindRenderbuffer)(GLenum, GLuint) = nullptr;
void (*renderbufferStorageMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei) = nullptr;
void (*getRenderbufferParameteriv)(GLenum, GLenum, GLint*) = nullptr;
void (*framebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint) = nullptr;
void (*genFramebuffers)(GLsizei, GLuint*) = nullptr;
void (*deleteFramebuffers)(GLsizei, const GLuint*) = nullptr;
void (*getIntegerv)(GLenum, GLint*) = nullptr;

template <class F>
bool get(F& f, const char* name) {
  f = reinterpret_cast<F>(glfwGetProcAddress(name));
  return f != nullptr;
}

bool loadGl() {
  static const bool ok = get(genRenderbuffers, "glGenRenderbuffers") && get(deleteRenderbuffers, "glDeleteRenderbuffers") &&
                         get(bindRenderbuffer, "glBindRenderbuffer") &&
                         get(renderbufferStorageMultisample, "glRenderbufferStorageMultisample") &&
                         get(getRenderbufferParameteriv, "glGetRenderbufferParameteriv") &&
                         get(framebufferRenderbuffer, "glFramebufferRenderbuffer") && get(genFramebuffers, "glGenFramebuffers") &&
                         get(deleteFramebuffers, "glDeleteFramebuffers") && get(getIntegerv, "glGetIntegerv");
  return ok;
}
}  // namespace

bool MsaaTarget::load(int width, int height, int samples) {
  unload();
  if (samples < 2 || !loadGl()) return false;
  GLint most = 0;
  getIntegerv(kMaxSamples, &most);
  int n = msaaSamples(samples, most);
  if (n == 0) return false;
  rlDrawRenderBatchActive();
  genFramebuffers(1, &fbo_);
  genRenderbuffers(1, &color_);
  genRenderbuffers(1, &depth_);
  bindRenderbuffer(kRenderbuffer, color_);
  renderbufferStorageMultisample(kRenderbuffer, n, kRgba8, width, height);
  GLint got = 0;
  getRenderbufferParameteriv(kRenderbuffer, kRenderbufferSamples, &got);
  bindRenderbuffer(kRenderbuffer, depth_);
  renderbufferStorageMultisample(kRenderbuffer, n, kDepth24, width, height);
  bindRenderbuffer(kRenderbuffer, 0);
  rlEnableFramebuffer(fbo_);
  framebufferRenderbuffer(kFramebuffer, kColor0, kRenderbuffer, color_);
  framebufferRenderbuffer(kFramebuffer, kDepthAttachment, kRenderbuffer, depth_);
  bool ok = rlFramebufferComplete(fbo_);
  rlDisableFramebuffer();
  if (!ok || got < 2) {
    TraceLog(LOG_WARNING, "multisampled scene target (%dx) is not complete: antialiasing off", n);
    unload();
    return false;
  }
  w_ = width;
  h_ = height;
  samples_ = got;
  return true;
}

void MsaaTarget::unload() {
  if (fbo_) deleteFramebuffers(1, &fbo_);
  if (color_) deleteRenderbuffers(1, &color_);
  if (depth_) deleteRenderbuffers(1, &depth_);
  fbo_ = color_ = depth_ = 0;
  samples_ = w_ = h_ = 0;
}

RenderTexture2D MsaaTarget::target() const {
  RenderTexture2D t{};
  t.id = fbo_;
  t.texture.width = w_;
  t.texture.height = h_;
  return t;
}

void MsaaTarget::resolve(const RenderTexture2D& dst) const {
  if (!fbo_) return;
  rlDrawRenderBatchActive();
  rlBindFramebuffer(RL_READ_FRAMEBUFFER, fbo_);
  rlBindFramebuffer(RL_DRAW_FRAMEBUFFER, dst.id);
  rlBlitFramebuffer(0, 0, w_, h_, 0, 0, dst.texture.width, dst.texture.height, kColorBufferBit);
  rlBindFramebuffer(kFramebuffer, 0);
}
