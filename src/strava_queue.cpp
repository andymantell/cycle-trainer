#include "strava_queue.h"

#include <chrono>
#include <filesystem>
#include <thread>

#include "ride_log.h"

namespace fs = std::filesystem;

namespace {
double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}  // namespace

void StravaQueue::poll(Profiles& ps) {
  // A finished upload: keep the new tokens, file the ride, note the result.
  if (running_.valid() && running_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    Done d = running_.get();
    runningProfile_.clear();
    for (auto& p : ps.list) {
      if (p.id != d.profileId) continue;
      if (!d.link.refreshToken.empty() &&
          (d.link.accessToken != p.strava.accessToken || d.link.refreshToken != p.strava.refreshToken)) {
        p.strava.accessToken = d.link.accessToken;
        p.strava.refreshToken = d.link.refreshToken;
        p.strava.expiresAt = d.link.expiresAt;
        ps.save();
      }
      lastProfile_ = p.id;
    }
    if (d.result.done) {
      std::error_code ec;
      fs::path from(d.path);
      fs::rename(from, from.parent_path().parent_path() / from.filename(), ec);
      lastLine_ = "On Strava";
      failures_ = 0;
      waitUntil_ = 0;
    } else {
      lastLine_ = "Not on Strava yet (" + d.result.error + "): it'll try again";
      failures_++;
      waitUntil_ = now() + (failures_ == 1 ? 60 : 300);
    }
  }
  if (running_.valid() || now() < waitUntil_ || !ps.app.stravaReady()) return;

  // The oldest waiting ride of any profile that uploads.
  for (auto& p : ps.list) {
    if (p.id.empty() || !p.strava.connected() || !p.strava.enabled) continue;
    std::error_code ec;
    fs::path dir = pendingDir(ps, p);
    if (!fs::is_directory(dir, ec)) continue;
    fs::path oldest;
    for (auto& e : fs::directory_iterator(dir, ec))
      if (e.path().extension() == ".fit" && (oldest.empty() || e.path().filename() < oldest.filename()))
        oldest = e.path();
    if (oldest.empty()) continue;

    // Its name on Strava, from the saved ride with the same start.
    std::string name = "Indoor ride";
    long start = std::atol(oldest.stem().string().c_str());
    for (auto& r : loadRides(ps.ridesDir(p)))
      if (r.start == start) name = r.workout + " (cycle trainer)";
    AppConfig app = ps.app;
    StravaLink link = p.strava;
    std::string id = p.id, path = oldest.string(), base = api;
    std::string externalId = "cycle-trainer-" + id + "-" + oldest.stem().string();
    runningProfile_ = id;
    // A detached thread, so quitting mid-upload doesn't wait for it: the
    // ride stays pending and goes next time.
    std::packaged_task<Done()> task([=]() mutable {
      Done d{id, path, link, {}};
      std::string err;
      if (!stravaRefresh(app, d.link, err)) {
        d.result.error = err;
        return d;
      }
      d.result = stravaUpload(d.link.accessToken, path, name, externalId, base);
      return d;
    });
    running_ = task.get_future();
    std::thread(std::move(task)).detach();
    return;
  }
}

std::string StravaQueue::status(const Profile& p) const {
  if (!p.strava.connected() || !p.strava.enabled) return "";
  if (runningProfile_ == p.id) return "Sending to Strava...";
  if (lastProfile_ == p.id) return lastLine_;
  return "";
}
