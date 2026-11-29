#include "ftms.h"

#include "heart_rate.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

std::string bleUuid(const std::string& s) {
  std::string u;
  for (char c : s) u += char(std::tolower(static_cast<unsigned char>(c)));
  if (u.size() == 4) return "0000" + u + "-0000-1000-8000-00805f9b34fb";
  return u;
}

namespace ftms {
namespace {

struct Reader {
  const Bytes& b;
  size_t at = 0;
  bool ok = true;
  bool need(size_t n) { return ok = ok && at + n <= b.size(); }
  unsigned u8() { return need(1) ? b[at++] : 0; }
  unsigned u16() {
    if (!need(2)) return 0;
    unsigned v = b[at] | (b[at + 1] << 8);
    at += 2;
    return v;
  }
  int s16() { return int16_t(u16()); }
  unsigned u24() {
    if (!need(3)) return 0;
    unsigned v = b[at] | (b[at + 1] << 8) | (b[at + 2] << 16);
    at += 3;
    return v;
  }
  uint32_t u32() {
    unsigned lo = u16(), hi = u16();
    return lo | (uint32_t(hi) << 16);
  }
  void skip(size_t n) {
    if (need(n)) at += n;
  }
};

void put16(Bytes& b, int v) {
  b.push_back(uint8_t(v & 0xff));
  b.push_back(uint8_t((v >> 8) & 0xff));
}

}  // namespace

bool parseBikeData(const Bytes& b, BikeData* out) {
  Reader r{b};
  unsigned f = r.u16();
  BikeData d;
  if (!(f & (1u << 0))) d.speedKmh = r.u16() * 0.01f;  // "More Data" clear: speed is here
  if (f & (1u << 1)) d.avgSpeedKmh = r.u16() * 0.01f;
  if (f & (1u << 2)) d.cadence = r.u16() * 0.5f;
  if (f & (1u << 3)) d.avgCadence = r.u16() * 0.5f;
  if (f & (1u << 4)) d.distanceM = int(r.u24());
  if (f & (1u << 5)) d.resistance = r.s16();
  if (f & (1u << 6)) d.power = r.s16();
  if (f & (1u << 7)) d.avgPower = r.s16();
  if (f & (1u << 8)) r.skip(5);  // energy: total, per hour, per minute
  if (f & (1u << 9)) d.heartRate = int(r.u8());
  if (f & (1u << 10)) r.skip(1);  // metabolic equivalent
  if (f & (1u << 11)) d.elapsedS = int(r.u16());
  if (!r.ok) return false;
  *out = d;
  return true;
}

bool parseFeatures(const Bytes& b, Features* out) {
  Reader r{b};
  Features f;
  f.machine = r.u32();
  f.target = r.u32();
  if (!r.ok) return false;
  *out = f;
  return true;
}

bool parseResistanceRange(const Bytes& b, ResistanceRange* out) {
  Reader r{b};
  ResistanceRange rr;
  rr.min = r.s16() * 0.1f;
  rr.max = r.s16() * 0.1f;
  rr.step = r.u16() * 0.1f;
  if (!r.ok || rr.max <= rr.min) return false;
  if (rr.step <= 0) rr.step = 0.1f;
  *out = rr;
  return true;
}

Bytes requestControl() { return {RequestControl}; }
Bytes startResume() { return {StartResume}; }
Bytes reset() { return {Reset}; }

Bytes simulation(float gradePct, float crr, float cw, float windMs) {
  Bytes b{SetSimulation};
  put16(b, int(std::lround(std::clamp(windMs, -32.0f, 32.0f) * 1000)));
  put16(b, int(std::lround(std::clamp(gradePct, -40.0f, 40.0f) * 100)));
  b.push_back(uint8_t(std::clamp(std::lround(crr * 10000), 0L, 255L)));
  b.push_back(uint8_t(std::clamp(std::lround(cw * 100), 0L, 255L)));
  return b;
}

Simulation gearedSimulation(float gradePct, float factor, float crr, float cw) {
  return {factor * gradePct + (factor - 1) * crr * 100, crr, cw * factor};
}

// The spec gives the level as a uint8 in steps of 0.1, which tops out at
// 25.5; trainers whose range goes higher take it as a sint16 instead.
Bytes resistance(float level) {
  long raw = std::lround(level * 10);
  Bytes b{SetResistance};
  if (raw >= 0 && raw <= 255) b.push_back(uint8_t(raw));
  else put16(b, int(std::clamp(raw, -32768L, 32767L)));
  return b;
}

Bytes targetPower(int watts) {
  Bytes b{SetPower};
  put16(b, std::clamp(watts, 0, 4000));
  return b;
}

bool parseReply(const Bytes& b, Reply* out) {
  if (b.size() < 3 || b[0] != Response) return false;
  out->op = b[1];
  out->result = b[2];
  return true;
}

const char* resultName(uint8_t r) {
  switch (r) {
    case Success: return "ok";
    case NotSupported: return "not supported";
    case InvalidParameter: return "invalid parameter";
    case Failed: return "failed";
    case NotPermitted: return "control not permitted";
  }
  return "unknown result";
}

}  // namespace ftms

