// Shut down and Restart on the menus: offered only in the kiosk session,
// and only when logind lets the rider do it without a password.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "power.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

int main() {
  // The kiosk, and logind says yes: offered.
  CHECK(powerOffered("1", "yes"));
  // Not the kiosk (a desktop, a dev machine): never, even if logind would.
  CHECK(!powerOffered(nullptr, "yes"));
  CHECK(!powerOffered("0", "yes"));
  CHECK(!powerOffered("", "yes"));
  // The kiosk, but logind wants a password (no polkit rule, or someone
  // else logged in too), says no, or couldn't be asked: not offered.
  CHECK(!powerOffered("1", "challenge"));
  CHECK(!powerOffered("1", "no"));
  CHECK(!powerOffered("1", "na"));
  CHECK(!powerOffered("1", ""));

  // Outside the kiosk the environment alone decides, without the bus.
  unsetenv("CYCLE_TRAINER_KIOSK");
  unsetenv("TRAINER_POWER");
  CHECK(!powerOffered());
  // Screenshots can show the screen, and choosing does nothing.
  setenv("TRAINER_POWER", "1", 1);
  CHECK(powerOffered());
  CHECK(powerNow(PowerAction::ShutDown));
  CHECK(powerNow(PowerAction::Restart));
  unsetenv("TRAINER_POWER");
  CHECK(powerNow(PowerAction::None));

  if (failures) std::printf("%d failure(s)\n", failures);
  else std::printf("power: all passed\n");
  return failures ? 1 : 0;
}
