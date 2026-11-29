// A ride as a FIT activity file, the format Strava (and Garmin) take:
// file_id, a timer start, a record a second (power, cadence, heart
// rate, speed, distance, altitude), a timer stop, then one lap, one session and the
// activity. Field numbers and scales follow Garmin's FIT profile; the
// file is checked by decoding it with an independent FIT reader.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "ride_log.h"

constexpr uint32_t kFitEpoch = 631065600;  // 1989-12-31 00:00 UTC, in unix seconds

uint16_t fitCrc(const uint8_t* data, size_t n, uint16_t crc = 0);
std::vector<uint8_t> encodeFit(const std::vector<RideSample>& samples, const RideSummary& s);
bool writeFit(const std::string& path, const std::vector<RideSample>& samples, const RideSummary& s);