bool looksLikeTrainer(const BleDevice& d) {
  std::string svc = bleUuid(ftms::kService);
  for (auto& u : d.uuids)
    if (bleUuid(u) == svc) return true;
  return false;
}

// --- FtmsTrainer ---------------------------------------------------------

FtmsTrainer::FtmsTrainer(std::unique_ptr<BleCentral> ble, Options o) : ble_(std::move(ble)), opt_(std::move(o)) {}

FtmsTrainer::~FtmsTrainer() {
  if (ble_) ble_->stop();
}

void FtmsTrainer::start() {
  std::string err;
  if (!ble_->start(&err)) {
    state_ = State::NoBluetooth;
    log("no Bluetooth: " + err);
    return;
  }
  ble_->every(250, [this] { tick(); });
  ble_->post([this] { scan(); });
}

void FtmsTrainer::log(const std::string& s) {
  std::lock_guard<std::mutex> l(m_);
  log_.push_back(s);
  if (log_.size() > 200) log_.erase(log_.begin());
}

std::vector<std::string> FtmsTrainer::takeLog() {
  std::lock_guard<std::mutex> l(m_);
  std::vector<std::string> out;
  out.swap(log_);
  return out;
}

void FtmsTrainer::scan() {
  state_ = State::Scanning;
  scanning_ = true;
  log(opt_.address.empty() ? "looking for a trainer" : "looking for " + opt_.address);
  ble_->scan(true, [this](const BleDevice& d) { found(d); });
}

void FtmsTrainer::found(const BleDevice& d) {
  if (!scanning_) return;
  bool match = opt_.address.empty() ? looksLikeTrainer(d) : d.address == opt_.address;
  if (!match) return;
  scanning_ = false;
  ble_->scan(false, nullptr);
  {
    std::lock_guard<std::mutex> l(m_);
    name_ = d.name.empty() ? "Trainer" : d.name;
    address_ = d.address;
  }
  log("found " + (d.name.empty() ? std::string("a trainer") : d.name) + " at " + d.address + ", connecting");
  state_ = State::Connecting;
  ble_->connect(d.address, [this](bool ok, const std::string& err) { connected(ok, err); });
}

void FtmsTrainer::connected(bool ok, const std::string& err) {
  if (!ok) {
    log("couldn't connect: " + err);
    retryAt_ = ble_->now() + 2;
    state_ = State::Off;
    return;
  }
  if (!ble_->has(ftms::kBikeData) || !ble_->has(ftms::kControl)) {
    log("connected, but it has no FTMS bike data and control point");
    ble_->disconnect();
    retryAt_ = ble_->now() + 5;
    state_ = State::Off;
    return;
  }
  log("connected");
  state_ = State::Setup;
  ble_->onDisconnect([this] { dropped(); });
  setup(0);
}

