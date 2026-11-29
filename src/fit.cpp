#include "fit.h"

#include <algorithm>
#include <cmath>
#include <fstream>

uint16_t fitCrc(const uint8_t* data, size_t n, uint16_t crc) {
  static const uint16_t table[16] = {0x0000, 0xCC01, 0xD801, 0x1400, 0xF001, 0x3C00, 0x2800, 0xE401,
                                     0xA001, 0x6C00, 0x7800, 0xB401, 0x5000, 0x9C01, 0x8801, 0x4400};
  for (size_t i = 0; i < n; i++) {
    uint16_t tmp = table[crc & 0xF];
    crc = (crc >> 4) & 0x0FFF;
    crc = crc ^ tmp ^ table[data[i] & 0xF];
    tmp = table[crc & 0xF];
    crc = (crc >> 4) & 0x0FFF;
    crc = crc ^ tmp ^ table[(data[i] >> 4) & 0xF];
  }
  return crc;
}

namespace {

// Base types, as FIT numbers them.
enum : uint8_t { kEnum = 0x00, kUint8 = 0x02, kUint16 = 0x84, kUint32 = 0x86, kUint32z = 0x8C };

struct Field {
  uint8_t num, size, type;
};

class Writer {
 public:
  std::vector<uint8_t> out;
  // A definition message for local type `local`, little-endian.
  void define(uint8_t local, uint16_t global, std::vector<Field> fields) {
    out.push_back(uint8_t(0x40 | local));
    out.push_back(0);  // reserved
    out.push_back(0);  // little-endian
    put(global, 2);
    out.push_back(uint8_t(fields.size()));
    for (auto& f : fields) out.insert(out.end(), {f.num, f.size, f.type});
  }
  void data(uint8_t local) { out.push_back(local & 0x0F); }
  void put(uint64_t v, int bytes) {
    for (int i = 0; i < bytes; i++) out.push_back(uint8_t(v >> (8 * i)));
  }
};

uint32_t fitTime(double unixSecs) { return uint32_t(std::max(0.0, unixSecs - double(kFitEpoch))); }
uint32_t scaled(double v, double scale, double offset = 0, uint32_t max = 0xFFFFFFFE) {
  double x = std::round((v + offset) * scale);
  return uint32_t(std::clamp(x, 0.0, double(max)));
}

}  // namespace

