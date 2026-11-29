// Connecting a profile to Strava (OAuth), following
// developers.strava.com/docs/authentication. The laptop has no browser,
// so the person opens the sign-in page on their phone (a QR code), and
// after approving, the phone lands on a localhost page that won't load;
// its address holds a one-time code, which they type into the game.
//
// Not yet tried against Strava itself: it needs the person's own API app.
// Rides go up as FIT files through POST /api/v3/uploads (see
// developers.strava.com/docs/uploads), then GET /uploads/:id until done.
#pragma once
#include <string>

#include "profile.h"

std::string stravaAuthorizeUrl(const AppConfig& app);
// Swap the code for tokens; fills link on success, else returns the error.
bool stravaExchangeCode(const AppConfig& app, const std::string& code, StravaLink& link, std::string& error);
// Make sure link.accessToken is good for at least an hour.
// `rejected` (if given) is set when Strava turned the refresh token down,
// so trying again won't help: the profile needs connecting again.
bool stravaRefresh(const AppConfig& app, StravaLink& link, std::string& error, bool* rejected = nullptr);

struct UploadResult {
  bool done = false;      // on Strava (or Strava already had it): don't send again
  long long activityId = 0;
  std::string error;      // why not, when not done
  // Not done, and trying again won't help: Strava read the file and turned
  // it down (refused), or no longer accepts this profile's sign-in
  // (unauthorised). Otherwise it's worth trying again later.
  bool refused = false, unauthorised = false;
};
// Upload one FIT file as a virtual ride and wait (up to about a minute)
// for Strava to make it an activity. `api` is the API's base URL, for
// tests; empty for Strava's own (or $CYCLE_TRAINER_STRAVA_API if set).
UploadResult stravaUpload(const std::string& accessToken, const std::string& fitPath, const std::string& name,
                          const std::string& externalId, const std::string& api = "");