// Reads what the trainer can do, subscribes, then takes control.
void FtmsTrainer::setup(int step) {
  if (state_ != State::Setup) return;
  auto next = [this, step] { ble_->post([this, step] { setup(step + 1); }); };
  switch (step) {
    case 0:
      if (!ble_->has(ftms::kFeature)) return next();
      ble_->read(ftms::kFeature, [this, next](bool ok, const Bytes& b) {
        ftms::Features f;
        if (ok && ftms::parseFeatures(b, &f)) {
          std::lock_guard<std::mutex> l(m_);
          features_ = f;
        }
        char s[160];
        std::snprintf(s, sizeof s, "features: power %s, cadence %s, simulation %s, resistance %s, ERG %s",
                      f.power() ? "yes" : "no", f.cadence() ? "yes" : "no", f.simulation() ? "yes" : "no",
                      f.resistanceTarget() ? "yes" : "no", f.powerTarget() ? "yes" : "no");
        log(ok ? s : "couldn't read features");
        next();
      });
      return;
    case 1:
      if (!ble_->has(ftms::kResistanceRange)) return next();
      ble_->read(ftms::kResistanceRange, [this, next](bool ok, const Bytes& b) {
        ftms::ResistanceRange rr;
        if (ok && ftms::parseResistanceRange(b, &rr)) {
          {
            std::lock_guard<std::mutex> l(m_);
            range_ = rr;
          }
          char s[96];
          std::snprintf(s, sizeof s, "resistance range %.1f to %.1f in steps of %.1f", rr.min, rr.max, rr.step);
          log(s);
        }
        next();
      });
      return;
    case 2:
      ble_->subscribe(
          ftms::kControl, [this](const Bytes& b) { reply(b); },
          [this, next](bool ok, const std::string& err) {
            if (!ok) log("couldn't subscribe to the control point: " + err);
            next();
          });
      return;
    case 3:
      if (!ble_->has(ftms::kStatus)) return next();
      ble_->subscribe(
          ftms::kStatus,
          [this](const Bytes& b) {
            char s[64];
            std::snprintf(s, sizeof s, "status 0x%02x (%zu bytes)", b.empty() ? 0 : b[0], b.size());
            log(s);
          },
          [next](bool, const std::string&) { next(); });
      return;
    case 4:
      ble_->subscribe(
          ftms::kBikeData,
          [this](const Bytes& b) {
            ftms::BikeData d;
            if (!ftms::parseBikeData(b, &d)) return;
            std::lock_guard<std::mutex> l(m_);
            if (d.power) power_ = float(std::max(0, *d.power));
            if (d.cadence) cadence_ = *d.cadence;
            dataAt_ = ble_->now();
            // A Hub with a strap paired passes the rate on; 0 means none.
            if (d.heartRate && *d.heartRate >= 25 && *d.heartRate <= 250 && hrSource_ != "heart rate service") {
              if (hrSource_.empty()) {
                hrSource_ = "bike data";
                log_.push_back("heart rate: in the trainer's bike data");
              }
              hr_ = *d.heartRate;
              hrAt_ = dataAt_;
            }
          },
          [this, next](bool ok, const std::string& err) {
            if (!ok) log("couldn't subscribe to bike data: " + err);
            next();
          });
      return;
    case 5:
      // A trainer that relays a strap may offer the Heart Rate Service too.
      if (!ble_->has(hrs::kMeasurement)) return next();
      ble_->subscribe(
          hrs::kMeasurement,
          [this](const Bytes& b) {
            hrs::Measurement m;
            if (!hrs::parse(b, &m)) return;
            int v = hrs::usable(m);
            if (v <= 0) return;
            std::lock_guard<std::mutex> l(m_);
            if (hrSource_ != "heart rate service") {
              hrSource_ = "heart rate service";
              log_.push_back("heart rate: from the trainer's heart rate service");
            }
            hr_ = v;
            hrAt_ = ble_->now();
          },
          [this, next](bool ok, const std::string& err) {
            log(ok ? "subscribed to the trainer's heart rate service" : "couldn't subscribe to heart rate: " + err);
            next();
          });
      return;
    case 6:
      state_ = State::Ready;
      haveControl_ = false;
      controlTries_ = 0;
      inFlight_ = false;
      queue_.clear();
      sentGrade_.reset();
      enqueue({Command::Control, ftms::requestControl()});
      enqueue({Command::Start, ftms::startResume()});
      log("ready");
      return;
  }
}

