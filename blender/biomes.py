"""The models for the biomes beyond the alpine one, and the mountain bike.

    blender -b --factory-startup -P blender/biomes.py -- assets/models
    python3 blender/biomes.py -- assets/models             # with the bpy wheel
    python3 blender/biomes.py -- assets/models palm deer   # only the models whose names start so

Kept apart from assets.py so the original set isn't rebuilt every time a
biome gets a new prop. Same conventions: metres, Blender axes X forward,
Z up, Y to the left; the front of a building (the side that faces the
road) is -Y. Long things that run beside the road (walls, vines, the
boardwalk) run along X. Everything is made with the kit (kit.py), so each
face carries its own painted-in light and shade.

Plants, rocks and ground cover come in two weights, as in assets.py: the
full model near the road and a "_far" one of a couple of dozen triangles
for the rest of the land.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(sys.argv[0] if sys.argv[0].endswith(".py") else __file__)))
import bpy  # noqa: E402,F401
from mathutils import Vector  # noqa: E402
import kit as K  # noqa: E402
from common import export, reset_scene  # noqa: E402
from kit import banded, dappled, lit, mix, tone  # noqa: E402,F401

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = ARGS[0] if ARGS else "assets/models"
ONLY = ARGS[1:]
os.makedirs(OUT, exist_ok=True)

TRUNK = "#6b4a32"
BARK_GREY = "#7d7468"
WHITE = "#f6f4ef"
BLACK = "#26262a"
GREY = "#9aa0a6"
STEEL = "#c3c7cc"
WINDOW = "#3b4a5a"
SNOW = "#f4f6f8"
RED = "#d8433b"
YELLOW = "#f2c230"
SKIN = "#e6b48f"
JERSEY = "#1f8fd6"       # the kit colours the game swaps for a profile's own
JERSEY_TRIM = "#ffd23f"


def wanted(name):
    return not ONLY or any(name.startswith(o) for o in ONLY)


def save(name):
    tris = K.triangles()
    K.flush(name)
    if wanted(name):
        export(os.path.join(OUT, name + ".glb"))
        print("wrote %s (%d triangles)" % (name, tris))
    reset_scene()


def snow(centre, normal):
    """Snow: white where the sky lights it, blue in its own shade."""
    if normal.z > 0.35:
        return SNOW
    return mix(SNOW, "#b4c6dc", 0.45 if normal.z > -0.2 else 0.85)


def dark(colour=BLACK):
    """Black things still need their tops to catch some light."""
    return lit(colour, top=1.5, side=1.1, under=0.85)


def door(x, y, z0, w, h, colour, frame=WHITE, face=-1, along="x", knob=YELLOW):
    turn = {("x", -1): 0, ("x", 1): math.pi, ("y", -1): -math.pi / 2, ("y", 1): math.pi / 2}[(along, face)]
    with K.group(loc=(x, y, z0), rot=(0, 0, turn)):
        K.box(frame, (w + 0.2, 0.06, h + 0.1), (0, -0.03, h / 2 + 0.05), skip="Yz")
        K.box(lit(colour), (w, 0.04, h), (0, -0.075, h / 2), skip="Yz")
        K.box(tone(colour, 0.8), (0.03, 0.02, h), (0, -0.1, h / 2), skip="Yz")      # the line between its boards
        K.box(knob, (0.07, 0.05, 0.07), (w * 0.32, -0.11, h * 0.5))


def chimney(x, y, z0, z1, colour, size=0.6, pot="#b4613c"):
    K.box(colour, (size, size, z1 - z0), (x, y, (z0 + z1) / 2), skip="z")
    K.box(colour, (size + 0.14, size + 0.14, 0.12), (x, y, z1 + 0.06))
    if pot:
        K.lathe(lit(pot), [(0.13, z1 + 0.12), (0.1, z1 + 0.42)], n=6, loc=(x, y, 0), caps=(False, False))
        K.lathe(BLACK, [(0.1, z1 + 0.4), (0.0, z1 + 0.4)], n=6, loc=(x, y, 0), caps=(False, False))


def blade(colour, foot, tip, width, bend=(0, 0, 0)):
    """A blade of grass or a leaf: a sliver from the ground to a point."""
    f, t = Vector(foot), Vector(tip)
    across = (t - f).cross(Vector((0, 0, 1)))
    if across.length < 1e-6:
        across = Vector((1, 0, 0))
    across = across.normalized() * width / 2
    mid = f.lerp(t, 0.55) + Vector(bend)
    K.add(colour, [f - across, f + across, mid + across * 0.7, mid - across * 0.7, t], [[0, 1, 2, 3], [3, 2, 4]])


# ---------------------------------------------------------------- autumn woods

AUTUMN = [  # each tree its own colour, flecked with its neighbours'
    ["#d9772b", "#e38a32", "#c4602a"],
    ["#e3b23c", "#edc74e", "#d6982e"],
    ["#c44a2c", "#d65b30", "#a63b27"],
    ["#b8612a", "#d9772b", "#e3b23c"],
]
AUTUMN_CROWNS = [  # (x, y, z, radius, (sx, sy, sz), detail)
    [(0, 0, 3.2, 1.5, (1.1, 1, 0.85), 2), (1.1, 0.3, 2.8, 0.85, (1, 1, 0.85), 1), (-0.95, -0.5, 2.9, 0.9, (1, 1, 0.85), 1),
     (-0.2, 1.05, 2.7, 0.75, (1, 1, 0.85), 1)],
    [(0, 0, 3.9, 1.15, (1, 1, 1.3), 2), (0.55, 0.3, 2.8, 0.85, (1, 1, 1), 1), (-0.5, -0.35, 3.0, 0.8, (1, 1, 1), 1)],
    [(-0.75, 0.1, 2.9, 1.2, (1, 1, 0.85), 2), (0.85, -0.2, 3.2, 1.05, (1, 1, 0.9), 2), (0.1, 0.55, 3.9, 0.75, (1, 1, 0.9), 1)],
    [(0, 0, 2.7, 1.2, (1.05, 1, 0.95), 2), (0.75, -0.4, 2.3, 0.7, (1, 1, 0.9), 1), (-0.65, 0.5, 2.25, 0.65, (1, 1, 0.9), 1)],
]
AUTUMN_TRUNKS = [2.3, 2.7, 2.3, 1.8]


def autumn_tree(i, far=False):
    """A broad tree in its autumn colours."""
    leaves, crowns, top = AUTUMN[i], AUTUMN_CROWNS[i], AUTUMN_TRUNKS[i]
    if far:
        x, y, z, r, sc, _ = crowns[0]
        cx = sum(c[0] for c in crowns) / len(crowns)
        K.broadleaf_far(leaves[0], TRUNK, (cx if i == 2 else x, y, z, r * [1.2, 1.2, 1.4, 1.2][i], sc), top, seed=2100 + i)
        return save("autumn_%d_far" % i)
    K.broadleaf(leaves, TRUNK, crowns, top, seed=2000 + 10 * i, lean=[0.06, -0.05, 0.03, -0.07][i])
    save("autumn_%d" % i)


def birch(i, far=False):
    """A slim white birch, its leaves gone yellow."""
    h = 4.6 + 0.9 * i
    bark = "#ece8df"
    leaves = ["#e7c13d", "#d7a52f", "#f0d35a"]
    if far:
        K.tube(tone(bark, 0.92), [(0, 0, 0), (0, 0, h * 0.7)], [0.12, 0.07], n=3, caps=(False, False))
        K.blob(lit(leaves[0], top=1.06, under=0.82), 0.95, (0.05, 0, h - 1.25), subdiv=1, scale=(0.95, 0.95, 1.55), lumps=0.1,
               seed=2400 + i)
        return save("birch_%d_far" % i)
    rng = random.Random(2400 + i)
    path = [(0, 0, 0), (0.06, 0, h * 0.35), (-0.03, 0.03, h * 0.7), (0, 0, h - 0.5)]
    K.tube(lit(bark, top=1.0, side=0.98, under=0.85), path, [0.13, 0.105, 0.075, 0.035], n=5, caps=(False, False))
    for k in range(5):  # the dark marks across the bark
        z = 0.5 + k * h * 0.13
        a = rng.uniform(0, 6.28)
        r = 0.135 - 0.012 * k
        c, s = math.cos(a), math.sin(a)
        x0 = 0.06 * min(z / (h * 0.35), 1)
        w = 0.07
        K.add("#3d3632", [(x0 + r * c + s * w, r * s - c * w, z - 0.03), (x0 + r * c - s * w, r * s + c * w, z - 0.03),
                          (x0 + r * c - s * w, r * s + c * w, z + 0.03), (x0 + r * c + s * w, r * s - c * w, z + 0.03)],
              [[0, 1, 2, 3]])
    crowns = [(0, 0, h - 0.55, 0.85, 2), (0.45, 0.2, h - 1.5, 0.7, 1), (-0.4, -0.25, h - 2.0, 0.62, 1), (0.1, -0.42, h - 2.6, 0.5, 1)]
    for k, (x, y, z, r, detail) in enumerate(crowns):
        if k:
            K.tube(tone(bark, 0.9), [(0, 0, z - 0.5), (x * 0.7, y * 0.7, z - 0.1)], [0.04, 0.02], n=3, caps=(False, False))
        K.blob(dappled(leaves, 2410 + 10 * i + k, top=1.06, under=0.8), r, (x, y, z), subdiv=detail, scale=(0.92, 0.92, 1.3),
               lumps=0.12, seed=2420 + 10 * i + k)
    save("birch_%d" % i)


def toadstool(far=False):
    """Fly agarics: red caps, white spots."""
    rng = random.Random(2500)
    caps = [(0, 0, 1.0), (0.27, 0.14, 0.7), (-0.12, 0.25, 0.5)]
    if far:
        for x, y, s in caps[:2]:
            K.add("#f1ead8", [(x - 0.035 * s, y, 0), (x + 0.035 * s, y, 0), (x, y, 0.26 * s)], [[0, 1, 2]])
            K.lathe(RED, [(0.17 * s, 0.22 * s), (0.0, 0.33 * s)], n=4, loc=(x, y, 0), caps=(True, False))
        return save("toadstool_far")
    for x, y, s in caps:
        K.tube(lit("#f1ead8"), [(x, y, 0), (x + 0.01, y, 0.15 * s), (x, y, 0.25 * s)], [0.05 * s, 0.035 * s, 0.04 * s], n=4,
               caps=(False, False))
        cap = lit("#d6312b", top=1.1, side=0.97, under=0.75)
        K.lathe(lambda c, n: "#efe2c4" if n.z < -0.3 else cap(c, n),
                [(0.05 * s, 0.25 * s), (0.17 * s, 0.22 * s), (0.1 * s, 0.31 * s), (0, 0.335 * s)], n=6, loc=(x, y, 0),
                caps=(False, False))
        for k in range(3):  # spots, lying on the cap
            az, tilt = k * 2.1 + rng.uniform(0, 0.8), rng.uniform(0.45, 0.9)
            r = 0.155 * s * math.sin(tilt) * 0.9
            K.lathe(WHITE, [(0.026 * s, 0.0), (0.0, 0.006)], n=4, caps=(False, False), rot=(0, tilt * 0.75, az),
                    loc=(x + r * math.cos(az), y + r * math.sin(az), (0.34 - 0.075 * tilt * tilt) * s + 0.004))
    save("toadstool")


def log():
    """A fallen log, along X: moss on top, a snapped branch, fungus on its side."""
    bark = lit("#6e4c33", top=1.1, side=0.95, under=0.7)

    def mossy(centre, normal):
        if normal.z > 0.6 and (-1.4 < centre.x < -0.3 or 0.9 < centre.x < 1.5):
            return tone("#5d8a3a", 1.0 + 0.08 * math.sin(centre.x * 9))
        return bark(centre, normal)
    K.tube(mossy, [(-2.0, 0, 0.3), (-1.0, 0.03, 0.31), (0, 0, 0.3), (1.0, -0.04, 0.3), (2.0, 0, 0.32)],
           [0.34, 0.33, 0.31, 0.3, 0.28], n=8, caps=(False, False), up=(0, 0, 1), phase=math.pi / 8)
    for x, r, turn in ((-2.0, 0.34, -1), (2.0, 0.28, 1)):  # the sawn ends, with their rings
        with K.group(loc=(x, 0, 0.3 if x < 0 else 0.32), rot=(0, turn * math.pi / 2, 0)):
            K.lathe(["#c9a27a", "#b58a60", "#c9a27a"], [(r, 0.0), (r * 0.66, 0.004), (r * 0.3, 0.008), (0, 0.01)], n=8,
                    caps=(False, False), phase=math.pi / 8)
    K.tube(bark, [(0.6, -0.1, 0.5), (0.85, -0.38, 0.8), (0.95, -0.5, 1.0)], [0.085, 0.065, 0.05], n=5)   # a snapped branch
    K.tube(bark, [(-1.2, 0.15, 0.52), (-1.3, 0.4, 0.72)], [0.06, 0.045], n=4)
    for k, (x, z) in enumerate([(0.1, 0.33), (0.3, 0.42), (0.22, 0.24)]):  # bracket fungus
        K.lathe(lit("#e3c9a0", top=1.05, under=0.7), [(0.13, 0.0), (0.0, 0.05)], n=5, loc=(x, -0.3, z), scale=(1, 0.75, 1),
                caps=(True, False))
    for k in range(3):
        blade("#6f9a48", (-0.5 + 0.2 * k, -0.42, 0), (-0.55 + 0.25 * k, -0.5, 0.3), 0.05)
    save("log")


def deer():
    """A stag standing alert, facing +X."""
    coat = lit("#9b6b42", top=1.1, side=1.0, under=0.8)
    pale, hoof = lit("#e8dcc7", top=1.0, side=0.97, under=0.85), dark("#3a2c22")

    def hide(centre, normal):
        if centre.x < -0.53 and centre.z > 0.85:
            return pale(centre, normal)                       # the white rump
        if normal.z < -0.55:
            return tone("#c9a57a", 0.92)                      # a lighter belly
        return coat(centre, normal)
    K.tube(hide, [(-0.64, 0, 1.03), (-0.52, 0, 1.06), (-0.2, 0, 1.03), (0.2, 0, 1.04), (0.42, 0, 1.09), (0.56, 0, 1.17)],
           [(0.1, 0.09), (0.24, 0.19), (0.25, 0.2), (0.25, 0.195), (0.21, 0.16), (0.13, 0.11)], n=8, up=(0, 0, 1),
           phase=math.pi / 8)
    K.tube(coat, [(0.47, 0, 1.13), (0.62, 0, 1.42), (0.7, 0, 1.62)], [(0.15, 0.11), (0.1, 0.085), (0.085, 0.08)], n=6,
           up=(-1, 0, 0), caps=(False, False))
    K.tube([coat, coat, pale], [(0.62, 0, 1.64), (0.76, 0, 1.68), (0.92, 0, 1.62), (1.01, 0, 1.58)],
           [(0.085, 0.085), (0.1, 0.09), (0.06, 0.06), (0.04, 0.045)], n=6, up=(0, 0, 1))
    K.box(BLACK, (0.03, 0.07, 0.04), (1.02, 0, 1.59))
    for s in (-1, 1):
        K.box(BLACK, (0.025, 0.015, 0.03), (0.84, s * 0.075, 1.69))                                  # eyes
        K.add(coat, [(0.68, s * 0.07, 1.74), (0.62, s * 0.22, 1.8), (0.7, s * 0.17, 1.7)], [[0, 1, 2]])   # ears
        K.add(tone("#e8dcc7", 0.95), [(0.685, s * 0.085, 1.735), (0.635, s * 0.2, 1.785), (0.695, s * 0.16, 1.71)], [[0, 1, 2]])
        bone = lit("#d9c7a5", top=1.05, under=0.8)
        K.tube(bone, [(0.71, s * 0.05, 1.74), (0.66, s * 0.17, 1.98), (0.7, s * 0.27, 2.2), (0.8, s * 0.3, 2.36)],
               [0.024, 0.02, 0.016, 0.0], n=4)                                                       # antlers
        K.tube(bone, [(0.69, s * 0.1, 1.84), (0.86, s * 0.13, 1.96)], [0.016, 0.0], n=3)
        K.tube(bone, [(0.67, s * 0.19, 2.02), (0.82, s * 0.24, 2.13)], [0.014, 0.0], n=3)
        K.tube([hide, coat, hoof], [(0.38, s * 0.11, 0.98), (0.4, s * 0.115, 0.55), (0.39, s * 0.115, 0.08), (0.4, s * 0.115, 0.0)],
               [(0.09, 0.07), (0.04, 0.04), (0.03, 0.03), (0.04, 0.035)], n=5, up=(1, 0, 0), caps=(False, True))
        K.tube([hide, coat, coat, hoof],
               [(-0.45, s * 0.11, 1.0), (-0.5, s * 0.115, 0.6), (-0.43, s * 0.115, 0.34), (-0.46, s * 0.115, 0.08),
                (-0.45, s * 0.115, 0.0)],
               [(0.12, 0.08), (0.06, 0.05), (0.035, 0.035), (0.03, 0.03), (0.04, 0.035)], n=5, up=(1, 0, 0), caps=(False, True))
    K.tube(pale, [(-0.64, 0, 1.1), (-0.72, 0, 1.02)], [(0.05, 0.035), (0.02, 0.015)], n=4, up=(0, 1, 0))   # tail
    save("deer")


def pumpkin(x, y, r, seed):
    rng = random.Random(seed)
    c = ["#e07a1f", "#ea8c2a", "#d06a1a"][seed % 3]
    K.lathe(lambda centre, normal: tone(c, (1.08 if int(math.atan2(normal.y, normal.x) * 4 / math.pi + 8) % 2 else 0.94) *
                                        (1.0 if normal.z > -0.2 else 0.8)),
            [(r * 0.5, 0.0), (r, r * 0.45), (r * 0.85, r * 1.05), (r * 0.2, r * 1.25)], n=8, loc=(x, y, 0), caps=(False, True),
            phase=rng.uniform(0, 1))
    K.tube("#5d7a3a", [(x, y, r * 1.2), (x + 0.02, y, r * 1.5)], [0.03, 0.02], n=3)


def cottage():
    """A timber-framed cottage with a steep roof, pumpkins by the door."""
    plaster = lit("#efe3c8", top=1.0, side=0.97, under=0.85)
    beam = lit("#4a3324", top=1.25, side=1.0, under=0.8)
    stone = lit("#8b8178", top=1.08, side=0.97, under=0.8)
    roof = lit("#7c4f2d", top=1.08, side=0.92, under=0.6)
    lx, ly, base, wall = 5.6, 4.4, 0.35, 3.5
    K.box(stone, (lx + 0.25, ly + 0.25, base), (0, 0, base / 2), skip="z")
    ridge = K.gable_house(plaster, roof, (lx, ly), wall, 50, eave=0.5, verge=0.45, roof_thick=0.26, base=base, under=beam)
    K.box(tone("#7c4f2d", 0.8), (lx + 0.94, 0.34, 0.14), (0, 0, ridge + 0.27))
    top = base + wall
    for y, face in ((-ly / 2, -1), (ly / 2, 1)):  # the frame on the long walls
        for x in (-2.72, -0.95, 0.95, 2.72):
            K.box(beam, (0.2, 0.08, wall), (x, y + face * 0.03, base + wall / 2), skip="zZ")
        for z in (base + 0.09, base + 1.95, top - 0.09):
            K.box(beam, (lx, 0.08, 0.18), (0, y + face * 0.03, z), skip="xX")
        for x, lean in ((-2.2, 0.5), (2.2, -0.5)):  # braces in the upper corners
            K.box(beam, (0.14, 0.07, 1.35), (x, y + face * 0.03, base + 2.75), rot=(0, lean, 0), skip="zZ")
    for x, face in ((-lx / 2, -1), (lx / 2, 1)):  # and on the gable ends
        for y in (-2.12, 0, 2.12):
            K.box(beam, (0.08, 0.2, wall if y else ridge - base - 0.4), (x + face * 0.03, y, base + (wall if y else ridge - base - 0.4) / 2),
                  skip="zZ")
        for z in (base + 1.95, top):
            K.box(beam, (0.08, ly, 0.18), (x + face * 0.03, 0, z), skip="yY")
        for s in (-1, 1):
            K.box(beam, (0.07, 0.14, 1.1), (x + face * 0.03, s * 0.8, top + 0.55), rot=(s * -0.6, 0, 0), skip="zZ")
    for x in (-1.85, 1.85):
        K.window(x, -ly / 2, base + 1.15, w=0.8, h=0.85, frame="#4a3324", sill="#4a3324", blooms=["#e2484a", "#f2c230", "#e2484a"])
        K.window(x, -ly / 2, base + 2.75, w=0.7, h=0.7, frame="#4a3324")
        K.window(x, ly / 2, base + 1.15, w=0.8, h=0.85, frame="#4a3324", face=1)
    for face in (-1, 1):
        K.window(face * lx / 2, 0, base + 1.15, w=0.8, h=0.85, frame="#4a3324", face=face, along="y")
        K.window(face * lx / 2, 0, base + 2.75, w=0.6, h=0.7, frame="#4a3324", face=face, along="y")
    door(0, -ly / 2, base, 0.9, 1.75, "#6e4a2c", frame="#4a3324")
    K.box(stone, (1.3, 0.5, base), (0, -ly / 2 - 0.3, base / 2), skip="z")
    chimney(1.7, 0.75, top, ridge + 0.75, lit("#9a5a3c", top=1.05, side=0.96, under=0.8), size=0.62)
    for k, (x, y, r) in enumerate([(0.95, -2.75, 0.24), (1.4, -2.6, 0.17), (1.25, -3.0, 0.14), (-1.1, -2.7, 0.2)]):
        pumpkin(x, y, r, 2700 + k)
    save("cottage")


# ---------------------------------------------------------------- red rock canyon

STRATA = ["#b9603a", "#cf7d4c", "#a24f30", "#d99a66", "#c2643a"]


def strata(z0, z1, bands=5, shift=0, top=1.1, under=0.68):
    """Red rock in layers: the colours in turn with height."""
    def fn(centre, normal):
        t = (centre.z - z0) / max(z1 - z0, 1e-6)
        c = STRATA[(int(t * bands) + shift) % len(STRATA)]
        z = normal.z
        return tone(c, round((0.96 + (top - 0.96) * z if z > 0 else 0.96 + (0.96 - under) * z) / 0.04) * 0.04)
    return fn


def ribbed(colour, n=8):
    """A cactus: its ribs light and dark in turn."""
    def fn(centre, normal):
        k = int(round(math.atan2(normal.y, normal.x) / (2 * math.pi / n))) % 2
        return tone(colour, (1.08 if k else 0.92) * (1.08 if normal.z > 0.45 else 1.0))
    return fn


def cactus(i, far=False):
    """A saguaro, arms raised."""
    g = "#4f8a3c" if i == 0 else "#5d9446"
    h = 3.2 if i == 0 else 2.4
    arms = [(1, 1.2, 0.95, 0.0), (-1, 1.75, 0.7, 2.6)] if i == 0 else [(1, 0.95, 0.7, 0.8)]
    if far:
        K.tube(lit(g), [(0, 0, 0), (0, 0, h - 0.15), (0, 0, h)], [0.25, 0.23, 0.0], n=4, caps=(False, False))
        side, z, up, turn = arms[0]
        c, s = math.cos(turn) * side, math.sin(turn) * side
        K.tube(tone(g, 0.92), [(0, 0, z), (0.62 * c, 0.62 * s, z + 0.05), (0.66 * c, 0.66 * s, z + up)], [0.15, 0.15, 0.1], n=3,
               caps=(False, True))
        return save("cactus_%d_far" % i)
    K.tube(ribbed(g), [(0, 0, 0), (0, 0, h * 0.5), (0, 0, h - 0.25), (0, 0, h - 0.07), (0, 0, h)], [0.25, 0.27, 0.25, 0.16, 0.0],
           n=8, caps=(False, False), up=(1, 0, 0), phase=math.pi / 8)
    for side, z, up, turn in arms:
        with K.group(rot=(0, 0, turn)):
            K.tube(ribbed(g, 6), [(0.1, 0, z), (side * 0.42, 0, z), (side * 0.62, 0, z + 0.14), (side * 0.66, 0, z + 0.5),
                                  (side * 0.66, 0, z + up), (side * 0.66, 0, z + up + 0.13)],
                   [0.15, 0.16, 0.17, 0.17, 0.15, 0.0], n=6, caps=(False, False), up=(0, 1, 0))
    if i == 1:  # in flower
        K.lathe("#f07fb0", [(0.0, h - 0.02), (0.13, h + 0.08)], n=6, caps=(False, False))
        K.lathe(YELLOW, [(0.05, h + 0.04), (0.0, h + 0.1)], n=4, caps=(False, False))
    save("cactus_%d" % i)


def hoodoo(i):
    """A spire of eroded red rock, soft layers under a harder cap."""
    rng = random.Random(2800 + i)
    layers = 5 + i * 2
    r = 1.4 + 0.3 * i
    profile, z = [(r * 1.08, 0.0)], 0.0
    for k in range(layers):
        hgt = rng.uniform(0.75, 1.2)
        rr = r * (1 - 0.62 * k / layers) * rng.uniform(0.88, 1.08)
        profile += [(rr, z + hgt * 0.35), (rr * 0.8, z + hgt)]
        z += hgt
    wob = {}
    K.lathe(strata(0, z, bands=layers * 2, shift=i), profile, n=8, caps=(False, False), phase=rng.uniform(0, 1),
            wobble=lambda k, j: wob.setdefault((k, j), rng.uniform(0.88, 1.1)))
    cap = lit("#8a4a2a", top=1.15, side=0.95, under=0.6)
    K.blob(cap, r * 0.62, (0.05, 0, z + 0.12), subdiv=1, scale=(1.1, 1.0, 0.42), lumps=0.1, seed=2990 + i, chops=3)
    save("hoodoo_%d" % i)


def redrock(i, far=False):
    """A boulder of layered red sandstone, flat on top like a little mesa."""
    rng = random.Random(3000 + i)
    sc = (rng.uniform(1.05, 1.5), rng.uniform(0.85, 1.2), rng.uniform(0.6, 0.85))
    paint = strata(0, 0.95, bands=4, shift=i)
    if far:
        K.blob(paint, 1.0, (0, 0, 0.2), subdiv=1, scale=sc, lumps=0.12, seed=3100 + i, floor=0)
        return save("redrock_%d_far" % i)
    K.blob(paint, 1.0, (0, 0, 0.2), subdiv=2, scale=sc, lumps=0.05, seed=3100 + i, floor=0, chops=8, chop_depth=(0.55, 0.85))
    extra = [[(1.05, 0.45, 0.45)], [(-1.0, -0.55, 0.4), (0.8, -0.75, 0.28)], [(1.0, 0.5, 0.55), (-0.25, -1.0, 0.32)]][i]
    for k, (x, y, r) in enumerate(extra):
        K.blob(strata(0, 0.5, bands=2, shift=i + k + 1), r, (x, y, r * 0.3), subdiv=1, scale=(1.15, 1, 0.75), lumps=0.08,
               seed=3120 + 10 * i + k, floor=0, chops=4, chop_depth=(0.55, 0.85))
    save("redrock_%d" % i)


def scrub(i, far=False):
    """Sagebrush: low grey-green clumps, twigs showing through."""
    cols = ["#7d8f62", "#6a7c54", "#909e70"]
    if far:
        K.blob(lit(cols[i], under=0.85), 0.6, (0, 0, 0.14), subdiv=1, scale=(1.2, 1.1, 0.7), lumps=0.12, seed=3300 + i, floor=0)
        return save("scrub_%d_far" % i)
    rng = random.Random(3200 + i)
    for k in range(4):
        r = rng.uniform(0.3, 0.5)
        x, y = rng.uniform(-0.5, 0.5), rng.uniform(-0.5, 0.5)
        K.blob(dappled(cols, 3310 + 10 * i + k, top=1.08, under=0.85), r, (x, y, r * 0.5), subdiv=1, scale=(1, 1, 0.8), lumps=0.2,
               seed=3320 + 10 * i + k, floor=0)
        for j in range(6):  # sprigs standing out of it all round
            a = rng.uniform(0, 6.28)
            blade(cols[j % 3] if j else "#8a7a5c", (x + r * 0.4 * math.cos(a), y + r * 0.4 * math.sin(a), r * 0.5),
                  (x + r * 1.25 * math.cos(a), y + r * 1.25 * math.sin(a), r * rng.uniform(1.3, 1.75)), 0.09)
    if i == 1:  # in yellow flower
        for k in range(5):
            a, d = rng.uniform(0, 6.28), rng.uniform(0.1, 0.5)
            K.lathe("#e8c63c", [(0.0, 0.0), (0.05, 0.05), (0.0, 0.1)], n=3, loc=(d * math.cos(a), d * math.sin(a), 0.5),
                    caps=(False, False))
    save("scrub_%d" % i)


def adobe():
    """A flat-roofed adobe house: roof beams through the walls, a ladder, an oven outside."""
    c = "#d7a676"
    wall = lit(c, top=1.06, side=0.98, under=0.8)
    wood = lit("#7a5536", top=1.15, side=1.0, under=0.8)
    turq = "#3f9a9a"
    K.box(wall, (5.0, 4.0, 3.05), (0, 0, 1.525), taper=(0.965, 0.955), skip="z")
    K.box(lit(tone(c, 0.82)), (4.3, 3.3, 0.02), (0, 0, 3.06), skip="z")                       # the roof inside its parapet
    K.box(wall, (2.8, 2.7, 1.75), (-0.8, 0.4, 3.9), taper=(0.95, 0.95), skip="z")
    K.box(lit(tone(c, 0.82)), (2.2, 2.1, 0.02), (-0.8, 0.4, 4.785), skip="z")
    for x in (-2.0, -1.0, 0.0, 1.0, 2.0):  # vigas, their sawn ends pale
        K.tube(wood, [(x, -1.9, 2.55), (x, -2.5, 2.55)], 0.085, n=6, caps=(False, False))
        K.lathe("#c9a27a", [(0.085, 0.0), (0.0, 0.002)], n=6, loc=(x, -2.5, 2.55), rot=(math.pi / 2, 0, 0), caps=(False, False))
    for x in (-1.6, -0.8, 0.0):
        K.tube(wood, [(x, -0.9, 4.4), (x, -1.3, 4.4)], 0.07, n=5)
    door(1.2, -1.97, 0, 0.95, 1.85, turq, frame="#7a5536")
    K.window(-1.2, -1.98, 1.55, w=0.75, h=0.7, frame=turq)
    K.window(-0.8, -0.93, 3.95, w=0.6, h=0.55, frame=turq)
    K.window(2.47, 0.2, 1.55, w=0.7, h=0.7, frame=turq, face=1, along="y")
    K.window(-2.47, -0.3, 1.55, w=0.7, h=0.7, frame=turq, face=-1, along="y")
    for s in (-1, 1):  # the ladder up to the roof
        K.tube(wood, [(2.05 + s * 0.24, -2.75, 0), (2.05 + s * 0.24, -2.02, 3.75)], 0.035, n=4)
    for k in range(7):
        t = (k + 0.7) / 7.6
        K.tube(wood, [(1.76, -2.75 + 0.73 * t, 3.75 * t), (2.34, -2.75 + 0.73 * t, 3.75 * t)], 0.025, n=3)
    for k in range(4):  # strings of chillies drying by the window
        x = -2.2 + 0.2 * k + (0.1 if k > 1 else 0)
        K.tube(lit(["#b8262a", "#c9342a"][k % 2]), [(x, -2.03, 2.3), (x, -2.07, 2.1), (x, -2.05, 1.75)], [0.04, 0.075, 0.0], n=5)
    # The bread oven, and pots by the door.
    clay = lit(tone(c, 0.94), top=1.08, side=0.97, under=0.8)
    K.blob(clay, 0.85, (3.5, -1.0, 0.25), subdiv=2, scale=(1, 1, 0.95), lumps=0.03, seed=31, floor=0)
    K.box(BLACK, (0.36, 0.06, 0.4), (3.5, -1.83, 0.3), rot=(0.2, 0, 0))
    for k, (x, r) in enumerate([(0.35, 0.2), (0.0, 0.15)]):
        K.lathe(lit("#b4613c"), [(r * 0.6, 0.0), (r, r * 1.2), (r * 0.7, r * 2.0), (r * 0.85, r * 2.25)], n=7, loc=(x, -2.35, 0),
                caps=(False, False))
    K.blob(dappled(["#5d9446", "#4f8a3c"], 33), 0.2, (0.35, -2.35, 0.55), subdiv=1, lumps=0.2, seed=34)
    save("adobe")


def windpump():
    """A farm windmill on a lattice tower, with its water tank."""
    steel = lit(GREY, top=1.12, side=0.98, under=0.75)
    top, foot, head = 7.0, 0.8, 0.13

    def corner(sx, sy, z):
        f = foot + (head - foot) * z / top
        return (sx * f, sy * f, z)
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    for sx, sy in corners:
        K.tube(steel, [corner(sx, sy, 0), corner(sx, sy, top)], 0.045, n=3, caps=(False, False))
    levels = [0.0, 1.9, 3.7, 5.3, 6.6]
    for j, z in enumerate(levels[1:]):
        for k in range(4):
            a, b = corners[k], corners[(k + 1) % 4]
            K.tube(steel, [corner(*a, z), corner(*b, z)], 0.025, n=3, caps=(False, False))
            lo = levels[j]
            K.tube(steel, [corner(*(a if (j + k) % 2 else b), lo), corner(*(b if (j + k) % 2 else a), z)], 0.018, n=3,
                   caps=(False, False))
    K.box(steel, (0.5, 0.5, 0.06), (0, 0, top))
    K.tube(steel, [(-0.3, 0, top + 0.2), (0.35, 0, top + 0.2)], 0.1, n=6)                     # the gearbox
    K.tube(steel, [(0, 0, 0.3), (0, 0, top)], 0.02, n=3, caps=(False, False))                # pump rod
    # The fan: blades between two hoops, facing -X into the wind.
    blade_col = [lit("#c9ccd0", top=1.05, side=1.0, under=0.8), lit("#b4b8bd", top=1.05, side=1.0, under=0.8)]
    for k in range(14):
        a0, a1 = 2 * math.pi * k / 14, 2 * math.pi * (k + 0.72) / 14
        pts = [(-0.34, 0.32 * math.cos(a0), top + 0.2 + 0.32 * math.sin(a0)), (-0.4, 0.32 * math.cos(a1), top + 0.2 + 0.32 * math.sin(a1)),
               (-0.44, 1.12 * math.cos(a1), top + 0.2 + 1.12 * math.sin(a1)), (-0.32, 1.12 * math.cos(a0), top + 0.2 + 1.12 * math.sin(a0))]
        K.add(blade_col[k % 2], pts, [[0, 1, 2, 3]])
    for r in (0.34, 1.1):
        K.hoop(steel, r, [(0.0, -0.012), (0.0, 0.012), (-0.03, 0.0)], n=14, loc=(-0.37, 0, top + 0.2), rot=(0, math.pi / 2, 0))
    K.tube(steel, [(0.3, 0, top + 0.2), (1.2, 0, top + 0.25)], 0.025, n=3)                    # the tail
    K.prism(lit("#c43d2f"), [(1.0, top - 0.1), (1.9, top - 0.25), (2.1, top + 0.25), (1.9, top + 0.75), (1.0, top + 0.6)], 0.03)
    # The tank: corrugated iron, water to the brim.
    def iron(centre, normal):
        k = int(round(math.atan2(normal.y, normal.x) / (math.pi / 8))) % 2
        return tone("#8c9196", (1.06 if k else 0.92) if abs(normal.z) < 0.5 else 1.1)
    K.lathe(iron, [(1.3, 0.0), (1.3, 1.2), (1.22, 1.2), (1.22, 1.1)], n=16, loc=(2.6, 1.5, 0), caps=(False, False))
    K.lathe("#5f9fbf", [(1.22, 1.1), (0.0, 1.1)], n=16, loc=(2.6, 1.5, 0), caps=(False, False))
    K.tube(steel, [(0.1, 0.1, 0.6), (1.2, 0.8, 1.35), (1.5, 1.0, 1.3)], 0.04, n=4)             # the pipe across to it
    save("windpump")


# ---------------------------------------------------------------- winter

SNOWPINES = [(5.0, 1.6, 4), (5.6, 1.45, 4), (6.8, 1.2, 5)]


def snow_pine(i, far=False):
    height, radius, tiers = SNOWPINES[i]
    col = ["#2e5f47", "#356a4e", "#264f3d"][i % 3]
    if far:
        K.conifer_far(col, height, radius, TRUNK, snow=SNOW)
        return save("snowpine_%d_far" % i)
    K.conifer(col, height, radius, tiers, TRUNK, seed=3400 + i, snow=SNOW)
    save("snowpine_%d" % i)


def snowman():
    K.blob(snow, 0.62, (0, 0, 0.45), subdiv=2, scale=(1, 1, 0.9), lumps=0.04, seed=3700, floor=0)
    K.blob(snow, 0.44, (0, 0, 1.22), subdiv=2, lumps=0.04, seed=3701)
    K.blob(snow, 0.31, (0, 0, 1.82), subdiv=2, lumps=0.03, seed=3702)
    K.lathe(lit("#f08a32"), [(0.055, 0.0), (0.0, 0.3)], n=5, loc=(0, -0.28, 1.82), rot=(math.pi / 2, 0, 0), caps=(False, False))
    coal = [(-0.11, -0.27, 1.93), (0.11, -0.27, 1.93), (0, -0.44, 1.3), (0, -0.44, 1.12), (0, -0.4, 0.95)]
    coal += [(0.16 * math.sin(a), -0.3 + 0.02 * abs(a), 1.74 - 0.05 * math.cos(a * 1.4)) for a in (-0.9, -0.45, 0, 0.45, 0.9)]
    for k, p in enumerate(coal):
        s = 0.045 if k < 5 else 0.028
        K.lathe(BLACK, [(0.0, -s), (s, 0.0), (0.0, s)], n=4, loc=p, rot=(math.pi / 2, 0, 0), caps=(False, False))
    scarf = lit("#c43d2f", top=1.1, side=1.0, under=0.8)
    K.hoop(scarf, 0.26, [(0.07, -0.06), (0.07, 0.06), (-0.04, 0.06), (-0.04, -0.06)], n=8, loc=(0, 0, 1.56))
    K.box(scarf, (0.15, 0.05, 0.45), (0.2, -0.3, 1.33), rot=(0.12, 0.15, 0))
    K.box(lit("#e9d9c0"), (0.15, 0.052, 0.06), (0.225, -0.325, 1.15), rot=(0.12, 0.15, 0))
    hat = dark()
    K.lathe(hat, [(0.3, 2.05), (0.3, 2.08), (0.19, 2.08), (0.2, 2.4), (0.0, 2.4)], n=10, caps=(True, False))
    K.lathe(lit("#c43d2f"), [(0.2, 2.1), (0.2, 2.17)], n=10, caps=(False, False), scale=(1.02, 1.02, 1))
    for s in (-1, 1):  # stick arms, one waving
        hand = (s * 0.95, 0, 1.75 if s > 0 else 1.5)
        K.tube(lit(TRUNK), [(s * 0.36, 0, 1.3), hand], [0.028, 0.018], n=3)
        for dz in (0.14, -0.04):
            K.tube(lit(TRUNK), [(hand[0] - s * 0.14, 0, hand[2] - 0.06), (hand[0] + s * 0.02, 0.08 if dz > 0 else -0.08, hand[2] + dz)],
                   0.012, n=3)
    save("snowman")


def cabin():
    """A log cabin under a thick roof of snow, lamps lit, smoke from the chimney."""
    lx, ly, r, rows = 5.6, 4.4, 0.3, 5
    logs = [lit("#7a5233", top=1.12, side=0.97, under=0.68), lit("#6c4a2e", top=1.12, side=0.97, under=0.68)]
    for k in range(rows):
        z = r + 2 * r * k * 0.93
        for y in (-ly / 2, ly / 2):
            K.tube(logs[0], [(-lx / 2 - 0.45, y, z), (lx / 2 + 0.45, y, z)], r, n=6, caps=(False, False), up=(0, 0, 1))
            for x in (-lx / 2 - 0.45, lx / 2 + 0.45):
                K.lathe(["#c9a27a", "#a9825c"], [(r, 0.0), (r * 0.5, 0.003), (0, 0.005)], n=6, loc=(x, y, z),
                        rot=(0, math.copysign(math.pi / 2, x), 0), caps=(False, False))
        for x in (-lx / 2, lx / 2):
            K.tube(logs[1], [(x, -ly / 2 - 0.45, z + r * 0.93), (x, ly / 2 + 0.45, z + r * 0.93)], r, n=6, caps=(False, False),
                   up=(0, 0, 1))
            for y in (-ly / 2 - 0.45, ly / 2 + 0.45):
                K.lathe(["#c9a27a", "#a9825c"], [(r, 0.0), (r * 0.5, 0.003), (0, 0.005)], n=6, loc=(x, y, z + r * 0.93),
                        rot=(-math.copysign(math.pi / 2, y), 0, 0), caps=(False, False))
    top = 2 * r * rows * 0.93 + r * 0.6
    pitch = math.tan(math.radians(35))
    ridge = top + ly / 2 * pitch
    boards = lit("#6c4a2e", top=1.1, side=0.95, under=0.75)
    with K.group(rot=(0, 0, math.pi / 2)):
        K.prism(boards, [(-ly / 2 - 0.1, top - 0.1), (ly / 2 + 0.1, top - 0.1), (0, ridge)], lx)
        e = ly / 2 + 0.7
        hi, lo = ridge + 0.18, ridge + 0.18 - e * pitch
        K.prism(lit("#5a3a24", top=1.0, side=0.9, under=0.6), [(-e, lo - 0.18), (0, hi - 0.2), (e, lo - 0.18), (e, lo), (0, hi), (-e, lo)],
                lx + 1.1)
        # The snow lying on it: thick, rounded over the eaves.
        K.prism(snow, [(-e - 0.08, lo - 0.1), (-e - 0.02, lo + 0.3), (-e * 0.5, lo + 0.34 + e * 0.5 * pitch), (0, hi + 0.38),
                       (e * 0.5, lo + 0.34 + e * 0.5 * pitch), (e + 0.02, lo + 0.3), (e + 0.08, lo - 0.1), (e, lo), (0, hi), (-e, lo)],
                lx + 1.25)
    rng = random.Random(3800)
    for k in range(9):  # icicles along the front eave
        x = -lx / 2 - 0.3 + k * (lx + 0.6) / 8 + rng.uniform(-0.15, 0.15)
        K.lathe("#dcebf5", [(0.0, -rng.uniform(0.25, 0.6)), (0.05, 0.0)], n=3, loc=(x, -e - 0.02, lo - 0.1), caps=(False, False))
    glow = "#f6c35a"
    for x in (-1.6, 1.6):
        K.window(x, -ly / 2 - r, 1.55, w=0.85, h=0.75, frame="#4a3020", glass=glow)
        K.box(snow, (1.05, 0.2, 0.1), (x, -ly / 2 - r - 0.1, 1.1))
    K.window(lx / 2 + r, 0, 1.55, w=0.85, h=0.75, frame="#4a3020", glass=glow, face=1, along="y")
    K.window(-lx / 2 - r, 0, 1.55, w=0.85, h=0.75, frame="#4a3020", glass=glow, face=-1, along="y")
    door(0, -ly / 2 - r, 0.1, 0.95, 1.85, "#5a3a24", frame="#4a3020")
    K.box(snow, (1.5, 0.7, 0.12), (0, -ly / 2 - r - 0.4, 0.06), skip="z")
    stone = lit("#8b8178", top=1.08, side=0.97, under=0.8)
    cz = ridge + 0.9
    K.box(stone, (0.7, 0.7, cz - top), (1.7, 0.9, (cz + top) / 2), skip="z")
    K.box(snow, (0.84, 0.84, 0.16), (1.7, 0.9, cz + 0.08))
    for k, (dx, dz, s) in enumerate([(0.05, 0.5, 0.22), (0.25, 1.05, 0.3), (0.6, 1.7, 0.4)]):   # smoke
        K.blob(lit("#e4e6ea", top=1.0, side=0.96, under=0.85), s, (1.7 + dx, 0.9, cz + dz), subdiv=1, lumps=0.15, seed=3810 + k)
    for row in range(3):  # firewood under the eaves, snow on top
        for k in range(5 - row):
            y = -1.2 + (k + row * 0.5) * 0.27
            K.tube(tone("#9a6236", rng.uniform(0.85, 1.1)), [(lx / 2 + 0.75, y, 0.14 + row * 0.235), (lx / 2 + 1.75, y, 0.14 + row * 0.235)],
                   0.13, n=5)
    K.box(snow, (1.1, 0.95, 0.1), (lx / 2 + 1.25, -0.65, 0.74), taper=(0.8, 0.5))
    K.blob(snow, 1.3, (-lx / 2 - 0.4, -1.2, -0.25), subdiv=1, scale=(1, 1.4, 0.6), lumps=0.1, seed=3820, floor=0)   # a drift
    save("cabin")


def sledge(far=False):
    red = lit("#c43d2f", top=1.1, side=1.0, under=0.8)
    if far:
        K.box(lit("#b47a45"), (1.1, 0.7, 0.06), (0, 0, 0.3))
        for y in (-0.3, 0.3):
            K.add("#c43d2f", [(-0.6, y, 0), (0.6, y, 0), (0.8, y, 0.3), (-0.5, y, 0.28)], [[0, 1, 2, 3]])
        return save("sledge_far")
    runner = [(-0.65, 0.0), (0.55, 0.0), (0.72, 0.06), (0.82, 0.2), (0.8, 0.31), (0.74, 0.3), (0.74, 0.2), (0.66, 0.1), (0.52, 0.05),
              (-0.65, 0.05)]
    for y in (-0.3, 0.3):
        K.prism(red, runner, 0.05, loc=(0, y, 0))
        for x in (-0.42, 0.3):
            K.box(lit("#9a6236"), (0.05, 0.05, 0.23), (x, y, 0.165), skip="zZ")
    for k, x in enumerate((-0.5, -0.25, 0.0, 0.25, 0.5)):
        K.box(lit(["#b47a45", "#c08850"][k % 2], top=1.08, side=0.95, under=0.75), (0.2, 0.74, 0.04), (x, 0, 0.3), skip="z")
    K.tube("#d9cfb8", [(0.78, -0.3, 0.28), (1.0, 0, 0.08), (0.78, 0.3, 0.28)], 0.012, n=3, caps=(False, False))   # the rope
    save("sledge")


# ---------------------------------------------------------------- coast

FRONDS = ["#3f8f3c", "#4ea245", "#367d36"]


def frond(col, root, az, length, rise, droop, width, segs=3):
    """A palm frond: a spine arching out and down, a leaf folded along it."""
    root = Vector(root)
    d, side = Vector((math.cos(az), math.sin(az), 0)), Vector((-math.sin(az), math.cos(az), 0))
    spine, left, right = [], [], []
    for k in range(segs + 1):
        t = k / segs
        p = root + d * (length * t) + Vector((0, 0, 2 * rise * t - (2 * rise + droop) * t * t))
        w = width * math.sin(math.pi * (0.12 + 0.88 * t))
        sag = Vector((0, 0, -0.45 * w))
        spine.append(p), left.append(p + side * w + sag), right.append(p - side * w + sag)
    n = segs + 1
    verts = spine + left + right
    faces = []
    for k in range(segs):
        if k == segs - 1:
            faces += [[k, k + 1, n + k], [k, 2 * n + k, k + 1]]
        else:
            faces += [[k, k + 1, n + k + 1, n + k], [k, 2 * n + k, 2 * n + k + 1, k + 1]]
    K.add(lambda c, nrm: tone(col, 1.06 if nrm.dot(side) > 0 else 0.86), verts, faces)


def palm(i, far=False):
    """A palm leaning out over the beach."""
    rng = random.Random(3900 + i)
    lean = 0.12 + 0.08 * i
    h = 6.4
    pts = [(lean * (h * k / 6) ** 2 * 0.15, 0, h * k / 6) for k in range(7)]
    top = Vector(pts[-1])
    if far:
        K.tube("#8a6a48", [pts[0], pts[3], pts[6]], [0.17, 0.13, 0.1], n=3, caps=(False, False))
        for k in range(6):
            a = k * math.pi / 3 + 0.3
            d = Vector((math.cos(a), math.sin(a), 0))
            s = Vector((-d.y, d.x, 0)) * 0.42
            mid = top + d * 1.2 + Vector((0, 0, 0.35))
            K.add(tone(FRONDS[k % 3], 0.95), [top, mid + s, top + d * 2.35 + Vector((0, 0, -0.85)), mid - s], [[0, 1, 2], [0, 2, 3]])
        return save("palm_%d_far" % i)
    bark = [lit(c, top=1.1, side=1.0, under=0.75) for c in ("#8a6a48", "#9c7a55")]
    K.tube([bark[k % 2] for k in range(6)], pts, [0.2, 0.15, 0.145, 0.13, 0.125, 0.11, 0.13], n=5, caps=(False, False))
    K.lathe(bark[0], [(0.3, -0.05), (0.19, 0.25)], n=5, caps=(False, False))
    for k in range(9):
        a = k * 2 * math.pi / 9 + rng.uniform(-0.2, 0.2)
        up = k % 3 == 0  # every third stands higher
        frond(FRONDS[k % 3], top, a, 2.5 if not up else 2.0, 0.75 if up else 0.3, 1.0 if not up else 0.2, 0.36)
    for k in range(3):  # coconuts
        a = k * 2.1 + 0.4
        K.lathe(lit("#6b4a2b", top=1.2), [(0.0, -0.12), (0.12, 0.0), (0.0, 0.1)], n=4,
                loc=(top.x + 0.16 * math.cos(a), 0.16 * math.sin(a), top.z - 0.14), caps=(False, False))
    save("palm_%d" % i)


def lighthouse():
    """A red and white lighthouse with the keeper's cottage at its foot."""
    white = lit(WHITE, top=1.0, side=0.97, under=0.82)
    red = lit(RED, top=1.06, side=0.98, under=0.8)
    stone = lit("#8b8178", top=1.08, side=0.97, under=0.8)
    h, bands = 12.0, 6
    K.lathe(stone, [(2.0, 0.0), (1.9, 0.5), (1.75, 0.5)], n=12, caps=(False, False))
    prof = [(1.7 - 0.72 * k / bands, 0.5 + (h - 0.5) * k / bands) for k in range(bands + 1)]
    K.lathe(lambda c, n: (red if int((c.z - 0.5) / ((h - 0.5) / bands)) % 2 else white)(c, n), prof, n=12, caps=(False, False))
    iron = dark()
    K.lathe(iron, [(1.0, h - 0.25), (1.45, h), (1.45, h + 0.1), (0.0, h + 0.1)], n=12, caps=(False, False))    # the gallery
    K.hoop(iron, 1.42, [(0.0, -0.02), (0.0, 0.02), (-0.04, 0.02), (-0.04, -0.02)], n=12, loc=(0, 0, h + 0.75))
    for k in range(12):
        a = 2 * math.pi * k / 12
        K.tube(iron, [(1.4 * math.cos(a), 1.4 * math.sin(a), h + 0.1), (1.4 * math.cos(a), 1.4 * math.sin(a), h + 0.75)], 0.02, n=3,
               caps=(False, False))
    K.lathe(white, [(0.8, h + 0.1), (0.8, h + 0.45)], n=8, caps=(False, False))
    K.lathe(lambda c, n: "#fff3b8" if c.z < h + 1.5 else iron(c, n), [(0.78, h + 0.45), (0.78, h + 1.55), (0.84, h + 1.55), (0.84, h + 1.65)],
            n=8, caps=(False, False))                                                                         # the lamp room
    for k in range(8):
        a = 2 * math.pi * k / 8
        K.tube(iron, [(0.79 * math.cos(a), 0.79 * math.sin(a), h + 0.45), (0.79 * math.cos(a), 0.79 * math.sin(a), h + 1.55)], 0.025,
               n=3, caps=(False, False))
    K.lathe(red, [(0.95, h + 1.6), (0.6, h + 2.2), (0.12, h + 2.6), (0.0, h + 2.62)], n=8, caps=(False, False))
    K.tube(iron, [(0, 0, h + 2.6), (0, 0, h + 3.2)], [0.03, 0.01], n=3)
    K.blob(iron, 0.1, (0, 0, h + 2.72), subdiv=0)
    for k, (a, z) in enumerate([(-1.57, 3.2), (-0.6, 5.6), (-2.3, 8.0), (-1.2, 10.2)]):                      # windows up the tower
        r = 1.7 - 0.72 * (z - 0.5) / (h - 0.5)
        K.box(WINDOW, (0.34, 0.1, 0.6), (r * math.cos(a), r * math.sin(a), z), rot=(0, 0, a + math.pi / 2))
        K.box(white, (0.46, 0.08, 0.08), (r * math.cos(a), r * math.sin(a), z - 0.36), rot=(0, 0, a + math.pi / 2))
    door(0, -1.72, 0.5, 0.8, 1.7, "#3f6fa8", frame=WHITE)
    K.box(stone, (1.2, 0.8, 0.5), (0, -2.1, 0.25), skip="z")
    with K.group(loc=(3.6, 0.6, 0)):  # the keeper's cottage
        K.box(stone, (4.0, 3.2, 0.3), (0, 0, 0.15), skip="z")
        ridge = K.gable_house(white, lit("#3a4a5a", top=1.1, side=0.92, under=0.6), (3.8, 3.0), 2.2, 38, eave=0.3, verge=0.25,
                              roof_thick=0.16, base=0.3)
        door(0.9, -1.5, 0.3, 0.8, 1.7, "#3f6fa8")
        K.window(-0.7, -1.5, 1.45, w=0.8, h=0.8, shutters="#3f6fa8")
        K.window(1.9, 0, 1.45, w=0.8, h=0.8, face=1, along="y")
        chimney(-1.2, 0, 2.5, ridge + 0.5, white, size=0.5)
    save("lighthouse")


