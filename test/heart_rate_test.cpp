// Heart rate: the Heart Rate Measurement bytes, a strap the computer
// connects to itself, and a Zwift Hub passing on a strap paired to it
// (either in its bike data or as a heart rate service of its own), all
// through the stand-in central. No Bluetooth needed.
#include <cstdio>
#include <memory>

#include "ftms.h"
#include "heart_rate.h"
#include "mock_central.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static void protocol() {
  hrs::Measurement m;
  // uint8 rate, no contact status: 72 bpm.
  CHECK(hrs::parse({0x00, 72}, &m) && m.bpm == 72 && !m.contact && m.rr.empty());
  CHECK(hrs::usable(m) == 72);
  // uint16 rate, 300 is not a person's.
  CHECK(hrs::parse({0x01, 0x2c, 0x01}, &m) && m.bpm == 300 && hrs::usable(m) == 0);
  // Contact supported and touching (bits 1-2 = 3): counts.
  CHECK(hrs::parse({0x06, 150}, &m) && m.contact && *m.contact && hrs::usable(m) == 150);
  // Contact supported but not touching (2): a strap lying on the table.
  CHECK(hrs::parse({0x04, 80}, &m) && m.contact && !*m.contact && hrs::usable(m) == 0);
  // Energy, then two RR intervals of 1024/1024 s and 512/1024 s.
  CHECK(hrs::parse({0x18, 60, 0x10, 0x00, 0x00, 0x04, 0x00, 0x02}, &m));
  CHECK(m.bpm == 60 && m.rr.size() == 2 && m.rr[0] == 1.0f && m.rr[1] == 0.5f);
  // Too short for what the flags claim.
  CHECK(!hrs::parse({0x01, 0x50}, &m));
  CHECK(!hrs::parse({0x08, 70, 0x01}, &m));
  CHECK(!hrs::parse({}, &m));
  // Zero is "no reading", as many straps send before they settle.
  CHECK(hrs::parse({0x00, 0}, &m) && hrs::usable(m) == 0);

  CHECK(looksLikeHeartRate({"a", "Polar H10", 0, {"0000180D-0000-1000-8000-00805F9B34FB"}}));
  CHECK(!looksLikeHeartRate({"b", "Zwift Hub", 0, {bleUuid("1826"), bleUuid("180d")}}));  // the trainer's
  CHECK(!looksLikeHeartRate({"c", "Headphones", 0, {bleUuid("110b")}}));

  CHECK(pickHeartRate(140, 150) == 140);  // the strap's own first
  CHECK(pickHeartRate(0, 150) == 150);
  CHECK(pickHeartRate(0, 0) == 0);
}

// A strap of its own, through a central that plays one.
static void strap() {
  auto mc = std::make_unique<MockCentral>();
  MockCentral* ble = mc.get();
  ble->dev = {"C0:FF:EE:00:00:42", "Polar H10", -55, {bleUuid("180d"), bleUuid("180f")}};
  ble->chars = {bleUuid("2a37"), bleUuid("2a38")};
  HeartRateMonitor h(std::move(mc), {});
  h.start();
  ble->advance(1);
  CHECK(h.state() == HeartRateMonitor::State::Ready);
  CHECK(h.name() == "Polar H10" && h.address() == "C0:FF:EE:00:00:42");
  CHECK(h.bpm() == 0 && !h.live());  // connected, nothing read yet
  auto beat = [&](Bytes b) { ble->subs[bleUuid("2a37")](b); };
  beat({0x06, 128});
  CHECK(h.bpm() == 128 && h.live());
  CHECK(h.status() == "Polar H10: 128 bpm");
  beat({0x04, 128});  // off the chest: ignored, the last one stands for now
  CHECK(h.bpm() == 128);
  ble->advance(6);  // nothing for longer than staleAfter
  CHECK(h.bpm() == 0);
  beat({0x00, 131});
  CHECK(h.bpm() == 131);
  // It drops out: no rate, then it's found again.
  ble->drop();
  CHECK(h.bpm() == 0 && h.state() == HeartRateMonitor::State::Off);
  int before = ble->connects;
  ble->advance(3);
  CHECK(ble->connects == before + 1 && h.state() == HeartRateMonitor::State::Ready);
}

