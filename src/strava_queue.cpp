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
// Keep a profile's new tokens, saving if they changed.
void keepTokens(Profiles& ps, const std::string& profileId, const StravaLink& link) {
  if (link.refreshToken.empty()) return;
  for (auto& p : ps.list) {
    if (p.id != profileId) continue;
    if (link.accessToken == p.strava.accessToken && link.refreshToken == p.strava.refreshToken) return;
    p.strava.accessToken = link.accessToken;
    p.strava.refreshToken = link.refreshToken;
    p.strava.expiresAt = link.expiresAt;
    ps.save();
  }
}
}  // namespace

void StravaQueue::poll(Profiles& ps) {
  // Tokens refreshed since the last frame: save them now, not after the upload.
  {
    std::unique_lock<std::mutex> l(fresh_->m);
    if (fresh_->ready) {
      fresh_->ready = false;
      std::string id = fresh_->profileId;
      StravaLink link = fresh_->link;
      l.unlock();
      keepTokens(ps, id, link);
    }
  }
  // A finished upload: keep the new tokens, file the ride, note the result.
  if (running_.valid() && running_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    Done d = running_.get();
    runningProfile_.clear();
    keepTokens(ps, d.profileId, d.link);
    State& st = state_[d.profileId];
    std::error_code ec;
    fs::path from(d.path);
    if (d.result.done) {
      fs::rename(from, from.parent_path().parent_path() / from.filename(), ec);
      st.line = "On Strava";
      st.failures = 0;
      st.waitUntil = 0;
    } else if (d.result.unauthorised) {
      // Trying again won't help until the profile is connected again.
      st.deadToken = d.link.refreshToken;
      st.line.clear();
    } else if (d.result.refused) {
      // Strava won't ever take this file: out of the way of the others.
      fs::create_directories(from.parent_path() / "refused", ec);
      fs::rename(from, from.parent_path() / "refused" / from.filename(), ec);
      st.line = "Strava wouldn't take a ride (" + d.result.error + ")";
    } else {
      st.line = "Not on Strava yet (" + d.result.error + "): it'll try again";
      st.failures++;
      st.waitUntil = now() + (st.failures == 1 ? 60 : 300);
    }
  }
  if (running_.valid() || !ps.app.stravaReady()) return;

  // The oldest waiting ride of any profile that uploads.
  for (auto& p : ps.list) {
    if (p.id.empty() || !p.strava.connected() || !p.strava.enabled) continue;
    auto st = state_.find(p.id);
    if (st != state_.end() && (now() < st->second.waitUntil || p.strava.refreshToken == st->second.deadToken)) continue;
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
    std::packaged_task<Done()> task([=, fresh = fresh_]() mutable {
      Done d{id, path, link, {}};
      std::string err;
      if (!stravaRefresh(app, d.link, err, &d.result.unauthorised)) {
        d.result.error = err;
        return d;
      }
      {
        std::lock_guard<std::mutex> l(fresh->m);
        fresh->profileId = id;
        fresh->link = d.link;
        fresh->ready = true;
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
  auto st = state_.find(p.id);
  if (st == state_.end()) return "";
  if (p.strava.refreshToken == st->second.deadToken) return "Strava needs connecting again";
  return st->second.line;
}