def beach_hut(i):
    """A striped beach hut on its deck, the gable and doors to the road."""
    a, b = [("#e5534b", WHITE), ("#3f8fd0", WHITE), ("#f2c230", "#3f8fd0"), ("#5cb37a", WHITE)][i]
    w, d, base, wall, peak = 2.1, 2.2, 0.4, 2.0, 0.75
    deck = lit("#c9a77a", top=1.08, side=0.95, under=0.7)
    K.box(deck, (w + 0.5, d + 1.1, 0.12), (0, -0.4, base - 0.06))
    for x in (-1.1, 1.1):
        for y in (-1.8, 0.95):
            K.box(lit("#8a6a48"), (0.12, 0.12, base - 0.1), (x, y, (base - 0.1) / 2), skip="zZ")
    K.box(deck, (1.0, 0.3, 0.1), (0, -2.1, base - 0.24))                                          # a step
    n = 6
    for k in range(n):  # the planks, striped
        x0, x1 = -w / 2 + w * k / n, -w / 2 + w * (k + 1) / n
        z0, z1 = base + wall + peak * (1 - abs(x0) / (w / 2)), base + wall + peak * (1 - abs(x1) / (w / 2))
        K.prism(lit([a, b][k % 2], top=1.04, side=0.98, under=0.82), [(x0, base), (x1, base), (x1, z1), (x0, z0)], d)
    roof = lit(b if b != WHITE else "#e9e6df", top=1.0, side=0.93, under=0.7)
    e, t = w / 2 + 0.22, 0.09
    slope = peak / (w / 2)
    top = base + wall + peak
    K.prism(roof, [(-e, top - e * slope), (0, top), (e, top - e * slope), (e, top - e * slope + t), (0, top + t * 1.3), (-e, top - e * slope + t)],
            d + 0.4)
    K.prism(lit(a), [(-e, top - e * slope - 0.1), (0, top - 0.1), (e, top - e * slope - 0.1), (e, top - e * slope), (0, top), (-e, top - e * slope)],
            0.05, loc=(0, -d / 2 - 0.2, 0))                                                         # bargeboard
    K.lathe(lit(a), [(0.07, 0.0), (0.0, 0.3)], n=4, loc=(0, -d / 2 - 0.2, top + 0.08), caps=(False, False))
    y = -d / 2
    K.box(lit(WHITE), (1.2, 0.04, 1.75), (0, y - 0.02, base + 0.875), skip="Yz")                   # the doors
    for s in (-1, 1):
        K.box(lit(a, top=1.04, side=0.98, under=0.82), (0.5, 0.04, 1.6), (s * 0.27, y - 0.05, base + 0.84), skip="Yz")
        K.box(WINDOW, (0.26, 0.03, 0.3), (s * 0.27, y - 0.075, base + 1.3), skip="Y")
        K.box(YELLOW, (0.04, 0.04, 0.1), (s * 0.06, y - 0.09, base + 0.85))
    if i % 2 == 0:  # a lifebelt on the gable
        K.hoop(lambda c, nrm: RED if int(math.atan2(c.z - (base + 2.25), c.x) * 2 / math.pi + 4.5) % 2 else WHITE, 0.2,
               [(0.06, -0.035), (0.06, 0.035), (-0.06, 0.035), (-0.06, -0.035)], n=8, loc=(0, y - 0.05, base + 2.25),
               rot=(math.pi / 2, 0, 0))
    else:  # a bucket and spade on the deck
        K.lathe(lit(RED), [(0.1, 0.0), (0.14, 0.25)], n=6, loc=(0.85, -1.6, base), caps=(True, False))
        K.tube(lit(YELLOW), [(0.6, -1.7, base), (0.68, -1.45, base + 0.45)], 0.018, n=3)
        K.box(lit(YELLOW), (0.12, 0.03, 0.16), (0.6, -1.7, base + 0.08), rot=(-0.3, 0, 0))
    save("beachhut_%d" % i)


