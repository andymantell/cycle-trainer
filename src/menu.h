// The screens before a ride: pick a profile (or make or edit one, and
// connect it to Strava), then pick a workout. Keyboard first, since the
// laptop sits in front of a bike; the mouse works too.
#pragma once
#include <cstdio>
#include <future>
#include <map>
#include <string>

#include "benchmark.h"
#include "calibrate.h"
#include "bests.h"
#include "hud.h"
#include "power.h"
#include "profile.h"
#include "ride_log.h"
#include "strava_login.h"
#include "suggest.h"
#include "graphics.h"
#include "synth.h"
#include "training.h"
#include "whats_new.h"
#include "workout.h"

struct MenuResult {
  bool start = false;
  bool classic = false;  // a named route (spec.route) as made, then free ride
  int card = 0;          // which ride-screen card, for kRideCards
  WorkoutSpec spec;
  bool benchmark = false;  // run the benchmark (the Graphics screen)
};

class Menu {
 public:
  Menu(Profiles& profiles, Hud& hud) : profiles_(profiles), hud_(hud) {}
  // Call between BeginDrawing/EndDrawing, over the backdrop.
  MenuResult frame();
  const Profile& profile() const { return profiles_.list[size_t(profiles_.last)]; }
  Profile& profile() { return profiles_.list[size_t(profiles_.last)]; }
  bool quit = false;
  // Set with quit when the rider chose Shut down or Restart (main does it
  // once the game has closed).
  PowerAction power = PowerAction::None;
  // Whether to offer Shut down and Restart (power.h: the kiosk only). Esc on
  // the profiles screen then asks what to do instead of closing the game.
  void setPower(bool offered) { powerOffered_ = offered; }
  void show(int screen);  // jump to a screen: 3 the ride screen, 4 the profile's rides, 5 sound, 6 calibrate, 7 graphics, 8 benchmark results, 9 what's new, 10 shut down
  // After the benchmark: its results (Esc back to the Graphics screen).
  void showBenchmark(const BenchReport& r) { bench_ = r, show(8); }
  // The sound levels the sound screen changes, and where they're kept.
  void setSound(sfx::Mix* mix, std::string dir) { mix_ = mix, soundDir_ = std::move(dir); }
  // The render quality the graphics screen changes (main applies it), and
  // where it's kept.
  void setGraphics(GraphicsSettings* g, std::string dir) { graphics_ = g, graphicsDir_ = std::move(dir); }
  // G while riding: the Graphics screen over the ride, which carries on
  // behind it. The menus' own screen is kept for after the ride.
  // rideGraphicsFrame (between BeginDrawing/EndDrawing) draws it and takes
  // its keys; Esc or "Back to the ride" saves and closes it.
  void openRideGraphics();
  void closeRideGraphics();
  bool rideGraphicsOpen() const { return overRide_; }
  void rideGraphicsFrame();
  // Every release's notes, newest first (whats_new.h), for What's new.
  void setNews(std::vector<news::Version> log) { news_ = std::move(log); }
  // The real trainer, for calibrating it; null with --fake.
  void setTrainer(FtmsTrainer* t) { trainer_ = t; }

 private:
  enum class Screen { Profiles, Edit, Strava, Workout, History, Sound, Calibrate, Graphics, Benchmark, WhatsNew, Power } screen_ = Screen::Profiles;
  Profiles& profiles_;
  Hud& hud_;
  int cursor_ = 0;          // highlighted row on the current screen
  int mode_ = 0;            // workout card: 0..3 modes, 4 the named routes
  bool confirmDelete_ = false;
  Profile draft_;           // the profile being edited
  int editing_ = -1;        // its index, -1 for a new one
  int estimate_ = 0;        // its FTP from recent rides, W (ftp.h); 0 if none
  std::string field_;       // text of the focused field while typing
  WorkoutSpec spec_;
  std::string code_, stravaMsg_;
  std::future<bool> exchange_;
  StravaLink pending_;
  std::string exchangeErr_;
  LoopbackLogin login_;
  bool phone_ = false, minimised_ = false, wasFullscreen_ = false;
  void restoreWindow();

  void profilesScreen();
  void powerScreen();
  bool powerOffered_ = false;
  int powerBack_ = 0;  // the profiles screen's cursor, for Esc back to it
  void historyScreen();
  void soundScreen();
  void graphicsScreen();
  GraphicsSettings* graphics_ = nullptr;
  std::string graphicsDir_;
  bool overRide_ = false;  // the Graphics screen is over a ride
  bool rideOpening_ = false;  // opened this frame (by G, still down)
  Screen menuScreen_ = Screen::Profiles;  // and the menus were on this, for after
  int menuCursor_ = 0;
  void benchmarkScreen();
  BenchReport bench_;
  bool benchAsked_ = false;  // Enter on Benchmark: frame() asks the game to run it
  void calibrateScreen();
  // What's new (menu_news.cpp): one release's notes at a time, newest first.
  void whatsNewScreen();
  std::vector<news::Version> news_;
  size_t newsAt_ = 0;     // which release
  float newsScroll_ = 0;  // how far down its notes, in 1080p pixels
  void startCalibration();
  FtmsTrainer* trainer_ = nullptr;
  Calibration cal_;
  FILE* calLog_ = nullptr;  // calibrate.txt in the profiles' folder, to send on
  Calibration::Step calLogged_ = Calibration::Step::Failed;
  sfx::Mix* mix_ = nullptr;
  std::string soundDir_;
  std::vector<RideSummary> history_;  // the shown profile's rides, newest first
  Suggestion today_;  // what to ride today, from the profile's rides
  void planToday();
  void openWorkout();  // to the ride screen, on the card last picked
  // The profile's rides screen: the weekly view, the list of rides, the
  // personal bests, or (under 14) the stickers.
  enum Tab { Weeks, Rides, BestsTab, StickersTab };
  int tab_ = Weeks;
  Bests bests_;
  void bestsView();
  long now_ = 0;
  std::vector<WeekSummary> weekList_;      // last 12 weeks, oldest first
  std::vector<TrainingState> trend_;       // last 84 days, oldest first
  int streak_ = 0;
  void weeksView();
  void ridesTable();
  // Each profile's saved rides, oldest first, read once per visit to the
  // menus (for young riders' stickers and week strip, rewards.h).
  std::map<std::string, std::vector<RideSummary>> rides_;
  const std::vector<RideSummary>& ridesOf(const Profile& p);
  void stickersView();
  void weekStrip(float y);  // the young rider's week: rides, rest days, today
  void editScreen();
  void stravaScreen();
  MenuResult workoutScreen();
  // The ride screen's two groups: the rides made afresh, and the named
  // routes (the kClassicCard slot of a profile's rides holds their settings).
  bool groupTabs(bool routesOn);
  MenuResult routeScreen();
  int madeCard_ = 0;  // the card to go back to from the routes
  void title(const std::string& t, const std::string& sub);
  void hint(const std::string& h);
  bool typeInto(std::string& s, size_t max, bool digitsOnly);
};
