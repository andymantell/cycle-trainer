// The mid-workout guidance: 3 s power, zones, time left and what's next,
// the ERG cadence hint and the drink reminder. No window or GPU needed.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "course.h"
#include "guidance.h"
#include "ride.h"
#include "workout.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)
static bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

int main() {
  // 3 s power: the mean over the last three seconds only.
  {
    PowerAverage p;
    CHECK(p.value() == 0);
    for (int i = 0; i < 600; i++) p.add(100, 1.0f / 60);  // 10 s at 100 W
    CHECK(near(p.value(), 100, 0.01f));
    for (int i = 0; i < 90; i++) p.add(400, 1.0f / 60);  // 1.5 s at 400 W
    CHECK(near(p.value(), 250, 1));
    for (int i = 0; i < 180; i++) p.add(400, 1.0f / 60);
    CHECK(near(p.value(), 400, 0.01f));
    // Uneven samples, as a trainer sends them: a 3 s window cut mid-sample.
    p.reset();
    p.add(200, 2), p.add(300, 2);  // the window holds 1 s of 200 and 2 of 300
    CHECK(near(p.value(), (200 + 600) / 3.0f, 0.01f));
    p.add(0, 0);  // no time, no change
    CHECK(near(p.value(), (200 + 600) / 3.0f, 0.01f));
  }

  // Zones on the usual boundaries.
  {
    CHECK(powerZone(100, 0) == 0);
    CHECK(powerZone(100, 200) == 1);  // 50%
    CHECK(powerZone(110, 200) == 2);  // 55%
    CHECK(powerZone(170, 200) == 3);  // 85%
    CHECK(powerZone(200, 200) == 4);  // 100%
    CHECK(powerZone(220, 200) == 5);  // 110%
    CHECK(powerZone(260, 200) == 6);  // 130%
    CHECK(powerZone(400, 200) == 7);  // 200%
    CHECK(std::string(zoneName(4, false)) == "Threshold");
    CHECK(std::string(zoneName(4, true)) == "Hard");
    for (int z = 1; z <= 7; z++) CHECK(std::string(zoneName(z, true)).size() > 0);
  }

  CHECK(countdownText(0) == "0:00");
  CHECK(countdownText(65.4f) == "1:06");
  CHECK(countdownText(65) == "1:05");
  CHECK(countdownText(3725) == "1:02:05");
  CHECK(countdownText(-3) == "0:00");

  // Time left and what's next, on a flat made-up stage: a two-part
  // recovery is one step, and the next stage carries the effort on.
  {
    std::vector<Segment> a = {{1000, 0, "Effort 1 of 2", true, 100},
                              {500, 0, "Recover", false, 40},
                              {500, 0, "Recover", false, 55},
                              {800, 0, "Effort 2 of 2", true, 100}};
    std::vector<Segment> b = {{1200, 0, "Effort 2 of 2", true, 100}, {2000, 0, "Cool-down", false, 50}};
    Course ca = makeCourse("A", a, 0, 1), cb = makeCourse("B", b, 0, 2);
    Pace p;
    p.ftp = 250;
    p.watts = 250;
    p.speed = 10;

    StepInfo st = stepAt({&ca}, 400, p);
    CHECK(st.valid);
    CHECK(near(st.left, 600 / steadySpeed(250, 0, p.mass), 0.5f));  // at the target's pace, not 10 m/s
    CHECK(near(st.progress, 0.4f, 0.01f));
    CHECK(st.hasNext && st.nextLabel == "Recover" && st.nextTarget == 40);
    // Both halves of the recovery, at 40% and 55% of FTP.
    float rec = 500 / steadySpeed(100, 0, p.mass) + 500 / steadySpeed(137.5f, 0, p.mass);
    CHECK(near(st.nextSecs, rec, 0.5f));

    // In the first half of the recovery, the time left includes the second.
    st = stepAt({&ca}, 1250, p);
    CHECK(near(st.left, 250 / steadySpeed(100, 0, p.mass) + 500 / steadySpeed(137.5f, 0, p.mass), 0.5f));
    CHECK(near(st.progress, 0.25f, 0.01f));
    CHECK(st.nextLabel == "Effort 2 of 2");

    // The last effort runs on into the next stage when it's there.
    st = stepAt({&ca}, 2700, p);
    CHECK(near(st.left, 10, 0.01f));  // the last 100 m at the speed now, only to this stage's end
    CHECK(!st.hasNext);
    st = stepAt({&ca, &cb}, 2700, p);
    CHECK(near(st.left, 10 + 1200 / steadySpeed(250, 0, p.mass), 0.5f));
    CHECK(st.hasNext && st.nextLabel == "Cool-down");
    CHECK(near(st.progress, 700.0f / 2000, 0.01f));
    // A missing next stage is skipped.
    CHECK(stepAt({&ca, nullptr}, 2700, p).valid);

    // Just off a descent, far too fast for the effort: not believed.
    p.speed = 18;
    st = stepAt({&ca}, 2000.5f, p);
    CHECK(near(st.left, 799.5f / steadySpeed(250, 0, p.mass), 0.5f));
    p.speed = 10;

    // Standing still: the rest of this segment at its target's pace.
    p.speed = 0;
    st = stepAt({&ca}, 0, p);
    CHECK(near(st.left, 1000 / steadySpeed(250, 0, p.mass), 0.5f));

    CHECK(!stepAt({&ca}, 5000, p).valid);
    CHECK(!stepAt({}, 0, p).valid);
  }

  // A real plan: every structured session gives a time left and a next
  // part from the start, and the efforts' time left is about as planned.
  {
    WorkoutSpec w = defaultSpec(Mode::Intervals);
    w.ftp = 250;
    w.seed = 4;
    WorkoutStream ws(w);
    Course c = makeCourse("I", ws.nextStage(), 0, 1), c2 = makeCourse("J", ws.nextStage(), 0, 2);
    Pace p;
    p.ftp = 250, p.watts = 150, p.mass = w.mass;
    StepInfo st = stepAt({&c}, 1, p);
    CHECK(st.valid && st.hasNext);
    CHECK(st.nextLabel == "Effort 1 of 5" || st.nextLabel == "Warm-up");
    // Find the first effort and check its planned four minutes.
    float at = 0;
    for (auto& sg : c.segments) {
      if (sg.effort) break;
      at += sg.length;
    }
    CHECK(at < c.length);
    if (at < c.length) {
      st = stepAt({&c, &c2}, at + 0.5f, p);
      CHECK(near(st.left, w.workMin * 60.0f, 15));
      CHECK(st.nextLabel == "Recover");
    }
  }

  // The clock on a part: restarts when the label changes, not when a
  // segment of the same part (or the next stage's carry-on) begins.
  {
    StepTimer t;
    Segment a{100, 0, "Recover", false, 40}, b{100, 0, "Recover", false, 55}, c{100, 0, "Effort 2 of 5", true, 105};
    CHECK(t.elapsed(a, 100) == 0);
    CHECK(t.elapsed(a, 130) == 30);
    CHECK(t.elapsed(b, 160) == 60);
    CHECK(t.elapsed(c, 170) == 0);
    CHECK(t.elapsed(c, 200) == 30);
    CHECK(near(StepTimer::progress(60, 180), 0.25f, 1e-4f));
    CHECK(StepTimer::progress(0, 0) == 0);
  }

  // ERG cadence hint: after four seconds under 75 rpm, gone after two at
  // 80 or more; nothing when ERG isn't holding a power.
  {
    CadenceHint h;
    for (int i = 0; i < 3 * 60; i++) CHECK(!h.update(65, true, 1.0f / 60));
    for (int i = 0; i < 70; i++) h.update(65, true, 1.0f / 60);
    CHECK(h.showing);
    for (int i = 0; i < 60; i++) h.update(78, true, 1.0f / 60);  // in between: stays
    CHECK(h.showing);
    for (int i = 0; i < 60; i++) h.update(85, true, 1.0f / 60);
    CHECK(h.showing);
    for (int i = 0; i < 65; i++) h.update(85, true, 1.0f / 60);
    CHECK(!h.showing);
    for (int i = 0; i < 600; i++) h.update(50, false, 1.0f / 60);
    CHECK(!h.showing);
    // A brief dip doesn't nag.
    for (int i = 0; i < 120; i++) h.update(70, true, 1.0f / 60);
    for (int i = 0; i < 10; i++) h.update(90, true, 1.0f / 60);
    for (int i = 0; i < 120; i++) h.update(70, true, 1.0f / 60);
    CHECK(!h.showing);
  }

  // Drink reminders: every 15 minutes, held during an effort for up to 5.
  {
    DrinkPrompt d;
    int fired = 0;
    for (float t = 0; t < 60 * 60; t += 1) fired += d.update(t, false);
    CHECK(fired == 3);  // at 15, 30 and 45 minutes
    DrinkPrompt e;
    CHECK(!e.update(14 * 60, false));
    CHECK(!e.update(16 * 60, true));   // mid-effort: wait
    CHECK(e.update(17 * 60, false));   // the effort's over
    CHECK(!e.update(18 * 60, false));  // not again so soon
    DrinkPrompt f;
    CHECK(!f.update(19 * 60, true));
    CHECK(f.update(20 * 60, true));  // a long effort: remind anyway
  }

  if (failures) std::printf("%d failures\n", failures);
  else std::printf("guidance: all passed\n");
  return failures ? 1 : 0;
}