def sailboat(i):
    """A little sloop under sail. It floats: the waterline is at z = 0."""
    hull_c = [WHITE, "#3f6fa8"][i % 2]
    sail_c = [WHITE, "#e5534b"][i % 2]
    hull = lit(hull_c, top=1.0, side=0.97, under=0.8)
    wood = lit("#c9a77a", top=1.05, side=0.95, under=0.75)

    def paint(centre, normal):
        if normal.z > 0.75:
            return wood(centre, normal)
        if centre.z < 0.03:
            return tone("#8a3a2e", 0.9)                         # antifouling below the waterline
        if centre.z > 0.3:
            return tone([RED, WHITE][i % 2], 0.97)              # a stripe under the gunwale
        return hull(centre, normal)
    stations = [(-1.7, 0.42, 0.3), (-1.2, 0.56, 0.38), (-0.2, 0.62, 0.42), (0.9, 0.5, 0.4), (1.6, 0.26, 0.3)]
    rings = []
    for x, beam, depth in stations:
        sheer = 0.42 + 0.1 * (x / 1.7) ** 2
        rings.append([Vector((x, -beam, sheer)), Vector((x, -beam * 0.8, sheer - 0.38)), Vector((x, 0, -depth)),
                      Vector((x, beam * 0.8, sheer - 0.38)), Vector((x, beam, sheer))])
    rings.append([Vector((2.15, 0, 0.56))])
    K.loft(paint, rings, caps=(True, False))
    K.box(lit(hull_c), (0.9, 0.6, 0.22), (0.55, 0, 0.55), taper=(0.85, 0.8))                       # the cabin top
    K.tube(wood, [(0.25, 0, 0.3), (0.25, 0, 5.0)], [0.05, 0.03], n=5)
    K.tube(wood, [(0.25, 0, 0.9), (-1.75, 0.1, 0.95)], 0.035, n=4)
    K.tube(wood, [(-1.75, 0, 0.5), (-1.3, 0, 0.62)], 0.02, n=3)                                    # tiller
    cloth = [tone(sail_c, 1.0), tone(sail_c, 0.93)]
    mast, clew, head = Vector((0.2, 0, 1.0)), Vector((-1.7, 0.1, 1.02)), Vector((0.22, 0, 4.85))
    for k in range(4):  # the mainsail in panels, bellied a little
        t0, t1 = k / 4, (k + 1) / 4
        a0, a1 = mast.lerp(head, t0), mast.lerp(head, t1)
        b0, b1 = clew.lerp(head, t0), clew.lerp(head, t1)
        belly = Vector((0, 0.16, 0))
        K.add(cloth[k % 2], [a0, (a0 + b0) / 2 + belly * (1 - t0), b0, b1, (a1 + b1) / 2 + belly * (1 - t1), a1],
              [[0, 1, 4, 5], [1, 2, 3, 4]])
    K.add(tone(sail_c, 0.97), [(2.1, 0, 0.62), (0.3, 0, 4.2), (0.45, 0.22, 0.75)], [[0, 1, 2]])   # the jib
    K.add(tone(sail_c, 0.9), [(2.1, 0, 0.62), (0.45, 0.22, 0.75), (1.0, 0.2, 2.0)], [[0, 1, 2]])
    K.add(RED, [(0.25, 0, 5.0), (0.25, 0, 4.82), (-0.2, 0.03, 4.9)], [[0, 1, 2]])                 # pennant
    save("boat_%d" % i)