void FtmsTrainer::dropped() {
  log("trainer disconnected");
  state_ = State::Off;
  inFlight_ = false;
  haveControl_ = false;
  queue_.clear();
  {
    std::lock_guard<std::mutex> l(m_);
    power_ = 0;
    cadence_ = -1;
    dataAt_ = -1e9;
    hr_ = 0;
    hrAt_ = -1e9;
    hrSource_.clear();
  }
  retryAt_ = ble_->now() + 2;
}

void FtmsTrainer::enqueue(Command c) {
  // Only the newest of a setting matters: drop any older one still waiting
  // (but not the one already sent, which its reply will take off).
  if (c.kind == Command::Grade || c.kind == Command::Resistance || c.kind == Command::Power)
    queue_.erase(std::remove_if(queue_.begin() + (inFlight_ && !queue_.empty() ? 1 : 0), queue_.end(),
                                [](const Command& q) {
                                  return q.kind == Command::Grade || q.kind == Command::Resistance ||
                                         q.kind == Command::Power;
                                }),
                 queue_.end());
  queue_.push_back(std::move(c));
  pump();
}

// Sends the next command once the last one has been answered.
void FtmsTrainer::pump() {
  if (inFlight_ || queue_.empty() || state_ != State::Ready) return;
  inFlight_ = true;
  sentAt_ = ble_->now();
  Bytes b = queue_.front().bytes;
  ble_->write(ftms::kControl, b, [this](bool ok, const std::string& err) {
    if (ok) return;  // the reply comes as an indication
    log("control point write failed: " + err);
    if (!queue_.empty()) queue_.pop_front();
    inFlight_ = false;
    pump();
  });
}

void FtmsTrainer::reply(const Bytes& b) {
  ftms::Reply r;
  if (!ftms::parseReply(b, &r)) return;
  if (!inFlight_ || queue_.empty()) return;
  Command c = queue_.front();
  queue_.pop_front();
  inFlight_ = false;
  if (r.op != c.bytes[0]) log("reply for a different command; carrying on");
  char s[96];
  std::snprintf(s, sizeof s, "command 0x%02x: %s", r.op, ftms::resultName(r.result));
  bool quiet = c.kind == Command::Grade && r.result == ftms::Success;
  if (!quiet || opt_.verbose) log(s);
  if (c.kind == Command::Control) {
    haveControl_ = r.result == ftms::Success;
    if (!haveControl_ && ++controlTries_ < 5) queue_.push_front({Command::Control, ftms::requestControl()});
  }
  if (r.result == ftms::NotPermitted && c.kind != Command::Control) {
    // The trainer forgot we had control (it does after a reset): ask again, then resend.
    queue_.push_front(c);
    queue_.push_front({Command::Control, ftms::requestControl()});
  }
  pump();
}

