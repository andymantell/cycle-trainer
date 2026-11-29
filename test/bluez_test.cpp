// The BlueZ code against a stand-in BlueZ on a private D-Bus: scanning,
// connecting, reading, writing and notifications, through to FtmsTrainer
// riding, holding a grade and reconnecting, on a Zwift Hub and an older KICKR. Needs dbus-daemon, not Bluetooth.
#include <gio/gio.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <thread>

#include "ble.h"
#include "fake_bluez.h"
#include "ftms.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static bool waitFor(std::function<bool()> f, double secs = 5) {
  auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(secs);
  while (std::chrono::steady_clock::now() < end) {
    if (f()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  return f();
}

static bool wrote(FakeBlueZ& fake, const Bytes& b) {
  for (auto& w : fake.writes())
    if (w == b) return true;
  return false;
}

static void central(FakeBlueZ& fake) {
  auto ble = makeBlueZ();
  std::string err;
  CHECK(ble->start(&err));
  CHECK(fake.powered);  // it turned the adapter on
  std::mutex m;
  std::map<std::string, BleDevice> seen;
  ble->post([&] {
    ble->scan(true, [&](const BleDevice& d) {
      std::lock_guard<std::mutex> l(m);
      seen[d.address] = d;
    });
  });
  CHECK(waitFor([&] {
    std::lock_guard<std::mutex> l(m);
    return seen.count("E0:11:22:33:44:55") > 0;
  }));
  {
    std::lock_guard<std::mutex> l(m);
    CHECK(seen.count("11:22:33:44:55:66") && !looksLikeTrainer(seen["11:22:33:44:55:66"]));
    CHECK(looksLikeTrainer(seen["E0:11:22:33:44:55"]) && seen["E0:11:22:33:44:55"].name == "Zwift Hub");
    CHECK(seen["E0:11:22:33:44:55"].rssi == -55);
  }
  // Connect, read, write, subscribe, all on the central's thread.
  std::promise<void> done;
  bool connected = false, hasData = false, hasNone = true, readOk = false, wroteOk = false;
  Bytes feature;
  std::vector<Bytes> notes;
  ble->post([&] {
    ble->scan(false, nullptr);
    ble->connect("E0:11:22:33:44:55", [&](bool ok, const std::string&) {
      connected = ok;
      hasData = ble->has("2ad2");
      hasNone = ble->has("2a37");
      ble->read("2acc", [&](bool ok, const Bytes& b) {
        readOk = ok;
        feature = b;
        ble->subscribe(
            "2ad9", [&](const Bytes& b) { notes.push_back(b); },
            [&](bool, const std::string&) {
              ble->write("2ad9", {0x00}, [&](bool ok, const std::string&) {
                wroteOk = ok;
                done.set_value();
              });
            });
      });
    });
  });
  CHECK(done.get_future().wait_for(std::chrono::seconds(5)) == std::future_status::ready);
  CHECK(connected && hasData && !hasNone && readOk && wroteOk);
  CHECK(feature.size() == 8 && feature[0] == 0x86);
  CHECK(waitFor([&] {
    std::promise<size_t> n;
    ble->post([&] { n.set_value(notes.size()); });
    return n.get_future().get() > 0;
  }));
  ble->post([&] { CHECK(!notes.empty() && notes[0] == (Bytes{0x80, 0x00, 0x01})); });
  int before = fake.disconnects;
  ble->stop();  // lets go of the trainer
  CHECK(fake.disconnects == before + 1);
}

static void trainer(FakeBlueZ& fake) {
  FtmsTrainer t(makeBlueZ(), {});
  t.start();
  CHECK(waitFor([&] { return t.live(); }));
  CHECK(t.name() == "Zwift Hub");
  CHECK(std::fabs(t.power() - 200) < 0.5f);
  CHECK(std::fabs(t.cadence() - 90) < 0.5f);
  CHECK(t.features().simulation());
  CHECK(wrote(fake, ftms::requestControl()) && wrote(fake, ftms::startResume()));
  t.setGrade(5);
  CHECK(waitFor([&] { return wrote(fake, ftms::simulation(5)); }));
  fake.watts = 310;
  CHECK(waitFor([&] { return std::fabs(t.power() - 310) < 0.5f; }));
  // Switched off and on again: it finds it and carries on.
  int connects = fake.connects;
  fake.dropTrainer();
  CHECK(waitFor([&] { return !t.live(); }));
  CHECK(waitFor([&] { return t.live(); }, 8));
  CHECK(fake.connects == connects + 1);
  t.setGrade(-2);
  CHECK(waitFor([&] { return wrote(fake, ftms::simulation(-2)); }));
}

// An older KICKR: Cycling Power and Wahoo's control characteristic.
static void kickr(FakeBlueZ& fake) {
  FtmsTrainer t(makeBlueZ(), {});
  t.start();
  CHECK(waitFor([&] { return t.live(); }));
  CHECK(t.protocol() == FtmsTrainer::Protocol::Wahoo);
  CHECK(t.name() == "KICKR 1A2B");
  CHECK(std::fabs(t.power() - 200) < 0.5f);
  CHECK(waitFor([&] { return std::fabs(t.cadence() - 90) < 15; }));  // from the crank counter
  CHECK(wrote(fake, wahoo::unlock()) && wrote(fake, wahoo::sim(80, 0.005f, 0.18f)));
  t.setGrade(5);
  CHECK(waitFor([&] { return wrote(fake, wahoo::grade(5)); }));
  t.setTargetPower(180);
  CHECK(waitFor([&] { return wrote(fake, wahoo::erg(180)); }));
}

int main() {
  // A private bus for the stand-in BlueZ.
  GTestDBus* bus = g_test_dbus_new(G_TEST_DBUS_NONE);
  g_test_dbus_up(bus);
  const char* addr = g_test_dbus_get_bus_address(bus);
  if (!addr) return std::printf("no dbus-daemon\n"), 1;
  setenv("TRAINER_BLE_BUS", addr, 1);
  {
    FakeBlueZ fake(addr);
    if (!fake.start()) return std::printf("couldn't start the stand-in BlueZ\n"), 1;
    central(fake);
    trainer(fake);
    fake.stop();
  }
  {
    FakeBlueZ fake(addr);
    fake.kickr = true;
    if (!fake.start()) return std::printf("couldn't start the stand-in BlueZ as a KICKR\n"), 1;
    kickr(fake);
    fake.stop();
  }
  // No BlueZ on the bus at all: start() says so rather than hanging.
  {
    auto ble = makeBlueZ();
    std::string err;
    CHECK(!ble->start(&err));
    CHECK(!err.empty());
    std::printf("without BlueZ: %s\n", err.c_str());
  }
  g_test_dbus_down(bus);
  g_object_unref(bus);
  if (failures) return std::printf("%d failures\n", failures), 1;
  std::printf("bluez: all good\n");
  return 0;
}
