// Rides waiting to go to Strava, sent one at a time in the background.
// A finished ride's FIT file goes to <rides dir>/pending/ when its
// profile uploads to Strava; once Strava has it, it moves up beside the
// other rides. Offline, or when Strava says no, it waits and tries again
// (after a minute, then five), and again each time the game starts.
#pragma once
#include <future>
#include <memory>
#include <mutex>
#include <string>

#include "profile.h"
#include "strava.h"

class StravaQueue {
 public:
  // Call every frame: applies a finished upload, starts the next.
  void poll(Profiles& ps);
  // A line for the results screen about this profile's uploads, or "".
  std::string status(const Profile& p) const;
  bool busy() const { return running_.valid(); }
  // Try again now (after a new ride), skipping any wait.
  void nudge() { waitUntil_ = 0, lastLine_.clear(); }
  // For tests: the API's base URL (see stravaUpload).
  std::string api;

 private:
  struct Done {
    std::string profileId, path;
    StravaLink link;  // refreshed tokens to keep
    UploadResult result;
  };
  // Tokens the upload thread has just refreshed, for poll() to save at
  // once: Strava's old refresh token stops working the moment a new one is
  // issued, so it mustn't wait for the upload (or be lost if the game quits
  // during it).
  struct Fresh {
    std::mutex m;
    bool ready = false;
    std::string profileId;
    StravaLink link;
  };
  std::shared_ptr<Fresh> fresh_ = std::make_shared<Fresh>();
  std::future<Done> running_;
  std::string runningProfile_;
  double waitUntil_ = 0;  // seconds, steady clock
  int failures_ = 0;
  std::string lastProfile_, lastLine_;
};

// The folder of a profile's rides waiting for Strava.
inline std::string pendingDir(const Profiles& ps, const Profile& p) { return ps.ridesDir(p) + "/pending"; }
