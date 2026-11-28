// Signing a profile in to Strava on the laptop itself, the way desktop
// apps do it (a "loopback" redirect): the game listens on 127.0.0.1, opens
// a browser window at Strava's sign-in page with a redirect back to
// http://localhost:<port>/exchange_token, and Strava's redirect delivers
// the code straight to the game. Nothing is typed but the Strava password.
//
// Strava's docs list localhost as allowed for the redirect; that it accepts
// a port in it is assumed, not yet tried.
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

#include "profile.h"

class LoopbackLogin {
 public:
  enum class State { Idle, Waiting, GotCode, Failed };
  ~LoopbackLogin() { cancel(); }

  // Listen, then open the browser. False (with error()) if neither works.
  bool start(const AppConfig& app, const std::string& browser);
  void cancel();
  State state();
  std::string code();
  std::string error();
  bool browserOpened() const { return browserOpened_; }

 private:
  std::thread thread_;
  std::atomic<int> listenFd_{-1};
  std::atomic<State> state_{State::Idle};
  std::mutex mutex_;
  std::string code_, error_, nonce_;
  bool browserOpened_ = false;
  void serve();
};

// Open a URL in a browser: the configured command if any, else $BROWSER,
// xdg-open, then common browsers by name.
bool openBrowser(const std::string& url, const std::string& configured);