def parasol(i):
    """A beach parasol with a towel, a ball and a bucket under it."""
    a, b = [("#e5534b", WHITE), ("#3f8fd0", "#f2c230")][i]
    K.tube(lit(WHITE), [(0, 0, 0), (0.05, 0, 2.3)], 0.03, n=4)

    def panels(centre, normal):
        k = int(math.atan2(centre.y, centre.x - 0.05) * 4 / math.pi + 8) % 2
        return tone([a, b][k], 1.0 if normal.z > 0 else 0.8)
    with K.group(loc=(0.05, 0, 0), rot=(0, 0.12, 0)):
        K.lathe(panels, [(1.35, 1.88), (0.75, 2.2), (0.0, 2.36)], n=8, caps=(False, False))
        K.lathe(lambda c, n: tone([b, a][int(math.atan2(c.y, c.x) * 4 / math.pi + 8) % 2], 0.9), [(1.35, 1.74), (1.35, 1.88)], n=8,
                caps=(False, False))                                                               # the valance
        K.lathe(lit(a), [(0.05, 2.34), (0.0, 2.46)], n=4, caps=(False, False))
    with K.group(loc=(0.95, -0.4, 0), rot=(0, 0, 0.3)):  # a striped towel
        for k in range(5):
            K.box([a, WHITE][k % 2] if b != WHITE else [a, b][k % 2], (0.34, 0.75, 0.03), (-0.68 + 0.34 * k, 0, 0.015), skip="z" + ("xX" if 0 < k < 4 else ""))
    K.blob(lambda c, n: [WHITE, RED, "#3f8fd0", YELLOW][int(math.atan2(n.y, n.x) * 2 / math.pi + 4) % 4], 0.19, (-0.6, -0.7, 0.19),
           subdiv=2)                                                                               # a beach ball
    K.lathe(lit(b if b != WHITE else YELLOW), [(0.1, 0.0), (0.14, 0.24)], n=6, loc=(-0.5, 0.6, 0), caps=(True, False))
    save("parasol_%d" % i)


