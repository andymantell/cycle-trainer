# Cycle trainer

A riding game for an indoor smart trainer. Every workout becomes a road:
an interval is a ramp to climb, a recovery is a descent, and a long ride
is a run of hills through the Alps, autumn woods, a red rock canyon, snow,
the coast, Tuscany or a highland moor. The road's grade sets the
trainer's resistance (or the trainer holds your target power in ERG), and
your power moves a little rider along a low-poly, tilt-shift diorama of
the stage.

It is written in C++ with [raylib](https://www.raylib.com/), to run full
screen on an old laptop (a Dell with Intel HD 4000 graphics) that boots
straight into it, with a Zwift Hub or a Wahoo KICKR over Bluetooth. Every
model and sound is made by code in this repository, so there is nothing
to license or download.

![Four stages from above: a climb, rolling hills, intervals, random](docs/shots/stages.png)
![Riding in the woods, the canyon, the snow, by the sea, in Tuscany and on the moor](docs/shots/riding_biomes.png)

## Contents

- [Features](#features)
- [Installing on the laptop](#installing-on-the-laptop)
  ([setting it up from scratch](docs/laptop-setup.md))
- [Your first ride](#your-first-ride)
- [Controls](#controls)
- [Rides and workouts](#rides-and-workouts)
- [Training: FTP, load and suggestions](#training-ftp-load-and-suggestions)
- [Young riders](#young-riders)
- [Trainers and heart rate](#trainers-and-heart-rate)
- [Strava](#strava)
- [Where things are kept](#where-things-are-kept)
- [Troubleshooting](#troubleshooting)
- [Building from source](#building-from-source)
- [Making a release](#making-a-release)
- [What hasn't been tried on real hardware yet](#what-hasnt-been-tried-on-real-hardware-yet)

## Features

- **Workouts as road.** Thirteen kinds of ride: a big climb, rolling hills,
  intervals, random hills, sweet spot, pyramid, over-unders, 30/30s, tempo, sprints, endurance,
  recovery and an FTP ramp test. The road goes on stage after stage for as long as you keep
  pedalling.
- **Named routes.** Ten hand-made rides in a group of their own, each a
  journey of two or three stages with its own villages, bridges, landmarks
  and a finish line: see [Named routes](#named-routes).
- **Three ways to use the trainer.** Hills (the trainer makes the road's
  grade, scaled by a difficulty from 0 to 150%), ERG (it holds the target
  power) or a fixed resistance, like a turbo's lever. Optional **virtual
  gears** on hills rides: twelve gears on Up and Down.
- **Fifteen biomes and two bikes.** Alpine, autumn woods, red rock canyon,
  winter, coast, Tuscan hills, highland moor, desert dunes, a volcanic
  island, rainforest, savanna, fjords, Provence in lavender, a cherry
  blossom valley and a neon city at night, or Mixed for a new one each
  stage. Every biome can be ridden on either bike. A mountain bike rides
  narrow singletrack winding through the woods, with switchbacks, berms,
  waymarkers and boardwalks.
- **Three cameras.** The tilt-shift diorama, a chase camera behind the
  rider, and first person.
- **Sound.** Each biome's ambience and the summit crowd from free field
  recordings (CC0 and CC-BY, credited in `assets/sounds/CREDITS.md`); the
  bike (air, tyres, chain, freewheel, gear shifts), countdown beeps into
  efforts and the fanfare made in code.
- **Guidance while you ride.** The power to hold and whether you're on it,
  3-second power with its zone, time left in this part and what's next, a
  cadence hint in ERG, and drink reminders.
- **FTP.** An FTP ramp test, and an estimate from any ride of 20 minutes
  or more.
- **Training load and weeks.** A load for each ride, a weekly ride goal
  with a streak, 12 weeks of history, and fitness, fatigue and form for
  adults.
- **Today's ride.** A suggestion from what you've ridden lately: a hard
  day, an easy day or a rest day.
- **Too easy or too hard?** Answer after a ride and the next one of that
  kind adjusts.
- **Personal bests and a ghost.** Best power over 5 s, 1, 5 and 20 minutes,
  longest ride, most climbing, and fastest time up every climb. Ride the
  same route again and race a ghost of your fastest ride.
- **Profiles for the family.** Each rider has their own settings, FTP, kit
  colour, camera, rides and Strava connection. Riders under 14 get
  free-form rides only, kid-friendly wording, stickers for turning up and
  rest-day suggestions.
- **FIT files and Strava.** Every ride is saved as a FIT file (power,
  cadence, speed, heart rate, altitude), and can go to Strava
  automatically.
- **Trainers and sensors.** The Zwift Hub and any trainer with Bluetooth
  FTMS, older Wahoo KICKRs over Wahoo's own protocol, heart rate through
  the Hub or from a strap, and a spin-down calibration.
- **Updates itself** from this repository's GitHub releases, and rolls back
  a new version that fails to start. After an update, **What's new** says
  what changed, in plain words; **W** on the profiles screen shows the
  notes for every version.

## Installing on the laptop

**Setting the laptop up from scratch** (a minimal Debian 13 with no
desktop that boots straight into the game, updates itself and lets
nothing in) is in [docs/laptop-setup.md](docs/laptop-setup.md); its
script, `packaging/kiosk-setup.sh`, does all of the steps below too. To
install on a computer you already use:

The packaged game is built on Ubuntu 22.04, so it needs 64-bit (x86_64)
Linux with glibc 2.35 or later: **Debian 12, Ubuntu 22.04 or newer**. It
also needs OpenGL 3.3, Bluetooth with BlueZ, and an internet connection
for updates and Strava.

```bash
sudo apt install curl libcurl4 libgl1 libx11-6 libxrandr2 libxinerama1 libxcursor1 libxi6 libglib2.0-0 bluez
curl -fsSL https://raw.githubusercontent.com/andymantell/cycle-trainer/main/packaging/install.sh | sh
~/cycle-trainer/run.sh
```

`install.sh` downloads the latest release from GitHub, checks it against
its `.sha256`, and unpacks it into `~/cycle-trainer` (or
`$CYCLE_TRAINER_HOME`). Running it again is safe. If the game needs a
library the computer doesn't have, it says which.

**Start the game with `~/cycle-trainer/run.sh` from then on.** That is the
command a kiosk set-up should launch at login. It opens full screen; add
`--windowed` for a window. Anything after `run.sh` is passed to the game.

**Updates.** At start-up, and every six hours while the menus are up (ten
minutes after a check that failed), the game asks GitHub for the latest
release. A newer one downloads in the background, is checked against its
`.sha256`, and is unpacked into `~/cycle-trainer/versions/`. The menus say
so in the top left, and the new version starts the next time the game
does, or straight away with **F5**. If a new version fails within 30
seconds of its first start, `run.sh` goes back to the previous one and
doesn't fetch that version again. `--no-update` skips the check.
The first time a new version starts, its notes (the GitHub release's own
text, carried with the build) open by themselves; **W** on the profiles
screen shows them again, and those of every version before.

## Your first ride

1. **Wake the trainer** (pedal a few turns) and make sure nothing else,
   such as Zwift on a phone, is connected to it. The game finds it in the
   background and says so when it's connected. Until then a fake trainer
   rides for you, which is handy for trying the game without a bike.
2. **Make a profile.** On the profiles screen press **N**, then fill in
   name, age, rider and bike weight, FTP, kit colour, virtual gears,
   camera and weekly goal. Up and Down move between fields, Left and Right
   change a choice, Enter saves. If you don't know your FTP, leave the
   default and ride the FTP ramp test, or just ride: any ride of 20 minutes
   or more raises it if it was set too low.
3. **Pick a ride.** Press **Enter** on your profile. Left and Right choose
   a card (Big climb, Rolling hills, Intervals...), Up and Down move
   through its settings, and Left and Right change them. **T** picks
   today's suggested ride. **Enter** starts.
4. **Ride.** Press **Esc** when you're done, then **Enter** to end the
   ride (Esc again rides on). A ride under 50 m just goes back to the
   menus.
5. **Results.** The results screen shows your time, distance, climbing,
   power, heart rate and any personal bests, then asks how it felt.

![Who's riding, a profile, choosing a ride, and the results](docs/shots/menus.png)

## Controls

The game is played with a keyboard. A mouse can click menu items, and its
wheel zooms the camera.

**Riding**

| Key | What it does |
|---|---|
| + / - | Hills: difficulty up or down 10%, kept for that ride next time. ERG: every target power 5% harder or easier, for this ride. Fixed resistance: resistance 5% up or down, kept |
| Up / Down | Shift a virtual gear, when virtual gears are on (hills rides). On the fake trainer, also 10 W more or less |
| C | Next camera: diorama, chase, first person (kept for the profile) |
| O | Overview of the whole stage |
| Mouse wheel | Zoom in or out (moves the chase camera nearer or further) |
| Space | Pause |
| M | Sound on or off |
| G | Graphics settings over the ride: quality and hills, as on the profiles screen. The ride carries on behind it and the trainer is asked just the same (ERG too); Esc or G goes back. The picture changes at once, the trees and hills from the stage after next |
| F1 | Frame-time panel: frames a second, how long a frame takes on the CPU and on the GPU against one screen refresh (16.7 ms at 60 Hz), the headroom left, and triangles drawn. Off by default |
| Esc | Ask to end the ride: Enter or Y ends it, Esc or N rides on |

**Anywhere**

These come with raylib, the library the game is built on, and work on every
screen.

| Key | What it does |
|---|---|
| F12 | Save a screenshot, `screenshot000.png`, `screenshot001.png` and so on |
| Left Ctrl + F12 | Start recording an animated GIF (10 frames a second); press again to stop and save it as `screenrecNNN.gif` |

Both land in the folder the game was started from. On the kiosk laptop
that's the rider's home folder (`/home/rider`, next to `cycle-trainer/`).
The numbering starts again from 000 each time the game starts and
overwrites what's there, so copy pictures off before restarting the game. A
GIF recording is held in memory until it is stopped, and it copies the
screen back from the graphics chip ten times a second, which may cost some
frames on the Dell.

**Menus**

| Screen | Keys |
|---|---|
| Profiles | Enter ride, R rides and history, E edit, N new profile, S sound, G graphics, C calibrate the trainer, W what's new, Delete twice to remove a profile, Esc quit, F5 restart into a downloaded update |
| Editing a profile | Up/Down (or Tab) field, Left/Right change a choice, Enter save, Esc cancel. On FTP, E uses the FTP your rides suggest. On Strava, Enter connects; once connected, Space turns uploads on or off and D disconnects |
| Choosing a ride | Left/Right card (or setting), Up/Down settings, T today's ride, Enter start, Esc back |
| Rides and history | Tab or Right next tab (Weeks, Rides, Bests, Stickers), Left previous, Up/Down scroll, Esc or R back |
| Results | Left/Right choose how it felt, Enter answer, Esc skip |
| Strava | Enter open the sign-in, P sign in with your phone instead, Esc back |
| Sound | Up/Down choose, Left/Right change, Esc done |
| Graphics | Up/Down row, Left/Right render quality or hills (flat / smooth), Enter on Benchmark runs it, Esc done. Also G while riding (no Benchmark there) |

## Rides and workouts

Each kind of ride is turned into a stream of road segments, a length and
a grade each. Time-based parts (an interval, a recovery) become the
distance the profile's rider would cover in that time at that power, from
the cycling power equation and their weight. When the plan runs out, the
road carries on as a free ride.

| Ride | The road |
|---|---|
| Big climb | A valley approach, then one long climb (about 65% of the chosen length) in ramps of 5 to 10.5% (by default) with a brief easing now and then, a summit with fans and an arch, a long descent |
| Rolling hills | Up 2 to 6.5% (by default), over, down, along; repeated |
| Intervals | A warm-up, then each effort as a ramp from 1% below the effort grade to 1.5% above it, sized to take the effort's minutes at the effort power (105% of FTP by default), each recovery as a descent then flat road, then a cool-down; red gantries mark the starts, blue the ends |
| Random | Hilly stretches across a chosen range of grades, each about 4 minutes (by default), then a 2-minute easy stretch: intervals in all but name |
| Sweet spot | Steady blocks (3 x 10 min by default) at 90% of FTP on a 4% climb, 5 min easy between |
| Pyramid | Sweet spot blocks of 5, 4, 3, 2 and 1 min with 4, 3, 2 and 1 min easy between |
| Over-unders | Sets (3 x 12 min) alternating 2 min at 95% and 2 min at 105% of FTP |
| 30/30s | Sets (3 x 10) of 30 s at 120% of FTP up a 7% kicker and 30 s easy down the far side, 5 min between sets |
| Tempo | One long block (30 min) at 82% of FTP on a 2.5% false flat |
| Sprints | 8 flat-out sprints of about 10 s between gantries, 3 min easy between |
| Endurance | One steady ride (60 min) at 65% of FTP on gentle road, with a 5 min warm-up and cool-down |
| Recovery | A short, very easy spin (30 min) at 50% of FTP on flat road |
| FTP ramp test | A 5 min warm-up, then one-minute steps from 100 W, 20 W more each minute, until you can't hold it |

The sessions from Sweet spot to the ramp test are for adults (see
[Young riders](#young-riders)). They follow the usual coaching recipes:
power levels as
[TrainingPeaks](https://www.trainingpeaks.com/learn/articles/power-training-levels/)
gives them, interval types from
[TrainerRoad](https://www.trainerroad.com/blog/interval-training-for-cyclists-interval-types-how-to-use-them/)
and [TrainRight](https://trainright.com/key-cycling-workouts/), and the
pyramid from
[BikeRadar](https://www.bikeradar.com/advice/fitness-and-training/sweet-spot-training-for-cyclists).

**Settings.** Every number that shapes a ride is a setting on its card:
length, grades, the number and length of efforts and recoveries, effort
power, warm-up and cool-down. Most cards also have:

- **Difficulty** (hills only): how much of each uphill you feel, from 0%
  (flat) to 150%; downhills stay as they are. Like a smart trainer's
  "trainer difficulty", the road on screen doesn't change, only how hard
  it is to ride.
- **Intensity** (sessions with target powers): each effort's target as a
  share of the recipe, 70 to 130%. Warm-ups, recoveries and cool-downs
  stay as they are.
- **Trainer**: hills, ERG or fixed resistance (see below).
- **Bike** (road or mountain bike) and **Scenery** (a biome, or Mixed).
- **Obstacles** (mountain bike, rides without target powers): None,
  Gentle or Full. See the mountain bike below.
- **Route**: a new one, or the same as last time, to race your ghost.

All of it is kept per profile, so each rider finds their rides as they
left them.

### Named routes

The ride screen has two groups, **Workouts and free rides** and **Named
routes**: Tab, or a click on the chips above the cards, goes between
them. A named route is always the same road. Each is two to four stages
laid out by hand, with villages, bridges, woods, gorges and landmarks
where the route says, place names that come up as you reach them, a start
banner and a finish line with a crowd. Your best time to the finish is
kept and shown when you beat it, and your ghost from the last time rides
with you. After the finish the road goes on as a free ride for as long as
you like.

| Route | Bike | | What's on it |
|---|---|---|---|
| Col des Marmottes | Road | 7.2 km, +330 m | From the church at Les Granges through the larch wood and past a chapel, then 4 km of lacets to the refuge on the col |
| Corniche des Sirenes | Road | 8.8 km, +170 m | A harbour village with market stalls, a cliff road, a causeway, and a climb to the lighthouse |
| Strada dei Cipressi | Road | 9.8 km, +250 m | Out through a town gate, a cypress avenue, an abbey, olive groves, then hairpins up to a walled hill town |
| Ravnefjord | Road | 8.4 km, +290 m | A stave church, boathouses, a road cut into the fjord wall, a waterfall bridge, and hairpins to a viewpoint |
| Caldeira do Dragao | Road | 9.0 km, +450 m | From a black-sand village past stone heads and through the forest to steam vents on the crater rim |
| Lavender Lane | Road | 4.1 km, +40 m | Gentle: windmills, a market village, beehives and a cypress avenue to the chateau gates |
| Kitsune Trail | MTB | 4.1 km, +90 m | Gentle: torii gates, a bamboo grove, a fox shrine, lanterns and a pagoda |
| Coyote Staircase | MTB | 5.9 km, +210 m | A slot canyon, under a rock arch, and two flights of switchbacks to the mesa top |
| The Drovers' Road | MTB | 7.0 km, +140 m | A stone circle, a tarn, a castle ruin on the crag, and down to the inn |
| Jaguar Falls | MTB | 5.9 km, +190 m | A stilt village, plank bridges, giant trees, and switchbacks beside the falls to a lost temple |

Routes are the files in `courses/`: [docs/routes.md](docs/routes.md) says
how one is written and checked.

### Hills, ERG or a fixed resistance

- **Hills** (the default): the trainer makes the road's grade, scaled by
  the difficulty.
- **ERG** (rides with target powers): the trainer holds each part's target
  power, whatever your gear or cadence. Sprints are flat out, which ERG
  can't hold, so they ride as hills, as do the free ride after the plan
  and any pause. A trainer that says it can't hold a power rides hills
  instead.
- **Fixed resistance** (any ride): one brake level, 0 to 100% of the
  trainer's range; the road doesn't change it.

Riders under 14 always ride hills.

**Virtual gears** (a profile setting, hills rides only): Up and Down shift
through 12 gears, each about 10% harder or easier, like a road cassette.
Every ride starts in gear 6, which feels like the bike's own gear. The
gear changes how hard the pedals feel, not how fast a given power rides.

### Guidance while riding

The HUD shows the power to hold ("Ride 220 W", or "Flat out!") and
whether you're on it, and:

- **Power** as a 3-second average, with a chip in its power zone's colour
  (Z1 Recovery to Z7 Sprint). Riders under 14 see words instead: Easy,
  Steady, Working, Hard, Very hard, Flat out.
- **Time left** in this part of the workout, and **what's next**: its name,
  power and roughly how long it lasts.
- In **ERG**, a reminder to spin a little faster if your cadence sits under
  75 rpm for a few seconds.
- A reminder to **drink** every 15 minutes, held back until an effort ends.
- **Heart rate** under the ride time, when there is one.
- Countdown beeps (3, 2, 1, go) into and out of each effort.

### Cameras

**C** goes round three cameras: the tilt-shift diorama, chase (the
default: a few bike lengths behind the rider; the mouse wheel moves it
nearer or further) and first person. Each profile keeps the camera it last
used, and it can be set on the profile's edit screen.

![Intervals in ERG on the chase camera, a Tuscan climb on the diorama, rolling hills by the coast in first person, and a mountain bike in the autumn woods](docs/shots/riding.png)
![A climb stage, and its summit](docs/shots/climb.png)

### Biomes and bikes

| Biome | The land | On it |
|---|---|---|
| Alpine | Valleys between high peaks, lakes, snow on the tops | Pines, chalets, cows; marmots on a climb |
| Autumn woods | Lower, softer hills, leaf litter | Orange, red and gold trees, birches, toadstools, fallen logs, timber cottages, deer |
| Red rock canyon | Sandstone ledges and banded cliffs, no lakes | Saguaros, sagebrush, hoodoos, adobe houses, windpumps |
| Winter | Snow everywhere but the cliffs; frozen lakes | Snow-laden pines, log cabins, snowmen, sledges, deer |
| Coast | An island sloping to beaches and the sea | Palms, beach huts, parasols, sailing boats, a lighthouse, sheep |
| Tuscan hills | Gentle hills, a patchwork of wheat, plough, sunflowers and lavender | Cypress avenues, olive groves, vineyards, hay bales, stone farmhouses |
| Highland moor | Rough upland, heather, peat and tarns | Dry-stone walls, a stone circle, windswept hawthorns, crofts, sheep |
| Desert dunes | A sea of sand in long crests, hot hazy air, green only round the water of an oasis | Date palms at the oases and round wells by the road, Bedouin tents, camel caravans, mud-brick kasbahs, wind-cut sandstone |
| Volcanic island | An island under a volcano: bare black lava and glowing channels above, thick green below, black sand at the sea; another cone across the water | Palms and tree ferns, steam vents by the road and a plume over the crater, carved stone heads, thatched houses on posts, outrigger canoes, lava rock |
| Rainforest | Thick wet forest under a closed canopy, hazy with mist; waterfalls come down the steep ground by the road into pools | Tall jungle trees hung with lianas, giant kapoks on buttress roots, ferns, mossy boulders, longhouses on posts, scarlet macaws; parrots and monkeys calling |
| Savanna | A wide plain of gold grass and red earth under a big sky, low rises, waterholes | Flat-topped acacias, baobabs, termite mounds, granite kopjes, round thatched huts; herds of zebra and gazelle, giraffes and elephants grazing back from the road; doves, and a lion far off |
| Fjords | Steep green land and dark rock round deep, dark water; across it the far shore stands straight up into snow-topped mountains; waterfalls by the road | Red, ochre and white wooden houses, turf-roofed boathouses at the water's edge, racks of drying fish, boats on the fjord, lupins along the verge, pines and sheep; gulls and a boat's horn |
| Provence lavender | A patchwork of fields, half of them lavender in rows, the rest vines, wheat and sunflowers; pale limestone hills, ochre trails, a hard blue sky | Rows of lavender and vines by the road, umbrella pines and olives, poppies in the verge, stone farmhouses with blue shutters and a dovecote, beehives, shepherds' stone huts, a windmill on a rise; cicadas, doves and a church bell |
| Cherry blossom valley | A green valley in spring, fallen blossom pink on the grass, wooded hills, snow still on the peaks | Cherry trees in flower along the road and through the valley, dark cedars above, bamboo groves, azaleas, stone lanterns, vermilion gates over the way (a run of them on a trail), farmhouses under thatch and tile, a temple and a five-storey pagoda, deer; a bush warbler, a river and a temple bell |
| Neon city at night | A city after dark under a purple sky: level streets, a harbour's dark water, a park here and there. Signs, lit windows, lamps and the paint on the road shine by themselves | Street lamps all along the way, shops lit behind their glass under neon signs, blocks of flats and towers stepping up away from the road to a skyline (never tall enough to hide the rider), screens over the street, vending machines; the city's hum, car horns, a siren far off |

![Desert dunes: the road, the trail, a kasbah village and the models](docs/shots/dunes.jpg)
![Volcanic island: a climb under lava cliffs, the trail, the island from above and the models](docs/shots/volcano.jpg)
![Rainforest: the road under the canopy, a waterfall by the trail, the forest from above and the models](docs/shots/rainforest.jpg)
![Savanna: giraffes by the road, the trail through acacias, a village of round huts and the animals](docs/shots/savanna.jpg)
![Fjords: a village of wooden houses, the trail under a waterfall, the fjord from above and the models](docs/shots/fjord.jpg)
![Provence: lavender by the road, the trail through the rows, the patchwork from above and the models](docs/shots/provence.jpg)
![Cherry blossom valley: an avenue of cherries, gates over the trail, a temple and the models](docs/shots/sakura.jpg)
![Neon city at night: a street of shops, the trail through the city, the skyline from above and the models](docs/shots/neon.jpg)

*Mixed* puts each stage somewhere new: every biome once before any comes
round again. A climb outside the Alps gets a name to match (Lizard Butte,
Passo del Grano, Black Fell...).

The **mountain bike** rides singletrack instead of the road: a line of
dirt worn a foot wide that weaves through the trees, with ferns, grass
and stumps crowding its edges and the woods closing in around it,
tight switchbacks and berms on the climbs, plank bridges, a trailhead
board at each stage, waymarkers in trail-centre colours (green, blue, red,
black by the steepest 50 m ahead) and boardwalk over wet ground. Climbs
come in short steeper and easier pitches with the same total climbing.
From the diorama camera the trees between you and the rider are cut away,
so the rider is never lost in the woods.

![Singletrack through the woods: chase, first person and the diorama](docs/shots/singletrack.jpg) Dirt
and an upright position cost more watts, so the same effort covers less
ground, and timed efforts are sized for it.

Every few hundred metres the trail has something to **ride up and over**:
a web of roots, a pile of logs, a slab of rock, a timber ramp or a pair of
dirt rollers, with a yellow warning post a few seconds before each. The
trail rides 3 to 5.5% steeper for the few seconds it takes to get to it
and across (so in hills mode the trainer pushes back, scaled by the
difficulty like any hill), then a little easier as you roll off. Push
through it or lose speed. They turn up only where the ride has no target
power to hold (climbs, rolling hills, random rides), never in a session's
efforts or recoveries. The ride screen's Obstacles row sets them to Full,
Gentle (the same things, half the push) or None; riders under 14 get
Gentle at most.

![A log pile, a rock roll, a timber ramp, roots, rollers and a warning post](docs/shots/obstacles.png)

![The same climb in each biome, and a mountain bike trail](docs/shots/biomes.png)

Within a biome no two stages are the same sort of place, and nor are two
kilometres of one. Along the way the road takes to a **balcony** cut
across a hillside, runs through a **gorge**, along a **ridge** with the
land falling away on both sides, into **woods** that close in on the
verge, and down the street of a **village**; here and there it crosses a
**stream** on a stone bridge (a timber one on the trail). Each biome has
its own mix: slot canyons and dry washes in the red rock, corniches and
causeways by the sea, ridge roads in Tuscany. Some stages sit in a closed
valley, others have mountains on one side and open country to the horizon
on the other.

![A bridge over a stream, a canyon gorge, a balcony road, a Tuscan village, a trail bridge in the woods, a winter hillside](docs/shots/terrain.png)

### Sound

Every sound is made by the game as it plays: each biome's ambience (wind,
streams, cowbells, birds, waves, cicadas, church bells...), the bike (air
rush, tyre hiss or dirt crunch, chain, freewheel, gear shifts), and game
cues (menu blips, countdowns, a summit fanfare, the roadside crowd on a
climb's last 450 m). **S** on the profiles screen sets the volume and the
ambient, bike and game levels; **M** mutes it mid-ride. Without a sound
card, or with `--no-sound`, the game is silent.

### Graphics

**G** on the profiles screen, or while riding, sets the render quality for the computer
(whoever rides), kept in `graphics.json`. Medium is how the game has always
looked, tuned for an older laptop's Intel HD 4000; the picture behind the
menu changes as you choose.

| | Low | Medium | High |
|---|---|---|---|
| Shadow map | 1024 | 2048 | 4096 |
| 3D resolution | 75% of the screen, scaled up | full | full |
| Full detail out to | 0.7 times as far | 800 m (less on the road cameras) | 1.4 times as far, kept loaded 1.4 times further round the rider |
| Scenery from the road | 1.8 km, haze by 2.4 km | 2.5 km, haze by 3.2 km | to the haze at 3.2 km |
| Scenery casts shadows to | 800 m | 1.6 km | 2.6 km |
| Trees | 65%, and fewer flowers and bushes | all | 120% |
| Antialiasing | FXAA | 2x multisampling and FXAA | 4x multisampling and FXAA |

The number of trees changes from the next stage built (the next ride).
`--quality low|medium|high` overrides it for one run; `--low` is
`--quality low`. Multisampling steadies edges that shimmer as the camera
moves; `--msaa 0|2|4|8` overrides the quality's for one run, to compare
with `--bench`, which prints the samples the card actually gave (a card
may round 2x up to 4x).

**Hills** picks how the land is shaded: Flat (the default) keeps the
low-poly facets; Smooth gives soft, rolling hills, with light and colour
blending across the ground, while trees, houses and rocks stay low-poly.
It is the same number of triangles, so it costs no frame rate, only a
little more memory (about 8 MB a stage) and build time. It changes from the
next stage built; `--shading flat|smooth` overrides it for one run.

**Benchmark** rides a tour of the heaviest places the game draws, about
three minutes unattended, and times every frame: the summit crowd on an
alpine col, the rainforest canopy, the neon city at night, a canyon gorge,
a Provence hill village, mountain bike singletrack through the autumn woods
with things to ride over, a timber trail bridge, a fjord corniche from the
rider's eyes, a cherry blossom village, and a volcanic island zoomed right
out. Each place is a stage of its own with a fixed seed, so runs compare;
the next one is built while the last is ridden, as on a real ride. It runs
with vsync off, so a faster setting shows as more frames. The results show
each place's frame rate, average, 95th percentile and worst frame (the
slowest place picked out), and the whole tour's, with the GPU's time a
frame; each run is added to `benchmark.txt` beside the profiles. Esc stops
it part way. `--bench tour` runs the same tour from the command line and
prints the results.

## Training: FTP, load and suggestions

**FTP.** Every target power is a share of the profile's FTP. Two things set
it, and the results screen says when it changes:

- **The FTP ramp test** (adults only, since it's a ride to failure). After
  the warm-up the target goes up 20 W a minute from 100 W; ERG is the
  default, so the trainer holds each step. Ride until you can't hold it,
  then Esc and Enter. FTP is 75% of your best minute's power, the usual
  ramp-test recipe, and it replaces the profile's FTP, up or down.
  Stopping in the first three steps gives no result.
- **Any ride of 20 minutes or more**, for every rider: 95% of the best 20
  minutes' average power. This only ever raises the FTP.

The profile's FTP field shows the best estimate from the last six weeks'
rides; **E** there uses it, which is how to bring an FTP set too high back
down without a ramp test. Rides with any time on the fake trainer don't
change FTP.

**Too easy or too hard.** The results screen asks how the ride felt. On
sessions with target powers, *too easy* raises every effort's target 5%
for next time (the Intensity setting) and *too hard* lowers it 5%. On
other rides ridden as hills, it makes the hills 10% harder or easier (the
Difficulty setting).

**Training load and weeks.** Each ride gets a training load: hours x IF² x
100, where IF is its normalised power over FTP, so an hour at FTP is 100.
**R** on the profiles screen opens the Weeks tab: rides this week against
the profile's weekly goal (3 by default) with a dot per day, the streak of
weeks in a row that met it, and time ridden each week for 12 weeks. Adults
also see fitness (42-day load), fatigue (7-day load) and form (the
difference). The Rides tab lists every ride.

**Today's ride.** The top of the ride screen suggests what to ride today,
and **T** (or a click) picks it:

- an easy day (Recovery) after a hard ride yesterday, or when form has
  dropped below -30;
- an Endurance ride for a first ride or after a week off;
- a rest day after three days riding in a row, or a ride already today;
- otherwise a hard day: whichever of Sweet spot, Over-unders, Intervals,
  30/30s, Big climb and Pyramid was ridden longest ago.

It only suggests; any ride still starts. A ride counts as hard at 85% of
FTP or more (normalised power), a training load of 75 or more, or when it
felt too hard.

![Weeks, personal bests, a young rider's stickers, and their week of rides and rest days](docs/shots/history.png)

**Personal bests and the ghost.** Each profile keeps its best power over
5 s, 1, 5 and 20 minutes, its longest ride, most climbing in a ride, and
fastest time up every climb it has topped. The results screen says which a
ride beat, and the Bests tab shows them all. Ride a route again ("Route:
Same as last" on the ride screen, or the Col des Marmottes) and a pale
ghost of your fastest ride of it rides beside you, with how far ahead or
behind you are under the ride clock. Only rides a real trainer powered
count for bests and ghosts.

## Young riders

A profile with an age under 14 is a young rider (a blank age counts as an
adult). Following British Cycling's advice of no set training sessions
until about that age:

- The ride screen offers only the free-form rides (Rolling hills, Random
  and the named routes, starting on a gentle one) with fewer settings, up to 90 minutes, always
  ridden as hills.
- The HUD uses words instead of power zones, and the history shows the
  weekly goal, streak, time and distance but no load numbers.
- FTP comes only from the estimate from rides, never a ramp test.
- **Stickers** for turning up, never for power or speed: rides,
  kilometres, metres climbed (the Eiffel Tower up to Everest), hours,
  weeks meeting the goal, and weeks with at least two rest days. They're
  the Stickers tab in the history, and the results screen shows new ones.
- **Rest days.** The ride screen shows the week so far, each day a ride or
  a rest, and suggests a rest day after three days riding in a row or when
  riding would leave fewer than two days off in seven. It only suggests.
- Today's ride for them is 30 minutes of Rolling hills at 60% difficulty
  on an easy day, or Random or the Col des Marmottes on a hard one.


## Trainers and heart rate

**Zwift Hub and other FTMS trainers.** The game rides with a trainer that
offers Bluetooth's Fitness Machine Service (FTMS), as the Zwift Hub and
Wahoo KICKRs on 2021 or later firmware do. It looks in the background from
start-up, and remembers the trainer it rode last: with more than one in
range it waits up to 15 seconds for that one before taking another. Once connected, power and cadence come from the trainer, and the
game sends the grade (or ERG target, or resistance) about once a second.
If the trainer drops out mid-ride, the rider coasts until it's back, and
the game keeps looking. When the game quits it lets go of the trainer, so
Zwift on a phone can have it. `--fake` doesn't look for a trainer at all.

**Older Wahoo KICKRs** without FTMS speak Wahoo's own protocol, an
extension of the Cycling Power service, and the game falls back to it.
Power meters offer Cycling Power too, so the game checks each such device
once and passes over the ones that aren't trainers.

**Heart rate** shows on the HUD, goes into the FIT file (so Strava gets
it), and its average and maximum go on the results screen and in the ride
history (the Rides tab's Heart column). It comes from either of two
places, a strap of the computer's own first:

- **A strap paired to the Zwift Hub.** Pair it in the Zwift Companion app
  (Equipment, your Hub, Pair device), and the Hub passes the rate on.
- **A Bluetooth heart rate strap of the computer's own.** The game connects
  to the first one it sees, looking for 15 seconds every minute until it
  has one. A strap already connected to the Hub usually won't take a
  second connection, so use one route or the other.

A reading of 0, or a strap that says it isn't touching skin, counts as
none, and after 5 seconds without a reading the HUD hides the rate.

**Heart rate zones.** The HUD colours the heart by zone and names it, with
a few words on what it's for. There are five, as a share of the rider's
maximum heart rate:

| Zone | Share of max | Name | Words | Under 14 |
| --- | --- | --- | --- | --- |
| 1 | below 60% | Recovery | gentle spin | Gentle: warming up |
| 2 | 60-70% | Easy | fat burn | Easy: can chat easily |
| 3 | 70-80% | Aerobic | builds fitness | Steady: breathing harder |
| 4 | 80-90% | Threshold | hard and steady | Hard: only a few words |
| 5 | 90% and up | Maximum | short bursts only | Flat out: short bursts only |

"Fat burn" is the usual name: the share of energy that comes from fat is
highest there, though harder riding burns more in all. The maximum is the
one typed on the profile (Max heart rate; leave it blank for automatic).
Automatic is 208 - 0.7 x age (Tanaka; about 200 at 12, 184 with no age),
raised whenever a ride holds a higher rate for 5 seconds; the results
screen says so when it does. The results screen also shows the time spent
in each zone.

**Calibration (spin-down).** Press **C** on the profiles screen, ideally
after ten minutes' riding. The game asks the trainer to run its own
spin-down if it offers one. If not, it walks you through the coast
itself: ride steadily for a minute, get above 32 km/h and hold it for 3
seconds, then stop pedalling and coast to a stop. A Zwift Hub on firmware
4.0.1 or later calibrates itself on a coast like that
([Zwift Insider](https://zwiftinsider.com/hub-firmware-4/)), though the
game can't see whether it did. What the trainer says goes to
`~/.config/cycle-trainer/calibrate.txt`.

A ride with any time on the fake trainer is kept on the computer but not
sent to Strava, and doesn't count for FTP, bests or ghosts.

## Strava

Each profile can connect to its own Strava account and upload every ride
as a virtual ride.

1. **Make a Strava API app** once for the computer, at
   [strava.com/settings/api](https://www.strava.com/settings/api), with
   the **Authorization Callback Domain** set to `localhost`.
2. **Put its id and secret** in `~/.config/cycle-trainer/config.json`:

   ```json
   {"strava_client_id": "12345", "strava_client_secret": "..."}
   ```

3. **Connect the profile.** On the profiles screen press **E**, go down to
   Strava and press Enter, then Enter again. The game opens Strava's
   sign-in in a browser on the laptop and catches Strava's redirect on
   `localhost` (ports 8642 to 8651), so you only type your Strava
   password. It tries `$BROWSER`, `xdg-open`, `firefox-esr`, `firefox`,
   `chromium`, `epiphany-browser` and `surf`, or the command in
   `"browser": "..."` in `config.json`.
   **No browser on the laptop?** Press **P** to sign in on your phone: scan
   the QR code, sign in, then type in the code from the address of the page
   the phone can't load.

After a ride, the FIT file waits in the profile's `pending/` folder and
uploads in the background; the results screen says how it went. Offline
or refused, it tries again after a minute, then every five, and at the
next start.

## Where things are kept

Everything the game saves is in `~/.config/cycle-trainer/` (or
`$XDG_CONFIG_HOME/cycle-trainer/`):

| File | What it holds |
|---|---|
| `profiles.json` | Profiles, their ride settings and Strava connections, and the trainer ridden last (a `.bak` copy is kept, and a damaged file is set aside) |
| `config.json` | Your Strava API app, and optionally `"browser"` |
| `sound.json` | Volume and sound levels |
| `graphics.json` | Render quality (Low, Medium or High) |
| `rides/<profile id>/` | `rides.json` (the ride list), a FIT file per ride, `bests.json`, `ghosts/`, and `pending/` for uploads still to go |
| `ble-scan.txt`, `ble-test.txt`, `hr-test.txt`, `calibrate.txt` | What the Bluetooth checks and the last calibration printed |

The ride being ridden is written to disk as it goes, so a crash or power
cut mid-ride is filed as a ride at the next start.

The installed game itself is in `~/cycle-trainer/`: `run.sh`, `current`
and `previous` (links into `versions/`), and `bad-version` if an update was
rolled back.

Screenshots (F12) and GIF recordings (Left Ctrl + F12) go into the folder
the game was started from: the rider's home folder on the kiosk laptop. See
[Controls](#controls).

## Troubleshooting

**Run the checks with `~/cycle-trainer/current/trainer`.** Each runs
without the game's window and saves what it prints in
`~/.config/cycle-trainer/`.

```bash
~/cycle-trainer/current/trainer --ble-scan          # 15 s: what Bluetooth sees nearby (--ble-scan 30 for longer)
~/cycle-trainer/current/trainer --ble-test          # about 90 s on the bike: connect, take control, step through grades and resistances
~/cycle-trainer/current/trainer --ble-test E0:11:22:33:44:55   # one trainer, by address
~/cycle-trainer/current/trainer --hr-test           # 30 s of readings from a heart rate strap
~/cycle-trainer/current/trainer --bench 60          # ride a climb unattended for 60 s, print frame times and triangles drawn
~/cycle-trainer/current/trainer --bench tour        # the Graphics screen's benchmark: a tour of the heaviest places, timed
~/cycle-trainer/current/trainer --version
```

| Problem | Try |
|---|---|
| The trainer never connects | Check BlueZ is running (`systemctl status bluetooth`; `sudo apt install bluez`), wake the trainer, and disconnect it from Zwift or any other app. Then `--ble-scan` to see whether the computer sees it, and `--ble-test` while riding |
| The wrong trainer connects | The game prefers the one it rode last, and only takes another if that one hasn't shown within 15 seconds. If two are in range the first time, switch the other one off until the right one has connected |
| No heart rate | `--ble-test` prints any heart rate the Hub passes on and which way it came, `--hr-test` a strap's own readings. A strap connected to the Hub usually won't connect to the computer as well |
| Low frame rate | **G** on the profiles screen, run the Benchmark to see which places are slow, and try Low (or `--quality low` for one run). `--bench 60` measures it, and prints the quality; add `--camera diorama` or `--camera cockpit`, or `--biome coast` and so on, to compare |
| A new version won't start | `run.sh` should have gone back to the previous one; `~/cycle-trainer/bad-version` names the version it skipped. Run `~/cycle-trainer/current/trainer --windowed` in a terminal to see what it prints |
| Sound problems | `--no-sound` leaves the sound card alone |
| No internet, or don't want updates | `--no-update` |
| A ride didn't reach Strava | The results screen gives the reason. Rides with any fake-trainer time are never uploaded. Check `config.json`, and that the API app's callback domain is `localhost` |
| Trying the game without a trainer | `--fake`; Up and Down then change the fake trainer's power |

## Building from source

On Debian 12 or Ubuntu 22.04 or newer:

```bash
sudo apt install build-essential cmake ninja-build git libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev libcurl4-openssl-dev libglib2.0-dev dbus
git clone https://github.com/andymantell/cycle-trainer.git && cd cycle-trainer
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/trainer --windowed
```

CMake downloads raylib and nlohmann/json itself. The game's options:

```
--windowed        a window instead of full screen
--fake            the fake trainer only; don't look for a real one
--quality Q       low, medium or high render quality for this run (--low is low); otherwise the Graphics screen's
--shading S       flat or smooth hills for this run; otherwise the Graphics screen's
--msaa N          antialiasing samples for this run (0 off: FXAA only); otherwise the quality's
--no-sound        leave the sound card alone
--no-update       don't check GitHub for a new release
--bench [SECS]    ride a climb unattended (30 s by default), print frame times and triangles drawn
--bench tour      the benchmark's tour of the heaviest places (as on the Graphics screen), print each place's frame times
--version         print the version
--ble-scan [SECS], --ble-test [ADDR], --hr-test    the Bluetooth checks above
```

**Tests.** `ctest --test-dir build --output-on-failure` runs them all:
workout plans and files, FTP, training load, suggestions, rewards, bests
and ghosts, the ride log and its recovery, FIT files, the Strava queue and
sign-in (against stand-ins), the trainer protocol and the BlueZ code
(against a stand-in BlueZ on a private D-Bus), trainer control,
calibration, heart rate, guidance, sound, the updater and `run.sh`, every
model file, and the world each biome builds. GitHub Actions runs them on
every pull request and push to `main` (`.github/workflows/build.yml`),
again under the address and undefined-behaviour sanitizers, and reads a
ride's FIT file back with Garmin's FIT SDK. Each run keeps the packed game
and two screenshots taken from it.

**Screenshots without a display.** This is how the pictures in
`docs/shots` are made:

```bash
xvfb-run -a -s "-screen 0 1920x1080x24" ./build/trainer --shot out.png --mode intervals --secs 300
#   --mode climb|rolling|intervals|random|classic|sweetspot|pyramid|overunders|3030|tempo|sprints|endurance|recovery|ramp
#   --route ID [--stage N]   a named route (courses/ID.json), from its Nth stage
#   --seed S   --secs N (ride that long first)   --size WxH   --zoom Z
#   --at METRES (put the rider that far along the stage; TRAINER_LAND=1 prints what the stage's road passes through)
#   --bike road|mtb   --biome mixed|alpine|autumn|canyon|winter|coast|tuscany|moor|dunes|volcano|rainforest|savanna|fjord|provence|sakura|neon
#   --view follow|overview|menu|results|models   --screen 0-7 (which menu; 4 ride history, 5 sound, 6 calibrate, 7 graphics)
#   --quality low|medium|high (screenshots are Medium otherwise)
#   --camera diorama|chase|cockpit   --difficulty PCT   --trainer-mode hills|erg|resistance   --ghost
```

Other tools: `./build/stage_stats` prints what each kind of stage puts on
the GPU, and `./build/sound_test --wav DIR` writes a WAV of every sound.
How the game is put together (the road, the land, level of detail, the
models, the sound, the trainer protocol, and a map of the source) is in
[docs/how-it-works.md](docs/how-it-works.md).

## Making a release

On GitHub: **Releases › Draft a new release**, create a new tag such as
`v1.2.0` on `main`, write the notes (or **Generate release notes**), and
**Publish release**. The notes are what the game's What's new screen
shows for that version.

Publishing starts the Release workflow (`.github/workflows/release.yml`):
it builds that tag, runs the tests, packs every release's notes with it
(`tools/changelog.sh`), and attaches `cycle-trainer-linux-x86_64.tar.gz`
and its `.sha256`, which takes a couple of minutes. Installed games pick it up at their next check.
Tags must be `vMAJOR.MINOR.PATCH` and only go up; pre-releases are
skipped.

## What hasn't been tried on real hardware yet

Everything so far has been built and tested in the cloud, against
stand-ins for the trainer, BlueZ and Strava, under a software renderer.
Still to try on the real thing:

- The Zwift Hub over Bluetooth (`--ble-test` on the laptop), ERG and fixed
  resistance, calibration, and the Wahoo fallback on an older KICKR.
- Heart rate through the Hub and from a strap of its own (`--hr-test`).
- A real upload to Strava. The FIT files read cleanly with Garmin's FIT
  SDK.
- Frame rates on the Dell's HD 4000, especially on the chase and first
  person cameras: `--bench 60 --camera cockpit`, and how much Low and High
  change them (`--quality low`, `--quality high`).

## Licence

MIT: see [LICENSE](LICENSE).
