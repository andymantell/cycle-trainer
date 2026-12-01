// The screen after a ride: what it added up to, the road's profile, and
// "how did that feel?", whose answer nudges the difficulty (hills) or the
// intensity (sessions with target powers) for next time.
#pragma once
#include <string>
#include <vector>

#include "hud.h"
#include "rewards.h"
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
  // Riders under 14 (rewards.h): stickers this ride earned, and a line on
  // the week or tomorrow's rest day. Set after open(); open() clears them.
  bool young = false;
  std::vector<int> stickers;
  std::string weekNote;
  std::vector<std::string> bests;  // personal bests this ride set, then how it went against the ghost
  int newBests = 0;                // how many of those lines are personal bests
  // Heart rate zones (hr_zones.h): the maximum they're from, words for
  // under 14s, and a line when this ride raised the maximum.
  int maxHr = 0;
  bool hrYoung = false;
  std::string hrNote;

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
// A sticker (rewards.h) as a round badge at `c`: in its colour once
// earned, a grey outline until then.
void drawSticker(const Sticker& s, Vector2 c, float r, bool got, const Hud& hud);
