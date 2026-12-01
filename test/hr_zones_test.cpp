// Heart rate zones: the maximum, the zones and their words, the flicker
// guard, time in zone and raising the maximum from a ride.
#include <cstdio>
#include <cstring>
#include <vector>

#include "hr_zones.h"
#include "profile.h"
#include "ride_log.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static std::vector<RideSample> ride(const std::vector<float>& hrs) {
  std::vector<RideSample> out;
  for (size_t i = 0; i < hrs.size(); i++) {
    RideSample s;
    s.t = float(i);
    s.heartRate = hrs[i];
    out.push_back(s);
  }
  return out;
}

int main() {
  // The estimate: 208 - 0.7 x age; no age, an adult of 35.
  CHECK(estimateMaxHr(12) == 200);
  CHECK(estimateMaxHr(45) == 177);
  CHECK(estimateMaxHr(0) == 184);

  // Where the maximum comes from.
  {
    Profile p;
    p.age = 12;
    CHECK(maxHrOf(p).bpm == 200 && maxHrOf(p).from == MaxHrFrom::Age);
    p.seenMaxHr = 195;  // lower than the estimate: the estimate stands
    CHECK(maxHrOf(p).bpm == 200);
    p.seenMaxHr = 207;
    CHECK(maxHrOf(p).bpm == 207 && maxHrOf(p).from == MaxHrFrom::Rides);
    p.maxHr = 190;  // typed wins
    CHECK(maxHrOf(p).bpm == 190 && maxHrOf(p).from == MaxHrFrom::Typed);
  }

  // Zones at 50/60/70/80/90% of 200.
  CHECK(hrZone(0, 200) == 0);
  CHECK(hrZone(120, 0) == 0);
  CHECK(hrZone(60, 200) == 1);  // below 50% counts as recovery
  CHECK(hrZone(100, 200) == 1);
  CHECK(hrZone(119, 200) == 1);
  CHECK(hrZone(120, 200) == 2);
  CHECK(hrZone(140, 200) == 3);
  CHECK(hrZone(160, 200) == 4);
  CHECK(hrZone(180, 200) == 5);
  CHECK(hrZone(215, 200) == 5);
  {
    auto st = hrZoneStarts(184);  // 92, 110.4, 128.8, 147.2, 165.6
    CHECK(st[0] == 92 && st[1] == 111 && st[2] == 129 && st[3] == 148 && st[4] == 166);
    for (int z = 0; z < kHrZones; z++) {
      CHECK(hrZone(float(st[size_t(z)]), 184) == z + 1);
      if (z > 0) CHECK(hrZone(float(st[size_t(z)] - 1), 184) == z);
    }
  }

  // Words: every zone has a name and a few words; "fat burn" for adults
  // only.
  for (int z = 1; z <= kHrZones; z++)
    for (bool young : {false, true}) {
      CHECK(std::strlen(hrZoneName(z, young)) > 0);
      CHECK(std::strlen(hrZoneWhat(z, young)) > 0);
      CHECK(std::strstr(hrZoneWhat(z, true), "fat") == nullptr);
    }
  CHECK(std::strcmp(hrZoneWhat(2, false), "fat burn") == 0);
  CHECK(std::strcmp(hrZoneName(0, false), "") == 0);
  CHECK(std::strcmp(hrZoneName(9, false), hrZoneName(5, false)) == 0);  // clamped

  // The tracker holds a zone until the rate is 2 bpm past the edge.
  {
    HrZoneTracker t;
    CHECK(t.update(130, 200) == 2);
    CHECK(t.update(140, 200) == 2);  // on the edge of 3
    CHECK(t.update(141, 200) == 2);
    CHECK(t.update(142, 200) == 3);
    CHECK(t.update(139, 200) == 3);  // just under: still 3
    CHECK(t.update(138.5f, 200) == 3);
    CHECK(t.update(137.9f, 200) == 2);
    CHECK(t.update(175, 200) == 4);  // two zones up: straight away
    CHECK(t.update(150, 200) == 3);  // two zones down, straight away
    CHECK(t.update(0, 200) == 0);    // strap off
    CHECK(t.update(141, 200) == 3);  // from none: straight in
  }

  // Seconds in each zone.
  {
    auto z = timeInZones(ride({0, 110, 110, 125, 150, 150, 150, 190, 90}), 200);
    CHECK(z[0] == 3 && z[1] == 1 && z[2] == 3 && z[3] == 0 && z[4] == 1);
  }

  // The held peak ignores a spike and strap faults.
  {
    CHECK(heldPeakHr(ride({150, 151, 152, 210, 153, 154, 155, 156, 150})) == 153);  // 210 sits in a run whose low is 153
    CHECK(heldPeakHr(ride({180, 181, 182, 240, 183, 184})) == 0);
    CHECK(heldPeakHr(ride({180, 181})) == 0);
    CHECK(heldPeakHr(ride({190, 191, 192, 193, 194, 195}), 5) == 191);
  }

  // Raising the maximum.
  {
    Profile p;
    p.age = 12;  // 200
    CHECK(maxHrAfterRide(p, 198) == 0 && p.seenMaxHr == 0);
    CHECK(maxHrAfterRide(p, 204) == 204 && p.seenMaxHr == 204);
    CHECK(maxHrOf(p).bpm == 204);
    CHECK(maxHrAfterRide(p, 203) == 0 && p.seenMaxHr == 204);
    p.maxHr = 195;  // typed: rides leave it alone
    CHECK(maxHrAfterRide(p, 210) == 0 && p.seenMaxHr == 204);
  }

  if (failures) std::printf("%d failure(s)\n", failures);
  else std::printf("hr zones: all passed\n");
  return failures ? 1 : 0;
}
