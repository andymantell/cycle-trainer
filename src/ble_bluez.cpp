// BleCentral over BlueZ's D-Bus API (org.bluez), with GLib's GDBus. BlueZ
// itself depends on GLib, so wherever there's a Bluetooth stack to talk to,
// the library is already there.
//
// The objects BlueZ shows:
//   /org/bluez/hci0                        Adapter1: discovery, power
//   /org/bluez/hci0/dev_AA_BB_..           Device1: Connect, Connected, ServicesResolved
//   .../dev_../service000c                 GattService1: UUID
//   .../dev_../service000c/char000d        GattCharacteristic1: UUID, ReadValue,
//                                          WriteValue, StartNotify, Value
// Everything runs on one thread with its own GLib main loop.
#include <gio/gio.h>

#include <chrono>
#include <cstdlib>
#include <future>
#include <map>
#include <memory>
#include <thread>

#include "ble.h"

namespace {

constexpr const char* kBlueZ = "org.bluez";
constexpr const char* kAdapter = "org.bluez.Adapter1";
constexpr const char* kDevice = "org.bluez.Device1";
constexpr const char* kService = "org.bluez.GattService1";
constexpr const char* kChar = "org.bluez.GattCharacteristic1";

using Var = std::shared_ptr<GVariant>;
Var keep(GVariant* v) { return Var(g_variant_ref_sink(v), g_variant_unref); }
using Props = std::map<std::string, Var>;

Bytes bytesOf(GVariant* v) {
  if (!v || !g_variant_is_of_type(v, G_VARIANT_TYPE_BYTESTRING)) return {};
  gsize n = 0;
  auto* p = static_cast<const uint8_t*>(g_variant_get_fixed_array(v, &n, 1));
  return Bytes(p, p + n);
}
GVariant* variantOf(const Bytes& b) {
  return g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, b.data(), b.size(), 1);
}
std::string str(const Props& p, const char* k) {
  auto it = p.find(k);
  if (it == p.end() || !g_variant_is_of_type(it->second.get(), G_VARIANT_TYPE_STRING)) return "";
  return g_variant_get_string(it->second.get(), nullptr);
}
bool boolean(const Props& p, const char* k) {
  auto it = p.find(k);
  return it != p.end() && g_variant_is_of_type(it->second.get(), G_VARIANT_TYPE_BOOLEAN) &&
         g_variant_get_boolean(it->second.get());
}

struct Fn {
  std::function<void()> fn;
  static gboolean once(gpointer p) {
    static_cast<Fn*>(p)->fn();
    return G_SOURCE_REMOVE;
  }
  static gboolean again(gpointer p) {
    static_cast<Fn*>(p)->fn();
    return G_SOURCE_CONTINUE;
  }
  static void drop(gpointer p) { delete static_cast<Fn*>(p); }
};

using Reply = std::function<void(GVariant* result, const std::string& err)>;

class BlueZ : public BleCentral {
 public:
  ~BlueZ() override { stop(); }

  bool start(std::string* err) override {
    if (ctx_) return ok_;
    ctx_ = g_main_context_new();
    loop_ = g_main_loop_new(ctx_, FALSE);
    std::promise<std::string> p;
    auto f = p.get_future();
    thread_ = std::thread([this, &p] {
      g_main_context_push_thread_default(ctx_);
      p.set_value(init());
      g_main_loop_run(loop_);
      cleanup();
      g_main_context_pop_thread_default(ctx_);
    });
    std::string e = f.get();
    ok_ = e.empty();
    if (!ok_ && err) *err = e;
    return ok_;
  }

  void stop() override {
    if (!ctx_) return;
    post([this] { g_main_loop_quit(loop_); });
    if (thread_.joinable()) thread_.join();
    for (GSource* s : sources_) g_source_destroy(s), g_source_unref(s);
    sources_.clear();
    g_main_loop_unref(loop_);
    g_main_context_unref(ctx_);
    ctx_ = nullptr;
    loop_ = nullptr;
  }

  void post(std::function<void()> fn) override {
    if (!ctx_) return;
    GSource* s = g_idle_source_new();
    g_source_set_callback(s, Fn::once, new Fn{std::move(fn)}, Fn::drop);
    g_source_attach(s, ctx_);
    g_source_unref(s);
  }

  void every(int ms, std::function<void()> fn) override {
    if (!ctx_) return;
    GSource* s = g_timeout_source_new(guint(ms));
    g_source_set_callback(s, Fn::again, new Fn{std::move(fn)}, Fn::drop);
    g_source_attach(s, ctx_);
    sources_.push_back(s);
  }

  double now() const override {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  }