def marram(far=False):
    """A tuft of dune grass, bent by the wind."""
    rng = random.Random(4000)
    cols = ["#b9b46a", "#9fa65a", "#c8c07c"]
    n = 6 if far else 16
    for k in range(n):
        a, d = rng.uniform(0, 6.28), rng.uniform(0.02, 0.3)
        x, y = d * math.cos(a), d * math.sin(a)
        hgt = rng.uniform(0.5, 0.95)
        tip = (x * 2.4 + 0.25, y * 2.4, hgt)
        if far:
            K.add(cols[k % 3], [(x - 0.07, y, 0), (x + 0.07, y, 0), tip], [[0, 1, 2]])
        else:
            blade(tone(cols[k % 3], rng.uniform(0.9, 1.08)), (x, y, 0), tip, 0.07, bend=(-0.06, 0, 0.1))
    save("marram" + ("_far" if far else ""))


# ---------------------------------------------------------------- tuscan farmland

CYPRESS = ["#2f5a35", "#355f3a"]


def cypress(i, far=False):
    """A tall dark cypress, a flame of a tree."""
    h = 7.2 + 1.5 * i
    col = CYPRESS[i]
    shape = [(0.3, 0.05), (0.68, 0.16), (0.8, 0.34), (0.74, 0.55), (0.56, 0.74), (0.3, 0.9), (0.0, 1.0)]
    if far:
        K.tube(tone(TRUNK, 0.9), [(0, 0, 0), (0, 0, 0.6)], 0.11, n=3, caps=(False, False))
        K.lathe(lit(col, top=1.1, under=0.8), [(0.3, 0.45), (0.85, h * 0.34), (0.55, h * 0.76), (0.0, h + 0.4)], n=4, caps=(False, False))
        return save("cypress_%d_far" % i)
    rng = random.Random(4100 + i)
    K.tube(lit(TRUNK), [(0, 0, 0), (0, 0, 0.8)], [0.16, 0.12], n=5, caps=(False, False))
    rings = []
    for k, (r, t) in enumerate(shape):
        z = 0.4 + (h + 0.1) * t
        if r == 0:
            rings.append([Vector((rng.uniform(-0.05, 0.05), 0, z))])
            continue
        phase = k * 0.45
        rings.append([Vector((r * rng.uniform(0.85, 1.12) * math.cos(phase + 2 * math.pi * j / 7),
                              r * rng.uniform(0.85, 1.12) * math.sin(phase + 2 * math.pi * j / 7), z + rng.uniform(-0.15, 0.15)))
                      for j in range(7)])
    K.loft(dappled([col, tone(col, 0.9), tone(col, 1.1)], 4150 + i, top=1.15, under=0.7), rings, caps=(True, False))
    save("cypress_%d" % i)


OLIVE = ["#8b9a6a", "#9ca97a", "#7c8c5e"]


def olive(i, far=False):
    """An old olive: a twisted grey trunk, silver-green leaves."""
    rng = random.Random(4200 + i)
    crowns = [(rng.uniform(-0.6, 0.8), rng.uniform(-0.5, 0.5), rng.uniform(1.9, 2.4), rng.uniform(0.62, 0.85)) for _ in range(4)]
    crowns[0] = (0.1, 0.0, 2.3, 0.95)
    if far:
        K.tube(tone(BARK_GREY, 0.9), [(0, 0, 0), (0.15, 0.05, 1.5)], [0.2, 0.12], n=3, caps=(False, False))
        K.blob(lit(OLIVE[i], top=1.08, under=0.9), 1.3, (0.1, 0, 2.2), subdiv=1, scale=(1.2, 1.1, 0.7), lumps=0.1, seed=4300 + i)
        return save("olive_%d_far" % i)
    bark = lit(BARK_GREY, top=1.1, side=0.97, under=0.75)
    K.tube(bark, [(0, 0, 0), (-0.06, 0.04, 0.45), (0.2, 0.1, 1.0)], [(0.3, 0.24), (0.2, 0.17), (0.16, 0.14)], n=6, caps=(False, False),
           up=(1, 0, 0))
    K.tube(bark, [(0.2, 0.1, 0.95), (-0.1, 0.25, 1.35), (-0.35, 0.3, 1.8)], [0.12, 0.09, 0.05], n=4, caps=(False, False))
    K.tube(bark, [(0.2, 0.1, 0.95), (0.5, -0.1, 1.4), (0.7, -0.2, 1.85)], [0.12, 0.09, 0.05], n=4, caps=(False, False))
    for k, (x, y, z, r) in enumerate(crowns):
        # Olive leaves are silver underneath, so the shade is light.
        K.blob(dappled(OLIVE, 4310 + 10 * i + k, top=1.1, under=0.92), r, (x, y, z), subdiv=2 if k == 0 else 1, scale=(1.25, 1.2, 0.72),
               lumps=0.13, seed=4320 + 10 * i + k)
    save("olive_%d" % i)


def vines():
    """A 6 m row of vines on posts and wire, along X, the grapes ripe."""
    post = lit("#8a6a48", top=1.1, side=0.97, under=0.75)
    for x in (-3.0, 0.0, 3.0):
        K.box(post, (0.09, 0.09, 1.55), (x, 0, 0.775), skip="z")
    for z in (0.85, 1.3):
        K.tube(GREY, [(-3, 0, z), (3, 0, z)], 0.008, n=3, caps=(False, False))
    leaves = ["#5d8a3a", "#6c9a40", "#4f7d34", "#7a9a3a"]
    rng = random.Random(4400)
    for k in range(5):
        x = -2.4 + 1.2 * k
        K.tube(lit("#5a4030"), [(x, 0, 0), (x + 0.05, 0.03, 0.45), (x - 0.03, 0, 0.9)], [0.055, 0.04, 0.03], n=4, caps=(False, False))
        for s in (-1, 1):
            K.blob(dappled(leaves, 4410 + 2 * k + s, top=1.1, under=0.78), 0.4, (x + s * 0.3, rng.uniform(-0.05, 0.05), 1.12 + rng.uniform(-0.06, 0.06)),
                   subdiv=1, scale=(1.05, 0.62, 0.8), lumps=0.16, seed=4420 + 2 * k + s)
        for s in (-1, 1):  # bunches hanging either side
            if (k + s) % 3:
                K.lathe(lit("#5a2c4a", top=1.3, side=1.0, under=0.8), [(0.0, -0.2), (0.075, -0.04), (0.05, 0.03)], n=4,
                        loc=(x + s * 0.22, -0.2 * s, 0.9), caps=(False, True))
    save("vines")


def haybale(i, far=False):
    straw = "#d8b860"
    if i == 0:  # a round bale lying where the baler dropped it
        if far:
            K.tube(lit(straw), [(0, -0.65, 0.75), (0, 0.65, 0.75)], 0.75, n=6)
            return save("haybale_0_far")
        K.tube(lambda c, n: tone(straw, (1.05 if int(math.atan2(n.z, n.x) * 6 / math.pi + 12) % 2 else 0.95) * (1.06 if n.z > 0.3 else 0.9 if n.z < -0.3 else 1)),
               [(0, -0.65, 0.75), (0, 0.65, 0.75)], 0.75, n=12, caps=(False, False), up=(0, 0, 1))
        for s in (-1, 1):
            K.lathe([tone(straw, 0.95), tone(straw, 0.84), tone(straw, 0.74)], [(0.75, 0.0), (0.5, 0.01), (0.22, 0.02), (0.0, 0.025)], n=12,
                    loc=(0, s * 0.65, 0.75), rot=(-s * math.pi / 2, 0, 0), caps=(False, False))
        return save("haybale_0")
    if far:
        K.box(lit("#dcc06a", top=1.06, side=0.96, under=0.75), (2.1, 0.5, 0.5), (0, 0, 0.25), skip="z")
        K.box(lit(tone("#dcc06a", 1.05), top=1.06, side=0.96, under=0.75), (1.0, 0.5, 0.5), (0, 0, 0.75))
        return save("haybale_1_far")
    spots = [(-0.55, 0, 0.25, 0.0), (0.55, 0.03, 0.25, 0.05), (0, 0, 0.75, -0.08)]
    for k, (x, y, z, turn) in enumerate(spots):  # a little stack of square ones
        c = tone("#dcc06a", [1.0, 0.94, 1.05][k])
        K.box(lit(c, top=1.06, side=0.96, under=0.75), (1.0, 0.5, 0.5), (x, y, z), rot=(0, 0, turn), skip="z" if z < 0.5 else "")
        for dx in (-0.25, 0.25):  # baling twine
            if True:
                K.box("#4a6fa0", (0.025, 0.51, 0.51), (x + dx * math.cos(turn), y + dx * math.sin(turn), z), rot=(0, 0, turn), skip="xXz")
    save("haybale_1")


def farmhouse():
    """A Tuscan farmhouse: warm stone, terracotta roofs, a tower, a pergola in the shade."""
    stone = lit("#e0c9a0", top=1.04, side=0.98, under=0.84)
    tile = lit("#c0603a", top=1.08, side=0.94, under=0.62)
    green = "#6e8a4f"
    ridge = K.gable_house(stone, tile, (7.0, 5.0), 3.7, 20, eave=0.45, verge=0.35, roof_thick=0.18)
    K.box(tone("#c0603a", 0.82), (7.74, 0.3, 0.12), (0, 0, ridge + 0.2))
    for k in range(13):  # the rows of tiles, as lines down the roof
        x = -3.6 + 0.6 * k
        for s in (-1, 1):
            if s > 0 and x > 1.0:
                continue  # the tower stands here
            K.box(tone("#c0603a", 0.84), (0.07, 3.0, 0.03), (x, s * 1.45, ridge + 0.19 - 1.45 * math.tan(math.radians(20))),
                  rot=(-s * math.radians(20), 0, 0), skip="z")
    with K.group(loc=(2.5, 0.9, 0)):  # the tower
        K.box(stone, (2.7, 2.7, 6.3), (0, 0, 3.15), skip="z")
        K.lathe(tile, [(2.35, 6.2), (0.0, 7.15)], n=4, phase=math.pi / 4, caps=(True, False))
        K.lathe(tile, [(0.12, 7.1), (0.0, 7.4)], n=4, caps=(False, False))
        for a, (dx, dy) in enumerate([(0, -1), (1, 0), (0, 1), (-1, 0)]):
            if dy:
                K.window(0, dy * 1.35, 5.3, w=0.55, h=0.8, face=dy, frame="#cbb48c", shutters=None)
            else:
                K.window(dx * 1.35, 0, 5.3, w=0.55, h=0.8, face=dx, along="y", frame="#cbb48c")
        K.window(0, -1.35, 2.5, w=0.7, h=1.0, frame="#cbb48c", shutters=green)
    for x in (-2.6, -1.1):
        K.window(x, -2.5, 2.55, w=0.7, h=1.0, frame="#cbb48c", shutters=green)
        K.window(x, 2.5, 2.55, w=0.7, h=1.0, frame="#cbb48c", shutters=green, face=1)
    K.window(-2.6, -2.5, 1.0, w=0.7, h=0.8, frame="#cbb48c", shutters=green)
    K.window(-3.5, 0, 2.55, w=0.7, h=1.0, frame="#cbb48c", shutters=green, face=-1, along="y")
    # The door under a round arch.
    arch = [(-0.6, 0.0), (0.6, 0.0), (0.6, 1.5)] + [(0.6 * math.cos(a), 1.5 + 0.6 * math.sin(a)) for a in
                                                     (math.pi * k / 6 for k in range(1, 6))] + [(-0.6, 1.5)]
    K.prism(lit("#cbb48c"), [(x * 1.2, z * 1.06) for x, z in arch], 0.1, loc=(-0.9, -2.5, 0))
    K.prism(lit("#6b4a32"), arch, 0.1, loc=(-0.9, -2.54, 0))
    K.box(YELLOW, (0.06, 0.05, 0.06), (-0.7, -2.61, 1.0))
    chimney(-2.2, 0.8, 4.2, ridge + 0.5, stone, size=0.55)
    # A pergola along the front, vines over it.
    wood = lit("#7a5a3c", top=1.15, side=1.0, under=0.8)
    for x in (0.2, 2.0, 3.8):
        K.box(wood, (0.12, 0.12, 2.3), (x, -4.2, 1.15), skip="zZ")
        K.box(wood, (0.1, 1.9, 0.1), (x, -3.35, 2.35))
    K.box(wood, (3.9, 0.1, 0.1), (2.0, -4.2, 2.3))
    leaves = ["#5d8a3a", "#6c9a40", "#4f7d34"]
    for k in range(4):
        K.blob(dappled(leaves, 4500 + k, under=0.75), 0.75, (0.5 + 1.0 * k, -3.4 + 0.2 * (k % 2), 2.5), subdiv=1, scale=(1, 1.3, 0.3),
               lumps=0.2, seed=4510 + k)
    for k, x in enumerate((-3.0, -2.35, -1.75)):  # pots of geraniums
        K.lathe(lit("#b4613c"), [(0.13, 0.0), (0.2, 0.36), (0.22, 0.4)], n=6, loc=(x, -2.95, 0), caps=(False, False))
        K.blob(dappled(["#d8433b", "#e2484a", "#5d8a3a"], 4520 + k), 0.24, (x, -2.95, 0.52), subdiv=1, lumps=0.15, seed=4530 + k)
    save("farmhouse")


def sheep():
    """A black-faced sheep, grazing head up, facing +X."""
    wool = lit("#f1ede4", top=1.0, side=0.95, under=0.78)
    black = dark("#2c2a2c")
    K.blob(wool, 0.56, (0, 0, 0.78), subdiv=2, scale=(1.3, 0.88, 0.8), lumps=0.09, seed=4600)
    K.blob(wool, 0.2, (0.62, 0, 1.13), subdiv=1, scale=(1.0, 1.0, 0.8), lumps=0.1, seed=4601)      # the wool on its head
    K.tube(black, [(0.6, 0, 1.08), (0.78, 0, 1.02), (0.95, 0, 0.93)], [(0.14, 0.13), (0.12, 0.115), (0.07, 0.075)], n=6, up=(0, 0, 1))
    for s in (-1, 1):
        K.add(tone("#2c2a2c", 1.3), [(0.66, s * 0.1, 1.1), (0.62, s * 0.27, 1.07), (0.7, s * 0.2, 1.02)], [[0, 1, 2]])   # ears
        K.box("#d9c7a5", (0.02, 0.012, 0.025), (0.84, s * 0.1, 1.04))
        for x in (-0.42, 0.4):
            K.tube(black, [(x, s * 0.2, 0.5), (x + 0.01, s * 0.2, 0.0)], [0.055, 0.04], n=4, caps=(False, True))
    K.blob(wool, 0.12, (-0.74, 0, 0.82), subdiv=1, scale=(1, 1, 1.2), lumps=0.1, seed=4602)        # tail
    save("sheep")


