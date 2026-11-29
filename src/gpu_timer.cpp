#include "gpu_timer.h"

#include <cstdint>

// raylib's bundled GLFW finds the GL entry points; rlgl doesn't expose these.
extern "C" void* glfwGetProcAddress(const char* name);

namespace {
using GLuint = unsigned;
using GLenum = unsigned;
using GLint = int;
using GLsizei = int;
using GLuint64 = std::uint64_t;
constexpr GLenum kTimeElapsed = 0x88BF, kResult = 0x8866, kResultAvailable = 0x8867;
void (*genQueries)(GLsizei, GLuint*) = nullptr;
void (*deleteQueries)(GLsizei, const GLuint*) = nullptr;
void (*beginQuery)(GLenum, GLuint) = nullptr;
void (*endQuery)(GLenum) = nullptr;
void (*getQueryObjectiv)(GLuint, GLenum, GLint*) = nullptr;
void (*getQueryObjectui64v)(GLuint, GLenum, GLuint64*) = nullptr;

template <class F>
bool load(F& f, const char* name) {
  f = reinterpret_cast<F>(glfwGetProcAddress(name));
  return f != nullptr;
}
}  // namespace

bool GpuTimer::init() {
  ok_ = load(genQueries, "glGenQueries") && load(deleteQueries, "glDeleteQueries") &&
        load(beginQuery, "glBeginQuery") && load(endQuery, "glEndQuery") &&
        load(getQueryObjectiv, "glGetQueryObjectiv") && load(getQueryObjectui64v, "glGetQueryObjectui64v");
  if (ok_) genQueries(kRing, ids_);
  return ok_;
}

void GpuTimer::begin() {
  if (!ok_ || open_) return;
  // Read every query that has finished; skip a slot still in flight.
  for (int i = 0; i < kRing; i++) {
    if (!pending_[i]) continue;
    GLint done = 0;
    getQueryObjectiv(ids_[i], kResultAvailable, &done);
    if (done) {
      GLuint64 ns = 0;
      getQueryObjectui64v(ids_[i], kResult, &ns);
      lastMs_ = float(double(ns) / 1e6);
      pending_[i] = false;
    }
  }
  if (pending_[at_]) return;  // GPU more than kRing frames behind: don't time this one
  beginQuery(kTimeElapsed, ids_[at_]);
  open_ = true;
}

void GpuTimer::end() {
  if (!open_) return;
  endQuery(kTimeElapsed);
  pending_[at_] = true;
  at_ = (at_ + 1) % kRing;
  open_ = false;
}

void GpuTimer::unload() {
  if (ok_) deleteQueries(kRing, ids_);
  ok_ = false;
}
