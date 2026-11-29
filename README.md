# Cycle trainer

A hill-climb game for an indoor smart trainer. Instead of riding power
intervals, you climb a mountain: the road's gradient sets the trainer's
resistance, and your power moves a little rider up a diorama of the climb.
It is written in C++ with raylib, for an old Dell XPS 15 (Intel HD 4000)
booting straight into the game. The design discussion is in the Claude Doc
"Trainer Game: Handover".

![Four stages from above: a climb, rolling hills, intervals, random](docs/shots/stages.png)
![Riding each kind of stage](docs/shots/riding.png)
![A climb stage, and its summit](docs/shots/climb.png)
![Profiles, a profile, Strava, the workout picker](docs/shots/menus.png)
![The alpine models, on the game's own model sheet](docs/shots/models.png)
![The biomes' models and both bikes](docs/shots/models_biomes.png)
![The same climb in each biome, and a mountain bike trail](docs/shots/biomes.png)
![Riding in the woods, the canyon, the snow, by the sea, in Tuscany and on the moor](docs/shots/riding_biomes.png)

## Building and running

```bash
sudo apt install libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev libcurl4-openssl-dev libglib2.0-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/trainer                 # fullscreen: profiles, workout, ride
./build/trainer --windowed      # in a window
./build/trainer --low           # smaller shadow map, for a struggling GPU
./build/trainer --bench 60      # ride a climb unattended, print frame times and triangles drawn
./build/stage_stats             # vertices per stage and per frame, before and after level of detail (no window)
./build/trainer --no-sound      # leave the sound card alone
```

**Riding:** Up/Down change the fake trainer's power by 10 W (no effect once a real trainer is connected), + and - change
the difficulty by 10% (in ERG every target power by 5%, with a fixed resistance the resistance by 5%; see below), C changes the camera (see below), O toggles the overview, the mouse wheel zooms, Space pauses, M mutes the sound, F1 shows the frame rate, Esc
asks whether to end the ride (Enter ends it, Esc rides on; a ride under
50 m just goes back to the menus).

**Cameras:** C goes round three: the tilt-shift diorama (the default),
chase (a few bike lengths behind the rider, with the mouse wheel moving it
nearer or further) and first person (from the rider's eyes, looking down
the road). Each profile keeps the camera it last used, and it can also be
set on the profile's edit screen. `--camera diorama|chase|cockpit` picks
one for `--shot` and `--bench`.

**After a ride:** the results screen shows the time, distance, climbing,
average, normalised and maximum power and the road's profile, then asks
how it felt. On the sessions with target powers (intervals, sweet spot,
pyramid, over-unders, 30/30s, tempo) too easy makes every effort's target
5% higher next time (the Intensity setting, 70% to 130% of the recipe),
too hard 5% lower, whichever way the trainer is used; warm-ups,
recoveries and cool-downs stay as they are, and any ERG +/- during the
ride counts towards it. On the other rides ridden as hills, too easy
makes the hills 10% harder next time (the difficulty setting), too hard
10% easier. Rides of a minute and 100 m or
more are kept per profile in `~/.config/cycle-trainer/rides/<profile id>/rides.json`,
each with a FIT file of the ride (power, cadence, speed, distance and
altitude a second at a time, then a lap, session and activity summary);
R on the profile screen shows them.

**Training load and weeks:** each ride gets a training load, hours x IF^2
x 100 with IF its normalised power over the FTP it was ridden at (an hour
at FTP is 100). R opens on the week view: rides this week against the
profile's weekly goal (Edit, rides a week, default 3) with a dot per day,
the streak of weeks in a row that met it, time each week for 12 weeks
(starred when the goal was met), and for adults fitness (42-day load),
fatigue (7-day load) and form (the difference) with their trend. Tab
switches to the list of rides. Riders under 14 see the goal, streak, time
and distance but no load numbers. The results screen shows the ride's load
(adults) and how the week is going. See `src/training.h`.

**Personal bests and the ghost:** each profile keeps its best power over
5 s, 1, 5 and 20 minutes, its longest ride, its most climbing in a ride,
and its fastest time up every climb it has topped (timed from the low
point before the summit to the top; the latest 60 climbs are kept). The
results screen says which ones a ride beat, a summit that beats the climb's
time says so as you cross it, and Right on the rides list (R on the profile
screen) shows them all. They're kept in `rides/<profile id>/bests.json`;
the first time, the longest ride and most climbing are filled in from the
rides already saved. The ghost is your fastest ride of a route: ride it
again ("Route: Same as last" on the ride screen, or the Col des Marmottes
card) and a pale, see-through rider rides it beside you, with how far
you're ahead or behind under the ride clock and a pale dot on the profile.
A ride replaces the ghost if it got as far and got there sooner. Ghosts
are kept as the time to every 10 m, in `rides/<profile id>/ghosts/`, for the
40 routes ridden most recently. Only rides a real trainer powered count
for bests and ghosts: time on the fake trainer isn't anybody's. The
difficulty isn't part of a route, so a ghost or climb time set at 80%
still stands at 100% (the climb list shows what each was ridden at). The
ghost is one more rider, about 4,700 triangles in the lit pass only, with
no shadow; `--bench 60 --ghost` rides with a made-up one to measure it.

**To Strava:** for a profile connected to Strava with uploads on, the FIT
file waits in `rides/<profile id>/pending/` and goes up in the background
(`POST /api/v3/uploads` as a VirtualRide marked trainer, then polled every
2 s until Strava makes it an activity), moving beside the other rides once
Strava has it. A duplicate counts as done. Offline or refused, it tries
again after a minute, then every five, and on the next start; the results
screen says how it went. `CYCLE_TRAINER_STRAVA_API` points the uploads at
a stand-in API for testing. Not yet tried against Strava itself.

Stills without a display (this is how the pictures in `docs/shots` are made):

```bash
xvfb-run -a -s "-screen 0 1920x1080x24" ./build/trainer --shot out.png --mode intervals --secs 300
#   --mode climb|rolling|intervals|random|classic|sweetspot|pyramid|overunders|3030|tempo|sprints|endurance|recovery|ramp|custom   --seed S   --secs N (ride first)
#   --bike road|mtb   --biome mixed|alpine|autumn|canyon|winter|coast|tuscany|moor
#   --view follow|overview|menu|results   --screen 0-6 (which menu; 4 the ride history, 5 sound, 6 calibrate)   --zoom Z   --size WxH
#   --camera diorama|chase|cockpit
#   --difficulty PCT (0-150)   --trainer-mode hills|erg|resistance   --ghost (race a made-up ghost)
```

## Workouts become road

Pick a profile, then a workout. Each one is turned into a stream of road
segments (length and grade), and the ride goes on stage after stage, a new
diorama each time, for as long as you keep pedalling:

| Workout | The road |
|---|---|
| Big climb | A valley approach, then one long climb (about 65% of the chosen length) in ramps of 5 to 10.5% (by default) with a brief easing now and then, a summit with fans and an arch, a long descent |
| Rolling hills | Up 2 to 6.5% (by default), over, down, along; repeated |
| Intervals | A warm-up, then each effort as a ramp from 1% below the effort grade to 1.5% above it (6 to 8.5% by default) sized to take the effort's minutes at the effort power (105% of FTP by default), each recovery as a descent then flat road, then a cool-down; red gantries mark the starts, blue the ends |
| Random | Hilly stretches of grades across a chosen range, each about 4 minutes (by default), then a 2-minute easy stretch (down, then flat): intervals in all but name, and it keeps the pattern after the plan runs out |
| Col des Marmottes | The original course as made |
| Sweet spot | Steady blocks (3 x 10 min by default) at 90% of FTP on a 4% climb, 5 min easy between |
| Pyramid | Sweet spot blocks of 5, 4, 3, 2 and 1 min with 4, 3, 2 and 1 min easy between |
| Over-unders | Sets (3 x 12 min) alternating 2 min at 95% and 2 min at 105% of FTP; the overs are just steep enough that the road keeps the unders' pace |
| 30/30s | Sets (3 x 10) of 30 s at 120% of FTP up a 7% kicker and 30 s easy down the far side, 5 min between sets |
| Tempo | One long block (30 min) at 82% of FTP on a 2.5% false flat |
| Sprints | 8 flat-out sprints of about 10 s between gantries, 3 min easy between |
| Endurance | One long steady ride (60 min) at 65% of FTP on gentle road rising and falling round 1%, with a 5 min warm-up and cool-down no harder than the ride; no gantries or countdowns |
| Recovery | A short, very easy spin (30 min) at 50% of FTP on flat road, no warm-up needed |
| FTP ramp test | A 5 min warm-up, then one-minute steps from 100 W, 20 W more each minute, until you can't hold it (see FTP below) |

The last nine are for adults (see Profiles) and come from the usual
coaching recipes: power levels as
[TrainingPeaks](https://www.trainingpeaks.com/learn/articles/power-training-levels/)
gives them, interval types from
[TrainerRoad](https://www.trainerroad.com/blog/interval-training-for-cyclists-interval-types-how-to-use-them/)
and [TrainRight](https://trainright.com/key-cycling-workouts/), the pyramid
from [BikeRadar](https://www.bikeradar.com/advice/fitness-and-training/sweet-spot-training-for-cyclists).
Each comes with a warm-up and cool-down (Recovery is easy from the start, so it has neither), and during the ride the HUD shows
the power to hold ("Ride 220 W", or "Flat out!") and whether you're on it.

While riding, the HUD also helps you along:

- **Power** is a 3-second average, steady enough to ride to. Under it, a
  chip in the colour of its power zone (Z1 Recovery to Z7 Sprint, the
  usual seven levels as a share of FTP). Riders under 14 see plain words
  instead: Easy, Steady, Working, Hard, Very hard, Flat out.
- On any ride with targets, **time left** in this part of the workout,
  with a bar that fills as you go, and **what's next**: its name, power and
  about how long it lasts. Time is worked out from your speed now and the
  planned power for the rest, so it's an estimate. Under 14s see the next
  part's name and length, without the watts.
- In **ERG**, if your cadence sits under 75 rpm for a few seconds, a
  reminder to spin a little faster (85 to 95 rpm) until it's back over 80.
  A trainer holding the power at a low cadence means grinding a big gear.
- Every 15 minutes, a reminder to **drink**, held back until an effort
  ends (unless the effort runs on more than 5 minutes past it).

Every number that shapes a workout is a setting on the ride screen, kept
per profile in `profiles.json` so each rider finds their rides as they
left them:

| Card | Settings |
|---|---|
| Big climb | Length, easiest and steepest ramp |
| Rolling hills | Length, steepest hill, warm-up |
| Intervals | Efforts, each effort, recovery, effort power (% of FTP), effort grade, warm-up, cool-down; the screen shows the total time |
| Random | Length, easiest and steepest grade, hilly and easy stretch minutes, warm-up |
| Sweet spot, Tempo | Blocks, each block, recovery, power, grade, warm-up, cool-down |
| Pyramid | Longest block, power, grade, warm-up, cool-down |
| Over-unders | Sets, each set, recovery, under and over power, grade, warm-up, cool-down |
| 30/30s | Sets, efforts a set, time between sets, power, kicker grade, warm-up, cool-down |
| Sprints | Sprints, time between, warm-up, cool-down |
| Endurance | Length, power (56 to 75% of FTP), grade, warm-up, cool-down |
| Recovery | Length, power (40 to 55% of FTP), warm-up, cool-down |
| Intervals and the sessions from Sweet spot to Tempo | Intensity: each effort's target, % of the recipe (70-130%) |
| FTP ramp test | First step (W), W more each minute, warm-up, cool-down; ERG by default |
| My workouts | Which workout file (see below) |
| All | Difficulty; Route (a new one, or the same as last time) except on the Col des Marmottes |

### Your own workouts

The **My workouts** card rides workout files: put them in
`~/.config/cycle-trainer/workouts/` and they appear the next time you come
to the ride screen. Three come with the game (in `workouts/`). It reads:

- **.zwo**, Zwift's format (what whatsonzwift.com and ZWOFactory give):
  warm-up, cool-down, ramp, steady, repeated intervals, free ride and
  max effort parts, powers as shares of FTP. Text messages and cadence
  targets are ignored.
- **.mrc**: minutes against % of FTP.
- **.erg**: minutes against watts. The watts are ridden as written,
  whatever the rider's FTP. TrainerRoad, Golden Cheetah and intervals.icu
  export these.

Each part rides at its target on a grade that matches it (a gentle descent
for recoveries up to about 9% for the hardest efforts), so hills mode
feels like the session; ERG holds the targets exactly. Ramps go up in steps
of a minute or less, free-ride parts are rolling road with no target, and
max efforts are flat-out sprints. The card's sketch is the chosen file's
power through the ride. A file that won't read is left out of the list.
`src/workout_file.*` reads them; `test/workout_file_test.cpp` checks them.

A profile can give the rider's age. Under 14 the ride screen offers only
the free-form rides (Rolling hills, Random and the Col des Marmottes) with
just length, steepest hill, difficulty and route, rides up to 90 minutes.
British Cycling advises no set training sessions until about that age.
Leaving the age blank counts as an adult.

Riders under 14 also collect stickers for turning up, never for power or
speed: rides, kilometres, metres climbed (the Eiffel Tower up to Everest),
hours, weeks in a row meeting the profile's weekly goal (the same streak
as the Weeks tab), and weeks with at least two rest days. They are the
Stickers tab on the rides screen (R), after Weeks, Rides and Bests, and the
results screen shows the ones a ride just earned. The ride screen shows the week so far, Monday to
Sunday, with each day a ride or a rest day, and suggests a rest day after
three days of riding in a row or when riding would leave fewer than two
days off in seven (British Cycling's advice for 12 to 14 year olds), as
today's ride suggestion does for them. It only suggests: the ride still
starts. See `src/rewards.h`.

**Today's ride:** the top of the ride screen suggests what to ride today
from the profile's saved rides, and T (or a click on it) picks that card.
An easy day follows a hard ride yesterday (a Recovery ride), the first
ride or a week off (an Endurance ride); under 14 it's 30 minutes of
Rolling hills at 60% difficulty. A Recovery ride is also the suggestion when
the last few days' load has run well ahead of fitness (form below -30;
see training load). A
rest day follows three days riding in a row, or a ride already today (and
under 14, five rides in the last six days).
Otherwise it's a hard day: the harder card ridden longest ago, from Sweet
spot, Over-unders, Intervals, 30/30s, Big climb and Pyramid, or for under
14s Random and the Col des Marmottes. A ride counts as hard at 85% of FTP
or more (normalised power, against the FTP kept with the ride), a
training load of 75 or more, or when it felt too hard.

### FTP

Every target power is a share of the profile's FTP, so it's worth keeping
right. Two things set it:

- **The FTP ramp test** (adults only, since it's a ride to failure). After
  the warm-up the target goes up 20 W every minute from 100 W; in ERG the
  trainer holds each step, as hills each step is steeper at the same pace.
  Ride until you can't hold it, then Esc and Enter to end. FTP is 75% of
  your best minute's power, the usual ramp-test recipe
  ([TrainerRoad](https://support.trainerroad.com/hc/en-us/articles/360006903031-Ramp-Test-FAQs),
  [TrainRight](https://trainright.com/ftp-tests-how-to-perform-20-minute-8-minute-and-ramp-tests/)),
  and it replaces the profile's FTP, up or down. Stopping in the first
  three steps gives no result.
- **Any ride of 20 minutes or more**, for every profile including young
  riders: 95% of the best 20 minutes' average power, as from a 20-minute
  test. It only ever raises the FTP, since an easy ride says nothing about
  how hard you could go.

The results screen says when the FTP changes. Rides with any time on the
fake trainer leave it alone. Each saved ride keeps its
best 20 minutes and the FTP it showed, and the profile screen's FTP row
shows the best from the last six weeks' rides ("your rides say 205 W");
E there types it in, which is how to bring an FTP set too high back down
without a ramp test.

Difficulty is how much of each uphill the rider feels, from 0% (flat) to
150%; downhills stay as they are. It works like a smart trainer's
"trainer difficulty": the road on screen doesn't change, only the speed it
costs (and, once the Hub is connected, the resistance). It can be changed
mid-ride with + and -, and the change is kept for that profile's next ride
of the same kind.

Time-based parts become distances through the speed the profile's rider
would hold at that power, from the cycling power equation and their weight.
When the plan runs out the road carries on as a free ride. A stage is about
3 km (a climb gets a stage of its own, foot to summit), built on a worker
thread while you ride the one before, so you only wait for the first
(about half a second to a second and a half here; untested on the Dell).

The road is laid out by a turtle that drives the course a metre at a time:
on easy road it meanders along an axis that bends round in a broad arc;
where the road climbs above 5.5% for more than 700 m it folds into a stack
of hairpins, each leg its own length and angle, each bend its own radius.
The land is then built round the road: the road's heights smeared out,
hills, lakes in the hollows, mountains towards the block's edges and peaks
beside a summit. Past the block's edges the land carries on to the horizon
in rings of ever bigger triangles (about 18k in all), into the biome's
distant mountain ranges or the open sea, and a haze hides where it stops.

## Profiles and Strava

Profiles live in `~/.config/cycle-trainer/profiles.json`: name, age, rider
and bike weight, FTP, kit colour, and an optional Strava connection. To connect
one, the install needs its own Strava API app (strava.com/settings/api,
callback domain `localhost`), with its id and secret in
`~/.config/cycle-trainer/config.json`:

```json
{"strava_client_id": "...", "strava_client_secret": "..."}
```

Connecting works the way desktop apps sign in (a loopback redirect): the
game listens on `127.0.0.1` (ports 8642 to 8651), opens Strava's sign-in in
a browser window on the laptop, and Strava's redirect to
`http://localhost:<port>/exchange_token` hands the code straight back, so
only the Strava password is typed. The laptop's image needs a browser for
this, used only while connecting; the game tries `$BROWSER`, `xdg-open`,
`firefox-esr`, `firefox`, `chromium`, `epiphany-browser` and `surf`, or
whatever `"browser": "..."` in `config.json` names. A request without the
`state` the game sent is turned away. If there's no browser, P on that
screen falls back to the phone: a QR code for the sign-in, then the code
from the address of the page the phone can't load, typed in.

`ctest --test-dir build` runs the tests: `test/workout_test.cpp` checks the
workout plans follow their settings, `test/ftp_test.cpp` the ramp test's
steps and result and the FTP estimate from rides, the difficulty control and ride
settings surviving a save and load; `test/world_test.cpp` checks the
Mixed biome order, trail grades keeping the climbing, the trail never
running over itself, each biome's land (the road on it, the sea round the
coast, no lakes in the canyon), every biome's models being there, and bike
and scenery surviving a save and load; `test/models_test.cpp` checks every
model file (its triangle budget, that it stands on the ground, that a far
model matches its near one), that both bikes' parts fit together (wheel
size, crank length, the shoe resting on the pedal rather than in it, the
kit colours being there to swap) and the view culling; `test/updater_test.cpp` and
`test/launcher_test.sh` cover updates; `test/strava_login_test.cpp` plays
Strava's redirect against the listener with a fake browser. Not yet tried
against Strava itself: that it accepts a port on a `localhost` redirect is
assumed (its docs say only that localhost is allowed), and the upload
waits for FIT recording.

## Getting it onto the laptop, and updates

GitHub builds the game and runs the tests on every pull request and push
to `main` (`.github/workflows/build.yml`); each run keeps the packed game
and two screenshots taken from it as the run's artifact.

**Making a release:** on GitHub, Releases › Draft a new release, create a
new tag like `v1.2.0` on `main`, and Publish. The Release workflow
(`.github/workflows/release.yml`) then builds that tag, runs the tests, and
attaches `cycle-trainer-linux-x86_64.tar.gz` and its `.sha256` to the
release, which takes a couple of minutes; the game ignores the release
until they're there. Tags go `vMAJOR.MINOR.PATCH`, and only ever upwards;
pre-releases are skipped by the game.

**First install on the laptop** (into `~/cycle-trainer`):

```bash
sudo apt install curl libcurl4 libgl1 libx11-6 libxrandr2 libxinerama1 libxcursor1 libxi6 bluez
curl -fsSL https://raw.githubusercontent.com/andymantell/cycle-trainer/main/packaging/install.sh | sh
~/cycle-trainer/run.sh
```

Start it with `~/cycle-trainer/run.sh` from then on (that's what the
kiosk image should launch). **Updates:** at start-up the game asks GitHub
for the latest release; if it's newer it downloads it in the background,
checks it against its `.sha256`, unpacks it into `versions/` and points
`current` at it. The menus say so (top left), and the new version runs the
next time the game starts, or straight away with F5. If a new version
fails within 30 seconds of its first start, `run.sh` goes back to the one
before and doesn't fetch that version again. `--no-update` skips the check.
The build is made on Ubuntu 22.04, so it needs glibc 2.35 or later
(Debian 12, Ubuntu 22.04 and newer).

## The trainer over Bluetooth

The game rides with the first trainer it finds that offers Bluetooth's
Fitness Machine Service (FTMS), which the Zwift Hub does. It looks in the
background from start-up, says "Zwift Hub connected" when it has it, and
from then on power and cadence come from the trainer and the grade you
feel (scaled by the difficulty) goes to it about once a second. Until then
the fake trainer rides instead. If the trainer drops out after that, the
rider gets no power (and coasts) until it's back, and the game looks again
every couple of seconds. A ride with any time on the fake trainer is kept
on this computer but not sent to Strava. `--fake` doesn't look at all. When the game
quits it lets go of the trainer, so Zwift on a phone can have it.

Two checks run without the game's window, and each saves what it prints to
`~/.config/cycle-trainer/ble-scan.txt` or `ble-test.txt` (and `--hr-test`,
below, to `hr-test.txt`):

```bash
~/cycle-trainer/current/trainer --ble-scan        # 15 s: what Bluetooth sees nearby
~/cycle-trainer/current/trainer --ble-test        # about 90 s on the bike
~/cycle-trainer/current/trainer --ble-test E0:11:22:33:44:55   # one trainer by address
```

`--ble-test` connects, takes control, then steps through flat, 5%, 10%,
-3%, then plain resistance at 20% and 60%, printing power, cadence and any
heart rate the Hub passes on each second and the trainer's answer to every command. It needs BlueZ
(`sudo apt install bluez`, and `systemctl status bluetooth` running) and
the Hub not connected to anything else.

### Heart rate

Heart rate shows on the ride screen (under the ride time), goes into the
FIT file a second at a time (so Strava gets it), and its average and
maximum go on the results screen and in the ride history. It comes from
either of two places, a strap of the computer's own first:

- **A strap paired to the Zwift Hub.** Pair it in the Zwift Companion app
  (Equipment, your Hub, Pair device). The Hub then passes the rate on, and
  the game reads it from the Hub's Indoor Bike Data heart rate field or a
  Heart Rate Service on the Hub, whichever the Hub offers. Zwift doesn't
  document which, so `--ble-test` prints it ("from the trainer's bike
  data" or "heart rate service").
- **A Bluetooth strap of its own** (Heart Rate Service, 0x180D). The game
  connects to the first one it sees, looking for 15 s every minute until it
  has one. A strap already connected to the Hub usually won't take a second
  connection, so use one route or the other.

```bash
~/cycle-trainer/current/trainer --hr-test         # 30 s of readings from a strap of its own
```

A rate of 0, or a strap that says it isn't touching skin, counts as none;
after 5 s without a reading the HUD hides the rate and the FIT file marks
those seconds as having none. The protocol and the strap's connection are
in `src/heart_rate.*`, tested by `test/heart_rate_test.cpp`. Untried on a
real strap or Hub so far.

The protocol and the trainer's state machine are in `src/ftms.*`; it talks
to BlueZ over D-Bus in `src/ble_bluez.cpp` (with GLib's GDBus, which BlueZ
itself needs, so it's on any machine with Bluetooth). `test/ftms_test.cpp`
runs the protocol against a stand-in central, and `test/bluez_test.cpp` runs
the BlueZ code against a stand-in BlueZ (`test/fake_bluez.cpp`) on a private
D-Bus. Neither has met a real Hub: until `--ble-test` has run on the Dell,
treat it as untried. In particular the resistance level's encoding differs
between trainers (the spec's one byte tops out at 25.5); the test shows
whether the Hub accepts it.

### Calibrating (spin-down)

Press **C** on the profiles screen to calibrate the trainer, ideally after
ten minutes' riding. The game first asks the trainer to run its own
spin-down (FTMS Spin Down Control): the trainer gives the speed to reach,
says when to stop pedalling, and says whether it worked. If the trainer
doesn't offer that, which may be the case for the Zwift Hub, the game
walks you through the same coast itself: ride steadily for a minute,
get above 32 km/h and hold it for 3 seconds, then stop pedalling and coast
to a stop. A Zwift Hub on firmware 4.0.1 or later calibrates itself on any
coast of 5 seconds or more from 15 km/h, once it has been ridden for a
minute and isn't in ERG
([Zwift Insider](https://zwiftinsider.com/hub-firmware-4/)), so the guided
coast gives it exactly that; the game can't see whether it did.

Everything the trainer says during it goes to
`~/.config/cycle-trainer/calibrate.txt`. `src/calibrate.*` is the
step-by-step logic; `test/calibrate_test.cpp` runs both ways, including end
to end against the stand-in Hub. Not yet tried on a real Hub.
**Wahoo KICKR.** A KICKR, KICKR CORE or KICKR SNAP on current firmware
has FTMS (Wahoo added it in 2021) and rides exactly like the Hub. Older
ones don't: they speak Wahoo's own protocol, an extension to the Cycling
Power service. The game falls back to it when a trainer has no FTMS:
power (and cadence, if it has a sensor) from Cycling Power Measurement,
and grade, ERG and resistance through Wahoo's control characteristic.
Wahoo doesn't publish that protocol; the encodings in `src/ftms.cpp`
(namespace `wahoo`) are the ones open trainer apps use, and have not met a
real KICKR here. Power meters offer Cycling Power too, so the game
connects to each such device once to see whether it's a trainer, and
passes over the ones that aren't. `--ble-scan` marks them, and
`--ble-test`'s summary says which protocol the trainer was ridden over.

### Hills, ERG or a fixed resistance

The ride screen's **Trainer** setting picks how a ride uses the trainer
(adults only: under 14 it is always hills):

- **Hills** (the default): the trainer makes the road's grade, scaled by
  the difficulty. + and - change the difficulty.
- **ERG: holds the power**, on Intervals and the structured sessions: the
  trainer holds each part's target power (warm-up, efforts, recoveries,
  cool-down) whatever gear or cadence you ride. Sprints are flat out, which
  ERG can't hold, so they ride as hills, as does the free ride after the
  plan and any pause. + and - make every target 5% harder or easier for
  that ride. A trainer that says it can't hold a power rides hills instead.
- **Fixed resistance**, on any ride: one brake level, 0 to 100% of the
  trainer's range, like a turbo's lever; the road's shape doesn't change
  it. + and - move it 5%, kept for next time.

Outside hills the difficulty isn't used, so it leaves the ride screen. The
fake trainer rides the targets either way; the panel under the grade says
what the trainer is being asked for. `src/control.*` decides what to send
each frame; `test/control_test.cpp` follows a session through the stand-in
Hub. ERG and resistance have only run against that stand-in so far.

## Biomes and bikes

Every workout card has a **Bike** and a **Scenery** setting, kept per
profile like the rest.

**Scenery** is one of seven biomes, or *Mixed*, which puts each stage
somewhere new (every biome once before any comes round again, never the
same twice running). A biome sets how the land is shaped, its colours, what
stands on it and the light:

| Biome | The land | On it |
|---|---|---|
| Alpine | Valleys between high peaks, lakes, snow on the tops | Pines, chalets, cows; marmots on a climb |
| Autumn woods | Lower, softer hills, leaf litter | Orange, red and gold trees, birches, toadstools, fallen logs, timber cottages, deer |
| Red rock canyon | Sandstone stepping down in ledges and banded cliffs, no lakes | Saguaros, sagebrush, hoodoos, adobe houses, windpumps |
| Winter | Snow everywhere but the cliffs; frozen lakes | Snow-laden pines, log cabins, snowmen, sledges, deer |
| Coast | An island: the land slopes to beaches and the sea at the block's edges | Palms, beach huts, parasols, sailing boats, a lighthouse on a headland, sheep |
| Tuscan hills | Gentle hills, a patchwork of wheat, plough, sunflowers and lavender | Cypress avenues along the road, olive groves, vineyards, hay bales, stone farmhouses |
| Highland moor | Rough upland, heather, peat and tarns | Dry-stone walls, a stone circle, windswept hawthorns, crofts, sheep |

A climb outside the Alps gets a name to match (Lizard Butte, Passo del
Grano, Black Fell...).

**Bike: Mountain bike** rides a dirt singletrack instead of the road:
2.2 m wide with a worn line wandering down it, twistier, folding into tight
switchbacks on any climb over about 4% for 300 m, the outside of each
switchback banked into a berm with timber edging. A trailhead board starts
each stage and waymarkers every 220 m carry the trail-centre colour of the
next 400 m (green, blue, red, black by its steepest 50 m). Boardwalk takes
it over wet ground, and now and then across the moor and through the
woods. The grades are broken into pitches of 40 to 160 m, alternately up to
3.5% steeper and easier than the plan, in equal pairs so the climbing (and
the work) is the same. Dirt and an upright position cost more watts
(rolling resistance 0.011 against 0.005, drag area 0.42 m² against 0.32),
so the same effort covers less ground, and timed efforts are sized for it.
The rider sits up on a green full-suspension bike with flat bars, baggies,
knee pads and a visor, and leans into bends on either bike.

The props are made by `blender/biomes.py` (see Models below).

Each biome now draws fewer triangles a frame than it did (on a rolling
stage 118k against 195k in the woods, 99k against 226k in the snow, 87k
against 254k on the coast, shadow and scene passes together), but none of
this has been tried on the HD 4000 yet: `--bench` with `--biome` on the
laptop will say.

## Sound

Every sound is made by the game as it plays (`src/synth.*`): filtered
noise, oscillators and envelopes, no recordings. So there is nothing to
license or download, and it all falls under this repository's MIT licence.
It runs on raylib's audio device at 22 050 Hz in 32-frame blocks and
costs about 0.2% of one core here (the `sound` test measures it). Without
a sound card, or with `--no-sound`, the game is simply silent;
screenshots never open it.

- **Ambient**, each biome its own: a wind bed with gusts everywhere (a
  howl in the snow and on the moor, whistling rock in the canyon), plus
  an alpine stream and cowbells, rustling leaves with a robin, crows and
  a woodpecker in the autumn woods, crickets, a hawk and echoes in the
  canyon, ravens in the snow, waves, gulls and a distant boat horn on the
  coast, cicadas, swallows and a village church bell in Tuscany, and a
  skylark, curlews, red grouse and sheep on the moor. A new stage's
  biome crossfades in over a few seconds.
- **Bike**: air rush that builds with speed, tarmac hiss or (mountain
  bike) dirt crunch and knobbly tyres, a chain whirr with the cadence,
  the freewheel ticking when you stop pedalling (a louder, faster hub on
  the mountain bike), and gear shifts from a virtual drivetrain (50/34
  and 11-28 on the road bike, 32 and 10-51 on the mountain bike) that
  picks the gear for your speed and cadence.
- **Game**: menu blips, race-timer beeps (3, 2, 1, go) into each effort
  and out of it, a double ping when an over-under's target changes, a
  fanfare at a summit, a chime as one diorama gives way to the next, the
  roadside crowd over a climb's last 450 m (chatter, whistles, shouts,
  clapping and, in the Alps, cowbells) that roars at the top.

**S** on the profile screen sets the volume and the ambient, bike and
game levels, or turns sound off; **M** mutes it mid-ride. They're kept in
`~/.config/cycle-trainer/sound.json`. To hear it all without the game,
`build/sound_test --wav DIR` writes a WAV of each biome, the bike, the
crowd and every cue.

## How it is put together

| File | What it does |
|---|---|
| `src/workout.*` | Workouts as a stream of segments, cut into stages |
| `src/ftp.*` | FTP from the ramp test, or estimated from a ride's best 20 minutes |
| `src/workout_file.*`, `workouts/` | Workout files (.zwo, .erg, .mrc) for the My workouts card, and the ones that come with the game |
| `src/course.*` | A stage's course: grade and height every metre, changes eased over 40 m; or one from `courses/*.json` |
| `src/road.*` | The turtle that lays the road out: meanders, arcs and hairpin stacks |
| `src/biome.*` | The biome table (land, colours, props, light), Mixed biome order, climb names, trail grades and waymark colours |
| `src/terrain.*` | The land round the road: cut and fill, hills, lakes, edge mountains, peaks, terraces, the sea, fields, colours, and the land beyond out to the horizon |
| `src/scenery.*` | Road paint or the dirt trail, forests, rocks, ground cover, hamlets, animals, gantries, each biome's own things, trail furniture; on a climb km stones, fans, camper vans, marmots and the arch |
| `src/stage.*` | Builds a stage on a worker thread, uploads it when it's needed |
| `src/ride.*`, `src/trainer.h` | Speed from power (gravity, rolling resistance, drag); the Trainer interface and a fake trainer |
| `src/ftms.*`, `src/ble*` | The real trainer: FTMS (or Wahoo's own protocol) over Bluetooth LE through BlueZ, and the `--ble-scan`/`--ble-test`/`--hr-test` checks |
| `src/heart_rate.*` | Heart rate: the Heart Rate Service protocol and a strap of the computer's own |
| `src/calibrate.*` | The spin-down calibration, step by step |
| `src/control.*` | What to ask the trainer each frame: a grade (hills), a power (ERG) or a resistance |
| `src/profile.*`, `src/strava.*`, `src/menu.*` | Profiles, the Strava connection, the menus |
| `src/ride_log.*`, `src/results.*` | The ride a second at a time, saved rides, the results screen |
| `src/bests.*`, `src/ghost.*` | Personal bests, and the ghost of a route's fastest ride |
| `src/suggest.*` | Today's ride, from the rides a profile has done |
| `src/rider.*` | The rider and bike from Blender parts, legs solved from hip to pedal each frame |
| `src/camera.*` | The chase and first-person cameras: where they sit on the road, their lens, depth range and level of detail |
| `src/renderer.*` | Shadow map, lit scene, a half-resolution blur, then FXAA, the tilt-shift composite and grade |
| `src/hud.*` | The numbers and the coloured course profile |
| `src/guidance.*` | Mid-workout guidance: 3 s power, zones, time left and what's next, ERG cadence hint, drink reminders |
| `src/synth.*`, `src/sound.*` | The sound, made in code; played through raylib's audio device |
| `src/paths.*`, `src/updater.*`, `packaging/` | Where the data is, the self-update from GitHub releases, packing and installing a release |
| `shaders/` | Flat shading from screen-space derivatives, shadows, swaying trees, rippling lakes, blur, composite |
| `src/sheet.*` | `--view models`: a sheet of any models, lit as in the game, for checking them |
| `blender/assets.py`, `blender/biomes.py`, `blender/kit.py` | Build every model and export `assets/models/*.glb` |

The look is a tilt-shift diorama: low-poly, flat-shaded, a long lens
looking down at the mountain, with the blur band on the rider. Each stage
is a block of detailed land round the road, set in coarser land that runs
on to a hazy horizon, which you see in the overview and at the start.

### Models

Every model is made by `blender/assets.py` (the alpine set, the road bike
and its rider) or `blender/biomes.py` (the other biomes, trail furniture,
the mountain bike), so they can be changed and rebuilt rather than edited
by hand. Both run in Blender, or in plain Python with the `bpy` wheel:

```bash
blender -b --factory-startup -P blender/assets.py -- assets/models [names...]
python3 blender/biomes.py -- assets/models palm deer     # only the models whose names start so
```

They build with `blender/kit.py`: tubes along a path, lofts, lathes,
prisms, lumpy blobs and chopped boulders, gathered into one mesh with a
colour per face. A colour can be a function of where a face is and which
way it points, which is how the models get their shading painted in
(lighter tops, darker undersides, dappled leaves, bands of rock) for
free: the game bakes each face's colour into its vertices and has no
textures. The kit also has whole trees and houses (`conifer`,
`broadleaf`, `gable_house`, `window`) that both scripts share.

To look at models as the game draws them, without riding to find them:

```bash
./build/trainer --shot sheet.png --view models                        # the alpine set
./build/trainer --shot sheet.png --view models --model "palm_0,deer;mtb,rider" --yaw 40 --pitch 20 --zoom 0.6
```

Rows are separated by `;`, and `rider` and `mtb` stand for the assembled
bikes. `--zoom` below 1 moves the camera in.

What stands in thousands is kept lean, and `test/models_test.cpp` holds
each kind of model to a triangle budget. Trees, rocks and ground cover
come in two weights: the full model within 35 m of the road
(`kFullDetail` in `src/scenery.cpp`), and a `<name>_far.glb` of two dozen
triangles in the same shape and colours for the rest of the land. A new
plant gets this for free by having a `_far` file beside it. Scenery is
merged into 64 m tiles; a tile is drawn only if its box is in the
camera's view, and casts shadows only if it is within 20 m of that view.
`--bench` prints the triangles drawn a frame in each pass.

The zoomed-out views (the fly-out between stages, the O overview, the
menus' backdrop) see the whole block from kilometres away, where a tree
is a few pixels. So each scenery tile has a second, far layer
(`src/meshes.h`, `src/view.h`): every model as a stand-in made when the
models load, a tree or bush as one double pyramid in its crown's colour
(8 triangles), anything else simplified to about a tenth, and anything
under 2 m left out. A tile more than 800 m from the camera draws its far
layer, and scenery more than 1.6 km off casts no shadow (a texel or two
of a shadow map that size). The riding camera never sees the far layer;
screenshots of the overview and menus with and without it differ in
about 1-2% of pixels, by a shade. `--lod near` or `--lod far` forces one
layer everywhere, to compare.

A stage's full detail goes to the GPU in tiles round the rider: within
420 m of the rider a tile is sent (a few a frame, nearest first), and
past 520 m it's freed (`Stage::streamNear`). The riding camera draws no
further than about 370 m out, so tiles are there before they're needed.
The land and the far layer go up whole, so the zoomed-out views have
everything. Full detail is also only kept within 220-380 m of the road,
as far as a 2.5 million vertex budget allows (`kNearBudget` in
`src/scenery.h`); further out there's only the far layer.

`./build/stage_stats` builds the first stage of each kind of ride in each
biome on both bikes and prints the most each puts on the GPU at once and
what a riding frame and a zoomed-out frame draw, before and after.
`test/lod_test.cpp` holds the big rolling stages to that budget. From
the stats tool, 56 stages (vertices; a triangle is three):

| | on the GPU per stage | riding frame | zoomed-out frame |
|---|---|---|---|
| before | 4.16M average, 7.94M worst | 0.49M, 0.96M | 8.20M, 15.77M |
| after | 2.73M average, 4.33M worst | 0.49M, 0.96M | 2.27M, 3.62M |

The riding frame was already lean (view culling); the win is in the
zoomed-out views, which were what made the fly-out slow.

The chase and first-person cameras (`src/camera.*`) sit on the road and
see to the horizon through a wide lens (55 and 68 degrees against the
diorama's 18), so they draw more: the land all the way out, and the
scenery's far layer up to 2.5 km off (`kRoadSceneryReach`), past which
the haze has it. A tree the same size on screen as at 800 m through the
long lens is much nearer through a wide one, so full detail gives way to
the far layer from 300 m (`lodDistanceFor`; full detail is streamed in to
420 m). The tilt-shift blur is off from the road, which saves its two
half-resolution passes, and the near clip plane comes in to 0.3-0.5 m
with the far plane at 30 km. Shadows cover 220 m round a point 70 m
ahead of the camera. `test/lod_test.cpp` counts what each camera draws
along the big rolling stages (vertices, scene and shadow passes, worst
frame per biome):

| | diorama | chase | first person |
|---|---|---|---|
| worst riding frame | 0.18-0.79M | 1.07-2.33M | 1.22-2.59M |

That's three to five times the diorama's riding frame, but under the
zoomed-out frame the fly-out already draws (up to 3.6M). Whether the
HD 4000 holds 60 fps on the road cameras is still to be measured:
`--bench 60 --camera cockpit` on the laptop.

The bikes and riders are exported in parts (frame, wheel, crank, pedal,
body, thigh, shin, foot), each with its origin at its pivot;
`src/rider.cpp` puts them together and turns them every frame, so the
legs follow the real cadence. The foot is its own part so that it stays
level on the pedal whatever the shin is doing.

## Not done yet

- Trying the Bluetooth trainer code on a real Zwift Hub (`--ble-test` on the Dell), and the
  Wahoo fallback on an older KICKR; heart rate through the Hub, and a strap of its own (`--hr-test`).
  Also the calibration (C on the profiles screen; send `calibrate.txt`).
- A real upload to Strava (tested only against a stand-in; the FIT file
  decodes cleanly with an independent FIT reader, fitdecode).
- Any test on the Dell itself. Everything so far has run under Mesa's
  software renderer in a cloud container, so frame rates from here mean
  nothing for the HD 4000: run `--bench` on the laptop.