// No strap in range: it looks in bursts, not all the time.
static void noStrap() {
  auto mc = std::make_unique<MockCentral>();
  MockCentral* ble = mc.get();
  ble->inRange = false;
  HeartRateMonitor h(std::move(mc), {});
  h.start();
  ble->advance(1);
  CHECK(ble->scanning && h.state() == HeartRateMonitor::State::Scanning);
  ble->advance(15);
  CHECK(!ble->scanning && h.state() == HeartRateMonitor::State::Off);
  ble->advance(40);
  CHECK(!ble->scanning);
  ble->advance(6);
  CHECK(ble->scanning);
  // A trainer is in range: not a strap, even though it offers heart rate.
  ble->dev.uuids.push_back(bleUuid("180d"));
  ble->inRange = true;
  ble->advance(60);
  CHECK(ble->connects == 0);
}

// The Hub passing on a paired strap in its Indoor Bike Data.
static void hubBikeData() {
  Rig rig;
  rig.t->start();
  rig.ble->advance(1);
  CHECK(rig.t->state() == FtmsTrainer::State::Ready);
  // Flags 0x0244: speed, cadence, power, heart rate.
  auto send = [&](int bpm) {
    rig.ble->subs[bleUuid("2ad2")]({0x44, 0x02, 0x10, 0x0e, 0xb4, 0x00, 0xc8, 0x00, uint8_t(bpm)});
  };
  rig.ble->bikeData(200, 90);  // no heart rate field at all
  CHECK(rig.t->heartRate() == 0 && rig.t->heartRateSource().empty());
  send(0);  // the field there, but no strap: 0
  CHECK(rig.t->heartRate() == 0);
  send(142);
  CHECK(rig.t->heartRate() == 142 && rig.t->power() == 200);
  CHECK(rig.t->heartRateSource() == "bike data");
  CHECK(rig.t->status().find("142 bpm") != std::string::npos);
  // Power keeps coming, the rate doesn't: it goes stale on its own.
  for (int i = 0; i < 6; i++) rig.ble->advance(1), rig.ble->bikeData(200, 90);
  CHECK(rig.t->heartRate() == 0 && rig.t->power() == 200);
  send(150);
  CHECK(rig.t->heartRate() == 150);
  rig.ble->drop();
  CHECK(rig.t->heartRate() == 0 && rig.t->heartRateSource().empty());
}

// The Hub with a heart rate service of its own: subscribed at setup, and
// preferred over the bike data field.
static void hubService() {
  Rig rig;
  rig.ble->chars.insert(bleUuid("2a37"));
  rig.t->start();
  rig.ble->advance(1);
  CHECK(rig.t->state() == FtmsTrainer::State::Ready);
  CHECK(rig.ble->subs.count(bleUuid("2a37")) == 1);
  rig.ble->subs[bleUuid("2a37")]({0x00, 135});
  CHECK(rig.t->heartRate() == 135 && rig.t->heartRateSource() == "heart rate service");
  rig.ble->subs[bleUuid("2ad2")]({0x44, 0x02, 0x10, 0x0e, 0xb4, 0x00, 0xc8, 0x00, 99});
  CHECK(rig.t->heartRate() == 135);  // the service's, not the bike data's
  // A Hub without one isn't asked.
  Rig plain;
  plain.t->start();
  plain.ble->advance(1);
  CHECK(plain.ble->subs.count(bleUuid("2a37")) == 0);
}

int main() {
  protocol();
  strap();
  noStrap();
  hubBikeData();
  hubService();
  if (failures) std::printf("%d heart rate check(s) failed\n", failures);
  else std::printf("heart rate: all checks passed\n");
  return failures ? 1 : 0;
}