void FtmsTrainer::tick() {
  double t = ble_->now();
  if (state_ == State::Off && t >= retryAt_) return scan();
  if (state_ != State::Ready) return;
  if (inFlight_ && t - sentAt_ > opt_.replyTimeout) {
    log("no reply from the trainer; moving on");
    if (!queue_.empty()) queue_.pop_front();
    inFlight_ = false;
  }
  // Grade, at most once per minGap, and only when it's moved; a gear
  // change goes at once, so a shift is felt as it's made.
  bool shifted = wantGear_ != sentGear_;
  if (wantGrade_ && (shifted || t - lastGradeAt_ >= opt_.minGap) &&
      (!sentGrade_ || shifted || std::fabs(*wantGrade_ - *sentGrade_) >= 0.05f)) {
    sentGrade_ = wantGrade_;
    sentGear_ = wantGear_;
    lastGradeAt_ = t;
    ftms::Simulation sim = ftms::gearedSimulation(*wantGrade_, wantGear_, opt_.crr, opt_.cw);
    enqueue({Command::Grade, ftms::simulation(sim.grade, sim.crr, sim.cw)});
  }
  pump();
}

void FtmsTrainer::setGrade(float pct, float gear) {
  ble_->post([this, pct, gear] { wantGrade_ = pct, wantGear_ = gear; });
}

void FtmsTrainer::setResistance(float level) {
  ble_->post([this, level] {
    wantGrade_.reset();
    sentGrade_.reset();
    ftms::ResistanceRange rr = resistanceRange();
    float v = rr.min + std::clamp(level, 0.0f, 1.0f) * (rr.max - rr.min);
    v = std::round(v / rr.step) * rr.step;
    char s[64];
    std::snprintf(s, sizeof s, "resistance %.0f%% (level %.1f)", level * 100, v);
    log(s);
    enqueue({Command::Resistance, ftms::resistance(v)});
  });
}

void FtmsTrainer::setTargetPower(int watts) {
  ble_->post([this, watts] {
    wantGrade_.reset();
    sentGrade_.reset();
    log("target power " + std::to_string(watts) + " W");
    enqueue({Command::Power, ftms::targetPower(watts)});
  });
}

bool FtmsTrainer::fresh() const {
  std::lock_guard<std::mutex> l(m_);
  return ble_->now() - dataAt_ < opt_.staleAfter;
}

float FtmsTrainer::power() const {
  if (!fresh()) return 0;
  std::lock_guard<std::mutex> l(m_);
  return power_;
}

float FtmsTrainer::cadence() const {
  if (!fresh()) return 0;
  std::lock_guard<std::mutex> l(m_);
  return cadence_;
}

int FtmsTrainer::heartRate() const {
  std::lock_guard<std::mutex> l(m_);
  return ble_->now() - hrAt_ < opt_.hrStaleAfter ? hr_ : 0;
}

std::string FtmsTrainer::heartRateSource() const {
  std::lock_guard<std::mutex> l(m_);
  return hrSource_;
}

std::string FtmsTrainer::name() const {
  std::lock_guard<std::mutex> l(m_);
  return name_.empty() ? "Trainer" : name_;
}

std::string FtmsTrainer::address() const {
  std::lock_guard<std::mutex> l(m_);
  return address_;
}

ftms::Features FtmsTrainer::features() const {
  std::lock_guard<std::mutex> l(m_);
  return features_;
}

ftms::ResistanceRange FtmsTrainer::resistanceRange() const {
  std::lock_guard<std::mutex> l(m_);
  return range_;
}

std::string FtmsTrainer::status() const {
  const char* st[] = {"off", "no Bluetooth", "looking", "connecting", "setting up", "ready"};
  char s[160];
  if (live() && heartRate() > 0)
    std::snprintf(s, sizeof s, "%s: %.0f W, %.0f rpm, %d bpm", name().c_str(), power(), std::max(0.0f, cadence()),
                  heartRate());
  else if (live())
    std::snprintf(s, sizeof s, "%s: %.0f W, %.0f rpm", name().c_str(), power(), std::max(0.0f, cadence()));
  else
    std::snprintf(s, sizeof s, "%s: %s%s", name().c_str(), st[int(state())],
                  state() == State::Ready ? " (no data yet)" : "");
  return s;
}
