// Keeping rides: filing a finished ride for its profile, and picking up a
// ride that was cut short (a crash, a power cut, the window closed) from
// the journal the ride log writes as it goes (see RideLog::journal).
#pragma once
#include <string>
#include <vector>

#include "profile.h"
#include "ride_log.h"

// Where a profile's ride in progress is written while it is ridden.
std::string journalPath(const Profiles& ps, const Profile& p);

// Files a ride (as the end of a ride does in main.cpp): its summary into the profile's rides.json, and its FIT
// file beside it, or into pending/ for Strava when the profile uploads
// and a real trainer made all the power (`real`). False if the summary
// couldn't be saved. `queued` is set to whether it now waits for Strava.
bool keepRide(const Profiles& ps, const Profile& p, const RideSummary& s, const std::vector<RideSample>& samples,
              bool real, bool* queued = nullptr);

// Rides left in progress by a run that never finished them: each one long
// enough to count is filed as keepRide would, and its journal removed.
// Returns how many were filed. Call at start-up, before any ride.
int recoverRides(const Profiles& ps);
