# Named routes

A named route is one JSON file in `courses/`. The game reads every file
there, shows them as the **Named routes** group on the ride screen in
`order`, and builds each stage's land to the file's plan instead of
rolling dice for it. `test/route_test.cpp` (`ctest -R route`) loads every
route, builds every stage and checks that what the file asks for is really
there.

## The file

```json
{
  "name": "Lavender Lane", "order": 6, "bike": "road", "gentle": true,
  "blurb": "A short, easy spin between the lavender fields to the chateau",
  "start_elevation": 240,
  "stages": [
    {
      "name": "Les Moulins", "biome": "provence", "seed": 71,
      "segments": [{ "length": 500, "grade": 0.5 }, { "length": 600, "grade": 1.5 }],
      "land": { "relief": 1.2 },
      "stretches": [{ "kind": "village", "from": 1050, "to": 1400, "name": "Saint-Aubin" }],
      "bridges": [{ "at": 800 }],
      "landmarks": [{ "model": "moulin", "at": 260, "side": "right", "off": 22, "pad": 9 }],
      "rows": [{ "models": ["poppy_0", "poppy_1"], "from": 100, "to": 640, "every": 5, "side": "both", "off": 1.6, "plant": true }],
      "mounds": [{ "kind": "crag", "at": 1200, "side": "left", "off": 130, "radius": 70, "height": 60 }],
      "places": [{ "at": 1540, "name": "Les Ruches", "note": "The beehives" }],
      "obstacles": [{ "kind": "rock", "at": 900 }],
      "finish_at": 2050
    }
  ]
}
```

All distances are metres along the stage's road. Names, notes and blurbs
are plain ASCII (the HUD font has no accents).

| Key | What it does |
|---|---|
| `bike` | `road` or `mtb`. A trail's segments get a trail's short pitches. |
| `gentle` | Marks the card "Gentle"; young riders start on the first gentle route. The test holds a gentle route to 5.5 km, 110 m of climbing and 7.5%. |
| `seed` | Fixes the road's bends and the land around it. Change it to get a different lie of the land for the same profile. |
| `land` | `open` (0 to 1) and `open_dir` (degrees) for an open side such as sea, `relief` for how big the hills are. |
| `stretches` | `village`, `woods`, `balcony`, `gorge` or `ridge` between `from` and `to`, with `side` and `size`. A `name` comes up on the HUD as the rider arrives. |
| `bridges` | A stream and bridge near `at` (the nearest spot that takes one within 120 m), `depth` for a deeper gully. |
| `landmarks` | One model at `at`, `off` metres to the `side`, on a levelled pad of radius `pad` that trees keep off. `raise`, `scale` and `turn` adjust it; `"over": true` stands it astride the road (a gate, an arch). |
| `rows` | Models every `every` metres from `from` to `to`: `side` `left`, `right` or `both`, `off`, `jitter`, `scale`, `vary`, `face` (`road`, `along`, `away`, `any`), `plant` for trees, `over` for gates astride a trail. |
| `mounds` | Hand-placed geology: `knoll`, `crag`, `butte`, `hollow` or `lake`, `off` metres from the road. |
| `places` | A name and note shown on the HUD at `at`. |
| `obstacles` | Mountain bike only: `roots`, `logs`, `rock`, `ramp` or `rollers` near `at`. Without any, the trail gets its usual obstacles. |
| `finish_at` | The last stage's finish line (40 m before the end if left out). |

## Laying one out

Hairpins come from the grades (a road stacks them where the climb averages
over 5.5% across 600 m), so write the segments first and then see where
the road went before placing anything:

```bash
ROUTE_PROBE=all ROUTE_MAP=/tmp/maps ./build/route_test > /tmp/maps/probe.txt
```

The probe lists every 100 m of each stage with its grade, height, how far
the road turns and whether it is in hairpins, on a bridge or in a stretch,
and writes the road line of each stage as `/tmp/maps/<route>_<stage>.csv`.
Villages, landmarks and the finish go on the straighter parts; the test
fails a village laid through hairpins, a landmark the road runs through or
one standing in water, a finish on a bridge, and a stage over the GPU
budget.

Then look at it:

```bash
xvfb-run -a ./build/trainer --shot out.png --route lavender_lane --stage 2 --at 1960 --camera chase
```

The landmark models (churches, the refuge, the town gate, the rock arch
and the rest) are built by `blender/routes.py` with the kit in
`blender/kit.py`, and can be looked over with `--view models`.
