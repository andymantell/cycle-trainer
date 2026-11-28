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
![Every model, rendered in Blender](docs/shots/models.png)

## Building and running

```bash
sudo apt install libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev libcurl4-openssl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/trainer                 # fullscreen: profiles, workout, ride
./build/trainer --windowed      # in a window
./build/trainer --low           # smaller shadow map, for a struggling GPU
./build/trainer --bench 60      # ride a climb unattended, print frame times
```

**Riding:** Up/Down change the fake trainer's power by 10 W, + and - change
the difficulty by 10% (see below), O toggles the overview, the mouse wheel zooms, Space pauses, F1 shows the frame rate, Esc
goes back to the menus.

Stills without a display (this is how the pictures in `docs/shots` are made):

```bash
xvfb-run -a -s "-screen 0 1920x1080x24" ./build/trainer --shot out.png --mode intervals --secs 300
#   --mode climb|rolling|intervals|random|classic   --seed S   --secs N (ride first)
#   --view follow|overview|menu   --screen 0-3 (which menu)   --zoom Z   --size WxH
#   --difficulty PCT (0-150)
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

Every number that shapes a workout is a setting on the ride screen, kept
per profile in `profiles.json` so each rider finds their rides as they
left them:

| Card | Settings |
|---|---|
| Big climb | Length, easiest and steepest ramp |
| Rolling hills | Length, steepest hill, warm-up |
| Intervals | Efforts, each effort, recovery, effort power (% of FTP), effort grade, warm-up, cool-down; the screen shows the total time |
| Random | Length, easiest and steepest grade, hilly and easy stretch minutes, warm-up |
| All | Difficulty; Route (a new one, or the same as last time) except on the Col des Marmottes |

A profile can give the rider's age. Under 14 the ride screen offers only
the free-form rides (Rolling hills, Random and the Col des Marmottes) with
just length, steepest hill, difficulty and route, rides up to 90 minutes.
British Cycling advises no set training sessions until about that age.
Leaving the age blank counts as an adult.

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
beside a summit.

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
workout plans follow their settings, the difficulty control and ride
settings surviving a save and load; `test/updater_test.cpp` and
`test/launcher_test.sh` cover updates; `test/strava_login_test.cpp` plays
Strava's redirect against the listener with a fake browser. Not yet tried
against Strava itself: that it accepts a port on a `localhost` redirect is
assumed (its docs say only that localhost is allowed), and the upload
waits for FIT recording.

## Getting it onto the laptop, and updates

GitHub builds the game and runs the tests on every pull request and push
to `main` (`.github/workflows/build.yml`); each run keeps the packed game
and two screenshots taken from it as the run's artifact.

**Making a release:** Actions › Release › Run workflow, and type a version
like `1.2.0` (or push a tag `v1.2.0`, or make a release with a new `v1.2.0`
tag on the Releases page). It builds that commit, runs the tests, and
attaches `cycle-trainer-linux-x86_64.tar.gz` and its `.sha256` to the
release. Versions go `vMAJOR.MINOR.PATCH`, and only ever upwards.

**First install on the laptop** (into `~/cycle-trainer`):

```bash
sudo apt install curl libcurl4 libgl1 libx11-6 libxrandr2 libxinerama1 libxcursor1 libxi6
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

## How it is put together

| File | What it does |
|---|---|
| `src/workout.*` | Workouts as a stream of segments, cut into stages |
| `src/course.*` | A stage's course: grade and height every metre, changes eased over 40 m; or one from `courses/*.json` |
| `src/road.*` | The turtle that lays the road out: meanders, arcs and hairpin stacks |
| `src/terrain.*` | The land round the road: cut and fill, hills, lakes, edge mountains, peaks, colours, diorama sides |
| `src/scenery.*` | Road paint, forests, rocks, flowers, hamlets, cows, gantries; on a climb km stones, fans, camper vans, marmots and the arch |
| `src/stage.*` | Builds a stage on a worker thread, uploads it when it's needed |
| `src/ride.*` | Speed from power (gravity, rolling resistance, drag); a fake trainer |
| `src/profile.*`, `src/strava.*`, `src/menu.*` | Profiles, the Strava connection, the menus |
| `src/rider.*` | The rider and bike from Blender parts, legs solved from hip to pedal each frame |
| `src/renderer.*` | Shadow map, lit scene, a half-resolution blur, then FXAA, the tilt-shift composite and grade |
| `src/hud.*` | The numbers and the coloured course profile |
| `src/paths.*`, `src/updater.*`, `packaging/` | Where the data is, the self-update from GitHub releases, packing and installing a release |
| `shaders/` | Flat shading from screen-space derivatives, shadows, swaying trees, rippling lakes, blur, composite |
| `blender/assets.py` | Builds every model and exports `assets/models/*.glb` |

The look is a tilt-shift diorama: low-poly, flat-shaded, a long lens
looking down at the mountain, with the blur band on the rider. The whole
course is a block of land with layered earth sides on a wooden plinth,
which you see in the overview and at the start.

### Models

Every model is made by `blender/assets.py`, so they can be changed and
rebuilt rather than edited by hand, and `blender/preview.py` renders a
contact sheet of them with Cycles:

```bash
blender -b --factory-startup -P blender/assets.py -- assets/models
blender -b --factory-startup -P blender/preview.py -- assets/models docs/shots/models.png
```

The bike and rider are exported in parts (frame, wheel, crank, pedal, body,
thigh, shin), each with its origin at its pivot; `src/rider.cpp` puts them
together and turns them every frame, so the legs follow the real cadence.

## Not done yet

- Talking to the Zwift Hub over Bluetooth FTMS (power, cadence in; grade out).
- FIT file recording and the Strava upload.
- A results screen at the end of a ride.
- Any test on the Dell itself. Everything so far has run under Mesa's
  software renderer in a cloud container, so frame rates from here mean
  nothing for the HD 4000: run `--bench` on the laptop.
- The stage swap uploads the new stage in one go (a hitch hidden by the fade).
