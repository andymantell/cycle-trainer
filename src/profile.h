// Rider profiles, kept in ~/.config/cycle-trainer/profiles.json (or
// $XDG_CONFIG_HOME). Each has its own body numbers, kit colour and an
// optional Strava connection. The Strava app's own id and secret (one
// per install, from strava.com/settings/api) live in config.json beside it.
#pragma once
#include <string>
#include <vector>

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

// The ride screen's cards: the four kinds of workout, then the Col des
// Marmottes as made.
constexpr int kRideCards = 5;

struct Profile {
  std::string name = "Rider";
  float riderKg = 75, bikeKg = 8;
  float ftp = 220;
  int age = 0;  // years; 0 = not given, treated as an adult
  int jersey = 0;  // index into kJerseys
  StravaLink strava;
  // The ride screen's settings as this rider last left them, one per card,
  // and the card they last picked.
  WorkoutSpec rides[kRideCards] = {defaultSpec(Mode::Climb), defaultSpec(Mode::Rolling), defaultSpec(Mode::Intervals),
                                   defaultSpec(Mode::Random), defaultSpec(Mode::Rolling)};
  int lastCard = 0;
  float mass() const { return riderKg + bikeKg; }
  // Under 14: free-form rides only. British Cycling's advice is no set
  // training sessions until about then.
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
  AppConfig app;

  void load();
  void save() const;
  std::string dir() const;
};

struct Jersey {
  const char* name;
  Color colour, trim;
};
extern const Jersey kJerseys[];
extern const int kJerseyCount;