# ---------------------------------------------------------------- moorland

HEATHER = ["#643e68", "#734876", "#7e527e", "#6a445e"]


def heather(i, far=False):
    """A clump of heather: brown and green below, purple with flower on top."""
    def bloom(seed):
        rng = random.Random(seed)

        def fn(centre, normal):
            if normal.z > 0.4:
                return tone(rng.choice(HEATHER), 1.0 if normal.z > 0.7 else 0.9)
            return rng.choice(["#6f5a3e", "#5f6a3e", "#66603c"])
        return fn
    if far:
        K.blob(bloom(4700 + i), 0.72, (0, 0, 0.05), subdiv=1, scale=(1.25, 1.2, 0.5), lumps=0.12, seed=4710 + i, floor=0)
        return save("heather_%d_far" % i)
    rng = random.Random(4720 + i)
    for k in range(5):
        r = rng.uniform(0.32, 0.55)
        x, y = rng.uniform(-0.65, 0.65), rng.uniform(-0.65, 0.65)
        K.blob(bloom(4730 + 10 * i + k), r, (x, y, r * 0.22), subdiv=1, scale=(1.2, 1.2, 0.75), lumps=0.22, seed=4740 + 10 * i + k,
               floor=0)
        for _ in range(4):  # spikes of flower standing up out of it
            a, d = rng.uniform(0, 6.28), rng.uniform(0, r * 0.9)
            K.lathe(tone(HEATHER[(k + i) % 4], 1.15), [(0.06, 0.0), (0.0, 0.3)], n=3,
                    loc=(x + d * math.cos(a), y + d * math.sin(a), r * (0.72 - 0.3 * d / r)), caps=(False, False))
    save("heather_%d" % i)


def stone_wall():
    """A 4 m length of dry-stone wall, along X: two courses and the coping stones on edge."""
    rng = random.Random(4900)
    cols = ["#9a958c", "#857f77", "#aaa59b", "#78736b"]
    for row in range(2):
        x = -2.0
        while x < 2.0 - 1e-6:
            w = min(rng.uniform(0.55, 0.95), 2.0 - x)
            if 2.0 - (x + w) < 0.3:
                w = 2.0 - x
            d = 0.6 - 0.09 * row + rng.uniform(-0.03, 0.03)
            c = lit(tone(cols[rng.randrange(4)], rng.uniform(0.95, 1.05)), top=1.1, side=0.97, under=0.7)
            K.box(c, (w - 0.025, d, 0.42), (x + w / 2, rng.uniform(-0.015, 0.015), 0.21 + 0.42 * row), taper=(0.97, 0.94),
                  skip="z" if row == 0 else "")
            x += w
    for k in range(9):  # the coping
        c = lit(cols[k % 4], top=1.12, side=0.97, under=0.7)
        K.box(c, (0.36, 0.44, 0.3), (-1.78 + 0.445 * k, 0, 0.97 + rng.uniform(-0.02, 0.03)), rot=(0, rng.uniform(-0.3, 0.3), 0),
              taper=(0.75, 0.8), skip="z")
    save("wall")


def standing_stone(i):
    """A weathered standing stone, lichen on its sunny side. It is set a
    little into the ground, so it can stand on a slope."""
    rng = random.Random(5000 + i)
    h = 2.5 + 0.8 * i
    col = ["#8f8c86", "#7b7872"][i]
    base = lit(col, top=1.12, side=0.97, under=0.7)

    spots = random.Random(5050 + i)

    def lichen(centre, normal):
        if normal.y < -0.2 and normal.z > -0.3 and spots.random() < 0.3:
            return tone("#a9b86a", 0.95)
        if normal.z > 0.5 and centre.z > h * 0.6:
            return tone("#c9c7b8", 1.0)
        return base(centre, normal)
    lean = (rng.uniform(-0.12, 0.12), rng.uniform(-0.06, 0.06))
    rings = []
    for k, t in enumerate((0.0, 0.16, 0.34, 0.52, 0.7, 0.86, 0.95, 1.0)):
        z = -0.28 + (h + 0.28) * t
        wx, wy = 0.5 * (1 - 0.3 * t) * (0.55 if t == 1.0 else 1), 0.28 * (1 - 0.25 * t) * (0.6 if t == 1.0 else 1)
        cx, cy = lean[0] * z, lean[1] * z
        pts = [(wx, -wy * 0.6), (wx * 0.75, wy), (-wx * 0.7, wy), (-wx, wy * 0.2), (-wx * 0.6, -wy)]
        rings.append([Vector((cx + px * rng.uniform(0.88, 1.1), cy + py * rng.uniform(0.88, 1.1), z + (rng.uniform(-0.12, 0.12) if 0 < t else 0)))
                      for px, py in pts])
    K.loft(lichen, rings, caps=(False, True))
    save("standing_stone_%d" % i)


def hawthorn(i, far=False):
    """A small tree bent by the wind, its crown streaming away downwind (+X)."""
    lean = 1.0 + 0.4 * i
    leaves = [["#5e7d3c", "#6b8a44", "#52703a"], ["#7a9a4c", "#6b8a44", "#86a352"]][i]
    if far:
        K.tube(tone("#5a4a3c", 0.9), [(0, 0, 0), (lean * 0.9, 0, 1.75)], [0.14, 0.07], n=3, caps=(False, False))
        K.blob(lit(leaves[0], top=1.08, under=0.8), 1.0, (lean * 1.15, 0.05, 2.0), subdiv=1, scale=(1.7, 1.0, 0.55), lumps=0.1, seed=5300 + i)
        return save("hawthorn_%d_far" % i)
    bark = lit("#5a4a3c", top=1.15, side=0.98, under=0.75)
    K.tube(bark, [(0, 0, 0), (lean * 0.12, 0.02, 0.6), (lean * 0.45, 0, 1.25), (lean * 0.9, 0, 1.7)], [0.17, 0.13, 0.1, 0.06], n=5,
           caps=(False, False))
    K.tube(bark, [(lean * 0.45, 0, 1.25), (lean * 0.75, 0.3, 1.55), (lean * 1.3, 0.4, 1.75)], [0.07, 0.05, 0.03], n=4, caps=(False, False))
    K.tube(bark, [(lean * 0.3, 0, 1.0), (lean * 0.55, -0.3, 1.5)], [0.06, 0.03], n=4, caps=(False, False))
    crowns = [(lean * 1.0, 0, 2.0, 0.88, (1.8, 1.0, 0.6), 2), (lean * 1.55, 0.35, 1.8, 0.6, (1.5, 1.0, 0.6), 1),
              (lean * 0.55, -0.35, 1.75, 0.5, (1.3, 1.0, 0.65), 1), (lean * 1.9, -0.1, 1.95, 0.42, (1.6, 1, 0.55), 1)]
    for k, (x, y, z, r, sc, detail) in enumerate(crowns):
        K.blob(dappled(leaves, 5310 + 10 * i + k, top=1.1, under=0.74), r, (x, y, z), subdiv=detail, scale=sc, lumps=0.14,
               seed=5320 + 10 * i + k)
    save("hawthorn_%d" % i)


def croft():
    """A whitewashed croft house: slate roof, a chimney at each gable, peat stacked by the wall."""
    white = lit("#eeece4", top=1.0, side=0.97, under=0.84)
    slate = lit("#4b5560", top=1.12, side=0.92, under=0.6)
    stone = lit("#8b8178", top=1.08, side=0.97, under=0.8)
    lx, ly, wall = 6.2, 4.0, 2.4
    K.box(stone, (lx + 0.16, ly + 0.16, 0.35), (0, 0, 0.175), skip="z")
    ridge = K.gable_house(white, slate, (lx, ly), wall, 40, eave=0.25, verge=0.0, roof_thick=0.14)
    for s in (-1, 1):  # the gables stand proud of the slates, a chimney on each
        with K.group(loc=(s * (lx / 2 + 0.06), 0, 0), rot=(0, 0, math.pi / 2)):
            p = math.tan(math.radians(40))
            K.prism(white, [(-ly / 2 - 0.2, wall - 0.2 * p + 0.1), (0, ridge + 0.1), (ly / 2 + 0.2, wall - 0.2 * p + 0.1),
                            (ly / 2 + 0.2, wall - 0.2 * p + 0.32), (0, ridge + 0.34), (-ly / 2 - 0.2, wall - 0.2 * p + 0.32)], 0.34)
        chimney(s * (lx / 2 - 0.12), 0, ridge - 0.3, ridge + 0.85, white, size=0.6)
    K.box(tone("#4b5560", 0.82), (lx - 0.3, 0.26, 0.1), (0, 0, ridge + 0.17))
    for x in (-1.75, 1.75):
        K.window(x, -ly / 2, 1.35, w=0.7, h=0.8, sill=None)
        K.window(x, ly / 2, 1.35, w=0.6, h=0.7, face=1)
    door(0, -ly / 2, 0.0, 0.9, 1.8, "#3f6fa8")
    K.box(stone, (1.3, 0.5, 0.12), (0, -ly / 2 - 0.3, 0.06), skip="z")
    peat = lit("#3f3128", top=1.3, side=1.0, under=0.8)
    for k, (w, z) in enumerate([(1.8, 0.2), (1.5, 0.6), (1.1, 1.0)]):  # the peat stack
        K.box(peat, (w, 0.9, 0.4), (lx / 2 + 1.2, -0.5, z), taper=(0.92, 0.9), skip="z" if k == 0 else "")
    K.box(lit("#7a5a3c"), (1.3, 0.35, 0.06), (-1.75, -ly / 2 - 0.35, 0.45))                         # a bench under the window
    for x in (-2.3, -1.2):
        K.box(lit("#5a4030"), (0.07, 0.3, 0.45), (x, -ly / 2 - 0.35, 0.225), skip="z")
    save("croft")


# ---------------------------------------------------------------- trail furniture

GRADES = ["#3c9a4a", "#2f6fc4", "#d33a32", "#222226"]


def trail_post(i):
    """A timber waymarker with the trail's grade colour on top (green, blue,
    red, black) and an arrow pointing on along the trail."""
    wood = lit("#8a6a48", top=1.12, side=0.97, under=0.75)
    col = lit(GRADES[i], top=1.3 if i == 3 else 1.08, side=1.0, under=0.85)
    K.box(wood, (0.16, 0.16, 1.05), (0, 0, 0.525), skip="zZ")
    K.box(col, (0.165, 0.165, 0.3), (0, 0, 1.2), skip="zZ")
    K.box(wood, (0.16, 0.16, 0.06), (0, 0, 1.38), taper=(0.45, 0.45), skip="z")
    for s in (-1, 1):  # the arrow, on the faces across the trail
        x = s * 0.0835
        K.add(WHITE, [(x, -0.05, 1.14), (x, 0.05, 1.14), (x, 0.05, 1.2), (x, -0.05, 1.2)], [[0, 1, 2, 3]])
        K.add(WHITE, [(x, -0.07, 1.2), (x, 0.07, 1.2), (x, 0, 1.29)], [[0, 1, 2]])
    save("trailpost_%d" % i)


def boardwalk():
    """2 m of boardwalk for the trail over wet ground, along X. Its posts
    go well down, since the ground falls away under it."""
    post = lit("#6b4a32", top=1.1, side=0.95, under=0.7)
    for x in (-0.75, 0.75):
        for y in (-0.9, 0.9):
            K.box(post, (0.14, 0.14, 1.5), (x, y, -0.65), skip="Z")
    for y in (-0.8, 0.8):
        K.box(lit("#7a5536", top=1.1, side=0.92, under=0.7), (2.02, 0.12, 0.14), (0, y, -0.05), skip="Z")
    rng = random.Random(5500)
    for k in range(8):
        c = tone(["#a07848", "#94703f", "#a98252"][k % 3], rng.uniform(0.95, 1.05))
        K.box(lit(c, top=1.08, side=0.9, under=0.7), (0.225, 2.0 + rng.uniform(-0.04, 0.04), 0.06), (-0.875 + 0.25 * k, rng.uniform(-0.02, 0.02), 0.03),
              skip="z")
    save("boardwalk")


def trailhead():
    """A trailhead board: the map of the trails under a little roof, a bike rack beside it."""
    post = lit("#6b4a32", top=1.15, side=0.97, under=0.75)
    for y in (-0.95, 0.95):
        K.box(post, (0.14, 0.14, 2.45), (0, y, 1.225), skip="z")
    K.box(lit("#8a6a48"), (0.08, 1.9, 1.25), (0, 0, 1.5))
    for s in (-1, 1):  # the map, on both faces
        x = s * 0.042
        K.box("#e8e1cf", (0.01, 1.74, 1.08), (x, 0, 1.5), skip="xX"[s < 0])
        K.text(BLACK, "TRAILS", 0.17, (x + s * 0.006, 0, 1.9), rot=(math.pi / 2, 0, s * math.pi / 2), depth=0.001)
        routes = [[(-0.7, 1.25), (-0.3, 1.5), (0.1, 1.3), (0.5, 1.6), (0.7, 1.45)], [(-0.7, 1.2), (-0.2, 1.1), (0.2, 1.2), (0.6, 1.05)],
                  [(-0.5, 1.7), (-0.1, 1.62), (0.25, 1.7), (0.6, 1.68)], [(-0.6, 1.02), (0.0, 1.0), (0.3, 1.1), (0.7, 1.22)]]
        for k, route in enumerate(routes):
            K.tube(GRADES[k], [(x + s * 0.008, y, z) for y, z in route], [(0.004, 0.018)] * len(route), n=4, up=(1, 0, 0),
                   caps=(False, False))
        K.box(RED, (0.012, 0.07, 0.07), (x + s * 0.008, -0.7, 1.22), rot=(math.pi / 4, 0, 0))     # you are here
    roof = lit("#5a3a24", top=1.12, side=0.92, under=0.65)
    with K.group(rot=(0, 0, 0)):
        K.prism(roof, [(-0.62, 2.28), (0, 2.68), (0.62, 2.28), (0.62, 2.36), (0, 2.78), (-0.62, 2.36)], 2.5)
    steel = lit(STEEL, top=1.1, side=0.95, under=0.75)
    for k in range(3):  # hoops to lean bikes on
        y = -0.8 + 0.8 * k
        K.tube(steel, [(1.0, y, 0), (1.0, y, 0.6), (1.1, y, 0.75), (1.5, y, 0.75), (1.6, y, 0.6), (1.6, y, 0)], 0.028, n=4)
    save("trailhead")


def berm_board():
    """Timber edging for the outside of a berm, along X."""
    post = lit("#6b4a32", top=1.15, side=0.97, under=0.75)
    for x in (-1.0, 0.0, 1.0):
        K.box(post, (0.12, 0.12, 0.67), (x, 0.03, 0.235), taper=(0.7, 0.7))
    for k, z in enumerate((0.2, 0.42)):
        K.box(lit(["#8a6a48", "#96744f"][k], top=1.1, side=0.97, under=0.75), (2.1, 0.07, 0.2), (0, -0.05, z))
    save("bermboard")


# ---------------------------------------------------------------- trail obstacles
#
# Things laid on the trail to ride up and over, along X from their start
# (x = 0) to their end, the trail's centre line at y = 0. Each one's riding
# line is straight between the heights below, a metre apart: the same
# numbers as src/obstacle.cpp, which lifts the rider along them.

PROFILES = {
    "roots": [0, 0.06, 0.03, 0.08, 0.03, 0.06, 0],
    "logs": [0, 0.30, 0.46, 0.30, 0],
    "rock": [0, 0.22, 0.48, 0.60, 0.48, 0.22, 0],
    "ladder": [0, 0.28, 0.56, 0.75, 0.75, 0.75, 0.56, 0.28, 0],
}


