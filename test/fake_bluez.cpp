#include "fake_bluez.h"

#include <gio/gio.h>

#include <cmath>
#include <cstdio>
#include <functional>
#include <future>
#include <map>

namespace {

const char* kXml = R"(
<node>
  <interface name="org.freedesktop.DBus.ObjectManager">
    <method name="GetManagedObjects"><arg type="a{oa{sa{sv}}}" direction="out"/></method>
  </interface>
  <interface name="org.bluez.Adapter1">
    <method name="StartDiscovery"/>
    <method name="StopDiscovery"/>
    <method name="SetDiscoveryFilter"><arg type="a{sv}" direction="in"/></method>
    <property name="Powered" type="b" access="readwrite"/>
    <property name="Address" type="s" access="read"/>
  </interface>
  <interface name="org.bluez.Device1">
    <method name="Connect"/>
    <method name="Disconnect"/>
    <property name="Address" type="s" access="read"/>
    <property name="Name" type="s" access="read"/>
    <property name="Alias" type="s" access="read"/>
    <property name="RSSI" type="n" access="read"/>
    <property name="UUIDs" type="as" access="read"/>
    <property name="Connected" type="b" access="read"/>
    <property name="ServicesResolved" type="b" access="read"/>
  </interface>
  <interface name="org.bluez.GattService1">
    <property name="UUID" type="s" access="read"/>
    <property name="Device" type="o" access="read"/>
    <property name="Primary" type="b" access="read"/>
  </interface>
  <interface name="org.bluez.GattCharacteristic1">
    <method name="ReadValue"><arg type="a{sv}" direction="in"/><arg type="ay" direction="out"/></method>
    <method name="WriteValue"><arg type="ay" direction="in"/><arg type="a{sv}" direction="in"/></method>
    <method name="StartNotify"/>
    <method name="StopNotify"/>
    <property name="UUID" type="s" access="read"/>
    <property name="Service" type="o" access="read"/>
    <property name="Value" type="ay" access="read"/>
    <property name="Flags" type="as" access="read"/>
  </interface>
</node>)";

const std::string kAdapterPath = "/org/bluez/hci0";
const std::string kHub = kAdapterPath + "/dev_E0_11_22_33_44_55";
const std::string kPhones = kAdapterPath + "/dev_11_22_33_44_55_66";
const std::string kSvc = kHub + "/service0010";
const std::string kData = kSvc + "/char0011";
const std::string kCtl = kSvc + "/char0014";
const std::string kFeat = kSvc + "/char0017";
std::string full(const char* u) {
  std::string s = u;
  return s.size() == 4 ? "0000" + s + "-0000-1000-8000-00805f9b34fb" : s;
}
const char* kWahooControl = "a026e005-0a7d-4ab3-97fa-f1500f9feb8b";

GVariant* bytes(const std::vector<uint8_t>& b) {
  return g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, b.data(), b.size(), 1);
}
GVariant* strv(std::initializer_list<std::string> l) {
  std::vector<const char*> v;
  for (auto& s : l) v.push_back(s.c_str());
  return g_variant_new_strv(v.data(), gssize(v.size()));
}

}  // namespace

struct FakeBlueZ::Impl {
  FakeBlueZ* self;
  GMainContext* ctx = nullptr;
  GMainLoop* loop = nullptr;
  GDBusConnection* bus = nullptr;
  GDBusNodeInfo* info = nullptr;
  std::mutex m;
  std::vector<std::vector<uint8_t>> writes;
  // path -> iface -> prop -> value (owned refs)
  std::map<std::string, std::map<std::string, std::map<std::string, GVariant*>>> objs;
  std::map<std::string, std::vector<guint>> regs;
  bool notifyData = false;

  void set(const std::string& path, const std::string& iface, const std::string& k, GVariant* v) {
    auto& slot = objs[path][iface][k];
    if (slot) g_variant_unref(slot);
    slot = g_variant_ref_sink(v);
  }

  void add(const std::string& path, std::map<std::string, std::map<std::string, GVariant*>> ifaces) {
    for (auto& [iface, props] : ifaces) {
      objs[path][iface];
      for (auto& [k, v] : props) set(path, iface, k, v);
      GDBusInterfaceInfo* ii = g_dbus_node_info_lookup_interface(info, iface.c_str());
      static const GDBusInterfaceVTable vt = {onCall, onGet, onSet, {nullptr}};
      regs[path].push_back(g_dbus_connection_register_object(bus, path.c_str(), ii, &vt, this, nullptr, nullptr));
    }
    g_dbus_connection_emit_signal(bus, nullptr, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesAdded",
                                  g_variant_new("(o@a{sa{sv}})", path.c_str(), ifacesOf(path)), nullptr);
  }

