// The screen after a ride: what it added up to, the road's profile, and
// "how did that feel?", whose answer nudges the difficulty (hills) or the
// intensity (sessions with target powers) for next time.
#pragma once
#include <string>
#include <vector>

#include "hud.h"
#include "ride_log.h"

class ResultsScreen {
 public:
  explicit ResultsScreen(Hud& hud) : hud_(hud) {}
  void open(const RideSummary& s, std::vector<RideSample> samples, std::string rider, Adjust adjust, int now, bool saved);
  // Call between BeginDrawing/EndDrawing. True once the rider is done.
  bool frame();
  Feel feel() const { return feel_; }
  std::string strava;  // a line about the Strava upload, set each frame
  std::string ftp;     // what the ride did to the rider's FTP (FtpChange::line), if anything
  std::string week;    // how the week's going (set after open)
  float load = -1;     // the ride's training load; below 0 not shown (young riders)
  std::vector<std::string> bests;  // personal bests this ride set, then how it went against the ghost
  int newBests = 0;                // how many of those lines are personal bests

 private:
  Hud& hud_;
  RideSummary s_;
  std::vector<RideSample> samples_;
  std::string rider_;
  Adjust adjust_ = Adjust::Difficulty;
  int now_ = 100;  // the difficulty or intensity this ride had
  bool saved_ = false;
  int choice_ = 1;  // highlighted answer: 0 too easy, 1 about right, 2 too hard
  Feel feel_ = Feel::Unsaid;
};

std::string clockText(float seconds);  // 4:05 or 1:02:03
