#include "heart_rate.h"

#include <cstdio>

namespace hrs {

bool parse(const Bytes& b, Measurement* out) {
  if (b.empty()) return false;
  const unsigned f = b[0];
  size_t at = 1;
  auto u16 = [&](unsigned* v) {
    if (at + 2 > b.size()) return false;
    *v = b[at] | (b[at + 1] << 8);
    at += 2;
    return true;
  };
  Measurement m;
  unsigned v = 0;
  if (f & 0x01) {
    if (!u16(&v)) return false;
  } else {
    if (at + 1 > b.size()) return false;
    v = b[at++];
  }
  m.bpm = int(v);
  // Bits 1-2: 0 or 1, contact not supported; 2, supported but not touching; 3, touching.
  if (f & 0x04) m.contact = (f & 0x02) != 0;
  if (f & 0x08) {
    if (!u16(&v)) return false;  // energy expended, kJ: not used
  }
  if (f & 0x10)
    while (at + 2 <= b.size()) {
      u16(&v);
      m.rr.push_back(float(v) / 1024.0f);
    }
  *out = m;
  return true;
}

int usable(const Measurement& m) {
  if (m.contact && !*m.contact) return 0;
  if (m.bpm < 25 || m.bpm > 250) return 0;
  return m.bpm;
}

}  // namespace hrs

bool looksLikeHeartRate(const BleDevice& d) {
  std::string hr = bleUuid(hrs::kService), ftms = bleUuid("1826");
  bool isHr = false, isTrainer = false;
  for (auto& u : d.uuids) {
    std::string x = bleUuid(u);
    isHr |= x == hr;
    isTrainer |= x == ftms;
  }
  return isHr && !isTrainer;
}

HeartRateMonitor::HeartRateMonitor(std::unique_ptr<BleCentral> ble, Options o) : ble_(std::move(ble)), opt_(std::move(o)) {}

HeartRateMonitor::~HeartRateMonitor() {
  if (ble_) ble_->stop();
}

void HeartRateMonitor::start() {
  std::string err;
  if (!ble_->start(&err)) {
    state_ = State::NoBluetooth;
    log("no Bluetooth: " + err);
    return;
  }
  ble_->every(500, [this] { tick(); });
  ble_->post([this] { scan(); });
}

void HeartRateMonitor::log(const std::string& s) {
  std::lock_guard<std::mutex> l(m_);
  log_.push_back(s);
  if (log_.size() > 200) log_.erase(log_.begin());
}

std::vector<std::string> HeartRateMonitor::takeLog() {
  std::lock_guard<std::mutex> l(m_);
  std::vector<std::string> out;
  out.swap(log_);
  return out;
}

// Looks in bursts (15 s on, 45 s off) rather than all ride long: scanning
// beside a connected trainer can make some adapters drop packets.
void HeartRateMonitor::scan() {
  state_ = State::Scanning;
  scanning_ = true;
  retryAt_ = ble_->now() + 15;
  ble_->scan(true, [this](const BleDevice& d) { found(d); });
}

void HeartRateMonitor::found(const BleDevice& d) {
  if (!scanning_) return;
  bool match = opt_.address.empty() ? looksLikeHeartRate(d) : d.address == opt_.address;
  if (!match) return;
  scanning_ = false;
  ble_->scan(false, nullptr);
  {
    std::lock_guard<std::mutex> l(m_);
    name_ = d.name.empty() ? "Heart rate strap" : d.name;
    address_ = d.address;
  }
  log("found " + (d.name.empty() ? std::string("a heart rate strap") : d.name) + " at " + d.address + ", connecting");
  state_ = State::Connecting;
  ble_->connect(d.address, [this](bool ok, const std::string& err) { connected(ok, err); });
}

void HeartRateMonitor::connected(bool ok, const std::string& err) {
  if (!ok || !ble_->has(hrs::kMeasurement)) {
    log(ok ? "connected, but it has no heart rate measurement" : "couldn't connect: " + err);
    if (ok) ble_->disconnect();
    state_ = State::Off;
    retryAt_ = ble_->now() + 5;
    return;
  }
  ble_->onDisconnect([this] { dropped(); });
  ble_->subscribe(
      hrs::kMeasurement,
      [this](const Bytes& b) {
        hrs::Measurement m;
        if (!hrs::parse(b, &m)) return;
        int v = hrs::usable(m);
        if (v <= 0) return;
        std::lock_guard<std::mutex> l(m_);
        bpm_ = v;
        at_ = ble_->now();
      },
      [this](bool ok, const std::string& err) {
        if (!ok) {
          log("couldn't subscribe to heart rate: " + err);
          ble_->disconnect();
          state_ = State::Off;
          retryAt_ = ble_->now() + 5;
          return;
        }
        log("ready");
        state_ = State::Ready;
      });
}

void HeartRateMonitor::dropped() {
  log("heart rate strap disconnected");
  state_ = State::Off;
  {
    std::lock_guard<std::mutex> l(m_);
    bpm_ = 0;
    at_ = -1e9;
  }
  retryAt_ = ble_->now() + 2;
}

void HeartRateMonitor::tick() {
  double t = ble_->now();
  if (state_ == State::Scanning && t >= retryAt_) {
    scanning_ = false;
    ble_->scan(false, nullptr);
    state_ = State::Off;
    retryAt_ = t + 45;
  } else if (state_ == State::Off && t >= retryAt_) {
    scan();
  }
}

int HeartRateMonitor::bpm() const {
  std::lock_guard<std::mutex> l(m_);
  return ble_->now() - at_ < opt_.staleAfter ? bpm_ : 0;
}

std::string HeartRateMonitor::name() const {
  std::lock_guard<std::mutex> l(m_);
  return name_.empty() ? "Heart rate strap" : name_;
}

std::string HeartRateMonitor::address() const {
  std::lock_guard<std::mutex> l(m_);
  return address_;
}

std::string HeartRateMonitor::status() const {
  const char* st[] = {"off", "no Bluetooth", "looking", "connecting", "ready"};
  char s[160];
  int b = bpm();
  if (state() == State::Ready && b > 0) std::snprintf(s, sizeof s, "%s: %d bpm", name().c_str(), b);
  else
    std::snprintf(s, sizeof s, "%s: %s%s", name().c_str(), st[int(state())],
                  state() == State::Ready ? " (no reading yet)" : "");
  return s;
}