  void remove(const std::string& path) {
    if (!objs.count(path)) return;
    std::vector<std::string> names;
    for (auto& [iface, props] : objs[path]) {
      names.push_back(iface);
      for (auto& [k, v] : props) g_variant_unref(v);
    }
    objs.erase(path);
    for (guint id : regs[path]) g_dbus_connection_unregister_object(bus, id);
    regs.erase(path);
    std::vector<const char*> c;
    for (auto& n : names) c.push_back(n.c_str());
    g_dbus_connection_emit_signal(bus, nullptr, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved",
                                  g_variant_new("(o@as)", path.c_str(), g_variant_new_strv(c.data(), gssize(c.size()))),
                                  nullptr);
  }

  GVariant* ifacesOf(const std::string& path) {
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE("a{sa{sv}}"));
    for (auto& [iface, props] : objs[path]) {
      GVariantBuilder p;
      g_variant_builder_init(&p, G_VARIANT_TYPE("a{sv}"));
      for (auto& [k, v] : props) g_variant_builder_add(&p, "{sv}", k.c_str(), v);
      g_variant_builder_add(&b, "{sa{sv}}", iface.c_str(), &p);
    }
    return g_variant_builder_end(&b);
  }

  void changed(const std::string& path, const std::string& iface, const std::string& k, GVariant* v) {
    set(path, iface, k, v);
    GVariantBuilder p;
    g_variant_builder_init(&p, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&p, "{sv}", k.c_str(), objs[path][iface][k]);
    g_dbus_connection_emit_signal(bus, nullptr, path.c_str(), "org.freedesktop.DBus.Properties", "PropertiesChanged",
                                  g_variant_new("(sa{sv}@as)", iface.c_str(), &p, g_variant_new_strv(nullptr, 0)),
                                  nullptr);
  }

  void later(int ms, std::function<void()> fn) {
    GSource* s = g_timeout_source_new(guint(ms));
    auto* f = new std::function<void()>(std::move(fn));
    g_source_set_callback(
        s,
        [](gpointer p) -> gboolean {
          (*static_cast<std::function<void()>*>(p))();
          return G_SOURCE_REMOVE;
        },
        f, [](gpointer p) { delete static_cast<std::function<void()>*>(p); });
    g_source_attach(s, ctx);
    g_source_unref(s);
  }

  // A KICKR's Cycling Power Measurement: power and the crank counter.
  float revs = 0;
  uint16_t crankTime = 0;
  std::vector<uint8_t> powerData() {
    // The time is that of the last whole revolution, as a crank sensor gives it.
    float before = revs;
    revs += self->rpm / 60 * 0.25f;
    if (uint16_t(revs) != uint16_t(before)) crankTime = uint16_t(std::lround((std::floor(revs) * 60 / self->rpm) * 1024));
    uint16_t r = uint16_t(revs);
    int w = self->watts;
    return {0x20, 0x00, uint8_t(w & 0xff), uint8_t(w >> 8), uint8_t(r & 0xff), uint8_t(r >> 8),
            uint8_t(crankTime & 0xff), uint8_t(crankTime >> 8)};
  }

  std::vector<uint8_t> bikeData() {
    uint16_t c = uint16_t(std::lround(self->rpm * 2));
    int w = self->watts;
    return {0x44, 0x00, 0x10, 0x0e, uint8_t(c & 0xff), uint8_t(c >> 8), uint8_t(w & 0xff), uint8_t(w >> 8)};
  }

  void init() {
    info = g_dbus_node_info_new_for_xml(kXml, nullptr);
    static const GDBusInterfaceVTable vt = {onCall, onGet, onSet, {nullptr}};
    GDBusInterfaceInfo* om = g_dbus_node_info_lookup_interface(info, "org.freedesktop.DBus.ObjectManager");
    g_dbus_connection_register_object(bus, "/", om, &vt, this, nullptr, nullptr);
    add(kAdapterPath, {{"org.bluez.Adapter1",
                        {{"Powered", g_variant_new_boolean(FALSE)}, {"Address", g_variant_new_string("00:1A:7D:DA:71:13")}}}});
    add(kPhones, {{"org.bluez.Device1",
                   {{"Address", g_variant_new_string("11:22:33:44:55:66")},
                    {"Name", g_variant_new_string("Headphones")},
                    {"Alias", g_variant_new_string("Headphones")},
                    {"RSSI", g_variant_new_int16(-70)},
                    {"UUIDs", strv({full("110b")})},
                    {"Connected", g_variant_new_boolean(FALSE)},
                    {"ServicesResolved", g_variant_new_boolean(FALSE)}}}});
  }

  void call(const std::string& path, const std::string& iface, const std::string& method, GVariant* args,
            GDBusMethodInvocation* inv) {
    if (method == "GetManagedObjects") {
      GVariantBuilder b;
      g_variant_builder_init(&b, G_VARIANT_TYPE("a{oa{sa{sv}}}"));
      for (auto& [p, _] : objs) g_variant_builder_add(&b, "{o@a{sa{sv}}}", p.c_str(), ifacesOf(p));
      return g_dbus_method_invocation_return_value(inv, g_variant_new("(a{oa{sa{sv}}})", &b));
    }
    if (method == "SetDiscoveryFilter" || method == "StopDiscovery")
      return g_dbus_method_invocation_return_value(inv, nullptr);
    if (method == "StartDiscovery") {
      self->discoveries++;
      g_dbus_method_invocation_return_value(inv, nullptr);
      if (!objs.count(kHub))
        later(50, [this] {
          add(kHub, {{"org.bluez.Device1",
                      {{"Address", g_variant_new_string("E0:11:22:33:44:55")},
                       {"Name", g_variant_new_string(self->kickr ? "KICKR 1A2B" : "Zwift Hub")},
                       {"Alias", g_variant_new_string(self->kickr ? "KICKR 1A2B" : "Zwift Hub")},
                       {"RSSI", g_variant_new_int16(-55)},
                       {"UUIDs", self->kickr ? strv({full("1818"), full("180a")}) : strv({full("1826"), full("180a")})},
                       {"Connected", g_variant_new_boolean(FALSE)},
                       {"ServicesResolved", g_variant_new_boolean(FALSE)}}}});
        });
      return;
    }
    if (method == "Connect") {
      if (path != kHub) return g_dbus_method_invocation_return_dbus_error(inv, "org.bluez.Error.Failed", "not a trainer");
      self->connects++;
      changed(kHub, iface, "Connected", g_variant_new_boolean(TRUE));
      g_dbus_method_invocation_return_value(inv, nullptr);
      // Services show a moment after connecting, as with the real thing.
      later(30, [this] {
        add(kSvc, {{"org.bluez.GattService1",
                    {{"UUID", g_variant_new_string(full(self->kickr ? "1818" : "1826").c_str())},
                     {"Device", g_variant_new_object_path(kHub.c_str())},
                     {"Primary", g_variant_new_boolean(TRUE)}}}});
        auto ch = [&](const std::string& p, const char* uuid, std::initializer_list<std::string> flags) {
          add(p, {{"org.bluez.GattCharacteristic1",
                   {{"UUID", g_variant_new_string(full(uuid).c_str())},
                    {"Service", g_variant_new_object_path(kSvc.c_str())},
                    {"Value", bytes({})},
                    {"Flags", strv(flags)}}}});
        };
        if (self->kickr) {
          ch(kData, "2a63", {"notify"});
          ch(kCtl, kWahooControl, {"write", "indicate"});
          ch(kFeat, "2a65", {"read"});
        } else {
          ch(kData, "2ad2", {"notify"});
          ch(kCtl, "2ad9", {"write", "indicate"});
          ch(kFeat, "2acc", {"read"});
        }
        changed(kHub, "org.bluez.Device1", "ServicesResolved", g_variant_new_boolean(TRUE));
      });
      return;
    }
    if (method == "Disconnect") {
      self->disconnects++;
      g_dbus_method_invocation_return_value(inv, nullptr);
      drop();
      return;
    }
    if (method == "ReadValue") {
      std::vector<uint8_t> v;
      if (path == kFeat) v = {0x86, 0x40, 0x00, 0x00, 0x0c, 0x20, 0x00, 0x00};
      return g_dbus_method_invocation_return_value(inv, g_variant_new("(@ay)", bytes(v)));
    }
    if (method == "WriteValue") {
      GVariant* ay = g_variant_get_child_value(args, 0);
      gsize n = 0;
      auto* p = static_cast<const uint8_t*>(g_variant_get_fixed_array(ay, &n, 1));
      std::vector<uint8_t> v(p, p + n);
      g_variant_unref(ay);
      {
        std::lock_guard<std::mutex> l(m);
        writes.push_back(v);
      }
      g_dbus_method_invocation_return_value(inv, nullptr);
      if (path == kCtl && !v.empty())
        later(10, [this, op = v[0]] {
          if (objs.count(kCtl))
            changed(kCtl, "org.bluez.GattCharacteristic1", "Value",
                    bytes(self->kickr ? std::vector<uint8_t>{0x01, op, 0x01} : std::vector<uint8_t>{0x80, op, 0x01}));
        });
      return;
    }
    if (method == "StartNotify") {
      g_dbus_method_invocation_return_value(inv, nullptr);
      if (path == kData && !notifyData) {
        notifyData = true;
        GSource* s = g_timeout_source_new(250);
        g_source_set_callback(
            s,
            [](gpointer p) -> gboolean {
              auto* im = static_cast<Impl*>(p);
              if (!im->notifyData || !im->objs.count(kData)) return G_SOURCE_CONTINUE;
              im->changed(kData, "org.bluez.GattCharacteristic1", "Value",
                          bytes(im->self->kickr ? im->powerData() : im->bikeData()));
              return G_SOURCE_CONTINUE;
            },
            this, nullptr);
        g_source_attach(s, ctx);
        g_source_unref(s);
      }
      return;
    }
    if (method == "StopNotify") return g_dbus_method_invocation_return_value(inv, nullptr);
    g_dbus_method_invocation_return_dbus_error(inv, "org.bluez.Error.NotSupported", method.c_str());
  }

  void drop() {
    notifyData = false;
    if (!objs.count(kHub) || !g_variant_get_boolean(objs[kHub]["org.bluez.Device1"]["Connected"])) return;
    remove(kData);
    remove(kCtl);
    remove(kFeat);
    remove(kSvc);
    changed(kHub, "org.bluez.Device1", "ServicesResolved", g_variant_new_boolean(FALSE));
    changed(kHub, "org.bluez.Device1", "Connected", g_variant_new_boolean(FALSE));
  }

  static void onCall(GDBusConnection*, const char*, const char* path, const char* iface, const char* method,
                     GVariant* args, GDBusMethodInvocation* inv, gpointer p) {
    static_cast<Impl*>(p)->call(path, iface, method, args, inv);
  }
  static GVariant* onGet(GDBusConnection*, const char*, const char* path, const char* iface, const char* prop,
                         GError** err, gpointer p) {
    auto* im = static_cast<Impl*>(p);
    auto& o = im->objs[path][iface];
    auto it = o.find(prop);
    if (it == o.end()) {
      g_set_error(err, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS, "no %s", prop);
      return nullptr;
    }
    return g_variant_ref(it->second);
  }
  static gboolean onSet(GDBusConnection*, const char*, const char* path, const char* iface, const char* prop,
                        GVariant* v, GError**, gpointer p) {
    auto* im = static_cast<Impl*>(p);
    if (std::string(prop) == "Powered") im->self->powered = g_variant_get_boolean(v);
    im->changed(path, iface, prop, v);  // takes its own reference
    return TRUE;
  }
};