def line_z(profile, x):
    """The riding line's height x metres in."""
    if x <= 0 or x >= len(profile) - 1:
        return 0.0
    i = int(x)
    return profile[i] + (profile[i + 1] - profile[i]) * (x - i)


def sawn(bark, wood="#c9a27a"):
    """Bark, but for the faces across Y (a log's sawn ends)."""
    def fn(centre, normal):
        return tone(wood, 0.95) if abs(normal.y) > 0.9 else bark(centre, normal)
    return fn


def obst_logs():
    """A pile of logs across the trail: a big one in the middle, one each
    side, smaller ones wedged in to make the ramp up and down."""
    prof = PROFILES["logs"]
    rng = random.Random(4100)
    barks = ["#6e4c33", "#7a583a", "#64452f"]

    def across(x, r, k, half=1.3):
        # A log across the trail whose top is on the riding line at x.
        col = sawn(lit(barks[k % 3], top=1.14, side=0.95, under=0.68))
        z = line_z(prof, x) - r
        skew = rng.uniform(-0.06, 0.06)
        a, b = half + rng.uniform(0, 0.25), half + rng.uniform(0, 0.25)
        K.tube(col, [(x - skew, -a, z), (x + skew, b, z)], r, n=8, up=(0, 0, 1), phase=math.pi / 8)
    across(2.0, 0.23, 0)
    across(1.0, 0.15, 1)
    across(3.0, 0.15, 2)
    across(1.5, 0.12, 2, 1.2)
    across(2.5, 0.12, 1, 1.2)
    for k, x in enumerate((0.3, 0.64, 3.36, 3.7)):
        across(x, 0.5 * line_z(prof, x) + 0.012, k, 1.15)
    stake = lit("#5a4030", top=1.15, side=0.95, under=0.7)
    for x in (0.72, 3.28):  # stakes that keep the pile from rolling
        for y in (-1.05, 1.05):
            K.box(stake, (0.09, 0.09, 0.42), (x, y, 0.17), taper=(0.6, 0.6))
    save("obst_logs")


def obst_rock(red=False):
    """A slab of bedrock breaking through the trail: up one side, over the
    hump and down the other."""
    prof = PROFILES["rock"]
    rng = random.Random(4200)
    base = "#b5603c" if red else "#8f8b84"
    cols = [tone(base, f) for f in (0.94, 1.0, 1.06)]

    def stone(centre, normal):
        c = cols[int(abs(centre.x * 3.1 + centre.y * 1.7)) % 3]
        z = normal.z
        return tone(c, K._step(0.72 + 0.42 * max(z, 0) ** 2))
    ys = [-1.75, -1.25, -0.55, 0.0, 0.55, 1.25, 1.75]
    rows = []
    for i in range(len(prof)):
        row = []
        for y in ys:
            edge = abs(y) > 1.5
            h = prof[i] * (1 - 0.22 * (abs(y) / 1.25) ** 2)
            if y != 0 and not edge and 0 < i < len(prof) - 1:
                h += rng.uniform(-0.05, 0.05)
            x = i + (rng.uniform(-0.22, 0.22) if y != 0 and 0 < i < len(prof) - 1 else 0)
            if i in (0, len(prof) - 1):
                x += (-1 if i == 0 else 1) * (0.25 - 0.2 * abs(y) / 1.75) if y != 0 else 0
            row.append((x, y * (1 + (0.1 * rng.uniform(-1, 1) if edge else 0)), -0.06 if edge else max(h, 0.0) - (0.04 if i in (0, len(prof) - 1) else 0)))
        rows.append(row)
    verts = [v for row in rows for v in row]
    n = len(ys)
    faces = []
    for i in range(len(rows) - 1):
        for j in range(n - 1):
            a, b, c, d = i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1
            # Split each quad the way that keeps the centre line's edges whole.
            faces += [[a, b, c], [a, c, d]] if (i + j) % 2 else [[a, b, d], [b, c, d]]
    K.add(stone, verts, faces)
    for (x, y, r) in ((1.2, 1.75, 0.3), (4.6, -1.8, 0.34), (3.3, 1.9, 0.22)):  # loose boulders beside it
        K.blob(stone, r, loc=(x, y, r * 0.35), subdiv=0, scale=(1.2, 1, 0.75), lumps=0.2, seed=int(x * 10), floor=-0.05)
    save("obst_rock_red" if red else "obst_rock")


def obst_ladder():
    """A timber ramp: slats on two beams, up to a level deck and down again."""
    prof = PROFILES["ladder"]
    rng = random.Random(4300)
    beam = lit("#6b4a32", top=1.12, side=0.93, under=0.68)
    n = len(prof) - 1
    top = [(x, max(prof[x] - 0.04, -0.02)) for x in range(n + 1)]
    outline = [(x, max(z - 0.16, -0.1)) for x, z in top] + top[::-1]
    for y in (-0.8, 0.8):
        K.prism(beam, outline, 0.12, loc=(0, y, 0))
    for x in (2.0, 3.0, 5.0, 6.0):  # legs
        h = prof[int(x)] - 0.1
        for y in (-0.8, 0.8):
            K.box(beam, (0.13, 0.13, h + 0.1), (x, y * 1.02, h / 2 - 0.05), skip="Z")
        K.box(beam, (0.08, 1.7, 0.1), (x, 0, h * 0.45))
    for i in range(n):
        slope = prof[i + 1] - prof[i]
        ang = math.atan(slope)
        for k in range(4):
            x = i + 0.125 + 0.25 * k
            z = line_z(prof, x)
            c = tone(["#a07848", "#94703f", "#a98252"][(i * 4 + k) % 3], rng.uniform(0.95, 1.05))
            K.box(lit(c, top=1.1, side=0.9, under=0.7), (0.225 / math.cos(ang), 2.0 + rng.uniform(-0.05, 0.05), 0.05),
                  (x + 0.025 * math.sin(ang), rng.uniform(-0.02, 0.02), z - 0.025 * math.cos(ang)), rot=(0, -ang, 0), skip="z")
    save("obst_ladder")


def obst_roots():
    """Roots across the trail from an old stump beside it: a rattle more than a climb."""
    prof = PROFILES["roots"]
    bark = lit("#6a4a34", top=1.22, side=0.98, under=0.7)
    sx, sy = 3.0, 1.75
    # Each root crosses the centre line at x, its top on the riding line there.
    for x, r, bend in ((1.0, 0.05, -0.5), (2.0, 0.03, 0.25), (3.0, 0.06, 0.2), (4.0, 0.03, -0.3), (5.0, 0.05, 0.45),
                       (0.45, 0.022, -0.2), (5.6, 0.022, 0.2), (2.55, 0.02, -0.1), (3.6, 0.025, 0.3)):
        z = line_z(prof, x) - r
        path = [(sx + (x - sx) * 0.12, sy - 0.2, 0.12), (sx + (x - sx) * 0.55, 0.95, max(z, 0.0) + 0.01),
                (x + bend * 0.2, 0.45, z), (x, 0, z), (x - bend * 0.5, -0.6, z - 0.005), (x - bend * 1.1, -1.15, z - 0.02),
                (x - bend * 1.5, -1.6, -0.03 - r)]
        K.tube(bark, path, [r * 1.7, r * 1.25, r * 1.05, r, r, r * 0.85, r * 0.5], n=5, up=(0, 0, 1), caps=(False, True))
    K.lathe(lit("#6e4c33", top=1.1, side=0.95, under=0.7), [(0.46, 0.0), (0.34, 0.14), (0.3, 0.48)], n=8, loc=(sx, sy, -0.02),
            caps=(False, False))
    K.lathe(["#c9a27a", "#b58a60", "#c9a27a"], [(0.3, 0.0), (0.2, 0.004), (0.09, 0.008), (0, 0.01)], n=8, loc=(sx, sy, 0.46),
            caps=(False, False))
    for k in range(3):
        blade("#6f9a48", (sx + 0.35, sy + 0.1 * k - 0.1, 0), (sx + 0.45, sy + 0.14 * k - 0.1, 0.3), 0.05)
    save("obst_roots")


def trail_warn():
    """A warning post before something to ride over: a yellow diamond with
    an exclamation mark, facing -Y (back down the trail)."""
    wood = lit("#8a6a48", top=1.12, side=0.97, under=0.75)
    K.box(wood, (0.11, 0.11, 1.15), (0, 0, 0.575), skip="z")
    with K.group(loc=(0, -0.075, 1.22), rot=(0, math.pi / 4, 0)):
        K.box(lit(BLACK, top=1.2, side=1.0, under=0.9), (0.5, 0.03, 0.5), (0, 0.012, 0))
        K.box(lit(YELLOW, top=1.05, side=1.0, under=0.9), (0.43, 0.03, 0.43), (0, 0, 0), skip="Y")
    K.box(BLACK, (0.065, 0.012, 0.2), (0, -0.096, 1.27), skip="Y")
    K.box(BLACK, (0.065, 0.012, 0.065), (0, -0.096, 1.105), skip="Y")
    save("trail_warn")


# ---------------------------------------------------------------- the mountain bike and its rider
#
# Same pivots as the road bike in assets.py so the game assembles it the
# same way, with its own geometry (see kMtb in src/rider.cpp):
#   rear axle (-0.54, 0.36), front axle (0.56, 0.36), bottom bracket (-0.07, 0.31)
# The wheel is 0.36 m to the tips of its knobs. The fork is slack (66
# degrees) and long enough that the crown clears the tyre by a few
# centimetres; the down tube clears it too.

M_REAR = (-0.54, 0, 0.36)
M_FRONT = (0.56, 0, 0.36)
M_BB = (-0.07, 0, 0.31)
M_SEAT = (-0.24, 0, 0.78)
M_CROWN = (0.348, 0, 0.737)         # the fork crown, on the steering axis
M_HEAD_BOT = (0.34, 0, 0.755)
M_HEAD_TOP = (0.291, 0, 0.865)
M_BAR = (0.325, 0, 0.93)            # where the stem holds the bar
M_GRIP = (0.305, 0.33, 0.965)       # the middle of a grip: the bar rises and sweeps back to it
M_WHEEL = 0.36


