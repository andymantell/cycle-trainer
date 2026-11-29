#include "guidance.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "ride.h"
#include "workout.h"

void PowerAverage::add(float watts, float dt) {
  if (dt <= 0) return;
  samples_.push_back({watts, dt});
  sum_ += watts * dt;
  span_ += dt;
  // Drop what's fallen out of the window, trimming the oldest sample so
  // the window is exactly full.
  while (!samples_.empty() && span_ - samples_.front().second >= window_) {
    sum_ -= samples_.front().first * samples_.front().second;
    span_ -= samples_.front().second;
    samples_.pop_front();
  }
  if (span_ > window_ && !samples_.empty()) {
    float cut = span_ - window_;
    auto& f = samples_.front();
    sum_ -= f.first * cut;
    f.second -= cut;
    span_ = window_;
  }
}

float PowerAverage::value() const { return span_ > 0 ? std::max(0.0f, sum_ / span_) : 0.0f; }

int powerZone(float watts, float ftp) {
  if (ftp <= 0) return 0;
  float pct = watts / ftp * 100;
  // Upper bounds of zones 1 to 6.
  const float tops[] = {55, 75, 90, 105, 120, 150};
  for (int z = 0; z < 6; z++)
    if (pct < tops[z]) return z + 1;
  return 7;
}

const char* zoneName(int zone, bool young) {
  static const char* adult[] = {"", "Recovery", "Endurance", "Tempo", "Threshold", "VO2 max", "Anaerobic", "Sprint"};
  static const char* kid[] = {"", "Easy", "Steady", "Working", "Hard", "Very hard", "Flat out", "Flat out"};
  zone = std::clamp(zone, 0, 7);
  return young ? kid[zone] : adult[zone];
}

std::string countdownText(float secs) {
  int t = int(std::ceil(std::max(0.0f, secs) - 0.001f));
  char buf[32];
  if (t >= 3600) std::snprintf(buf, sizeof buf, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
  else std::snprintf(buf, sizeof buf, "%d:%02d", t / 60, t % 60);
  return buf;
}

namespace {

constexpr float kNowSecs = 10;  // how close to a segment end the speed now counts

// A segment in order across the courses given.
struct Ref {
  const Segment* seg;
  float start;  // distance of its start along the first course (later courses follow on)
};

bool sameStep(const Segment& a, const Segment& b) { return a.label == b.label && a.effort == b.effort; }

// Seconds to ride `len` metres of `seg` at its expected power.
float secsFor(const Segment& seg, float len, const Pace& p) {
  float w = seg.target > 0 ? p.ftp * seg.target / 100 : seg.target < 0 ? std::max(p.watts, p.ftp * 2) : p.watts;
  w = std::max(w, 60.0f);
  float v = steadySpeed(w, feltGrade(seg.grade, p.difficulty), p.mass, p.crr, p.cda);
  return len / std::max(v, 0.5f);
}

}  // namespace

StepInfo stepAt(const std::vector<const Course*>& courses, float s, const Pace& p) {
  StepInfo out;
  std::vector<Ref> segs;
  float at = 0;
  for (const Course* c : courses) {
    if (!c) continue;
    for (auto& sg : c->segments) segs.push_back({&sg, at}), at += sg.length;
  }
  if (segs.empty() || s < 0 || s >= at) return out;
  size_t i = 0;
  while (i + 1 < segs.size() && s >= segs[i].start + segs[i].seg->length) i++;
  const Segment& now = *segs[i].seg;
  // The step's ends.
  size_t first = i, last = i;
  while (first > 0 && sameStep(*segs[first - 1].seg, now)) first--;
  while (last + 1 < segs.size() && sameStep(*segs[last + 1].seg, now)) last++;
  out.valid = true;
  float segLeft = segs[i].start + now.length - s;
  // The speed now only near the segment's end, where it's what the
  // countdown beeps go by; before that it still carries the last part's
  // pace (fast off a descent, slow off a climb), so use the target's.
  out.left = p.speed > 1 && segLeft <= kNowSecs * p.speed ? segLeft / p.speed : secsFor(now, segLeft, p);
  for (size_t j = i + 1; j <= last; j++) out.left += secsFor(*segs[j].seg, segs[j].seg->length, p);
  float from = segs[first].start, to = segs[last].start + segs[last].seg->length;
  out.progress = std::clamp((s - from) / std::max(1.0f, to - from), 0.0f, 1.0f);
  // What follows it.
  if (last + 1 < segs.size()) {
    const Segment& nx = *segs[last + 1].seg;
    out.hasNext = true;
    out.nextLabel = nx.label;
    out.nextTarget = nx.target;
    for (size_t j = last + 1; j < segs.size() && sameStep(*segs[j].seg, nx); j++)
      out.nextSecs += secsFor(*segs[j].seg, segs[j].seg->length, p);
  }
  return out;
}

float StepTimer::elapsed(const Segment& seg, float t) {
  if (!started || seg.label != label || seg.effort != effort) label = seg.label, effort = seg.effort, start = t, started = true;
  return std::max(0.0f, t - start);
}

bool CadenceHint::update(float rpm, bool active, float dt) {
  if (!active) {
    showing = false, low = ok = 0;
    return false;
  }
  if (rpm < kLow) low += dt, ok = 0;
  else if (rpm >= kGood) ok += dt, low = 0;
  if (!showing && low >= kAfter) showing = true;
  if (showing && ok >= kClear) showing = false;
  return showing;
}

bool DrinkPrompt::update(float rideTime, bool inEffort) {
  float since = rideTime - last;
  if (since < kEvery || (inEffort && since < kEvery + kHoldMax)) return false;
  last = rideTime;
  return true;
}
