// GPU uploads spread over frames. A stage is a few hundred meshes; sending
// them all to the GPU in one frame stalls that frame on a slow laptop, so
// each mesh is queued as a job and the main loop runs a slice of the queue
// each frame, up to a budget of vertices. Plain C++, no GL: the jobs do the
// GL calls, and they run on whichever thread calls run().
#pragma once
#include <cstddef>
#include <deque>
#include <functional>
#include <utility>

// Vertices to send per frame while riding. A vertex is 16 bytes (position
// and colour), so this is about 1 MB a frame; a stage (2 to 3 million
// vertices) goes up in under a second at 60 fps, long before the rider
// reaches the end of the stage before.
constexpr long kUploadBudget = 60000;

class UploadQueue {
 public:
  // cost: what the job sends, in vertices. fn runs once, in queue order.
  void add(long cost, std::function<void()> fn) {
    jobs_.push_back({cost, std::move(fn)});
    queued_ += cost;
  }

  // Run jobs in order until their cost reaches `budget`. At least one job
  // runs when any are waiting, so a job bigger than the budget still goes
  // (on its own) and the queue always finishes. A budget of 0 or less runs
  // everything. Returns the cost run; done() says whether anything is left.
  long run(long budget) {
    long spent = 0;
    while (!jobs_.empty() && (budget <= 0 || spent == 0 || spent + jobs_.front().cost <= budget)) {
      Job j = std::move(jobs_.front());
      jobs_.pop_front();
      queued_ -= j.cost;
      spent += j.cost;
      j.fn();
    }
    return spent;
  }

  void clear() {
    jobs_.clear();
    queued_ = 0;
  }
  bool done() const { return jobs_.empty(); }
  size_t pending() const { return jobs_.size(); }
  long queuedCost() const { return queued_; }
  long largestJob() const {
    long m = 0;
    for (auto& j : jobs_) m = j.cost > m ? j.cost : m;
    return m;
  }

 private:
  struct Job {
    long cost;
    std::function<void()> fn;
  };
  std::deque<Job> jobs_;
  long queued_ = 0;
};