def _lerp(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def mtb_frame():
    c = lit("#2e9e5b", top=1.08, side=0.98, under=0.8)
    black = dark()
    steel = lit(STEEL)
    gold = lit("#d9a520")
    pivot = (-0.2, 0, 0.5)   # the main pivot, above the bottom bracket
    K.tube(c, [M_BB, _lerp(M_BB, M_SEAT, 0.45), M_SEAT], [0.026, 0.024, 0.02], n=8)                          # seat tube
    K.tube(c, [(-0.225, 0, 0.74), _lerp((-0.225, 0, 0.74), M_HEAD_TOP, 0.5), _lerp(M_HEAD_BOT, M_HEAD_TOP, 0.75)],
           [(0.02, 0.022), (0.024, 0.024), (0.028, 0.026)], n=8)                                              # top tube
    K.tube(c, [M_BB, _lerp(M_BB, M_HEAD_BOT, 0.5), _lerp(M_HEAD_BOT, M_HEAD_TOP, 0.2)], [(0.036, 0.03), (0.04, 0.03), (0.036, 0.03)],
           n=8)                                                                                               # down tube
    K.tube(c, [_lerp(M_HEAD_BOT, M_HEAD_TOP, -0.05), _lerp(M_HEAD_BOT, M_HEAD_TOP, 1.1)], 0.033, n=8)         # head tube
    K.tube(black, [_lerp(M_HEAD_BOT, M_HEAD_TOP, 1.1), _lerp(M_HEAD_BOT, M_HEAD_TOP, 1.4)], 0.022, n=8)       # spacers
    K.tube(c, [_lerp(M_BB, M_SEAT, 0.62), _lerp((-0.225, 0, 0.74), M_HEAD_TOP, 0.3)], 0.014, n=6)             # a brace
    # The back end: a swingarm on the pivot, a link up to the shock.
    for s in (-1, 1):
        K.tube(c, [(pivot[0], s * 0.04, pivot[2]), (-0.36, s * 0.07, 0.4), (M_REAR[0], s * 0.075, M_REAR[2])],
               [0.018, 0.016, 0.013], n=6)                                                                    # chainstay
        K.tube(c, [(-0.285, s * 0.045, 0.66), (-0.4, s * 0.07, 0.52), (M_REAR[0], s * 0.075, M_REAR[2])], [0.014, 0.013, 0.011], n=6)
        K.box(steel, (0.04, 0.01, 0.05), (M_REAR[0], s * 0.078, M_REAR[2]))                                   # dropout
        K.tube(black, [(-0.285, s * 0.045, 0.66), (-0.21, s * 0.035, 0.63)], (0.016, 0.008), n=4)             # rocker link
    K.tube(steel, [(pivot[0], -0.05, pivot[2]), (pivot[0], 0.05, pivot[2])], 0.02, n=6)
    K.tube(black, [(-0.21, 0, 0.63), (-0.13, 0, 0.6)], 0.024, n=6)                                            # the shock
    K.tube(gold, [(-0.13, 0, 0.6), (-0.03, 0, 0.565)], 0.016, n=6)
    K.tube(lit("#f2c230"), [(-0.2, 0, 0.627), (-0.1, 0, 0.59)], 0.03, n=6, caps=(False, False))               # its spring
    K.box(c, (0.03, 0.05, 0.03), (-0.02, 0, 0.56))
    # The fork: crown, gold stanchions, black lowers and their arch.
    off = Vector((0.914, 0, 0.407)) * 0.012
    for s in (-1, 1):
        top = Vector((M_CROWN[0], s * 0.066, M_CROWN[2])) + off
        axle = Vector((M_FRONT[0], s * 0.066, M_FRONT[2]))
        mid = top.lerp(axle, 0.42)
        K.tube(gold, [top, mid], 0.017, n=6, caps=(False, False))
        K.tube(black, [mid, top.lerp(axle, 0.9), axle], [0.024, 0.022, 0.018], n=6)
    K.box(black, (0.05, 0.19, 0.035), (M_CROWN[0] + 0.012, 0, M_CROWN[2] + 0.004), rot=(0, -0.42, 0))         # crown
    arch = Vector((M_CROWN[0], 0, M_CROWN[2])).lerp(Vector((M_FRONT[0], 0, M_FRONT[2])), 0.4) + Vector((0.035, 0, 0.012))
    K.tube(black, [(arch.x - 0.02, -0.066, arch.z - 0.03), (arch.x, -0.045, arch.z), (arch.x, 0.045, arch.z),
                   (arch.x - 0.02, 0.066, arch.z - 0.03)], 0.012, n=4)
    # Dropper post and saddle.
    K.tube(black, [M_SEAT, (-0.262, 0, 0.86)], 0.019, n=6)
    K.tube(steel, [(-0.262, 0, 0.86), (-0.29, 0, 0.955)], 0.014, n=6)
    K.tube(black, [(-0.43, 0, 0.985), (-0.39, 0, 0.99), (-0.31, 0, 0.98), (-0.21, 0, 0.975), (-0.15, 0, 0.968)],
           [(0.01, 0.045), (0.02, 0.075), (0.018, 0.055), (0.014, 0.028), (0.008, 0.014)], n=8, up=(0, 0, 1))
    # Stem, a wide riser bar, grips, brake levers.
    steer = _lerp(M_HEAD_BOT, M_HEAD_TOP, 1.4)
    K.tube(black, [steer, M_BAR], (0.02, 0.024), n=6)
    for s in (-1, 1):
        gx, gy, gz = M_GRIP
        K.tube(black, [M_BAR, (M_BAR[0], s * 0.06, M_BAR[2]), (gx + 0.006, s * 0.17, gz), (gx + 0.002, s * (gy - 0.055), gz)], 0.012,
               n=6, caps=(False, False))
        K.tube(lit("#3a3a40", top=1.4), [(gx + 0.002, s * (gy - 0.055), gz), (gx - 0.002, s * (gy + 0.06), gz)], 0.018, n=6)
        K.tube(steel, [(gx + 0.02, s * (gy - 0.075), gz - 0.005), (gx + 0.06, s * (gy - 0.06), gz - 0.02), (gx + 0.07, s * (gy + 0.02), gz - 0.025)],
               0.006, n=3)
    # Bottom bracket, cassette, derailleur, chain (the chainring is on the crank).
    K.tube(steel, [(M_BB[0], -0.045, M_BB[2]), (M_BB[0], 0.045, M_BB[2])], 0.034, n=10)
    K.lathe(steel, [(0.085, 0.0), (0.07, 0.01), (0.05, 0.02), (0.03, 0.03)], n=12, loc=(M_REAR[0], -0.03, M_REAR[2]), rot=(math.pi / 2, 0, 0))
    K.box(black, (0.03, 0.02, 0.05), (M_REAR[0] + 0.01, -0.08, M_REAR[2] - 0.07))
    K.box(black, (0.016, 0.008, 0.11), (M_REAR[0] + 0.03, -0.072, M_REAR[2] - 0.13), rot=(0, -0.4, 0))
    chain = tone(STEEL, 0.55)
    K.tube(chain, [(M_BB[0], -0.07, M_BB[2] + 0.1), (M_REAR[0], -0.055, M_REAR[2] + 0.06)], 0.005, n=4)
    K.tube(chain, [(M_BB[0], -0.07, M_BB[2] - 0.1), (M_REAR[0] + 0.06, -0.072, M_REAR[2] - 0.18), (M_REAR[0], -0.055, M_REAR[2] - 0.06)],
           0.005, n=4)
    K.lathe(steel, [(0.075, -0.002), (0.075, 0.002)], n=10, loc=(M_FRONT[0], 0.05, M_FRONT[2]), rot=(math.pi / 2, 0, 0))   # brake discs
    K.lathe(steel, [(0.07, -0.002), (0.07, 0.002)], n=10, loc=(M_REAR[0], 0.05, M_REAR[2]), rot=(math.pi / 2, 0, 0))
    K.box(black, (0.03, 0.03, 0.05), (M_FRONT[0] - 0.045, 0.06, M_FRONT[2] + 0.07))                           # calipers
    K.box(black, (0.05, 0.03, 0.03), (M_REAR[0] + 0.03, 0.062, M_REAR[2] + 0.075))
    save("mtb_frame")


def mtb_wheel():
    """One wheel, axle along Y: a fat knobbly tyre, 0.36 m to the knobs' tips."""
    turn = (math.pi / 2, 0, 0)
    n = 24
    rubber = lit("#2a2a2e", top=1.5, side=1.0, under=0.8)
    section = [(0.036 * math.cos(a), 0.034 * math.sin(a)) for a in (k * math.pi / 3 for k in range(6))]
    K.hoop(rubber, 0.314, section, n=n, rot=turn)
    knob = lit("#3a3a40", top=1.3)
    m = 30
    for k in range(m):  # knobs: down the middle and, between them, out on the shoulders
        a = 2 * math.pi * k / m
        c, s = math.cos(a), math.sin(a)
        if k % 2 == 0:
            K.box(knob, (0.03, 0.03, 0.02), (0.35 * c, 0, 0.35 * s), rot=(0, math.pi / 2 - a, 0), skip="z")
        else:
            for y in (-0.026, 0.026):
                K.box(knob, (0.028, 0.016, 0.02), (0.343 * c, y, 0.343 * s), rot=(0, math.pi / 2 - a, 0), skip="z")

    def rim(centre, normal):
        a = math.degrees(math.atan2(centre.z, centre.x)) % 360
        if any(abs((a - m + 180) % 360 - 180) < 14 for m in (90, 210, 330)) and abs(normal.y) > 0.5:
            return YELLOW
        return tone("#3c3f46", 1.1 if abs(normal.y) > 0.5 else 0.9)
    K.hoop(rim, 0.288, [(0.0, -0.017), (0.0, 0.017), (-0.022, 0.012), (-0.022, -0.012)], n=n, rot=turn)
    K.tube(lit(GREY), [(0, -0.06, 0), (0, 0.06, 0)], 0.016, n=8)
    for y in (-0.04, 0.04):
        K.lathe(lit(GREY), [(0.028, -0.003), (0.028, 0.003)], n=10, loc=(0, y, 0), rot=turn)
    spokes = 16
    for k in range(spokes):
        a = 2 * math.pi * k / spokes
        side = 1 if k % 2 else -1
        b = a + side * 0.9
        K.tube(STEEL, [(0.026 * math.cos(b), side * 0.04, 0.026 * math.sin(b)), (0.268 * math.cos(a), 0, 0.268 * math.sin(a))], 0.0026,
               n=3, caps=(False, False))
    save("mtb_wheel")


KIT_SHADE = 0.86   # as in assets.py: the kit colours also appear at this brightness, and the game swaps both


def _kit(colour):
    return lambda centre, normal: tone(colour, KIT_SHADE) if normal.z < -0.25 else colour


def mtb_body():
    """The rider sat up, hands wide on the bar: a loose jersey, baggy shorts,
    a trail helmet with a peak, a pack on the back."""
    jersey, trim = _kit(JERSEY), _kit(JERSEY_TRIM)
    skin = lit(SKIN, top=1.05, side=1.0, under=0.86)
    baggies = lit("#4a4e57", top=1.25, side=1.05, under=0.85)
    black = dark()
    side = (0, 1, 0)
    K.tube(baggies, [(-0.35, 0, 0.99), (-0.31, 0, 1.0), (-0.25, 0, 1.04), (-0.19, 0, 1.1)],
           [(0.075, 0.055), (0.15, 0.095), (0.17, 0.115), (0.165, 0.115)], n=8, up=side, caps=(True, False))
    spine = [(-0.19, 0, 1.1), (-0.17, 0, 1.13), (-0.1, 0, 1.24), (-0.03, 0, 1.33), (0.04, 0, 1.4), (0.1, 0, 1.445), (0.145, 0, 1.475)]
    K.tube([trim, jersey, jersey, jersey, trim, jersey], spine,
           [(0.165, 0.115), (0.168, 0.12), (0.178, 0.125), (0.19, 0.122), (0.195, 0.11), (0.18, 0.09), (0.08, 0.06)], n=8, up=side,
           caps=(False, True))
    # A hydration pack between the shoulders, its hose over one of them.
    K.tube(lit("#3a3a40", top=1.4, side=1.1, under=0.9), [(-0.15, 0, 1.3), (-0.12, 0, 1.36), (-0.04, 0, 1.46), (0.0, 0, 1.5)],
           [(0.08, 0.03), (0.105, 0.05), (0.1, 0.05), (0.06, 0.03)], n=6, up=side)
    K.tube(tone(JERSEY_TRIM, 1.0), [(-0.02, 0.07, 1.5), (0.12, 0.1, 1.47), (0.17, 0.11, 1.36)], 0.008, n=3)
    K.tube(skin, [(0.13, 0, 1.47), (0.19, 0, 1.55)], [0.05, 0.044], n=6)                    # neck
    K.blob(skin, 0.098, (0.225, 0, 1.615), subdiv=2, scale=(1.05, 0.9, 1.1), rot=(0, 0.15, 0))   # head
    K.blob(skin, 0.05, (0.265, 0, 1.56), subdiv=1, scale=(1.0, 1.05, 0.8))                  # jaw
    K.add(skin, [(0.318, -0.014, 1.61), (0.318, 0.014, 1.61), (0.345, 0, 1.59), (0.32, 0, 1.573)], [[0, 2, 1], [0, 3, 2], [1, 2, 3]])
    helmet = lit("#f4f4f4", top=1.0, side=0.94, under=0.8)

    def shell(centre, normal):
        if centre.x < 0.15:
            return JERSEY
        if 0.16 < centre.x < 0.3 and 0.035 < abs(centre.y) < 0.085 and normal.z > 0.2:
            return BLACK
        return helmet(centre, normal)
    K.tube(shell, [(0.085, 0, 1.6), (0.115, 0, 1.655), (0.165, 0, 1.69), (0.225, 0, 1.705), (0.28, 0, 1.695), (0.325, 0, 1.67),
                   (0.345, 0, 1.645)],
           [(0.03, 0.04), (0.075, 0.09), (0.085, 0.108), (0.088, 0.112), (0.082, 0.106), (0.06, 0.088), (0.02, 0.04)], n=10, up=(0, 0, 1),
           phase=math.pi / 10)
    K.box(lit("#3a3a40", top=1.4), (0.11, 0.17, 0.014), (0.385, 0, 1.672), rot=(0, 0.12, 0), taper=(0.8, 0.75))     # the peak
    K.tube(black, [(0.275, -0.094, 1.625), (0.318, -0.05, 1.623), (0.33, 0, 1.622), (0.318, 0.05, 1.623), (0.275, 0.094, 1.625)],
           [(0.01, 0.004), (0.022, 0.005), (0.018, 0.005), (0.022, 0.005), (0.01, 0.004)], n=4, up=(0, 0, 1), phase=math.pi / 4)
    for s in (-1, 1):
        K.tube(black, [(0.22, s * 0.092, 1.655), (0.255, s * 0.07, 1.545)], 0.006, n=3, caps=(False, False))    # straps
        shoulder = (0.09, s * 0.175, 1.43)
        hand = (M_GRIP[0], s * M_GRIP[1], M_GRIP[2] + 0.022)
        wrist = (hand[0] - 0.05, s * (M_GRIP[1] + 0.005), hand[2] + 0.035)
        elbow = (0.16, s * 0.34, 1.2)
        K.blob(jersey, 0.07, (shoulder[0], s * 0.165, shoulder[2] - 0.004), subdiv=1, scale=(1.0, 0.9, 0.9), rot=(0.4, 0.3, 0.2))
        K.tube([jersey, jersey, trim, skin, skin], [shoulder, _lerp(shoulder, elbow, 0.6), elbow, _lerp(elbow, wrist, 0.3),
                                                    _lerp(elbow, wrist, 0.4), wrist],
               [0.066, 0.058, 0.052, 0.046, 0.04, 0.032], n=6, caps=(False, False))
        K.tube(black, [wrist, _lerp(wrist, hand, 0.6), hand, (hand[0] + 0.035, hand[1], hand[2] - 0.02)],
               [0.032, 0.037, (0.03, 0.036), (0.016, 0.03)], n=6, up=(0, 0, 1))                              # glove on the grip
        K.blob(baggies, 0.095, (-0.25, s * 0.09, 1.0), subdiv=1, scale=(1.1, 0.8, 1.0))                       # hip
    save("mtb_body")


def mtb_thigh():
    """From the hip (the origin) down -Z to the knee, 0.44 m: baggy shorts to the knee, a knee pad."""
    baggies = lit("#4a4e57", top=1.25, side=1.05, under=0.85)
    pad = dark("#2a2a2e")
    K.tube([baggies, baggies, baggies, tone("#4a4e57", 0.7), pad],
           [(0, 0, 0.03), (0.012, 0, -0.1), (0.012, 0, -0.3), (0.012, 0, -0.34), (0.008, 0, -0.345), (0, 0, -0.45)],
           [(0.088, 0.082), (0.094, 0.086), (0.084, 0.08), (0.086, 0.082), (0.058, 0.056), (0.052, 0.052)], n=8, up=(1, 0, 0))
    K.blob(pad, 0.062, (0.012, 0, -0.44), subdiv=1, scale=(1.05, 0.95, 1.05))
    save("mtb_thigh")


def mtb_shin():
    """From the knee (the origin) down -Z to the ankle, 0.45 m: the pad's lower half, bare calf, a long sock."""
    skin = lit(SKIN, top=1.05, side=1.0, under=0.86)
    sock = lit("#3c9a4a", top=1.05, side=1.0, under=0.85)
    K.tube([dark("#2a2a2e"), skin, skin, sock, sock],
           [(0, 0, 0.0), (-0.004, 0, -0.1), (-0.012, 0, -0.13), (-0.008, 0, -0.24), (0, 0, -0.3), (0, 0, -0.455)],
           [(0.056, 0.054), (0.058, 0.054), (0.054, 0.048), (0.044, 0.041), (0.036, 0.035), (0.034, 0.033)], n=8, up=(1, 0, 0))
    save("mtb_shin")


def mtb_foot():
    """A flat-pedal shoe, from the ankle (the origin). The game keeps it
    level; the pedal's axle is 0.065 m ahead of the ankle and 0.075 m
    below, so the sole comes down to the top of the pedal's pins."""
    upper = lit("#3a3a40", top=1.4, side=1.1, under=0.9)

    def shoe(centre, normal):
        if centre.z < -0.043:
            return "#c9a27a" if abs(normal.z) < 0.7 else "#8a6a48"      # a gum sole
        if 0.03 < centre.x < 0.1 and normal.z > 0.35:
            return "#3c9a4a"                                            # laces
        return upper(centre, normal)
    K.blob(lit("#3c9a4a"), 0.038, (0, 0, -0.004), subdiv=1)                                  # the ankle, in its sock
    K.tube(shoe, [(-0.085, 0, -0.03), (-0.07, 0, -0.022), (-0.02, 0, -0.016), (0.03, 0, -0.02), (0.08, 0, -0.03), (0.13, 0, -0.036),
                  (0.165, 0, -0.04), (0.182, 0, -0.045)],
           [(0.022, 0.03), (0.036, 0.042), (0.042, 0.046), (0.038, 0.048), (0.028, 0.05), (0.022, 0.05), (0.017, 0.044), (0.008, 0.025)],
           n=8, up=(0, 0, 1), phase=math.pi / 8)
    K.box(shoe, (0.26, 0.094, 0.014), (0.05, 0, -0.051), taper=(0.97, 0.95))
    save("mtb_foot")


def mtb_pedal():
    """A flat pedal with pins."""
    K.box(lit("#d9a520", top=1.1, side=0.95, under=0.75), (0.1, 0.1, 0.018), (0, 0, 0), taper=(0.92, 0.92))
    K.box(dark(), (0.05, 0.102, 0.02), (0, 0, 0))
    for x in (-0.04, 0.04):
        for y in (-0.035, 0.0, 0.035):
            K.lathe(STEEL, [(0.004, 0.009), (0.0, 0.016)], n=3, loc=(x, y, 0), caps=(False, False))
    save("mtb_pedal")


def main():
    reset_scene()
    for i in range(4):
        for far in (False, True):
            autumn_tree(i, far)
        beach_hut(i)
        trail_post(i)
    for i in range(3):
        for far in (False, True):
            redrock(i, far)
            snow_pine(i, far)
    for i in range(2):
        for far in (False, True):
            birch(i, far), cactus(i, far), scrub(i, far), palm(i, far), cypress(i, far), olive(i, far)
            haybale(i, far), heather(i, far), hawthorn(i, far)
        hoodoo(i), sailboat(i), parasol(i), standing_stone(i)
    obst_rock(red=True)
    for far in (False, True):
        toadstool(far), sledge(far), marram(far)
    for build in (log, deer, cottage, adobe, windpump, snowman, cabin, lighthouse, vines, farmhouse, sheep, stone_wall, croft,
                  boardwalk, trailhead, berm_board, obst_logs, obst_rock, obst_ladder, obst_roots, trail_warn,
                  mtb_frame, mtb_wheel, mtb_body, mtb_thigh, mtb_shin, mtb_foot, mtb_pedal):
        build()


if __name__ == "__main__":  # (lands.py borrows this file's helpers without rebuilding its models)
    main()
