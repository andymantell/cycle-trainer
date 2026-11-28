// The queue that spreads a stage's GPU uploads over frames: jobs run in
// order, each frame's slice stops at the budget, a job bigger than the
// budget still runs on its own, and the queue always drains. No GPU needed.
#include <cstdio>
#include <vector>

#include "upload_queue.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

int main() {
  // In order, sliced by the budget.
  {
    UploadQueue q;
    std::vector<int> ran;
    for (int i = 0; i < 10; i++) q.add(100, [&ran, i] { ran.push_back(i); });
    CHECK(q.pending() == 10);
    CHECK(q.queuedCost() == 1000);
    CHECK(q.run(350) == 300);  // three fit; a fourth would pass 350
    CHECK(ran.size() == 3);
    CHECK(q.queuedCost() == 700);
    CHECK(!q.done());
    int frames = 1;
    while (!q.done()) q.run(350), frames++;
    CHECK(frames == 4);  // 3 + 3 + 3 + 1
    CHECK(ran.size() == 10);
    bool ordered = true;
    for (int i = 0; i < 10; i++) ordered &= ran[size_t(i)] == i;
    CHECK(ordered);
    CHECK(q.run(350) == 0);  // nothing left: a no-op
  }

  // A job over budget runs alone; it never jams the queue.
  {
    UploadQueue q;
    int n = 0;
    q.add(5000, [&] { n++; });
    q.add(10, [&] { n++; });
    CHECK(q.run(100) == 5000);
    CHECK(n == 1);
    CHECK(q.run(100) == 10);
    CHECK(n == 2);
    CHECK(q.done());
  }

  // A budget of 0 runs everything (loading screens, screenshots).
  {
    UploadQueue q;
    int n = 0;
    for (int i = 0; i < 50; i++) q.add(kUploadBudget, [&] { n++; });
    q.run(0);
    CHECK(n == 50);
    CHECK(q.done());
    CHECK(q.queuedCost() == 0);
  }

  // Clearing drops what's left without running it (a stage unloaded part way up).
  {
    UploadQueue q;
    int n = 0;
    for (int i = 0; i < 5; i++) q.add(1, [&] { n++; });
    q.run(2);
    q.clear();
    CHECK(n == 2);
    CHECK(q.done());
    CHECK(q.queuedCost() == 0);
    CHECK(q.largestJob() == 0);
  }

  // Zero-cost jobs (an empty mesh) don't stall a slice.
  {
    UploadQueue q;
    int n = 0;
    for (int i = 0; i < 4; i++) q.add(0, [&] { n++; });
    q.add(100, [&] { n++; });
    q.run(100);
    CHECK(n == 5);
  }

  if (failures) std::printf("%d check(s) failed\n", failures);
  else std::printf("upload_queue_test: all passed\n");
  return failures ? 1 : 0;
}
