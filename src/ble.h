// A Bluetooth LE central, as small as the trainer needs: scan, connect to
// one device, then read, write and subscribe to its characteristics by
// UUID. The real one talks to BlueZ (ble_bluez.h); tests use a stand-in.
//
// Everything is asynchronous and single-threaded from the caller's point of
// view: callbacks, posted work and timers all run on the central's own
// thread, one at a time, so code driven by it needs no locks of its own.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using Bytes = std::vector<uint8_t>;

struct BleDevice {
  std::string address;             // AA:BB:CC:DD:EE:FF
  std::string name;                // may be empty
  int rssi = 0;                    // dBm, 0 if unknown
  std::vector<std::string> uuids;  // advertised services, lower-case 128-bit
};

// "1826" or "2ad2" to the full 128-bit Bluetooth base UUID, lower case.
std::string bleUuid(const std::string& shortOrFull);

class BleCentral {
 public:
  using Done = std::function<void(bool ok, const std::string& err)>;
  virtual ~BleCentral() = default;

  // Finds the adapter and powers it on. False (with a reason) if there is
  // no Bluetooth to use; nothing else works then.
  virtual bool start(std::string* err) = 0;
  // Runs fn on the central's thread, soon.
  virtual void post(std::function<void()> fn) = 0;
  // Runs fn on the central's thread every ms milliseconds until stop().
  virtual void every(int ms, std::function<void()> fn) = 0;
  // Seconds on a steady clock (a test can move it by hand).
  virtual double now() const = 0;

  // Discovery. found is called for each device seen, again as it updates.
  virtual void scan(bool on, std::function<void(const BleDevice&)> found) = 0;
  // Connects and waits for its services to be listed.
  virtual void connect(const std::string& address, Done done) = 0;
  virtual void disconnect() = 0;
  // Called once if the connected device goes away.
  virtual void onDisconnect(std::function<void()> fn) = 0;
  // After connect(): whether the device has this characteristic.
  virtual bool has(const std::string& charUuid) const = 0;
  virtual void read(const std::string& charUuid, std::function<void(bool ok, const Bytes&)> done) = 0;
  // A write with response.
  virtual void write(const std::string& charUuid, const Bytes& value, Done done) = 0;
  // Notifications or indications; onValue gets each new value.
  virtual void subscribe(const std::string& charUuid, std::function<void(const Bytes&)> onValue, Done done) = 0;
  // Stops timers and the thread; no callbacks run after it returns.
  virtual void stop() = 0;
};

// The system's BlueZ over D-Bus (or the bus at $TRAINER_BLE_BUS, for tests).
std::unique_ptr<BleCentral> makeBlueZ();
