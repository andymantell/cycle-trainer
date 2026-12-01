// Heart rate zones: the usual five, as a share of the rider's maximum heart
// rate (the split Garmin and Polar use by default):
//   1  -60%    Recovery   gentle spin (usually from 50%; here anything
//                         below 60%, so a rider always has a zone)
//   2  60-70%  Easy       "fat burn": the share of energy from fat is highest
//                         here, though harder riding burns more in all
//   3  70-80%  Aerobic    builds fitness
//   4  80-90%  Threshold  hard and steady
//   5  90%+    Maximum    short bursts only
// Riders under 14 get plain words that say how it
// feels instead ("can chat easily"), and nothing about fat.
//
// The maximum comes from, in turn: the number the rider typed on their
// profile; otherwise the higher of an estimate from their age and the
// highest rate they have held on a ride (so the zones follow the rider
// once a hard ride shows the estimate was low).
#pragma once
#include <array>
#include <vector>

struct RideSample;
struct Profile;

constexpr int kHrZones = 5;

// Tanaka, Monahan & Seals (2001): 208 - 0.7 x age. It holds about as
// well for children as anything else does (about 200 at 12). No age given:
// an adult of 35.
int estimateMaxHr(int age);

// Where a profile's maximum comes from, and what it is.
enum class MaxHrFrom { Typed, Age, Rides };
struct MaxHr {
  int bpm = 0;
  MaxHrFrom from = MaxHrFrom::Age;
};
MaxHr maxHrOf(const Profile& p);

// 1..5; 0 with no heart rate or maximum.
int hrZone(float bpm, int maxHr);
// The bpm each zone starts at, [0] for zone 1 (where it would, at 50%)
// .. [4] for zone 5.
std::array<int, kHrZones> hrZoneStarts(int maxHr);
// "Easy"; under 14 "Easy" too, from a list in plain words.
const char* hrZoneName(int zone, bool young);
// What the zone is, in a few words: "fat burn"; under 14 "can chat easily".
const char* hrZoneWhat(int zone, bool young);

// The zone to show, held until the rate is a couple of beats into the next
// one, so it doesn't flicker on a boundary.
struct HrZoneTracker {
  static constexpr float kMargin = 2;  // bpm
  int zone = 0;
  int update(float bpm, int maxHr);
};

// Seconds in each zone over a ride's samples ([0] zone 1 .. [4] zone 5).
std::array<float, kHrZones> timeInZones(const std::vector<RideSample>& samples, int maxHr);

// The highest rate held for `secs` seconds in a row (each sample is a
// second), so one strap spike doesn't count; 0 if none. Rates above 230
// are taken as strap faults and break a run.
int heldPeakHr(const std::vector<RideSample>& samples, int secs = 5);

// What a ride's held peak does to the profile: raises the maximum seen on
// rides when it's higher than the maximum in use (never when the rider
// typed one). The new maximum, or 0 when nothing changed.
int maxHrAfterRide(Profile& p, int heldPeak);
