// Connecting a profile to Strava (OAuth), following
// developers.strava.com/docs/authentication. The laptop has no browser,
// so the person opens the sign-in page on their phone (a QR code), and
// after approving, the phone lands on a localhost page that won't load;
// its address holds a one-time code, which they type into the game.
//
// Not yet tried against Strava itself: it needs the person's own API app.
// The upload (POST /api/v3/uploads) comes with FIT recording.
#pragma once
#include <string>

#include "profile.h"

std::string stravaAuthorizeUrl(const AppConfig& app);
// Swap the code for tokens; fills link on success, else returns the error.
bool stravaExchangeCode(const AppConfig& app, const std::string& code, StravaLink& link, std::string& error);
// Make sure link.accessToken is good for at least an hour.
bool stravaRefresh(const AppConfig& app, StravaLink& link, std::string& error);
