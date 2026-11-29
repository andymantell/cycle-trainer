// Command-line checks for the trainer, run without the game's window:
//
//   trainer --ble-scan [secs]        list the Bluetooth devices nearby,
//                                    marking the trainers
//   trainer --ble-test [ADDRESS]     connect, read power and cadence, step
//                                    the grade and resistance while you pedal
//                                    (and say whether it passes on a heart rate)
//   trainer --hr-test [ADDRESS]      find a heart rate strap and show its
//                                    readings for 30 s
//
// Both also write what they print to ~/.config/cycle-trainer/ble-*.txt.
#pragma once
#include <string>

int bleScan(int secs);
int bleTest(const std::string& address);
int hrTest(const std::string& address);