std::vector<uint8_t> encodeFit(const std::vector<RideSample>& samples, const RideSummary& s) {
  Writer w;
  // Time on the clock (pauses included) against time riding: the records
  // are stamped with the first, so a paused ride shows its gap rather than
  // being squeezed up, and the totals give both.
  const double onClock = std::max(double(s.seconds), samples.empty() ? 0.0 : double(clockOf(samples.back())));
  const uint32_t start = fitTime(double(s.start)), end = start + uint32_t(std::lround(onClock));

  // file_id: an activity, from a development device.
  w.define(0, 0, {{0, 1, kEnum}, {1, 2, kUint16}, {2, 2, kUint16}, {3, 4, kUint32z}, {4, 4, kUint32}});
  w.data(0);
  w.put(4, 1);       // type: activity
  w.put(255, 2);     // manufacturer: development
  w.put(1, 2);       // product
  w.put(start | 1, 4);  // serial number: any non-zero
  w.put(start, 4);   // time created

  // event: timer start and (later) stop.
  w.define(1, 21, {{253, 4, kUint32}, {0, 1, kEnum}, {1, 1, kEnum}});
  w.data(1);
  w.put(start, 4);
  w.put(0, 1);  // timer
  w.put(0, 1);  // start

  // record: a second at a time. Heart rate is 0xFF (FIT's "invalid") for
  // a second without one.
  auto bpm = [](float v) { return v > 0 ? uint32_t(std::clamp(std::lround(v), 1L, 0xFEL)) : 0xFFu; };
  w.define(2, 20, {{253, 4, kUint32}, {5, 4, kUint32}, {2, 2, kUint16}, {6, 2, kUint16}, {7, 2, kUint16}, {4, 1, kUint8},
                   {3, 1, kUint8}});
  const RideSample* before = nullptr;
  for (auto& r : samples) {
    if (before && (clockOf(r) - clockOf(*before)) - (r.t - before->t) > 1.5f) {
      // A pause: the timer stopped after the last record and started again here.
      w.data(1);
      w.put(start + uint32_t(std::lround(clockOf(*before))), 4);
      w.put(0, 1);  // timer
      w.put(4, 1);  // stop all
      w.data(1);
      w.put(start + uint32_t(std::lround(clockOf(r))), 4);
      w.put(0, 1);  // timer
      w.put(0, 1);  // start
    }
    before = &r;
    w.data(2);
    w.put(start + uint32_t(std::lround(clockOf(r))), 4);
    w.put(scaled(r.distance, 100), 4);
    w.put(scaled(r.elevation, 5, 500, 0xFFFE), 2);
    w.put(scaled(r.speed, 1000, 0, 0xFFFE), 2);
    w.put(uint32_t(std::clamp(std::lround(r.power), 0L, 0xFFFEL)), 2);
    w.put(uint32_t(std::clamp(std::lround(r.cadence), 0L, 0xFEL)), 1);
    w.put(bpm(r.heartRate), 1);
  }

  w.data(1);
  w.put(end, 4);
  w.put(0, 1);  // timer
  w.put(4, 1);  // stop all

  // lap and session share their totals.
  const uint32_t elapsed = scaled(onClock, 1000), riding = scaled(s.seconds, 1000), dist = scaled(s.distance, 100);
  const uint32_t ascent = scaled(s.climbed, 1, 0, 0xFFFE);
  const uint32_t avgP = scaled(s.avgPower, 1, 0, 0xFFFE), maxP = scaled(s.maxPower, 1, 0, 0xFFFE),
                 normP = scaled(s.normPower, 1, 0, 0xFFFE);
  const uint32_t avgHr = bpm(s.avgHeartRate), maxHr = bpm(s.maxHeartRate);
  // Speed and cadence: the average speed is distance over time; the
  // average cadence is over the seconds spent pedalling.
  double maxV = 0, cadSum = 0, maxCad = 0;
  int pedalling = 0;
  for (auto& r : samples) {
    maxV = std::max(maxV, double(r.speed));
    maxCad = std::max(maxCad, double(r.cadence));
    if (r.cadence > 0) cadSum += r.cadence, pedalling++;
  }
  const uint32_t avgV = scaled(s.seconds > 0 ? s.distance / s.seconds : 0, 1000, 0, 0xFFFE),
                 topV = scaled(maxV, 1000, 0, 0xFFFE);
  const uint32_t avgCad = scaled(pedalling ? cadSum / pedalling : 0, 1, 0, 0xFE), topCad = scaled(maxCad, 1, 0, 0xFE);
  w.define(3, 19, {{253, 4, kUint32}, {2, 4, kUint32}, {7, 4, kUint32}, {8, 4, kUint32}, {9, 4, kUint32},
                   {21, 2, kUint16}, {19, 2, kUint16}, {20, 2, kUint16}, {33, 2, kUint16}, {13, 2, kUint16},
                   {14, 2, kUint16}, {0, 1, kEnum}, {1, 1, kEnum}, {25, 1, kEnum}, {39, 1, kEnum},
                   {17, 1, kUint8}, {18, 1, kUint8}, {15, 1, kUint8}, {16, 1, kUint8}});
  w.data(3);
  for (uint32_t v : {end, start, elapsed, riding, dist}) w.put(v, 4);
  for (uint32_t v : {ascent, avgP, maxP, normP, avgV, topV}) w.put(v, 2);
  for (uint32_t v : {9u, 1u, 2u, 6u}) w.put(v, 1);  // lap, stop, cycling, indoor cycling
  for (uint32_t v : {avgCad, topCad, avgHr, maxHr}) w.put(v, 1);

  w.define(4, 18, {{253, 4, kUint32}, {2, 4, kUint32}, {7, 4, kUint32}, {8, 4, kUint32}, {9, 4, kUint32},
                   {22, 2, kUint16}, {20, 2, kUint16}, {21, 2, kUint16}, {34, 2, kUint16}, {25, 2, kUint16},
                   {26, 2, kUint16}, {14, 2, kUint16}, {15, 2, kUint16}, {0, 1, kEnum}, {1, 1, kEnum},
                   {5, 1, kEnum}, {6, 1, kEnum}, {18, 1, kUint8}, {19, 1, kUint8}, {16, 1, kUint8},
                   {17, 1, kUint8}});
  w.data(4);
  for (uint32_t v : {end, start, elapsed, riding, dist}) w.put(v, 4);
  for (uint32_t v : {ascent, avgP, maxP, normP, 0u, 1u, avgV, topV}) w.put(v, 2);
  for (uint32_t v : {8u, 1u, 2u, 6u}) w.put(v, 1);  // session, stop, cycling, indoor cycling
  for (uint32_t v : {avgCad, topCad, avgHr, maxHr}) w.put(v, 1);

  w.define(5, 34, {{253, 4, kUint32}, {0, 4, kUint32}, {1, 2, kUint16}, {2, 1, kEnum}, {3, 1, kEnum}, {4, 1, kEnum}});
  w.data(5);
  w.put(end, 4);
  w.put(riding, 4);
  w.put(1, 2);   // one session
  w.put(0, 1);   // manual
  w.put(26, 1);  // activity
  w.put(1, 1);   // stop

  // The 14-byte header (with its own CRC), the records, then the file CRC.
  std::vector<uint8_t> file;
  auto put = [&](uint64_t v, int bytes) {
    for (int i = 0; i < bytes; i++) file.push_back(uint8_t(v >> (8 * i)));
  };
  file.push_back(14);
  file.push_back(0x20);  // protocol 2.0
  put(2132, 2);          // profile version 21.32
  put(w.out.size(), 4);
  file.insert(file.end(), {'.', 'F', 'I', 'T'});
  put(fitCrc(file.data(), 12), 2);
  file.insert(file.end(), w.out.begin(), w.out.end());
  put(fitCrc(file.data(), file.size()), 2);
  return file;
}

bool writeFit(const std::string& path, const std::vector<RideSample>& samples, const RideSummary& s) {
  auto bytes = encodeFit(samples, s);
  std::ofstream out(path, std::ios::binary);
  if (!out) return false;
  out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
  return bool(out);
}
