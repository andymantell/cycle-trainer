// Rider profiles, kept in ~/.config/cycle-trainer/profiles.json (or
// $XDG_CONFIG_HOME). Each has its own body numbers, kit colour and an
// optional Strava connection. The Strava app's own id and secret (one
// per install, from strava.com/settings/api) live in config.json beside it.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "camera.h"
#include "raylib.h"
#include "workout.h"

struct StravaLink {
  bool enabled = false;       // upload rides for this profile
  std::string athlete;        // name shown once connected
  std::string refreshToken;   // long-lived; empty = not connected
  std::string accessToken;    // six hours
  long expiresAt = 0;         // unix seconds
  bool connected() const { return !refreshToken.empty(); }
};

// The ride screen's cards: the first four kinds of workout, the Col des
// Marmottes as made, the structured sessions, the FTP ramp test, then
// the rider's own workout files. The order is how profiles.json keeps
// each card's settings, so new cards go on the end.
constexpr int kRideCards = 15;
constexpr int kRampCard = 13;
constexpr int kCustomCard = 14;
constexpr int kClassicCard = 4;
inline Mode cardMode(int card) {
  return card == kClassicCard ? Mode::Rolling : card < kClassicCard ? Mode(card) : Mode(card - 1);
}

struct Profile {
  std::string id;  // stable, for the profile's ride folder; made on first save
  std::string name = "Rider";
  float riderKg = 75, bikeKg = 8;
  float ftp = 220;
  int age = 0;  // years; 0 = not given, treated as an adult
  // Maximum heart rate for the zones (see hr_zones.h): what the rider
  // typed, 0 for automatic; and the highest held on a ride so far.
  int maxHr = 0, seenMaxHr = 0;
  int jersey = 0;  // index into kJerseys
  // Virtual gears on hills rides: Up/Down shift (see control.h).
  bool gears = false;
  // The riding camera this rider last chose (C while riding, see camera.h):
  // 0 the diorama, 1 chase (the default), 2 first person.
  int camera = int(kDefaultCam);
  // Rides a week to aim for, 0 for none (see training.h).
  int weeklyGoal = 3;
  StravaLink strava;
  // The ride screen's settings as this rider last left them, one per card,
  // and the card they last picked.
  std::array<WorkoutSpec, kRideCards> rides = [] {
    std::array<WorkoutSpec, kRideCards> r;
    for (int c = 0; c < kRideCards; c++) r[size_t(c)] = defaultSpec(cardMode(c));
    return r;
  }();
  int lastCard = 0;
  float mass() const { return riderKg + bikeKg; }
  // Under 14: free-form rides only. British Cycling's advice is no set
  // training sessions until about then. No ramp test either (a ride to
  // failure); their FTP comes from their rides (see ftp.h).
  bool young() const { return age > 0 && age < 14; }
};

struct AppConfig {
  std::string stravaClientId, stravaClientSecret;
  std::string browser;  // command to open a URL, if the usual ones aren't there
  bool stravaReady() const { return !stravaClientId.empty() && !stravaClientSecret.empty(); }
};

struct Profiles {
  std::vector<Profile> list;
  int last = 0;  // the one picked last time
  std::string trainer;  // the Bluetooth address of the trainer ridden last, "" if none yet
  AppConfig app;

  // A damaged profiles.json is set aside as profiles.json.damaged and the
  // last good copy (profiles.json.bak) is used, rather than starting again
  // from one default rider and saving over what was there.
  void load();
  // False (with `problem` set) if the file couldn't be written; the file
  // that was there is then left as it was. The one before each save is kept
  // as profiles.json.bak.
  bool save();
  // What went wrong with the last load or save, to show the rider; "" if nothing.
  std::string problem;
  std::string dir() const;
  // Where a profile's rides are kept (see ride_log.h).
  std::string ridesDir(const Profile& p) const { return dir() + "/rides/" + p.id; }
};

struct Jersey {
  const char* name;
  Color colour, trim;
};
extern const Jersey kJerseys[];
extern const int kJerseyCount;
