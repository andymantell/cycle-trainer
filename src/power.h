// Shutting the laptop down (or restarting it) from the menus. Only offered
// in the kiosk session that packaging/kiosk-setup.sh sets up, where its
// xinitrc sets CYCLE_TRAINER_KIOSK=1, and only when logind says the rider
// may do it without a password (polkit allows the active local session).
#pragma once
#include <string>

enum class PowerAction { None, ShutDown, Restart };

// What logind answers to CanPowerOff/CanReboot ("yes", "no", "challenge",
// "na"), or "" if it couldn't be asked (no system bus, not Linux).
std::string logindCan(const char* method);

// Whether the menus offer Shut down and Restart, from the environment's
// CYCLE_TRAINER_KIOSK (null if unset) and logind's CanPowerOff answer.
// TRAINER_POWER=1 offers them anyway (for screenshots); choosing one then
// does nothing but close the game.
bool powerOffered(const char* kioskEnv, const std::string& canPowerOff);
bool powerOffered();  // the same, from this process's environment and logind

// Asks logind to shut down or restart now. Call it after the game has
// closed its window and saved everything. False (and why, in err) if
// logind said no.
bool powerNow(PowerAction a, std::string* err = nullptr);
