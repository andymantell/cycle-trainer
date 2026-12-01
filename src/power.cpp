#include "power.h"

#include <cstdlib>
#include <cstring>

#include <gio/gio.h>

namespace {
// A call to logind's manager on the system bus; null (and err set) if it failed.
GVariant* callLogind(const char* method, GVariant* args, std::string* err) {
  GError* e = nullptr;
  GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, &e);
  if (!bus) {
    if (err) *err = e ? e->message : "no system bus";
    if (e) g_error_free(e);
    if (args) g_variant_unref(g_variant_ref_sink(args));
    return nullptr;
  }
  GVariant* r = g_dbus_connection_call_sync(bus, "org.freedesktop.login1", "/org/freedesktop/login1",
                                            "org.freedesktop.login1.Manager", method, args, nullptr,
                                            G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, &e);
  if (!r) {
    if (err) *err = e ? e->message : "no answer";
    if (e) g_error_free(e);
  }
  g_object_unref(bus);
  return r;
}
}  // namespace

std::string logindCan(const char* method) {
  GVariant* r = callLogind(method, nullptr, nullptr);
  if (!r) return "";
  const gchar* s = nullptr;
  g_variant_get(r, "(&s)", &s);
  std::string out = s ? s : "";
  g_variant_unref(r);
  return out;
}

bool powerOffered(const char* kioskEnv, const std::string& canPowerOff) {
  return kioskEnv && std::strcmp(kioskEnv, "1") == 0 && canPowerOff == "yes";
}

bool powerOffered() {
  const char* fake = std::getenv("TRAINER_POWER");
  if (fake && std::strcmp(fake, "1") == 0) return true;
  const char* kiosk = std::getenv("CYCLE_TRAINER_KIOSK");
  if (!kiosk) return false;  // not the kiosk: don't ask the bus at all
  return powerOffered(kiosk, logindCan("CanPowerOff"));
}

bool powerNow(PowerAction a, std::string* err) {
  if (a == PowerAction::None) return true;
  const char* fake = std::getenv("TRAINER_POWER");
  if (fake && std::strcmp(fake, "1") == 0) return true;  // screenshots: pretend
  // false: don't ask for a password (there's nobody to type one).
  GVariant* r = callLogind(a == PowerAction::ShutDown ? "PowerOff" : "Reboot", g_variant_new("(b)", FALSE), err);
  if (!r) return false;
  g_variant_unref(r);
  return true;
}
