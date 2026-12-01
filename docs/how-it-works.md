# How it works

The README covers using the game. This is how it is put together, for anyone changing it.

## Workouts become road

Each kind of ride is a stream of road segments, a length and a grade each
(`src/workout.*`), cut into stages (`src/stage.*`). Time-based parts become distances through the speed the profile's rider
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

Before the land is built, the stage plans what its road passes through
(`src/landform.*`): stretches of 220 to 600 m of balcony road, gorge,
ridge, woods or village with open road between, by the biome's odds, and
streams across the road's line. Each setting raises or lowers the land
beside its stretch (a gorge's lower wall stays under the diorama camera's
line of sight), a stream cuts a gully through the land and the road's bed,
and the scenery puts a bridge over it, lines a village's street with
houses and thickens or thins the trees. Hairpin stacks and the last of a
climb are left alone. The land's triangle count is unchanged.

## The trainer

`src/control.*` decides what to ask the trainer each frame: a grade
(hills, already scaled by the difficulty and any virtual gear), a power
(ERG) or a resistance level. Outside hills the difficulty isn't used, so it
leaves the ride screen. The fake trainer rides the targets either way; the
panel under the grade says what the trainer is being asked for.
`test/control_test.cpp` follows a session through the stand-in Hub.

The protocol and the trainer's state machine are in `src/ftms.*`; it talks
to BlueZ over D-Bus in `src/ble_bluez.cpp` (with GLib's GDBus, which BlueZ
itself needs, so it's on any machine with Bluetooth). `test/ftms_test.cpp`
runs the protocol against a stand-in central, and `test/bluez_test.cpp` runs
the BlueZ code against a stand-in BlueZ (`test/fake_bluez.cpp`) on a private
D-Bus. `$TRAINER_BLE_BUS` points the BlueZ code at another bus. Neither has
met a real Hub: until `--ble-test` has run on the Dell, treat it as untried.
The resistance level's encoding differs between trainers; the test shows
whether the Hub accepts it.

The Wahoo fallback's encodings are in `src/ftms.cpp` (namespace `wahoo`).
Wahoo doesn't publish its protocol, so they are the ones open trainer apps
use, and have not met a real KICKR.

Heart rate is in `src/heart_rate.*`, tested by `test/heart_rate_test.cpp`.
Through the Hub, the game reads it from the Hub's Indoor Bike Data heart
rate field or a Heart Rate Service on the Hub, whichever the Hub offers.
Zwift doesn't document which, so `--ble-test` prints it ("from the
trainer's bike data" or "heart rate service"). Seconds without a reading
are marked as having none in the FIT file.

`src/calibrate.*` is the spin-down calibration, step by step;
`test/calibrate_test.cpp` runs both ways (the trainer's own spin-down, and
the guided coast), including end to end against the stand-in Hub.

## Sound

The biomes' ambience, the summit crowd, gulls, menu clicks and a few cues
are free recordings in `assets/sounds` (22 050 Hz Ogg Vorbis, about 4 MB).
Each is CC0 or CC-BY 4.0, never non-commercial, no-derivatives or
share-alike, so they can be bundled and shipped; `assets/sounds/CREDITS.md`
says where each came from and gives the credit CC-BY asks for (those files
are under their own licences, not this repository's MIT licence).
`tools/sounds/build_sounds.py` rebuilds them from the sources: it layers
recordings into each biome's bed, loops it with a crossfade so the join
can't be heard, and levels every bed to -24 LUFS. To swap a sound, change
its row there and run it again.

Everything else is made by the game as it plays (`src/synth.*`): filtered
noise, oscillators and envelopes, the bike above all, whose sound follows
the speed, cadence and gears. The recordings load on a thread of their own
when the game starts (`src/sound.cpp`); until one is in, or if a file is
missing, its part is made in code instead. Over a recorded bed only the
callers that stand out (bells and horns) are still made in code; the birds
are in the recording. It runs on raylib's audio device at 22 050 Hz in 32-frame blocks and
costs about 0.2% of one core here (the `sound` test measures it). Without
a sound card, or with `--no-sound`, the game is simply silent;
screenshots never open it.

To hear it all without the game, `build/sound_test --wav DIR` writes a WAV of each biome, the bike, the crowd and every cue.

## Biomes and the GPU

Each biome now draws fewer triangles a frame than it did (on a rolling
stage 118k against 195k in the woods, 99k against 226k in the snow, 87k
against 254k on the coast, shadow and scene passes together), but none of
this has been tried on the HD 4000 yet: `--bench` with `--biome` on the
laptop will say.

## The source

| File | What it does |
|---|---|
| `src/main.cpp`, `src/args.*` | Startup checks (`--version`, the Bluetooth tools), the command line, and the frame loop |
| `src/game.h`, `src/game*.cpp` | The game itself: `game.cpp` starts up, starts and ends a ride, swaps stages and times climbs; `game_frame.cpp` runs a frame (trainer, riding keys, riding, sound, frame timing); `game_camera.cpp` places the camera and draws the world; `game_screens.cpp` draws the menus, loading, results and riding HUD over it |
| `src/stage_draw.*` | Drawing a stage for one renderer pass (tiles at their level of detail, horizon, water, clouds, rider, ghost), and the ghost chip |
| `src/workout.*` | Workouts as a stream of segments, cut into stages |
| `src/ftp.*` | FTP from the ramp test, or estimated from a ride's best 20 minutes |
| `src/course.*` | A stage's course: grade and height every metre, changes eased over 40 m, and a named route's plan for the stage (`Curation`) |
| `src/route.*` | The named routes: `courses/*.json` read into stages, each with its plan of stretches, bridges, landmarks, rows of props, mounds, place names and finish line ([routes.md](routes.md)) |
| `src/road.*` | The turtle that lays the road out: meanders, arcs and hairpin stacks |
| `src/biome.*` | The biome table (land, colours, props, light), Mixed biome order, climb names, trail grades and waymark colours |
| `src/shapes.h` | The shapes particular biomes add to the land (sand dunes, a volcano's cone, a fjord's far shore) |
| `src/landform.*` | What the road passes through on a stage: stretches of balcony, gorge, ridge, woods and village, streams and their bridges, and which side of the stage is open; chosen from the seed and the biome's odds |
| `src/terrain.*` | The land round the road: cut and fill (a trail leans with the hillside instead), hills, lakes, edge mountains, peaks, terraces, the sea, fields, colours, and the land beyond out to the horizon |
| `src/scenery.*` | Road paint or the dirt trail, forests, rocks, ground cover, hamlets, animals, gantries, each biome's own things, trail furniture; on a climb km stones, fans, camper vans, marmots and the arch |
| `src/stage.*` | Builds a stage on a worker thread, uploads it when it's needed |
| `src/ride.*`, `src/trainer.h` | Speed from power (gravity, rolling resistance, drag); the Trainer interface and a fake trainer |
| `src/ftms.*`, `src/ble*` | The real trainer: FTMS (or Wahoo's own protocol) over Bluetooth LE through BlueZ, and the `--ble-scan`/`--ble-test`/`--hr-test` checks |
| `src/heart_rate.*` | Heart rate: the Heart Rate Service protocol, a strap of the computer's own, and the rate the Hub passes on |
| `src/calibrate.*` | The spin-down calibration, step by step |
| `src/control.*` | What to ask the trainer each frame: a grade (hills), a power (ERG) or a resistance |
| `src/profile.*`, `src/strava.*`, `src/menu.*` | Profiles, the Strava connection, the menus |
| `src/ride_log.*`, `src/results.*` | The ride a second at a time, saved rides, the results screen |
| `src/bests.*`, `src/ghost.*` | Personal bests, and the ghost of a route's fastest ride |
| `src/suggest.*` | Today's ride, from the rides a profile has done |
| `src/training.*` | Training load, weeks against the weekly goal, the streak, fitness, fatigue and form |
| `src/rewards.*` | Under-14 stickers and rest days |
| `src/ride_keep.*` | The ride written to disk as it's ridden (`in-progress.ride`), and filed at the next start if it never ended |
| `src/fit.*` | The FIT file of a ride |
| `src/strava_login.*`, `src/strava_queue.*`, `src/upload_queue.h` | Strava's sign-in through a loopback redirect, and the upload queue with its retries |
| `src/rider.*` | The rider and bike from Blender parts, legs solved from hip to pedal each frame |
| `src/camera.*` | The chase and first-person cameras: where they sit on the road, their lens, depth range and level of detail |
| `src/renderer.*` | Shadow map, lit scene, a half-resolution blur, then FXAA, the tilt-shift composite and grade |
| `src/hud.*` | The numbers and the coloured course profile |
| `src/guidance.*` | Mid-workout guidance: 3 s power, zones, time left and what's next, ERG cadence hint, drink reminders |
| `src/synth.*`, `src/sound.*` | The sound: recordings and sound made in code, mixed and played through raylib's audio device |
| `src/paths.*`, `src/updater.*`, `packaging/` | Where the data is, the self-update from GitHub releases, packing and installing a release |
| `shaders/` | Flat shading from screen-space derivatives, shadows, swaying trees, rippling lakes, blur, composite |
| `src/meshes.*`, `src/view.*` | Models as GPU meshes, scenery tiles, their far stand-ins and view culling |
| `tools/stage_stats.cpp` | What each kind of stage puts on the GPU, before and after level of detail |
| `src/sheet.*` | `--view models`: a sheet of any models, lit as in the game, for checking them |
| `blender/assets.py`, `blender/biomes.py`, `blender/lands.py`, `blender/woods.py`, `blender/kit.py` | Build every model and export `assets/models/*.glb` |

The look is a tilt-shift diorama: low-poly, flat-shaded, a long lens
looking down at the mountain, with the blur band on the rider. Each stage
is a block of detailed land round the road, set in coarser land that runs
on to a hazy horizon, which you see in the overview and at the start.

## Models

![The alpine models, on the game's own model sheet](shots/models.png)
![The biomes' models and both bikes](shots/models_biomes.png)

Every model is made by `blender/assets.py` (the alpine set, the road bike
and its rider), `blender/biomes.py` (the next six biomes, trail furniture,
the mountain bike), `blender/lands.py` (the biomes since: desert dunes, volcanic island, rainforest, savanna, fjords, Provence, cherry blossom valley, neon city) or
`blender/woods.py` (the ferns, grass and stumps along a trail), so they can
be changed and rebuilt rather than edited by hand. They run in Blender, or
in plain Python with the `bpy` wheel:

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
