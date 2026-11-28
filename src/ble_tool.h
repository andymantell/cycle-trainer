// Command-line checks for the trainer, run without the game's window:
//
//   trainer --ble-scan [secs]        list the Bluetooth devices nearby,
//                                    marking the trainers
//   trainer --ble-test [ADDRESS]     connect, read power and cadence, step
//                                    the grade and resistance while you pedal
//
// Both also write what they print to ~/.config/cycle-trainer/ble-*.txt.
#pragma once
#include <string>

int bleScan(int secs);
int bleTest(const std::string& address);
