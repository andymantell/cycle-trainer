# Cycle trainer

A hill-climb game for an indoor smart trainer. Instead of riding power
intervals, you climb a mountain: the road's gradient sets the trainer's
resistance, and your power moves a little rider up a diorama of the climb.
It is written in C++ with raylib, for an old Dell XPS 15 (Intel HD 4000)
booting straight into the game. The design discussion is in the Claude Doc
"Trainer Game: Handover".

![The Col des Marmottes from above](docs/shots/overview.png)
![Riding through a hairpin](docs/shots/hairpin.png)
![Fans on the last few hundred metres](docs/shots/fans.png)
![Every model, rendered in Blender](docs/shots/models.png)

## Building and running

```bash
sudo apt install libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/trainer                 # the Col des Marmottes
./build/trainer courses/other.json
```

Keys: Up/Down change the fake trainer's power by 10 W, O toggles the
overview, the mouse wheel zooms, Space pauses, R restarts, F goes
fullscreen, F1 shows the frame rate.

Stills without a display (this is how the pictures in `docs/shots` are made):

```bash
xvfb-run -a -s "-screen 0 1920x1080x24" ./build/trainer --shot out.png --secs 200
#   --secs N      ride N seconds first      --zoom Z     closer (<1) or further (>1)
#   --view overview                          --size WxH   window size
```

## How it is put together

| File | What it does |
|---|---|
| `courses/*.json` | A course: segments of length and grade, road layout, set pieces |
| `src/course.*` | Loads a course; grade and height every metre, with changes eased over 40 m |
| `src/road.*` | Lays the road out as switchback legs joined by hairpins, one point per metre |
| `src/terrain.*` | The mountain round the road: cut and fill, peaks, river, colours, diorama sides |
| `src/scenery.*` | Road paint, trees, rocks, flowers, chalets, cows, marmots, km stones, barriers, the summit arch, clouds |
| `src/ride.*` | Speed from power (gravity, rolling resistance, drag); a fake trainer |
| `src/rider.*` | The rider and bike from Blender parts, legs solved from hip to pedal each frame |
| `src/renderer.*` | Shadow map, lit scene, then the tilt-shift lens and grade |
| `src/hud.*` | The numbers and the coloured course profile |
| `shaders/` | Flat-shaded lighting from screen-space derivatives, shadows, tilt-shift |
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
- Course select, results screen, more biomes and MTB courses.
- Any test on the Dell itself. Everything so far has run under Mesa's
  software renderer in a cloud container.