  void scan(bool on, std::function<void(const BleDevice&)> found) override {
    found_ = std::move(found);
    if (!on) {
      call(adapter_, kAdapter, "StopDiscovery", nullptr, nullptr);
      return;
    }
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&b, "{sv}", "Transport", g_variant_new_string("le"));
    call(adapter_, kAdapter, "SetDiscoveryFilter", g_variant_new("(a{sv})", &b), [this](GVariant*, const std::string&) {
      call(adapter_, kAdapter, "StartDiscovery", nullptr, [](GVariant*, const std::string&) {});
    });
    // Devices BlueZ already sees: one still connected won't be advertising.
    for (auto& [path, ifaces] : objs_) {
      auto d = ifaces.find(kDevice);
      if (d != ifaces.end() && (boolean(d->second, "Connected") || d->second.count("RSSI"))) report(path);
    }
  }

  void connect(const std::string& address, Done done) override {
    std::string path;
    for (auto& [p, ifaces] : objs_) {
      auto d = ifaces.find(kDevice);
      if (d != ifaces.end() && str(d->second, "Address") == address) path = p;
    }
    if (path.empty()) return done(false, "no device " + address);
    dev_ = path;
    chars_.clear();
    notify_.clear();
    connectDone_ = std::move(done);
    // Give up if the services never show.
    GSource* s = g_timeout_source_new_seconds(30);
    // The timer belongs to this attempt only: one left over from an earlier
    // attempt must not cut a later one short.
    int attempt = ++connectAttempt_;
    g_source_set_callback(s, Fn::once, new Fn{[this, attempt] {
                            if (attempt == connectAttempt_ && connectDone_) finishConnect(false, "timed out");
                          }},
                          Fn::drop);
    g_source_attach(s, ctx_);
    g_source_unref(s);
    if (boolean(objs_[path][kDevice], "Connected")) return checkResolved();
    call(path, kDevice, "Connect", nullptr, [this, path](GVariant*, const std::string& err) {
      if (dev_ != path || !connectDone_) return;
      if (!err.empty()) return finishConnect(false, err);
      checkResolved();
    });
  }

  void disconnect() override {
    if (dev_.empty()) return;
    std::string d = dev_;
    dev_.clear();
    chars_.clear();
    notify_.clear();
    disconnected_ = nullptr;
    call(d, kDevice, "Disconnect", nullptr, nullptr);
  }

  void onDisconnect(std::function<void()> fn) override { disconnected_ = std::move(fn); }

  bool has(const std::string& uuid) const override { return chars_.count(bleUuid(uuid)) > 0; }

  void read(const std::string& uuid, std::function<void(bool, const Bytes&)> done) override {
    auto it = chars_.find(bleUuid(uuid));
    if (it == chars_.end()) return done(false, {});
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE("a{sv}"));
    call(it->second, kChar, "ReadValue", g_variant_new("(a{sv})", &b), [done](GVariant* r, const std::string& err) {
      if (!err.empty() || !r) return done(false, {});
      GVariant* v = g_variant_get_child_value(r, 0);
      Bytes out = bytesOf(v);
      g_variant_unref(v);
      done(true, out);
    });
  }

  void write(const std::string& uuid, const Bytes& value, Done done) override {
    auto it = chars_.find(bleUuid(uuid));
    if (it == chars_.end()) return done(false, "no characteristic " + uuid);
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&b, "{sv}", "type", g_variant_new_string("request"));
    call(it->second, kChar, "WriteValue", g_variant_new("(@aya{sv})", variantOf(value), &b),
         [done](GVariant*, const std::string& err) { done(err.empty(), err); });
  }

  void subscribe(const std::string& uuid, std::function<void(const Bytes&)> onValue, Done done) override {
    auto it = chars_.find(bleUuid(uuid));
    if (it == chars_.end()) return done(false, "no characteristic " + uuid);
    notify_[it->second] = std::move(onValue);
    call(it->second, kChar, "StartNotify", nullptr, [done](GVariant*, const std::string& err) {
      // Already notifying is fine.
      bool ok = err.empty() || err.find("InProgress") != std::string::npos || err.find("Already") != std::string::npos;
      done(ok, err);
    });
  }

 private:
  // On the thread. "" or what went wrong.
  std::string init() {
    GError* e = nullptr;
    const char* addr = std::getenv("TRAINER_BLE_BUS");
    if (addr && *addr)
      bus_ = g_dbus_connection_new_for_address_sync(
          addr, GDBusConnectionFlags(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
          nullptr, nullptr, &e);
    else
      bus_ = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, &e);
    if (!bus_) return take(e, "no system D-Bus");
    subs_.push_back(g_dbus_connection_signal_subscribe(bus_, kBlueZ, "org.freedesktop.DBus.ObjectManager", nullptr,
                                                       nullptr, nullptr, G_DBUS_SIGNAL_FLAGS_NONE, onSignal, this,
                                                       nullptr));
    subs_.push_back(g_dbus_connection_signal_subscribe(bus_, kBlueZ, "org.freedesktop.DBus.Properties",
                                                       "PropertiesChanged", nullptr, nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
                                                       onSignal, this, nullptr));
    GVariant* r = g_dbus_connection_call_sync(bus_, kBlueZ, "/", "org.freedesktop.DBus.ObjectManager",
                                              "GetManagedObjects", nullptr, G_VARIANT_TYPE("(a{oa{sa{sv}}})"),
                                              G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, &e);
    if (!r) return take(e, "BlueZ isn't running (is the bluetooth service on?)");
    GVariant* objs = g_variant_get_child_value(r, 0);
    GVariantIter it;
    g_variant_iter_init(&it, objs);
    const char* path;
    GVariant* ifaces;
    while (g_variant_iter_next(&it, "{&o@a{sa{sv}}}", &path, &ifaces)) {
      added(path, ifaces);
      g_variant_unref(ifaces);
    }
    g_variant_unref(objs);
    g_variant_unref(r);
    for (auto& [p, ifs] : objs_)
      if (ifs.count(kAdapter) && adapter_.empty()) adapter_ = p;
    if (adapter_.empty()) return "no Bluetooth adapter";
    if (!boolean(objs_[adapter_][kAdapter], "Powered")) {
      GVariant* s = g_dbus_connection_call_sync(
          bus_, kBlueZ, adapter_.c_str(), "org.freedesktop.DBus.Properties", "Set",
          g_variant_new("(ssv)", kAdapter, "Powered", g_variant_new_boolean(TRUE)), nullptr, G_DBUS_CALL_FLAGS_NONE,
          5000, nullptr, &e);
      if (!s) return take(e, "couldn't turn Bluetooth on (is it blocked? try: rfkill unblock bluetooth)");
      g_variant_unref(s);
    }
    return "";
  }

  static std::string take(GError* e, const char* what) {
    std::string s = what;
    if (e) s += std::string(": ") + e->message, g_error_free(e);
    return s;
  }

  void cleanup() {
    if (!bus_) return;
    if (!dev_.empty()) {
      // Let go of the trainer so the next run (or another app) can have it.
      GVariant* r = g_dbus_connection_call_sync(bus_, kBlueZ, dev_.c_str(), kDevice, "Disconnect", nullptr, nullptr,
                                                G_DBUS_CALL_FLAGS_NONE, 2000, nullptr, nullptr);
      if (r) g_variant_unref(r);
    }
    for (guint s : subs_) g_dbus_connection_signal_unsubscribe(bus_, s);
    subs_.clear();
    g_object_unref(bus_);
    bus_ = nullptr;
  }

  void call(const std::string& path, const char* iface, const char* method, GVariant* args, Reply done) {
    auto* d = done ? new Reply(std::move(done)) : nullptr;
    g_dbus_connection_call(
        bus_, kBlueZ, path.c_str(), iface, method, args, nullptr, G_DBUS_CALL_FLAGS_NONE,
        std::string(method) == "Connect" ? 30000 : 10000, nullptr,
        [](GObject* src, GAsyncResult* res, gpointer p) {
          GError* e = nullptr;
          GVariant* r = g_dbus_connection_call_finish(G_DBUS_CONNECTION(src), res, &e);
          auto* d = static_cast<Reply*>(p);
          if (d) (*d)(r, e ? e->message : "");
          delete d;
          if (r) g_variant_unref(r);
          if (e) g_error_free(e);
        },
        d);
  }

  void added(const std::string& path, GVariant* ifaces) {
    GVariantIter it;
    g_variant_iter_init(&it, ifaces);
    const char* name;
    GVariant* props;
    while (g_variant_iter_next(&it, "{&s@a{sv}}", &name, &props)) {
      merge(objs_[path][name], props);
      g_variant_unref(props);
    }
  }

  static void merge(Props& into, GVariant* dict) {
    GVariantIter it;
    g_variant_iter_init(&it, dict);
    const char* k;
    GVariant* v;
    while (g_variant_iter_next(&it, "{&sv}", &k, &v)) {
      into[k] = keep(v);
      g_variant_unref(v);
    }
  }

  static void onSignal(GDBusConnection*, const char*, const char* path, const char*, const char* signal,
                       GVariant* params, gpointer self) {
    static_cast<BlueZ*>(self)->signal(path, signal, params);
  }

  void signal(const std::string& path, const std::string& signal, GVariant* params) {
    if (signal == "InterfacesAdded") {
      const char* obj;
      GVariant* ifaces;
      g_variant_get(params, "(&o@a{sa{sv}})", &obj, &ifaces);
      added(obj, ifaces);
      g_variant_unref(ifaces);
      if (objs_[obj].count(kDevice)) report(obj);
    } else if (signal == "InterfacesRemoved") {
      const char* obj;
      GVariant* names;
      g_variant_get(params, "(&o@as)", &obj, &names);
      std::string o = obj;
      GVariantIter it;
      g_variant_iter_init(&it, names);
      const char* n;
      while (g_variant_iter_next(&it, "&s", &n)) objs_[o].erase(n);
      g_variant_unref(names);
      if (objs_[o].empty()) objs_.erase(o);
      if (o == dev_ && !objs_.count(o)) lost();
    } else if (signal == "PropertiesChanged") {
      const char* iface;
      GVariant* changed;
      g_variant_get(params, "(&s@a{sv}@as)", &iface, &changed, nullptr);
      std::string ifc = iface;
      Props delta;
      merge(delta, changed);
      g_variant_unref(changed);
      for (auto& [k, v] : delta) objs_[path][ifc][k] = v;
      if (ifc == kChar && delta.count("Value")) {
        auto n = notify_.find(path);
        if (n != notify_.end()) {
          auto fn = n->second;  // the callback may change notify_
          fn(bytesOf(delta["Value"].get()));
        }
      } else if (ifc == kDevice) {
        if (path == dev_) {
          if (delta.count("ServicesResolved") && connectDone_) checkResolved();
          if (delta.count("Connected") && !boolean(delta, "Connected")) lost();
        }
        if (delta.count("RSSI") || delta.count("UUIDs") || delta.count("Name")) report(path);
      }
    }
  }

  void report(const std::string& path) {
    if (!found_) return;
    const Props& p = objs_[path][kDevice];
    BleDevice d;
    d.address = str(p, "Address");
    d.name = str(p, "Name");
    if (d.name.empty()) d.name = str(p, "Alias");
    if (auto it = p.find("RSSI"); it != p.end() && g_variant_is_of_type(it->second.get(), G_VARIANT_TYPE_INT16))
      d.rssi = g_variant_get_int16(it->second.get());
    if (auto it = p.find("UUIDs"); it != p.end() && g_variant_is_of_type(it->second.get(), G_VARIANT_TYPE("as"))) {
      GVariantIter vi;
      g_variant_iter_init(&vi, it->second.get());
      const char* u;
      while (g_variant_iter_next(&vi, "&s", &u)) d.uuids.push_back(bleUuid(u));
    }
    auto fn = found_;
    fn(d);
  }

  void checkResolved() {
    if (!boolean(objs_[dev_][kDevice], "ServicesResolved")) return;  // a PropertiesChanged will bring us back
    // Map characteristic UUIDs to their paths, preferring the FTMS service's.
    std::string ftms = bleUuid("1826");
    std::string prefix = dev_ + "/";
    for (int pass = 0; pass < 2; pass++)
      for (auto& [p, ifs] : objs_) {
        auto c = ifs.find(kChar);
        if (c == ifs.end() || p.compare(0, prefix.size(), prefix) != 0) continue;
        std::string svc = str(c->second, "Service");
        bool inFtms = objs_.count(svc) && objs_[svc].count(kService) && bleUuid(str(objs_[svc][kService], "UUID")) == ftms;
        if ((pass == 0) != inFtms) continue;
        chars_.emplace(bleUuid(str(c->second, "UUID")), p);
      }
    finishConnect(true, "");
  }

  void finishConnect(bool ok, const std::string& err) {
    auto done = std::move(connectDone_);
    connectDone_ = nullptr;
    if (!ok) dev_.clear();
    if (done) done(ok, err);
  }

  void lost() {
    if (dev_.empty()) return;
    if (connectDone_) return finishConnect(false, "disconnected");
    dev_.clear();
    chars_.clear();
    notify_.clear();
    auto fn = std::move(disconnected_);
    disconnected_ = nullptr;
    if (fn) fn();
  }

  GMainContext* ctx_ = nullptr;
  GMainLoop* loop_ = nullptr;
  std::thread thread_;
  bool ok_ = false;
  GDBusConnection* bus_ = nullptr;
  std::vector<guint> subs_;
  std::vector<GSource*> sources_;
  std::map<std::string, std::map<std::string, Props>> objs_;
  std::string adapter_, dev_;
  std::map<std::string, std::string> chars_;  // uuid -> path
  std::map<std::string, std::function<void(const Bytes&)>> notify_;
  std::function<void(const BleDevice&)> found_;
  std::function<void()> disconnected_;
  Done connectDone_;
  int connectAttempt_ = 0;
};

}  // namespace

std::unique_ptr<BleCentral> makeBlueZ() { return std::make_unique<BlueZ>(); }
