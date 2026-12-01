// Cycle trainer: ride workouts as mountains on a smart trainer.
//
//   trainer                         menus, then ride
//   trainer --shot out.png [--secs N] [--mode climb|rolling|intervals|random|classic|
//           sweetspot|pyramid|overunders|3030|tempo|sprints|endurance|recovery|ramp|custom]
//           [--seed S] [--bike road|mtb] [--biome mixed|alpine|autumn|canyon|winter|coast|tuscany|moor|dunes|volcano|rainforest|savanna|fjord|provence|sakura|neon]
//           [--view follow|overview|menu|results] [--camera diorama|chase|cockpit] [--zoom Z] [--size WxH]
//   trainer --shot out.png --route ID [--stage N] [--at M]   a named route (courses/ID.json), from its Nth stage
//   trainer --shot F --view menu    the menus over their ride: --biome, --bike and --at M (metres in) say which
//   trainer --bench [secs]          ride a climb unattended and print frame times
//   trainer --bench tour            the Graphics screen's benchmark: a tour of the heaviest places, timed
//   trainer --windowed              a window instead of fullscreen
//   trainer ... --quality low|medium|high  render quality for this run (the Graphics screen's is kept; --low is low)
//   trainer ... --shading flat|smooth  the hills' shading for this run (the Graphics screen's is kept)
//   trainer ... --fps               start with the frame-time panel (F1) showing
//   trainer ... --difficulty PCT    how much of each uphill to feel (default 100)
//   trainer ... --obstacles off|gentle|full   things to ride over on a mountain bike trail (default full)
//   trainer ... --trainer-mode M    hills (default), erg or resistance
//   trainer ... --lod auto|near|far  level of detail: as normal, or all full / all far stand-ins
//   trainer ... --ghost             (--shot, --bench) ride with a made-up ghost a little faster
//   trainer --no-update             don't look for a newer release
//   trainer --no-sound              don't open the sound card
//   trainer --version               print the version
//   trainer --fake                  don't look for a Bluetooth trainer
//   trainer --ble-scan [secs]       list Bluetooth devices nearby, then exit
//   trainer --ble-test [ADDRESS]    try the trainer: power, cadence, heart rate, grade, resistance
//   trainer --hr-test [ADDRESS]     try a heart rate strap connected to the computer itself
//
// The game rides with the first FTMS trainer (a Zwift Hub) it finds over
// Bluetooth, and the fake trainer until then; if the real one drops out the
// rider has no power until it's back. Heart rate comes from a strap it
// finds itself, or else from the trainer.
// Riding keys: Up/Down fake-trainer power, +/- difficulty, C camera, O overview,
// mouse wheel zoom, Space pause, M mute, F1 frame rate, Esc back to the menus.
//
// The game itself is in game.h and the files it names.

#include <cstdio>
#include <cstdlib>
#include <string>

#include "args.h"
#include "ble_tool.h"
#include "game.h"
#include "paths.h"
#include "power.h"

int main(int argc, char** argv) {
  auto t0 = Clock::now();
  for (int i = 1; i < argc; i++)
    if (std::string(argv[i]) == "--version") return std::printf("%s\n", trainerVersion()), 0;
  // The Bluetooth checks, without a window.
  for (int i = 1; i < argc; i++) {
    std::string s = argv[i];
    bool more = i + 1 < argc && argv[i + 1][0] != '-';
    if (s == "--ble-scan") return bleScan(more ? std::atoi(argv[i + 1]) : 15);
    if (s == "--ble-test") return bleTest(more ? argv[i + 1] : "");
    if (s == "--hr-test") return hrTest(more ? argv[i + 1] : "");
  }
  Game game(parseArgs(argc, argv));
  if (int code = game.open(t0); code >= 0) return code;
  while (game.running())
    if (!game.frame()) break;
  game.benchReport();
  int code = game.close();
  // Shut down or Restart from the menus: everything is saved and the
  // window is closed, so it's only logind's turn now.
  if (PowerAction a = game.power(); a != PowerAction::None) {
    std::string why;
    if (!powerNow(a, &why)) std::fprintf(stderr, "cycle-trainer: couldn't %s: %s\n",
                                         a == PowerAction::ShutDown ? "shut down" : "restart", why.c_str());
  }
  return code;
}