bool FakeBlueZ::start() {
  impl = new Impl{this};
  std::promise<bool> ready;
  auto f = ready.get_future();
  thread_ = std::thread([this, &ready] {
    Impl* im = impl;
    im->ctx = g_main_context_new();
    g_main_context_push_thread_default(im->ctx);
    im->loop = g_main_loop_new(im->ctx, FALSE);
    GError* e = nullptr;
    im->bus = g_dbus_connection_new_for_address_sync(
        addr_.c_str(),
        GDBusConnectionFlags(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
        nullptr, nullptr, &e);
    bool ok = im->bus != nullptr;
    if (ok) {
      GVariant* r = g_dbus_connection_call_sync(im->bus, "org.freedesktop.DBus", "/org/freedesktop/DBus",
                                                "org.freedesktop.DBus", "RequestName",
                                                g_variant_new("(su)", "org.bluez", 4u), nullptr, G_DBUS_CALL_FLAGS_NONE,
                                                5000, nullptr, &e);
      ok = r != nullptr;
      if (r) g_variant_unref(r);
    }
    if (e) std::fprintf(stderr, "fake bluez: %s\n", e->message), g_error_free(e);
    if (ok) im->init();
    ready.set_value(ok);
    if (ok) g_main_loop_run(im->loop);
    if (im->bus) g_dbus_connection_close_sync(im->bus, nullptr, nullptr), g_object_unref(im->bus);
    g_main_context_pop_thread_default(im->ctx);
  });
  return f.get();
}

void FakeBlueZ::stop() {
  if (!impl) return;
  if (impl->loop) {
    GSource* s = g_idle_source_new();
    g_source_set_callback(
        s, [](gpointer p) -> gboolean { return g_main_loop_quit(static_cast<GMainLoop*>(p)), G_SOURCE_REMOVE; },
        impl->loop, nullptr);
    g_source_attach(s, impl->ctx);
    g_source_unref(s);
  }
  if (thread_.joinable()) thread_.join();
  impl = nullptr;  // leaked on purpose: a test process, and late D-Bus callbacks may still point at it
}

void FakeBlueZ::dropTrainer() {
  GSource* s = g_idle_source_new();
  g_source_set_callback(
      s, [](gpointer p) -> gboolean { return static_cast<Impl*>(p)->drop(), G_SOURCE_REMOVE; }, impl, nullptr);
  g_source_attach(s, impl->ctx);
  g_source_unref(s);
}

std::vector<std::vector<uint8_t>> FakeBlueZ::writes() {
  std::lock_guard<std::mutex> l(impl->m);
  return impl->writes;
}
