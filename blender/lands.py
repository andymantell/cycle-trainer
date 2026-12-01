"""The models for the later biomes: desert dunes and those after it.

    blender -b --factory-startup -P blender/lands.py -- assets/models
    python3 blender/lands.py -- assets/models               # with the bpy wheel
    python3 blender/lands.py -- assets/models camel well    # only the models whose names start so

Kept apart from biomes.py for the same reason that is apart from
assets.py: a new biome's props shouldn't mean rebuilding every other
model. Same conventions (see biomes.py): metres, Blender axes X forward, Z
up; the front of a building is -Y; animals face +X; plants, rocks and
ground cover have a "_far" twin of a couple of dozen triangles.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(sys.argv[0] if sys.argv[0].endswith(".py") else __file__)))
import bpy  # noqa: E402,F401
from mathutils import Vector  # noqa: E402
import kit as K  # noqa: E402
import biomes as B  # noqa: E402
from biomes import BLACK, STEEL, WHITE, YELLOW, blade, dark, door, frond, save  # noqa: E402,F401
from common import reset_scene  # noqa: E402
from kit import banded, dappled, lit, mix, tone  # noqa: E402,F401


# ---------------------------------------------------------------- desert dunes

DATE_FRONDS = ["#5f9148", "#70a355", "#4f7f3e"]
MUD = "#cf9e6c"          # sun-dried brick
PALM_WOOD = "#7a5536"


def date_palm(i, far=False):
    """A date palm: a tall straight trunk ringed with old leaf scars, a full
    round crown, bunches of dates hanging under it."""
    rng = random.Random(6000 + i)
    h = 7.4 if i == 0 else 6.2
    lean = 0.25 if i == 0 else -0.4
    pts = [(lean * (k / 6) ** 2, 0.06 * math.sin(k), h * k / 6) for k in range(7)]
    top = Vector(pts[-1])
    if far:
        K.tube("#8f7152", [pts[0], pts[3], pts[6]], [0.2, 0.15, 0.13], n=3, caps=(False, False))
        for k in range(6):
            a = k * math.pi / 3 + 0.5 * i
            d = Vector((math.cos(a), math.sin(a), 0))
            s = Vector((-d.y, d.x, 0)) * 0.5
            mid = top + d * 1.3 + Vector((0, 0, 0.55 if k % 2 else 0.2))
            K.add(tone(DATE_FRONDS[k % 3], 0.95), [top, mid + s, top + d * 2.5 + Vector((0, 0, -0.9 if k % 2 == 0 else -0.2)), mid - s],
                  [[0, 1, 2], [0, 2, 3]])
        return save("datepalm_%d_far" % i)
    bark = [lit(c, top=1.12, side=1.0, under=0.72) for c in ("#8f7152", "#a2835f")]
    K.tube([bark[k % 2] for k in range(6)], pts, [0.24, 0.19, 0.17, 0.165, 0.16, 0.17, 0.2], n=5, caps=(False, False))
    K.lathe(bark[0], [(0.36, -0.05), (0.23, 0.3)], n=5, caps=(False, False))
    # The boot: stubs of cut fronds under the crown.
    K.lathe(lit("#9a7a52", top=1.15, under=0.7), [(0.2, h - 0.5), (0.34, h - 0.12), (0.16, h + 0.12)], n=6, loc=(top.x, top.y, 0),
            caps=(False, False))
    for k in range(7):  # the lower fronds arch out and hang
        a = k * 2 * math.pi / 7 + rng.uniform(-0.15, 0.15)
        frond(DATE_FRONDS[k % 3], top, a, 2.7, 0.55, 1.5, 0.4)
    for k in range(4):  # the upper ones stand up out of the crown
        a = k * 2 * math.pi / 4 + 0.4 + rng.uniform(-0.15, 0.15)
        frond(DATE_FRONDS[(k + 1) % 3], top + Vector((0, 0, 0.1)), a, 2.1, 1.35, 0.5, 0.34)
    for k in range(3):  # dates
        a = k * 2.1 + 0.9 + i
        x, y = top.x + 0.42 * math.cos(a), top.y + 0.42 * math.sin(a)
        K.tube(lit(["#d9822b", "#c96a22", "#e09a38"][k], top=1.15, under=0.75),
               [(top.x + 0.15 * math.cos(a), top.y + 0.15 * math.sin(a), h - 0.1), (x, y, h - 0.45), (x * 1.0, y, h - 1.0)],
               [0.03, 0.11, 0.0], n=4, caps=(False, False))
    save("datepalm_%d" % i)


SANDSTONE = ["#c79a68", "#d6ac78", "#b88a5c", "#dcb684"]


def sand_rock(i, far=False):
    """Wind-cut sandstone: rounded, undercut on the side the sand blows from,
    its layers showing, sand drifted against its foot."""
    rng = random.Random(6100 + i)
    sc = [(1.35, 1.0, 0.72), (1.0, 1.15, 0.95), (1.6, 0.9, 0.55)][i]
    paint = banded(SANDSTONE, 0, 1.0 * sc[2], top=1.1, under=0.66)
    if far:
        K.blob(paint, 1.0, (0, 0, 0.22), subdiv=1, scale=sc, lumps=0.1, seed=6110 + i, floor=0)
        return save("sandrock_%d_far" % i)
    K.blob(paint, 1.0, (0, 0, 0.22), subdiv=2, scale=sc, lumps=0.045, seed=6110 + i, floor=0, chops=5, chop_depth=(0.6, 0.9))
    # The drift on its lee side.
    a = rng.uniform(0, 6.28)
    b = a + 2.4
    K.blob(banded(SANDSTONE[1:] + SANDSTONE[:1], 0, 0.5, top=1.1, under=0.66), 0.5,
           (0.9 * sc[0] * math.cos(b), 0.9 * sc[1] * math.sin(b), 0.1), subdiv=2, scale=(1.2, 0.9, 0.7), lumps=0.05, seed=6130 + i,
           floor=0, chops=4, chop_depth=(0.6, 0.9))
    K.blob(lit("#ead09a", top=1.06, side=0.98, under=0.9), 0.8, (0.85 * sc[0] * math.cos(a), 0.85 * sc[1] * math.sin(a), -0.28),
           subdiv=1, scale=(1.3, 1.0, 0.55), lumps=0.05, seed=6120 + i, floor=0)
    save("sandrock_%d" % i)


def dry_grass(i, far=False):
    """A tussock of bleached desert grass."""
    cols = ["#c9b06a", "#b59a58", "#d8c282", "#9c8a4e"]
    rng = random.Random(6200 + i)
    if far:
        for k in range(3):
            a = k * 2.1
            blade(cols[k], (0.1 * math.cos(a), 0.1 * math.sin(a), 0), (0.5 * math.cos(a), 0.5 * math.sin(a), 0.7), 0.5)
        return save("dunegrass_%d_far" % i)
    for cx, cy, n, r in ([(0, 0, 13, 0.55)] if i == 0 else [(-0.25, 0.1, 8, 0.42), (0.3, -0.12, 7, 0.36)]):
        for k in range(n):
            a = k * 6.283 / n + rng.uniform(-0.25, 0.25)
            out = r * rng.uniform(0.45, 1.0)
            blade(cols[k % 4], (cx + 0.05 * math.cos(a), cy + 0.05 * math.sin(a), 0),
                  (cx + out * math.cos(a), cy + out * math.sin(a), rng.uniform(0.45, 0.85) * (1.5 - out)), 0.075,
                  bend=(0.1 * math.cos(a), 0.1 * math.sin(a), 0.1))
    save("dunegrass_%d" % i)


def camel():
    """A dromedary standing, facing +X, a striped blanket over its hump."""
    coat = lit("#c89a62", top=1.1, side=1.0, under=0.78)
    pale = lit("#dcb682", top=1.06, side=1.0, under=0.82)
    hoof = dark("#4a3a2c")

    def hide(centre, normal):
        if normal.z < -0.6:
            return tone("#d8b88a", 0.9)
        return coat(centre, normal)
    # Body: deep at the chest, tucked up at the flank.
    K.tube(hide, [(-0.95, 0, 1.52), (-0.8, 0, 1.5), (-0.4, 0, 1.44), (0.1, 0, 1.4), (0.5, 0, 1.42), (0.72, 0, 1.5), (0.85, 0, 1.58)],
           [(0.12, 0.1), (0.3, 0.24), (0.36, 0.29), (0.4, 0.3), (0.38, 0.28), (0.28, 0.2), (0.16, 0.13)], n=8, up=(0, 0, 1),
           phase=math.pi / 8)
    K.blob(coat, 0.42, (-0.12, 0, 1.86), subdiv=1, scale=(1.15, 0.62, 0.95), lumps=0.06, seed=6301)        # the hump
    # Neck: down from the chest, then up in a long curve to the head.
    K.tube(coat, [(0.72, 0, 1.46), (1.0, 0, 1.42), (1.22, 0, 1.62), (1.3, 0, 1.98), (1.32, 0, 2.26)],
           [(0.2, 0.15), (0.15, 0.115), (0.12, 0.1), (0.1, 0.09), (0.095, 0.09)], n=6, up=(0, 0, 1), caps=(False, False))
    K.tube([coat, coat, pale], [(1.24, 0, 2.3), (1.4, 0, 2.34), (1.6, 0, 2.27), (1.72, 0, 2.2)],
           [(0.1, 0.095), (0.115, 0.1), (0.085, 0.085), (0.06, 0.07)], n=6, up=(0, 0, 1))
    K.box(BLACK, (0.03, 0.09, 0.03), (1.735, 0, 2.21))                                                 # nostrils
    for s in (-1, 1):
        K.box(BLACK, (0.035, 0.015, 0.035), (1.47, s * 0.098, 2.37))                                   # eyes
        K.add(coat, [(1.3, s * 0.06, 2.4), (1.25, s * 0.17, 2.47), (1.34, s * 0.12, 2.37)], [[0, 1, 2]])   # ears
        # Legs: long, knobbly at the knee, wide soft feet.
        K.tube([hide, coat, coat, hoof], [(0.52, s * 0.17, 1.3), (0.55, s * 0.17, 0.75), (0.53, s * 0.17, 0.68), (0.55, s * 0.17, 0.09),
                                          (0.57, s * 0.17, 0.0)],
               [(0.13, 0.09), (0.062, 0.06), (0.075, 0.07), (0.045, 0.045), (0.085, 0.075)], n=5, up=(1, 0, 0), caps=(False, True))
        K.tube([hide, coat, coat, hoof], [(-0.66, s * 0.17, 1.38), (-0.72, s * 0.17, 0.8), (-0.66, s * 0.17, 0.62), (-0.7, s * 0.17, 0.09),
                                          (-0.68, s * 0.17, 0.0)],
               [(0.17, 0.1), (0.075, 0.065), (0.06, 0.055), (0.045, 0.045), (0.085, 0.075)], n=5, up=(1, 0, 0), caps=(False, True))
    K.tube(coat, [(-0.93, 0, 1.56), (-1.05, 0, 1.3), (-1.03, 0, 0.95)], [0.035, 0.025, 0.04], n=4)       # tail
    # The blanket: stripes across the hump, tassels along its hem.
    stripes = ["#b8322c", "#e8d9b8", "#2f6f8f", "#e0a22e", "#b8322c"]
    for k, c in enumerate(stripes):
        x = -0.48 + 0.18 * k
        dz = 0.44 - 0.5 * abs(k - 2) * 0.09 - (0.06 if k in (0, 4) else 0)
        K.prism(lit(c, top=1.08, side=0.98, under=0.8),
                [(-0.37, 1.22), (-0.32, 1.2), (-0.3, 1.7), (-0.2, 1.86 + dz), (0.2, 1.86 + dz), (0.3, 1.7), (0.32, 1.2), (0.37, 1.22),
                 (0.35, 1.74), (0.23, 1.91 + dz), (-0.23, 1.91 + dz), (-0.35, 1.74)],
                0.18, loc=(x, 0, 0), rot=(0, 0, math.pi / 2), caps=(k == 4, k == 0))
    save("camel")


def crenel(x, y, z, size, colour):
    """A stepped corner merlon, the mark of a kasbah's skyline."""
    K.box(colour, (size, size, size * 0.6), (x, y, z + size * 0.3), skip="z")
    K.box(colour, (size * 0.6, size * 0.6, size * 0.5), (x, y, z + size * 0.85), skip="z")
    K.lathe(colour, [(size * 0.3, z + size * 1.1), (0.0, z + size * 1.5)], n=4, loc=(x, y, 0), caps=(False, False), phase=math.pi / 4)


def kasbah():
    """A mud-brick house with a corner tower: battered walls, stepped
    merlons, a band of pattern pressed into the tower, palm beams, a
    striped awning over the door."""
    wall = lit(MUD, top=1.08, side=0.98, under=0.78)
    trim = lit(tone(MUD, 1.12), top=1.05, side=1.0, under=0.8)
    wood = lit(PALM_WOOD, top=1.15, side=1.0, under=0.8)
    roof = lit(tone(MUD, 0.84))
    # The house and the roof inside its parapet.
    K.box(wall, (6.4, 4.6, 3.3), (0.4, 0, 1.65), taper=(0.97, 0.96), skip="z")
    K.box(roof, (5.6, 3.8, 0.02), (0.4, 0, 3.02), skip="z")
    K.box(trim, (6.25, 4.45, 0.14), (0.4, 0, 3.3), skip="zZ")
    K.box(roof, (5.9, 4.1, 0.02), (0.4, 0, 3.36), skip="z")
    # The tower, at the left end and forward of the front wall.
    tx, ty = -2.75, -0.5
    K.box(wall, (2.6, 2.6, 5.6), (tx, ty, 2.8), taper=(0.9, 0.9), skip="z")
    K.box(roof, (2.0, 2.0, 0.02), (tx, ty, 5.35), skip="z")
    K.box(trim, (2.42, 2.42, 0.16), (tx, ty, 5.62), skip="zZ")
    for sx in (-1, 1):
        for sy in (-1, 1):
            crenel(tx + sx * 1.02, ty + sy * 1.02, 5.68, 0.42, trim)
    for sx, sy in ((1, -1), (1, 1), (-0.72, -1)):  # and on the house's corners
        crenel(0.4 + sx * 3.0, sy * 2.08, 3.36, 0.36, trim)
    # The pattern: a row of little pointed niches round the top of the tower, two slits below.
    shadow = tone(MUD, 0.55)
    for k in range(5):
        x = tx - 0.8 + 0.4 * k
        K.prism(shadow, [(-0.1, 4.55), (0.1, 4.55), (0.1, 4.8), (0.0, 4.95), (-0.1, 4.8)], 0.04, loc=(x, ty - 1.2, 0), caps=(True, False))
        K.prism(shadow, [(-0.1, 4.55), (0.1, 4.55), (0.1, 4.8), (0.0, 4.95), (-0.1, 4.8)], 0.04, loc=(tx + 1.2, ty - 0.8 + 0.4 * k, 0),
                rot=(0, 0, math.pi / 2), caps=(True, False))
    for x in (-0.35, 0.35):
        K.box(shadow, (0.14, 0.05, 0.7), (tx + x, ty - 1.25, 3.5), rot=(-0.036, 0, 0))
    K.window(tx, ty - 1.3, 2.1, w=0.55, h=0.7, frame="#3f8f8a")
    # Palm-log beams through the front wall under the parapet.
    for k in range(7):
        x = -0.9 + 0.62 * k
        K.tube(wood, [(x, -2.2, 2.72), (x, -2.62, 2.72)], 0.075, n=5, caps=(False, False))
        K.lathe("#c9a27a", [(0.075, 0.0), (0.0, 0.002)], n=5, loc=(x, -2.62, 2.72), rot=(math.pi / 2, 0, 0), caps=(False, False))
    # The door in a keyhole arch, and the windows.
    arch = [(-0.62, 0), (0.62, 0), (0.62, 1.55), (0.5, 1.95), (0.25, 2.22), (0, 2.3), (-0.25, 2.22), (-0.5, 1.95), (-0.62, 1.55)]
    K.prism(trim, [(x * 1.28, z * 1.08) for x, z in arch], 0.1, loc=(1.3, -2.28, 0), caps=(True, False))
    K.prism(lit("#2f7f86", top=1.0, side=1.0), arch, 0.06, loc=(1.3, -2.36, 0), caps=(True, False))
    K.box(tone("#2f7f86", 0.75), (0.035, 0.03, 2.2), (1.3, -2.4, 1.1), skip="Yz")
    for x in (1.12, 1.48):
        K.box(YELLOW, (0.06, 0.05, 0.06), (x, -2.41, 1.05))
    K.window(3.0, -2.26, 1.75, w=0.6, h=0.75, frame="#3f8f8a")
    K.window(-0.6, -2.3, 1.75, w=0.6, h=0.75, frame="#3f8f8a")
    K.window(3.58, 0.4, 1.75, w=0.6, h=0.75, frame="#3f8f8a", face=1, along="y")
    # An awning of striped cloth on two poles.
    for k in range(6):
        c = ["#c8452f", "#efe2c2"][k % 2]
        x0 = 0.25 + 0.36 * k
        K.add(lit(c, top=1.05, side=1.0, under=0.8), [(x0, -2.3, 2.62), (x0 + 0.36, -2.3, 2.62), (x0 + 0.36, -4.0, 2.2), (x0, -4.0, 2.2),
                                                       (x0 + 0.36, -4.05, 2.0), (x0, -4.05, 2.0)],
              [[0, 3, 2, 1], [0, 1, 2, 3], [3, 5, 4, 2], [3, 2, 4, 5]])
    for x in (0.3, 2.36):
        K.tube(wood, [(x, -3.95, 0), (x, -3.95, 2.2)], 0.045, n=4)
    # By the door: water jars, a rug over the wall.
    for k, (x, r) in enumerate([(2.5, 0.24), (2.95, 0.18)]):
        K.lathe(lit("#b4613c"), [(r * 0.55, 0.0), (r, r * 1.3), (r * 0.6, r * 2.3), (r * 0.8, r * 2.6)], n=7, loc=(x, -2.75, 0),
                caps=(False, False))
    for k, c in enumerate(["#a8322c", "#e8d9b8", "#a8322c", "#2f6f8f", "#a8322c"]):
        K.box(lit(c), (0.9, 0.03, 0.28), (-0.6, -2.3, 1.2 - 0.26 * k), rot=(-0.036, 0, 0), skip="Y")
    save("kasbah")


def tent():
    """A Bedouin tent: a long low roof of dark striped goat hair on poles,
    open along the front, rugs and cushions inside."""
    cloth = ["#3a2f2a", "#4a3c34", "#e6d6b4"]

    def stripe(centre, normal):
        k = int((centre.x + 20) / 1.6 + (0.5 if centre.y > 0 else 0))
        return tone(cloth[k % 2], 1.1 if normal.z > 0.3 else 0.88)
    wood = lit(PALM_WOOD, top=1.15, side=1.0, under=0.8)
    xs = [-3.2, -1.6, 0.0, 1.6, 3.2]
    ridge = [2.15, 2.45, 2.3, 2.45, 2.15]          # the roof sags between its poles
    front, back = -2.1, 2.3
    # The roof: ridge to the front poles, and ridge down to the back wall.
    for k in range(4):
        a, b = xs[k], xs[k + 1]
        za, zb = ridge[k], ridge[k + 1]
        mid = (a + b) / 2
        K.add(stripe, [(a, 0, za), (b, 0, zb), (b, front, 1.75), (a, front, 1.75), (mid, front * 0.5, (za + zb) / 2 - 0.42)],
              [[0, 4, 1], [1, 4, 2], [2, 4, 3], [3, 4, 0], [0, 1, 4], [1, 2, 4], [2, 3, 4], [3, 0, 4]])
        K.add(stripe, [(a, 0, za), (b, 0, zb), (b, back, 1.0), (a, back, 1.0), (b, back + 0.25, 0.0), (a, back + 0.25, 0.0)],
              [[0, 1, 2, 3], [3, 2, 1, 0], [3, 2, 4, 5], [5, 4, 2, 3]])
    for k in range(16):  # a woven band along the front edge
        x = xs[0] + 0.4 * k
        K.add(lit(["#e6d6b4", "#b8322c"][k % 2], top=1.0, side=1.0, under=0.9),
              [(x, front - 0.01, 1.77), (x + 0.4, front - 0.01, 1.77), (x + 0.4, front - 0.01, 1.5), (x, front - 0.01, 1.5)],
              [[0, 1, 2, 3], [3, 2, 1, 0]])
    for x, s in ((xs[0], -1), (xs[-1], 1)):  # the end walls
        K.add(stripe, [(x, 0, ridge[0]), (x, back, 1.0), (x + s * 0.2, back + 0.25, 0), (x + s * 0.25, front + 0.5, 0), (x, front, 1.75)],
              [[0, 1, 2, 3, 4], [4, 3, 2, 1, 0]])
    for k, x in enumerate(xs):
        K.tube(wood, [(x, 0, 0), (x, 0, ridge[k] + 0.12)], 0.05, n=4)
        K.tube(wood, [(x, front, 0), (x, front, 1.78)], 0.04, n=4)
        K.tube("#d9c7a5", [(x, front, 1.75), (x * 1.08, front - 1.5, 0.0)], 0.012, n=3, caps=(False, False))   # guy ropes
    # Inside: rugs, cushions, a brass coffee pot on a tray.
    for k, c in enumerate(["#a8322c", "#e0a22e", "#a8322c", "#2f6f8f", "#a8322c", "#e8d9b8", "#a8322c"]):
        K.box(lit(c, top=1.0), (0.8, 3.0, 0.04), (-2.4 + 0.8 * k, 0.1, 0.02), skip="z")
    for k, (x, y, c) in enumerate([(-2.3, 1.5, "#2f6f8f"), (-1.3, 1.6, "#c8452f"), (1.9, 1.55, "#e0a22e"), (2.7, 1.3, "#2f6f8f")]):
        K.blob(lit(c, top=1.08, under=0.8), 0.34, (x, y, 0.2), subdiv=1, scale=(1.3, 0.8, 0.5), lumps=0.05, seed=6400 + k)
    K.lathe(lit("#c9982e", top=1.2), [(0.42, 0.06), (0.45, 0.09)], n=8, loc=(0.4, -0.6, 0))
    K.lathe(lit("#d9a520", top=1.25, side=1.05), [(0.1, 0.09), (0.14, 0.2), (0.06, 0.38), (0.09, 0.44), (0.0, 0.52)], n=6,
            loc=(0.4, -0.6, 0), caps=(False, False))
    K.tube(lit("#d9a520", top=1.25), [(0.5, -0.6, 0.3), (0.66, -0.6, 0.4), (0.7, -0.6, 0.47)], [0.03, 0.02, 0.012], n=4)
    save("tent")


def well():
    """A desert well: a ring of stone, a pulley on a palm-wood frame, a
    bucket on its rope, and a trough for the camels."""
    stone = dappled(["#c9b08a", "#b89e7a", "#d6bf98"], 6500, top=1.1, under=0.75)
    wood = lit(PALM_WOOD, top=1.15, side=1.0, under=0.8)
    K.lathe(stone, [(1.08, 0.0), (1.0, 0.7), (0.72, 0.7), (0.72, 0.25)], n=10, caps=(False, False))
    K.lathe("#2b3a3a", [(0.72, 0.25), (0.0, 0.25)], n=10, caps=(False, False))                 # dark water a long way down
    for s in (-1, 1):
        K.tube(wood, [(s * 1.22, 0, 0), (s * 0.98, 0, 2.3)], 0.07, n=5)
    K.tube(wood, [(-1.15, 0, 2.22), (1.15, 0, 2.22)], 0.06, n=5)
    K.hoop(lit("#8a6a48", top=1.2), 0.17, [(-0.04, -0.05), (0.04, -0.05), (0.04, 0.05), (-0.04, 0.05)], n=8, loc=(0.1, 0, 2.02),
           rot=(math.pi / 2, 0, 0))
    K.tube("#d9c7a5", [(0.27, 0, 2.02), (0.27, 0, 1.25)], 0.014, n=3, caps=(False, False))
    K.tube("#d9c7a5", [(-0.07, 0, 2.02), (-0.75, 0.9, 0.75)], 0.014, n=3, caps=(False, False))   # and off to a peg
    K.lathe(wood, [(0.13, 0.95), (0.17, 1.25)], n=7, loc=(0.27, 0, 0), caps=(True, False))       # the bucket
    K.lathe("#3fa6a0", [(0.165, 1.2), (0.0, 1.2)], n=7, loc=(0.27, 0, 0), caps=(False, False))
    # The trough.
    K.box(stone, (2.4, 0.8, 0.45), (0.3, -1.9, 0.225), taper=(1.04, 1.1), skip="zZ")
    K.box(stone, (2.5, 0.88, 0.02), (0.3, -1.9, 0.45), skip="z")
    K.box("#3fa6a0", (2.2, 0.6, 0.02), (0.3, -1.9, 0.47), skip="z")
    save("well")


# ---------------------------------------------------------------- volcanic island

FERN = ["#3f9a48", "#52ad52", "#2f8440"]
BASALT = ["#3c393d", "#48444a", "#322f34", "#514a4a"]
THATCH = ["#c9a765", "#b8944f", "#d6b877"]


def tree_fern(i, far=False):
    """A tree fern: a dark shaggy trunk and a wide flat crown of long fronds,
    new ones standing curled in the middle."""
    rng = random.Random(7000 + i)
    h = 3.4 if i == 0 else 2.5
    lean = 0.3 if i == 0 else -0.2
    pts = [(lean * (k / 4) ** 2, 0, h * k / 4) for k in range(5)]
    top = Vector(pts[-1])
    if far:
        K.tube("#4a382c", [pts[0], pts[2], pts[4]], [0.22, 0.18, 0.16], n=3, caps=(False, False))
        for k in range(6):
            a = k * math.pi / 3 + 0.4 * i
            d = Vector((math.cos(a), math.sin(a), 0))
            s = Vector((-d.y, d.x, 0)) * 0.7
            mid = top + d * 1.4 + Vector((0, 0, 0.45))
            K.add(tone(FERN[k % 3], 0.95), [top, mid + s, top + d * 2.9 + Vector((0, 0, -0.3)), mid - s], [[0, 1, 2], [0, 2, 3]])
        return save("treefern_%d_far" % i)
    bark = [lit(c, top=1.15, side=1.0, under=0.7) for c in ("#4a382c", "#5a4636")]
    K.tube([bark[k % 2] for k in range(4)], pts, [0.27, 0.22, 0.2, 0.19, 0.23], n=5, caps=(False, False))
    K.lathe(bark[0], [(0.4, -0.05), (0.26, 0.3)], n=5, caps=(False, False))
    for k in range(8):
        a = k * 2 * math.pi / 8 + rng.uniform(-0.15, 0.15)
        frond(FERN[k % 3], top, a, 3.0 + rng.uniform(-0.3, 0.3), 0.75, 0.9, 0.55, segs=4)
    for k in range(3):  # fiddleheads
        a = k * 2.1 + 0.5
        K.tube(lit("#8fbf5a", top=1.15), [top, top + Vector((0.12 * math.cos(a), 0.12 * math.sin(a), 0.5)),
                                          top + Vector((0.3 * math.cos(a), 0.3 * math.sin(a), 0.72)),
                                          top + Vector((0.4 * math.cos(a), 0.4 * math.sin(a), 0.6))], [0.045, 0.04, 0.035, 0.05], n=3,
               caps=(False, True))
    save("treefern_%d" % i)


def lava_rock(i, far=False):
    """Basalt thrown out by the volcano: black, sharp-edged, pitted, rust
    where the rain has got at it."""
    def paint(centre, normal):
        c = BASALT[int(abs(centre.x * 7.3 + centre.y * 5.1 + centre.z * 9.7)) % 4]
        if normal.z > 0.75 and (int(centre.x * 3 + centre.y * 4 + 10) % 4 == 0):
            c = mix(c, "#6a4638", 0.4)                                    # rust on the tops
        z = normal.z
        return tone(c, round((1.0 + 0.35 * z if z > 0 else 1.0 + 0.3 * z) / 0.05) * 0.05)
    sc = [(1.2, 1.0, 0.9), (0.95, 1.2, 1.25), (1.5, 1.0, 0.65)][i]
    if far:
        K.blob(paint, 1.0, (0, 0, 0.25), subdiv=1, scale=sc, lumps=0.14, seed=7100 + i, floor=0, chops=9, chop_depth=(0.45, 0.8))
        return save("lavarock_%d_far" % i)
    K.blob(paint, 1.0, (0, 0, 0.25), subdiv=2, scale=sc, lumps=0.14, seed=7100 + i, floor=0, chops=9, chop_depth=(0.45, 0.8))
    rng = random.Random(7110 + i)
    for k in range(2):
        a = rng.uniform(0, 6.28)
        r = rng.uniform(0.3, 0.5)
        K.blob(paint, r, (1.0 * sc[0] * math.cos(a), 1.0 * sc[1] * math.sin(a), r * 0.3), subdiv=1, scale=(1.1, 0.9, 0.9), lumps=0.2,
               seed=7120 + 10 * i + k, floor=0, chops=3, chop_depth=(0.4, 0.8))
    save("lavarock_%d" % i)


def hibiscus(i, far=False):
    """A low hibiscus bush in flower: red on one, yellow on the other."""
    leaves = ["#3f8f40", "#4fa04a", "#327a38"]
    bloom = ["#e23a4a", "#f2b632"][i]
    if far:
        K.blob(lit(leaves[i], under=0.8), 0.6, (0, 0, 0.3), subdiv=1, scale=(1.2, 1.1, 0.85), lumps=0.12, seed=7200 + i, floor=0)
        return save("hibiscus_%d_far" % i)
    rng = random.Random(7210 + i)
    for k, (x, y, r) in enumerate([(0, 0, 0.5), (0.45, 0.2, 0.36), (-0.35, -0.3, 0.33)][:2 + i]):
        K.blob(dappled(leaves, 7220 + 10 * i + k, top=1.12, under=0.75), r, (x, y, r * 0.75), subdiv=1, scale=(1.1, 1.0, 0.9), lumps=0.18,
               seed=7230 + 10 * i + k, floor=0)
    for k in range(6):
        a, d, z = k * 1.05 + rng.uniform(-0.3, 0.3), rng.uniform(0.25, 0.55), rng.uniform(0.45, 0.8)
        x, y = d * math.cos(a), d * math.sin(a)
        K.lathe(bloom, [(0.0, 0.0), (0.12, 0.06), (0.0, 0.02)], n=5, loc=(x, y, z), rot=(0.8 * math.sin(a), -0.8 * math.cos(a), 0),
                caps=(False, False))
        K.lathe("#f6e27a", [(0.02, 0.02), (0.0, 0.12)], n=3, loc=(x, y, z), rot=(0.8 * math.sin(a), -0.8 * math.cos(a), 0),
                caps=(False, False))
    save("hibiscus_%d" % i)


def fale():
    """An island house: a floor on posts, open sides with a low rail, a
    big steep roof of thatch, steps up the front, a hammock under it."""
    wood = lit("#8a6238", top=1.15, side=1.0, under=0.75)
    darkwood = lit("#6b4a2b", top=1.15, side=1.0, under=0.75)
    thatch = dappled(THATCH, 7300, top=1.1, under=0.6)
    lx, ly, floor = 6.0, 4.4, 0.9
    for x in (-2.7, -0.9, 0.9, 2.7):
        for y in (-1.9, 1.9):
            K.tube(darkwood, [(x, y, 0), (x, y, 3.1)], 0.09, n=5)
    K.box(wood, (lx, ly, 0.16), (0, 0, floor))
    # Woven half-walls at the back and ends; the front is open.
    mat = dappled(["#d6bf8a", "#c4a970", "#e0cc9c"], 7310, top=1.0, under=0.9)
    K.box(mat, (lx - 0.3, 0.06, 1.0), (0, 1.9, floor + 0.58), skip="z")
    for s in (-1, 1):
        K.box(mat, (0.06, ly - 0.6, 1.0), (s * 2.7, 0, floor + 0.58), skip="z")
        K.tube(wood, [(s * 2.7, -1.9, floor + 0.75), (s * 0.9, -1.9, floor + 0.75)], 0.045, n=4)      # the front rail, a gap for the steps
    # The roof: hipped, its eaves well below the wall tops, a comb of thatch along the ridge.
    ez, rz = 2.75, 5.3
    eave = [(-3.7, -2.9, ez), (3.7, -2.9, ez), (3.7, 2.9, ez), (-3.7, 2.9, ez)]
    ridge = [(-1.5, 0, rz), (1.5, 0, rz)]
    K.add(thatch, eave + ridge, [[0, 1, 5, 4], [1, 2, 5], [2, 3, 4, 5], [3, 0, 4]])
    K.box(lit(THATCH[1], top=1.15, under=0.7), (3.5, 0.34, 0.26), (0, 0, rz + 0.06))
    for x in (-1.5, 1.5):
        K.tube(darkwood, [(x, -0.5, rz - 0.25), (x, 0.5, rz + 0.45)], 0.04, n=3)
        K.tube(darkwood, [(x, 0.5, rz - 0.25), (x, -0.5, rz + 0.45)], 0.04, n=3)
    # Steps, a hammock, a surfboard against a post, a stem of bananas.
    for k in range(4):
        K.box(wood, (1.5, 0.3, 0.07), (0, -2.35 - 0.3 * k, floor - 0.02 - 0.22 * k))
    for s in (-1, 1):
        K.tube(darkwood, [(s * 0.78, -2.2, floor), (s * 0.78, -3.4, 0.05)], 0.035, n=3)
    hang = [(-2.6, 0.9, 2.3), (-2.0, 0.9, 1.75), (-1.3, 0.9, 1.6), (-0.6, 0.9, 1.75), (0.0, 0.9, 2.3)]
    for k in range(4):
        (ax, ay, az), (bx, by, bz) = hang[k], hang[k + 1]
        w = 0.45 if 0 < k < 3 else 0.12
        w2 = 0.45 if k in (0, 1, 2) and k + 1 in (1, 2, 3) else 0.12
        K.add(lit(["#e8e2d0", "#3f8fb0"][k % 2], top=1.0, under=0.8), [(ax, ay - w if k else ay, az), (ax, ay + w if k else ay, az),
                                                                      (bx, by + (w2 if k < 3 else 0), bz), (bx, by - (w2 if k < 3 else 0), bz)],
              [[0, 1, 2, 3], [3, 2, 1, 0]])
    K.prism(lit("#f2c230", top=1.0, side=1.0), [(-0.26, 0), (0.26, 0), (0.3, 1.2), (0.2, 1.9), (0, 2.2), (-0.2, 1.9), (-0.3, 1.2)], 0.07,
            loc=(3.05, -2.05, 0.0), rot=(0.12, 0, 0.3))
    K.box("#e23a4a", (0.07, 0.075, 1.9), (3.05, -2.07, 1.0), rot=(0.12, 0, 0.3))
    K.tube(lit("#6fa03c", top=1.1), [(-2.9, -2.1, 2.55), (-2.95, -2.15, 2.2), (-2.95, -2.15, 1.75)], [0.03, 0.17, 0.05], n=5)
    save("fale")


def vent():
    """A fumarole: a low cone of cinders crusted yellow with sulphur, steam
    rolling up out of it. (The game lets the steam sway like a tree.)"""
    def crust(centre, normal):
        if centre.z > 0.42:
            return tone("#e0c83a", 1.05 if normal.z > 0.3 else 0.85)                  # sulphur round the mouth
        c = BASALT[int(abs(centre.x * 9 + centre.y * 7)) % 4]
        return tone(mix(c, "#b89a3a", 0.25 if centre.z > 0.25 else 0.0), 1.2 if normal.z > 0.4 else 0.95)
    wob = {}
    rng = random.Random(7400)
    K.lathe(crust, [(1.25, 0.0), (0.85, 0.3), (0.5, 0.62), (0.3, 0.7), (0.22, 0.45)], n=9, caps=(False, False),
            wobble=lambda k, j: wob.setdefault((k, j), rng.uniform(0.85, 1.15)))
    K.lathe("#2a2628", [(0.22, 0.45), (0.0, 0.4)], n=9, caps=(False, False))
    steam = [lit(c, top=1.0, side=0.97, under=0.88) for c in ("#f4f4f0", "#e9ecee", "#f8f8f6")]
    z, r, x = 0.9, 0.3, 0.0
    for k in range(5):
        K.blob(steam[k % 3], r, (x, 0.08 * math.sin(k * 2.0), z), subdiv=2, scale=(1.0, 1.0, 0.85), lumps=0.13, seed=7410 + k)
        z += r * 1.25
        r *= 1.33
        x += 0.12 * (k + 1)
    save("vent")


def plume():
    """The cloud over the crater: ash-grey where it leaves the mountain,
    whiter as it rises and spreads, leaning with the wind. Scaled up many
    times in the game."""
    z, r, x = 1.72, 2.2, 0.0
    for k in range(7):
        t = k / 6
        c = mix("#8a8684", "#f2f0ec", min(1.0, t * 1.5))
        K.blob(lit(c, top=1.0, side=0.94, under=0.78), r, (x, 0.5 * math.sin(k * 1.7), z), subdiv=2, scale=(1.1, 1.0, 0.8), lumps=0.16,
               seed=7500 + k)
        z += r * 1.05
        x += 0.9 + 0.7 * k
        r *= 1.24
    save("plume")


def stone_head():
    """A great stone head on a plinth: heavy brow, long nose, pursed lips,
    a red stone topknot."""
    stone = dappled(["#6a6660", "#5e5a56", "#757068"], 7600, top=1.2, under=0.7)
    # Seen from the side (x forward is +, facing -Y in the game so turn it).
    side = [(-0.55, 0.0), (0.62, 0.0), (0.66, 0.9), (0.5, 1.05), (0.72, 1.25), (0.7, 1.45), (0.56, 1.5), (0.6, 1.62), (0.88, 1.75),
            (0.94, 2.35), (0.62, 2.55), (0.74, 2.85), (0.6, 3.3), (-0.2, 3.45), (-0.6, 3.1), (-0.66, 1.4)]
    with K.group(rot=(0, 0, -math.pi / 2)):
        K.prism(stone, side, 1.0, taper=1.0)
        for s in (-1, 1):
            K.box(stone, (0.32, 0.12, 1.15), (0.0, s * 0.56, 2.3), rot=(0, 0.08, 0))                    # long ears
            K.box("#2c2a2a", (0.03, 0.2, 0.14), (0.675, s * 0.24, 2.62), rot=(0, -0.1, 0))             # eyes in the brow's shadow
        K.prism(stone, [(0.6, 1.7), (1.02, 1.82), (1.02, 2.3), (0.6, 2.5)], 0.3)                         # the nose stands proud
    K.lathe(lit("#9a4a36", top=1.15, under=0.7), [(0.5, 3.36), (0.56, 3.9), (0.3, 3.95), (0.28, 4.1), (0.0, 4.12)], n=8, loc=(0, 0.1, 0),
            caps=(False, False))
    K.box(dappled(["#5e5a56", "#6a6660"], 7601, top=1.15, under=0.7), (1.6, 1.9, 0.3), (0, 0, 0.05), taper=(0.94, 0.94))
    save("stonehead")


def outrigger():
    """An outrigger canoe drawn up on the sand, paddle across it."""
    hull = lit("#b85a2e", top=1.1, side=1.0, under=0.7)
    wood = lit("#c9a26a", top=1.1, side=1.0, under=0.75)
    K.tube([hull] * 6, [(-2.6, 0, 0.62), (-2.2, 0, 0.36), (-1.2, 0, 0.26), (0.0, 0, 0.24), (1.2, 0, 0.26), (2.2, 0, 0.36), (2.6, 0, 0.62)],
           [(0.0, 0.0), (0.2, 0.16), (0.27, 0.27), (0.29, 0.3), (0.27, 0.27), (0.2, 0.16), (0.0, 0.0)], n=6, up=(0, 0, 1),
           phase=math.pi / 6)
    K.box("#f2e8d0", (4.0, 0.5, 0.03), (0, 0, 0.47), taper=(0.9, 0.7))                                 # the open top, pale inside
    K.tube(wood, [(-1.9, -1.5, 0.16), (-0.9, -1.56, 0.12), (0.9, -1.56, 0.12), (1.9, -1.5, 0.16)], [0.0, 0.1, 0.1, 0.0], n=5)   # the float
    for x in (-0.8, 0.8):
        K.tube(wood, [(x, 0.25, 0.5), (x, -0.8, 0.56), (x, -1.52, 0.2)], 0.035, n=4)
    K.tube(wood, [(-0.5, 0.42, 0.5), (0.9, -0.3, 0.52)], 0.025, n=4)                                    # the paddle
    K.box(wood, (0.5, 0.2, 0.03), (1.08, -0.39, 0.52), rot=(0, 0, -0.47), taper=(1, 0.6))
    save("outrigger")


# ---------------------------------------------------------------- rainforest

JUNGLE = [["#2f7a3a", "#3c8c44", "#286a34"], ["#3f9048", "#4ea352", "#33803e"], ["#357f52", "#429260", "#2c6f46"]]
JUNGLE_BARK = "#6a5a48"


def jungle_tree(i, far=False):
    """A forest tree grown up to the light: a tall bare trunk, its leaves in
    flat layers at the top, lianas hanging from the boughs."""
    h = [8.5, 10.0, 7.2][i]
    cols = JUNGLE[i]
    crowns = [[(0, 0, h, 2.5, (1.25, 1.15, 0.5), 2), (1.7, 0.6, h - 1.5, 1.6, (1.2, 1.0, 0.45), 1),
               (-1.5, -0.9, h - 2.3, 1.5, (1.1, 1.2, 0.45), 1), (-0.4, 1.7, h - 1.0, 1.3, (1.1, 1.0, 0.5), 1)],
              [(0.2, 0, h, 2.8, (1.2, 1.3, 0.45), 2), (-1.9, 0.5, h - 1.8, 1.7, (1.2, 1.0, 0.45), 1),
               (1.6, -1.2, h - 2.6, 1.6, (1.0, 1.2, 0.5), 1)],
              [(0, 0, h, 2.3, (1.3, 1.2, 0.55), 2), (1.5, 1.0, h - 1.4, 1.5, (1.1, 1.1, 0.5), 1),
               (-1.6, 0.3, h - 2.0, 1.4, (1.2, 1.0, 0.45), 1), (0.3, -1.6, h - 2.8, 1.2, (1.0, 1.1, 0.5), 1)]][i]
    if far:
        K.tube(tone(JUNGLE_BARK, 0.9), [(0, 0, 0), (0, 0, h - 1.5)], [0.24, 0.14], n=3, caps=(False, False))
        K.blob(lit(cols[0], top=1.1, under=0.72), 3.0, (0, 0, h - 0.6), subdiv=1, scale=(1.3, 1.25, 0.55), lumps=0.1, seed=8000 + i)
        return save("jungle_%d_far" % i)
    K.broadleaf(cols, JUNGLE_BARK, crowns, h - 1.6, seed=8010 + 10 * i, lean=0.25 if i != 1 else -0.2, lumps=0.14)
    vine = lit("#4a7a3a", top=1.1, under=0.8)
    for k, (x, y, z, r, sc, d) in enumerate(crowns[1:3]):   # lianas
        K.tube(vine, [(x * 0.9, y * 0.9, z - r * 0.3), (x * 0.95, y * 0.9 + 0.15, z - 3.0), (x * 0.8, y * 0.85, max(0.5, z - 5.2 - k))],
               [0.035, 0.03, 0.02], n=3, caps=(False, False))
    save("jungle_%d" % i)


def kapok(i, far=False):
    """A forest giant standing through the canopy: plank buttresses at its
    foot, a pale smooth trunk, a wide flat umbrella of a crown."""
    h = 15.5 if i == 0 else 13.0
    bark = "#a39a88"
    leaf = ["#3a8a44", "#4a9c4e", "#2f7a3c"] if i == 0 else ["#4a9450", "#5aa65a", "#3c8446"]
    if far:
        K.tube(tone(bark, 0.92), [(0, 0, 0), (0, 0, h - 2)], [0.5, 0.26], n=3, caps=(False, False))
        K.blob(lit(leaf[0], top=1.1, under=0.7), 4.6, (0, 0, h - 0.4), subdiv=1, scale=(1.25, 1.2, 0.36), lumps=0.1, seed=8100 + i)
        return save("kapok_%d_far" % i)
    trunk = lit(bark, top=1.1, side=1.0, under=0.75)
    K.tube(trunk, [(0, 0, 0), (0.1, 0, h * 0.4), (0, 0.1, h * 0.75), (0, 0, h - 1.6)], [0.62, 0.46, 0.36, 0.26], n=6, caps=(False, False))
    for k in range(5):  # buttresses
        a = k * 2 * math.pi / 5 + 0.3 * i
        c, s = math.cos(a), math.sin(a)
        K.add(lit(tone(bark, 0.95 if k % 2 else 1.04), top=1.1, under=0.8),
              [(0.5 * c, 0.5 * s, 0), (1.7 * c, 1.7 * s, -0.1), (0.42 * c, 0.42 * s, 2.6), (0.95 * c - 0.1 * s, 0.95 * s + 0.1 * c, 0.7)],
              [[0, 1, 3], [3, 1, 2], [0, 3, 2]])
    spread = [(3.4, 0.6), (-2.6, 2.4), (-1.2, -3.3)] if i == 0 else [(3.0, -0.6), (-3.0, 1.2), (0.2, 3.1)]
    K.blob(dappled(leaf, 8110 + i, top=1.14, under=0.66), 3.3, (0, 0, h), subdiv=2, scale=(1.3, 1.25, 0.34), lumps=0.12, seed=8120 + i)
    for k, (x, y) in enumerate(spread):
        z = h - 0.9 - 0.4 * (k % 2)
        K.tube(trunk, [(0, 0, h - 2.2), (x * 0.55, y * 0.55, z - 0.7), (x, y, z - 0.2)], [0.17, 0.11, 0.05], n=3, caps=(False, False))
        K.blob(dappled(leaf, 8130 + 10 * i + k, top=1.14, under=0.66), 2.1, (x, y, z), subdiv=1, scale=(1.25, 1.2, 0.36), lumps=0.14,
               seed=8140 + 10 * i + k)
    save("kapok_%d" % i)


def ground_fern(i, far=False):
    """A fern of the forest floor, fronds arching out all round."""
    cols = ["#3f9a48", "#52ad52", "#2f8440"] if i == 0 else ["#4aa052", "#62b65c", "#378a44"]
    if far:
        for k in range(3):
            a = k * 2.1 + i
            blade(cols[k], (0.05 * math.cos(a), 0.05 * math.sin(a), 0), (1.1 * math.cos(a), 1.1 * math.sin(a), 0.55), 0.6,
                  bend=(0, 0, 0.3))
        return save("junglefern_%d_far" % i)
    rng = random.Random(8200 + i)
    n = 7 if i == 0 else 6
    for k in range(n):
        a = k * 2 * math.pi / n + rng.uniform(-0.2, 0.2)
        frond(cols[k % 3], (0, 0, 0.08), a, rng.uniform(1.1, 1.5), rng.uniform(1.1, 1.5), 0.04, 0.22)
    if i == 1:  # a new frond uncurling
        K.tube(lit("#8fbf5a", top=1.15), [(0, 0, 0), (0.03, 0, 0.5), (0.12, 0, 0.66), (0.18, 0, 0.56)], [0.03, 0.028, 0.025, 0.035], n=3)
    save("junglefern_%d" % i)


def moss_rock(i, far=False):
    """A boulder of the wet forest: grey stone, green with moss wherever it
    faces the sky."""
    def paint(centre, normal):
        if normal.z > 0.42:
            return tone(["#5f9a48", "#6fa852", "#528a42"][int(abs(centre.x * 5 + centre.y * 7)) % 3], 1.0 + 0.12 * normal.z)
        return tone(["#7a7e74", "#6c7068", "#868a7e"][int(abs(centre.x * 3 + centre.z * 11)) % 3], 0.98 + 0.25 * normal.z)
    sc = [(1.3, 1.05, 0.8), (1.0, 1.2, 1.05), (1.55, 1.0, 0.6)][i]
    if far:
        K.blob(paint, 1.0, (0, 0, 0.22), subdiv=1, scale=sc, lumps=0.1, seed=8300 + i, floor=0, chops=5, chop_depth=(0.6, 0.9))
        return save("mossrock_%d_far" % i)
    K.blob(paint, 1.0, (0, 0, 0.22), subdiv=2, scale=sc, lumps=0.06, seed=8300 + i, floor=0, chops=5, chop_depth=(0.6, 0.9))
    K.blob(paint, 0.45, (1.0 * sc[0], 0.35, 0.1), subdiv=1, scale=(1.1, 1.0, 0.8), lumps=0.1, seed=8310 + i, floor=0, chops=3)
    for k in range(3):  # a fern growing out of a crack
        a = 0.6 + 2.0 * k
        frond("#52ad52", (-0.5 * sc[0], 0.3, 0.55 * sc[2]), a, 0.7, 0.4, 0.3, 0.14, segs=2)
    save("mossrock_%d" % i)


def longhouse():
    """A longhouse on posts above the wet ground: plank walls, a steep
    palm-leaf roof, a veranda along the front with a ladder up to it,
    washing on a line, a dugout canoe underneath."""
    plank = dappled(["#8a6238", "#7a5632", "#96703f"], 8400, top=1.1, under=0.72)
    post = lit("#5a4028", top=1.15, side=1.0, under=0.75)
    leafroof = dappled(["#7a8a4a", "#8c9a56", "#6a7a40", "#9a9a5c"], 8401, top=1.1, under=0.6)
    lx, ly, floor = 9.0, 4.2, 1.5
    for x in (-4.1, -2.05, 0, 2.05, 4.1):
        for y in (-3.4, -1.9, 1.9):
            K.tube(post, [(x, y, 0), (x, y, floor)], 0.1, n=5, caps=(False, False))
    K.box(plank, (lx + 0.3, ly + 1.9, 0.16), (0, -0.85, floor))                    # the floor runs out under the veranda
    ridge = K.gable_house(plank, leafroof, (lx, ly), 2.3, 42, eave=1.9, verge=0.7, roof_thick=0.22, base=floor + 0.08,
                          under=tone("#5a4028", 0.9))
    K.box(lit("#8c9a56", top=1.15, under=0.7), (lx + 1.5, 0.4, 0.22), (0, 0, ridge + 0.2))
    for x in (-3.0, 0.2, 3.0):
        door(x, -ly / 2 - 0.02, floor + 0.08, 0.85, 1.8, "#3f6f5a", frame="#5a4028")
    for x in (-1.4, 1.6):
        K.window(x, -ly / 2 - 0.02, floor + 1.25, w=0.8, h=0.75, frame="#c9b48a", shutters="#3f6f5a")
    # The veranda's rail and its posts up to the eave.
    for x in (-4.4, -2.2, 2.2, 4.4):
        K.tube(post, [(x, -3.75, floor), (x, -3.75, floor + 2.2)], 0.07, n=4)
    for a, b in ((-4.4, -0.9), (0.9, 4.4)):
        K.tube(post, [(a, -3.75, floor + 0.85), (b, -3.75, floor + 0.85)], 0.045, n=4)
    for s in (-1, 1):  # the ladder
        K.tube(post, [(s * 0.55, -3.8, floor), (s * 0.55, -4.9, 0)], 0.05, n=4)
    for k in range(5):
        t = (k + 0.7) / 5.6
        K.tube(post, [(-0.55, -3.8 - 1.1 * t, floor * (1 - t)), (0.55, -3.8 - 1.1 * t, floor * (1 - t))], 0.035, n=3)
    # Washing between two of the veranda's posts.
    K.tube("#d9c7a5", [(2.2, -3.75, floor + 1.9), (4.4, -3.75, floor + 1.9)], 0.012, n=3, caps=(False, False))
    for k, (c, w, hgt) in enumerate([("#d8433b", 0.5, 0.7), ("#f2c230", 0.4, 0.5), ("#e8e2d0", 0.6, 0.8), ("#3f8fb0", 0.45, 0.6)]):
        x = 2.55 + 0.5 * k
        K.add(lit(c, top=1.0, under=0.85), [(x - w / 2, -3.76, floor + 1.9), (x + w / 2, -3.76, floor + 1.9),
                                            (x + w / 2, -3.78, floor + 1.9 - hgt), (x - w / 2, -3.78, floor + 1.9 - hgt)],
              [[0, 1, 2, 3], [3, 2, 1, 0]])
    # The dugout under the floor.
    hull = lit("#6b4a2b", top=1.15, side=1.0, under=0.7)
    K.tube([hull] * 4, [(-3.6, 0.4, 0.5), (-2.9, 0.4, 0.3), (-1.0, 0.4, 0.24), (0.9, 0.4, 0.3), (1.6, 0.4, 0.5)],
           [(0.0, 0.0), (0.2, 0.26), (0.25, 0.34), (0.2, 0.26), (0.0, 0.0)], n=6, up=(0, 0, 1), phase=math.pi / 6)
    save("longhouse")


def macaw():
    """A scarlet macaw on a dead stump: red, with yellow and blue in its
    wings and a long tail."""
    stump = lit("#6a5a48", top=1.2, side=1.0, under=0.75)
    K.tube(stump, [(0, 0, 0), (0.03, 0, 0.8), (0, 0.02, 1.45)], [0.17, 0.12, 0.09], n=5)
    K.tube(stump, [(0, 0, 1.15), (0.3, 0.05, 1.5), (0.42, 0.05, 1.55)], [0.05, 0.035, 0.03], n=4)
    red = lit("#d6322c", top=1.1, side=1.0, under=0.78)
    with K.group(loc=(0.32, 0.05, 1.56)):
        K.tube(red, [(0.02, 0, 0.04), (0.0, 0, 0.2), (0.03, 0, 0.36), (0.06, 0, 0.44)], [(0.05, 0.05), (0.085, 0.075), (0.07, 0.065), (0.055, 0.055)],
               n=6, up=(1, 0, 0))                                                                            # body up to the head
        K.blob(lit("#f4efe6"), 0.035, (0.09, 0, 0.44), subdiv=1, scale=(0.5, 1.25, 1.0))                     # the bare white face
        K.tube(dark("#2c2a2c"), [(0.1, 0, 0.45), (0.16, 0, 0.42), (0.15, 0, 0.36)], [0.03, 0.022, 0.0], n=4)   # the hooked bill
        for s in (-1, 1):
            K.box(BLACK, (0.012, 0.012, 0.014), (0.095, s * 0.045, 0.455))
            K.add("#d6322c", [(0.0, s * 0.075, 0.33), (-0.03, s * 0.09, 0.2), (0.03, s * 0.08, 0.24)], [[0, 1, 2]])
            K.add("#f2c230", [(-0.03, s * 0.09, 0.2), (0.03, s * 0.08, 0.24), (-0.05, s * 0.085, 0.1), (0.0, s * 0.08, 0.14)],
                  [[0, 1, 3, 2]])
            K.add("#2f6fc4", [(-0.05, s * 0.085, 0.1), (0.0, s * 0.08, 0.14), (-0.1, s * 0.05, -0.08)], [[0, 1, 2]])
        K.add(tone("#d6322c", 0.9), [(-0.03, 0.03, 0.08), (-0.03, -0.03, 0.08), (-0.2, 0, -0.5)], [[0, 1, 2], [2, 1, 0]])   # the tail
        K.add("#2f6fc4", [(-0.05, 0.02, 0.0), (-0.05, -0.02, 0.0), (-0.24, 0, -0.62)], [[0, 1, 2], [2, 1, 0]])
    save("macaw")


def mist():
    """The spray at the foot of a waterfall: low white billows. (It sways.)"""
    cols = [lit(c, top=1.0, side=0.97, under=0.9) for c in ("#f6f8f6", "#eef3f2", "#fafafa")]
    for k, (x, y, r) in enumerate([(0, 0, 0.95), (1.2, 0.5, 0.7), (-1.1, 0.8, 0.65), (0.3, -1.2, 0.6), (-0.6, -0.5, 0.8)]):
        K.blob(cols[k % 3], r, (x, y, r * 0.3), subdiv=1, scale=(1.3, 1.25, 0.4), lumps=0.15, seed=8600 + k, floor=0)
    save("mist")


# ---------------------------------------------------------------- savanna

ACACIA = [["#7d9440", "#8ea44a", "#6c8236"], ["#869a3e", "#98ac4c", "#748836"], ["#74903e", "#86a048", "#647e34"]]
ACACIA_BARK = "#5e4c3a"


def acacia(i, far=False):
    """An umbrella thorn: a leaning trunk forking into boughs that hold up
    a wide, flat crown."""
    h = [5.2, 6.0, 4.4][i]
    cols = ACACIA[i]
    pads = [[(0.3, 0, h, 2.7, (1.35, 1.25, 0.2), 2), (2.6, 0.9, h - 0.25, 1.7, (1.3, 1.2, 0.2), 1),
             (-2.3, -1.0, h - 0.35, 1.6, (1.25, 1.3, 0.2), 1), (-0.6, 2.4, h - 0.2, 1.5, (1.2, 1.2, 0.2), 1)],
            [(-0.2, 0.2, h, 3.0, (1.4, 1.2, 0.19), 2), (2.9, -0.6, h - 0.3, 1.8, (1.3, 1.25, 0.2), 1),
             (-2.8, 1.2, h - 0.4, 1.7, (1.3, 1.2, 0.2), 1)],
            [(0, 0, h, 2.4, (1.3, 1.35, 0.22), 2), (2.2, 1.3, h - 0.3, 1.5, (1.25, 1.2, 0.2), 1),
             (-1.9, -1.6, h - 0.2, 1.5, (1.3, 1.2, 0.2), 1), (1.0, -2.2, h - 0.4, 1.3, (1.2, 1.2, 0.2), 1)]][i]
    if far:
        K.tube(tone(ACACIA_BARK, 0.9), [(0, 0, 0), (0, 0, h - 0.4)], [0.2, 0.1], n=3, caps=(False, False))
        K.blob(lit(cols[0], top=1.1, under=0.7), 3.4, (0, 0, h), subdiv=1, scale=(1.35, 1.3, 0.19), lumps=0.08, seed=9000 + i)
        return save("acacia_%d_far" % i)
    bark = lit(ACACIA_BARK, top=1.15, side=1.0, under=0.75)
    lean = [0.5, -0.4, 0.3][i]
    fork = (lean, 0.1, h * 0.45)
    K.tube(bark, [(0, 0, 0), (lean * 0.6, 0.05, h * 0.25), fork], [0.26, 0.2, 0.17], n=6, caps=(False, False))
    for k, (x, y, z, r, sc, d) in enumerate(pads):
        K.tube(bark, [fork, ((fork[0] + x) * 0.5, (fork[1] + y) * 0.5, h * 0.72), (x * 0.85, y * 0.85, z - 0.2)],
               [0.13, 0.09, 0.05], n=4, caps=(False, False))
        K.blob(dappled(cols, 9010 + 10 * i + k, top=1.14, under=0.62), r, (x, y, z), subdiv=d, scale=sc, lumps=0.1,
               seed=9020 + 10 * i + k)
    save("acacia_%d" % i)


def kopje(i, far=False):
    """Granite boulders weathered round and heaped together."""
    def paint(centre, normal):
        c = ["#b39a7a", "#a38a6c", "#c0a888"][int(abs(centre.x * 3 + centre.y * 5 + centre.z * 7)) % 3]
        return tone(c, 0.8 + 0.3 * max(normal.z, 0) + (0.08 if normal.x > 0.3 else 0))
    sc = [(1.25, 1.0, 0.9), (1.0, 1.15, 1.15), (1.5, 1.1, 0.7)][i]
    if far:
        K.blob(paint, 1.0, (0, 0, 0.3), subdiv=1, scale=sc, lumps=0.05, seed=9100 + i, floor=0)
        return save("kopje_%d_far" % i)
    K.blob(paint, 1.0, (0, 0, 0.3), subdiv=2, scale=sc, lumps=0.04, seed=9100 + i, floor=0)
    K.blob(paint, 0.55, (0.95 * sc[0], 0.4, 0.15), subdiv=1, scale=(1.1, 1.0, 0.9), lumps=0.06, seed=9110 + i, floor=0)
    K.blob(paint, 0.4, (-0.7 * sc[0], -0.6, 0.1), subdiv=1, scale=(1, 1.1, 0.85), lumps=0.06, seed=9120 + i, floor=0)
    save("kopje_%d" % i)


def sav_grass(i, far=False):
    """A stand of tall gold grass."""
    cols = ["#d8c070", "#c9ae5c", "#e3cf88", "#b89c50"]
    rng = random.Random(9200 + i)
    if far:
        for k in range(3):
            a = k * 2.1 + i
            blade(cols[k], (0.1 * math.cos(a), 0.1 * math.sin(a), 0), (0.55 * math.cos(a), 0.55 * math.sin(a), 1.0), 0.55)
        return save("savgrass_%d_far" % i)
    for cx, cy, n, r in ([(0, 0, 14, 0.6)] if i == 0 else [(-0.3, 0.1, 8, 0.45), (0.32, -0.15, 8, 0.4)]):
        for k in range(n):
            a = k * 6.283 / n + rng.uniform(-0.25, 0.25)
            out = r * rng.uniform(0.4, 1.0)
            blade(cols[k % 4], (cx + 0.05 * math.cos(a), cy + 0.05 * math.sin(a), 0),
                  (cx + out * math.cos(a), cy + out * math.sin(a), rng.uniform(0.75, 1.1) * (1.4 - out)), 0.085,
                  bend=(0.1 * math.cos(a), 0.1 * math.sin(a), 0.12))
    save("savgrass_%d" % i)


def rondavel():
    """A round hut: mud walls painted in bands, a thatched cone of a roof,
    a blue door, clay pots beside it."""
    wall = banded(["#8a4a30", "#c9925c", "#c9925c", "#ead8ae", "#c9925c"], 0, 2.1)
    K.lathe(wall, [(2.3, 0), (2.3, 0.42), (2.3, 1.26), (2.3, 1.68), (2.3, 2.1)], n=12, caps=(False, False), phase=math.pi / 12)
    thatch = dappled(["#c9a85c", "#b8964e", "#d6b86c", "#a8864a"], 9300, top=1.12, under=0.6)
    K.lathe(thatch, [(3.0, 1.85), (2.0, 2.9), (0.9, 3.9), (0.0, 4.6)], n=12, caps=(True, False), phase=math.pi / 12)
    K.lathe(lit("#8a6a3a"), [(0.2, 4.3), (0.15, 4.7), (0.0, 4.95)], n=5, caps=(False, False))   # the topknot
    door(0, -2.3 * math.cos(math.pi / 12) - 0.01, 0, 0.8, 1.75, "#2f6f9f", frame="#ead8ae")
    clay = lit("#a8623a", top=1.15, side=1.0, under=0.75)
    for x, sc in ((1.05, 1.0), (1.55, 0.7)):
        K.lathe(clay, [(0.12, 0), (0.26, 0.2), (0.24, 0.42), (0.12, 0.56), (0.15, 0.62)], n=6, loc=(x, -2.6, 0), scale=(sc, sc, sc),
                caps=(True, False))
    # A bench of a split log by the door.
    K.box(lit("#7a5a3a", top=1.15), (0.95, 0.3, 0.1), (-1.25, -2.55, 0.38))
    for x in (-1.6, -0.9):
        K.box(lit("#5e4c3a"), (0.1, 0.24, 0.36), (x, -2.55, 0.18))
    save("rondavel")


def termite():
    """A termite mound: spires of red earth as tall as a rider."""
    def earth(centre, normal):
        c = ["#b0683c", "#a25c34", "#bd7646"][int(abs(centre.z * 4 + centre.x * 3)) % 3]
        return tone(c, 0.85 + 0.25 * max(normal.z, 0) + (0.07 if normal.x > 0.2 else 0))
    K.lathe(earth, [(0.75, 0), (0.6, 0.5), (0.42, 1.2), (0.3, 1.9), (0.14, 2.5), (0, 2.8)], n=6, caps=(False, False),
            wobble=lambda k, i: 1 + 0.18 * math.sin(k * 2.3 + i * 1.7))
    K.lathe(earth, [(0.45, 0), (0.3, 0.6), (0.15, 1.3), (0, 1.6)], n=5, loc=(0.6, 0.3, 0), caps=(False, False),
            wobble=lambda k, i: 1 + 0.15 * math.sin(k * 1.7 + i))
    K.lathe(earth, [(0.35, 0), (0.2, 0.5), (0, 1.0)], n=5, loc=(-0.5, -0.45, 0), caps=(False, False))
    save("termite")


def baobab():
    """A baobab: a trunk as fat as a hut, a few stubby boughs out of the
    top of it with a tuft of leaves on each."""
    def bark(centre, normal):
        c = ["#a0907e", "#948472", "#ab9b88"][int(abs(centre.z * 2 + centre.x * 3 + centre.y * 5)) % 3]
        return tone(c, 0.82 + 0.25 * max(normal.z, 0) + (0.08 if normal.x > 0.2 else 0))
    K.lathe(bark, [(2.0, -0.1), (1.6, 0.5), (1.7, 2.0), (1.75, 3.5), (1.5, 5.0), (1.1, 6.0)], n=8, caps=(False, True),
            wobble=lambda k, i: 1 + 0.06 * math.sin(k * 1.9 + i))
    rng = random.Random(9400)
    leaf = ["#7d9440", "#8ea44a", "#6c8236"]
    for k in range(6):
        a = k * 6.283 / 6 + rng.uniform(-0.3, 0.3)
        out, up = rng.uniform(2.6, 3.6), rng.uniform(7.2, 8.6)
        c, s = math.cos(a), math.sin(a)
        K.tube(bark, [(0.7 * c, 0.7 * s, 5.6), (1.6 * c, 1.6 * s, 6.6), (out * c, out * s, up)], [0.42, 0.26, 0.1], n=5,
               caps=(False, False))
        K.tube(bark, [(1.6 * c, 1.6 * s, 6.6), ((out - 0.3) * c - 0.9 * s, (out - 0.3) * s + 0.9 * c, up - 0.3)], [0.18, 0.06], n=3,
               caps=(False, False))
        K.blob(dappled(leaf, 9410 + k, top=1.12, under=0.65), 0.95, (out * c, out * s, up + 0.2), subdiv=1, scale=(1.3, 1.3, 0.5),
               lumps=0.12, seed=9420 + k)
    save("baobab")


def zebra():
    """A zebra standing, facing +X: stripes round the body, neck and legs."""
    W = lit("#efeae0", top=1.06, side=1.0, under=0.85)
    B = lit("#2b2726", top=1.45, side=1.1, under=0.9)

    def alt(n, start=0):
        return [W if (k + start) % 2 == 0 else B for k in range(n)]
    xs = [-0.78, -0.66, -0.5, -0.34, -0.18, -0.02, 0.14, 0.3, 0.46, 0.6, 0.7]
    rad = [(0.14, 0.12), (0.27, 0.22), (0.3, 0.25), (0.3, 0.26), (0.3, 0.27), (0.31, 0.27), (0.31, 0.27), (0.31, 0.26),
           (0.3, 0.25), (0.25, 0.2), (0.16, 0.13)]
    K.tube(alt(10), [(x, 0, 1.05 + 0.03 * abs(x)) for x in xs], rad, n=6, up=(0, 0, 1), phase=math.pi / 6)
    K.tube(alt(4, 1), [(0.56, 0, 1.12), (0.72, 0, 1.3), (0.84, 0, 1.48), (0.94, 0, 1.64), (1.0, 0, 1.74)],
           [(0.2, 0.13), (0.16, 0.11), (0.14, 0.1), (0.12, 0.095), (0.11, 0.09)], n=6, up=(0, 0, 1), caps=(False, False))
    K.tube([W, B, B], [(0.94, 0, 1.76), (1.12, 0, 1.7), (1.3, 0, 1.57), (1.4, 0, 1.49)],
           [(0.11, 0.1), (0.115, 0.1), (0.085, 0.08), (0.06, 0.065)], n=6, up=(0, 0, 1))
    K.add(B, [(0.6, 0, 1.3), (0.98, 0, 1.82), (0.92, 0, 1.95), (0.55, 0, 1.46)], [[0, 1, 2, 3], [3, 2, 1, 0]])   # the mane
    for s in (-1, 1):
        K.box(BLACK, (0.03, 0.015, 0.03), (1.14, s * 0.1, 1.74))
        K.add(W, [(0.98, s * 0.06, 1.84), (0.94, s * 0.14, 1.98), (1.03, s * 0.1, 1.83)], [[0, 1, 2], [2, 1, 0]])
        for x, top in ((0.5, 0.11), (-0.6, 0.13)):
            K.tube([W, B, W, B], [(x, s * 0.15, 1.0), (x, s * 0.15, 0.68), (x + 0.01, s * 0.15, 0.42), (x, s * 0.15, 0.12),
                                  (x + 0.02, s * 0.15, 0.0)],
                   [(top, 0.08), 0.06, 0.048, 0.04, 0.052], n=4, up=(1, 0, 0), caps=(False, True))
    K.tube([W, B], [(-0.76, 0, 1.12), (-0.9, 0, 0.85), (-0.9, 0, 0.5)], [0.03, 0.025, 0.045], n=3)
    save("zebra")


def gazelle():
    """A gazelle standing, facing +X: tan, white underneath, a black stripe
    along its side, ringed horns swept back."""
    def hide(centre, normal):
        if normal.z < -0.7:
            return tone("#f2ece0", 0.9)
        if normal.z < -0.2:
            return "#2e2a28"
        return tone("#cf9450", 0.92 + 0.14 * max(normal.z, 0))
    tan = lit("#cf9450", top=1.08, side=1.0, under=0.8)
    K.tube(hide, [(-0.44, 0, 0.66), (-0.36, 0, 0.64), (-0.18, 0, 0.62), (0.02, 0, 0.62), (0.2, 0, 0.63), (0.34, 0, 0.66), (0.42, 0, 0.7)],
           [(0.08, 0.07), (0.16, 0.12), (0.17, 0.13), (0.17, 0.13), (0.17, 0.13), (0.14, 0.1), (0.09, 0.07)], n=6, up=(0, 0, 1),
           phase=math.pi / 6)
    K.tube(tan, [(0.36, 0, 0.7), (0.48, 0, 0.86), (0.54, 0, 1.0)], [(0.1, 0.07), (0.07, 0.055), (0.06, 0.05)], n=6, up=(0, 0, 1),
           caps=(False, False))
    K.tube([tan, lit("#f2ece0")], [(0.5, 0, 1.02), (0.62, 0, 1.0), (0.74, 0, 0.94)], [(0.065, 0.06), (0.06, 0.055), (0.035, 0.035)], n=6,
           up=(0, 0, 1))
    K.add("#f2ece0", [(-0.46, 0.08, 0.74), (-0.46, -0.08, 0.74), (-0.47, 0, 0.5)], [[2, 1, 0]])                  # the white rump
    for s in (-1, 1):
        K.box(BLACK, (0.02, 0.012, 0.02), (0.6, s * 0.057, 1.03))
        K.add(tan, [(0.5, s * 0.04, 1.06), (0.45, s * 0.12, 1.14), (0.54, s * 0.07, 1.05)], [[0, 1, 2], [2, 1, 0]])
        K.tube(dark("#2e2a28"), [(0.53, s * 0.03, 1.07), (0.5, s * 0.05, 1.24), (0.42, s * 0.07, 1.36)], [0.016, 0.013, 0.0], n=3)
        for x, top in ((0.3, 0.06), (-0.34, 0.075)):
            K.tube([tan, tan, dark("#2e2a28")], [(x, s * 0.08, 0.6), (x + 0.01, s * 0.08, 0.34), (x, s * 0.08, 0.06), (x + 0.01, s * 0.08, 0.0)],
                   [(top, 0.045), 0.026, 0.02, 0.026], n=4, up=(1, 0, 0), caps=(False, True))
    K.tube(dark("#2e2a28"), [(-0.44, 0, 0.7), (-0.5, 0, 0.56)], [0.018, 0.012], n=3)
    save("gazelle")


def giraffe():
    """A giraffe standing, facing +X: a patchwork coat, a long neck."""
    coat = dappled(["#c8893a", "#b3742c", "#e6cf96", "#c8893a", "#a86a2a"], 9500, top=1.06, under=0.85)
    cream = lit("#e6cf96", top=1.06, side=1.0, under=0.82)
    brown = dark("#5e4024")
    K.tube(coat, [(-0.95, 0, 1.98), (-0.8, 0, 1.98), (-0.45, 0, 2.02), (0, 0, 2.1), (0.45, 0, 2.2), (0.75, 0, 2.32), (0.9, 0, 2.42)],
           [(0.16, 0.14), (0.4, 0.3), (0.44, 0.33), (0.46, 0.34), (0.48, 0.34), (0.38, 0.27), (0.22, 0.17)], n=8, up=(0, 0, 1),
           phase=math.pi / 8)
    K.tube(coat, [(0.72, 0, 2.36), (1.0, 0, 2.9), (1.22, 0, 3.5), (1.42, 0, 4.1), (1.54, 0, 4.5)],
           [(0.3, 0.2), (0.21, 0.15), (0.16, 0.13), (0.13, 0.11), (0.11, 0.1)], n=6, up=(0, 0, 1), caps=(False, False))
    K.tube([coat, cream, cream], [(1.46, 0, 4.52), (1.66, 0, 4.52), (1.88, 0, 4.42), (2.02, 0, 4.34)],
           [(0.12, 0.11), (0.125, 0.11), (0.085, 0.08), (0.06, 0.065)], n=6, up=(0, 0, 1))
    K.add(brown, [(0.8, 0, 2.62), (1.5, 0, 4.56), (1.42, 0, 4.62), (0.7, 0, 2.74)], [[0, 1, 2, 3], [3, 2, 1, 0]])   # the mane
    for s in (-1, 1):
        K.box(BLACK, (0.035, 0.015, 0.035), (1.7, s * 0.11, 4.56))
        K.add(cream, [(1.52, s * 0.08, 4.6), (1.46, s * 0.24, 4.66), (1.58, s * 0.12, 4.58)], [[0, 1, 2], [2, 1, 0]])
        K.tube([coat, brown], [(1.6, s * 0.05, 4.6), (1.58, s * 0.05, 4.78), (1.58, s * 0.05, 4.84)], [0.025, 0.022, 0.035], n=3)
        for x, top, z in ((0.62, 0.15, 2.0), (-0.72, 0.17, 1.85)):
            K.tube([coat, coat, cream, brown], [(x, s * 0.2, z), (x + 0.02, s * 0.2, 1.1), (x, s * 0.2, 1.0), (x + 0.01, s * 0.2, 0.1),
                                                (x + 0.03, s * 0.2, 0.0)],
                   [(top, 0.11), 0.075, 0.085, 0.055, 0.08], n=4, up=(1, 0, 0), caps=(False, True))
    K.tube([coat, brown], [(-0.93, 0, 2.0), (-1.05, 0, 1.5), (-1.04, 0, 1.05)], [0.035, 0.025, 0.05], n=3)
    save("giraffe")


def elephant():
    """An elephant standing, facing +X: big ears, a trunk hanging, tusks."""
    grey = lit("#8f8c88", top=1.1, side=1.0, under=0.74)
    pale = lit("#a09c96", top=1.08, side=1.0, under=0.78)
    ivory = lit("#ece4cc", top=1.05, side=1.0, under=0.85)
    K.tube(grey, [(-1.55, 0, 1.95), (-1.4, 0, 2.0), (-0.9, 0, 2.08), (-0.2, 0, 2.12), (0.5, 0, 2.1), (1.0, 0, 2.05), (1.3, 0, 2.05)],
           [(0.4, 0.3), (0.85, 0.7), (1.0, 0.85), (1.02, 0.88), (1.0, 0.84), (0.85, 0.7), (0.5, 0.45)], n=8, up=(0, 0, 1),
           phase=math.pi / 8)
    K.blob(grey, 0.78, (1.6, 0, 2.5), subdiv=1, scale=(0.95, 0.85, 1.1), lumps=0.04, seed=9600)
    K.tube([grey, grey, grey, pale], [(2.05, 0, 2.3), (2.4, 0, 1.75), (2.45, 0, 1.0), (2.4, 0, 0.45), (2.55, 0, 0.22)],
           [(0.3, 0.27), (0.22, 0.2), (0.16, 0.15), (0.11, 0.11), (0.09, 0.09)], n=6, up=(1, 0, 0))
    for s in (-1, 1):
        K.box(BLACK, (0.04, 0.02, 0.04), (2.05, s * 0.5, 2.62))
        K.add(lambda c, n, s=s: tone("#8f8c88", 1.02 if n.x > 0 else 0.84),
              [(1.5, s * 0.6, 3.05), (0.95, s * 1.3, 3.15), (0.55, s * 1.45, 2.5), (0.85, s * 1.2, 1.65), (1.45, s * 0.62, 1.95)],
              [[0, 1, 2, 3, 4], [4, 3, 2, 1, 0]])                                                              # an ear
        K.tube(ivory, [(1.95, s * 0.3, 1.95), (2.45, s * 0.36, 1.5), (2.85, s * 0.3, 1.62)], [0.075, 0.06, 0.0], n=4)
        for x in (0.75, -0.95):
            K.tube([grey, pale], [(x, s * 0.48, 1.6), (x, s * 0.48, 0.22), (x + 0.02, s * 0.48, 0.0)], [0.34, 0.27, 0.3], n=6,
                   caps=(False, True))
    K.tube([grey, dark("#3a3836")], [(-1.55, 0, 2.1), (-1.72, 0, 1.5), (-1.7, 0, 1.0)], [0.05, 0.035, 0.06], n=3)
    save("elephant")


# ---------------------------------------------------------------- fjords

def fjord_house(i):
    """A wooden house of the north on a stone footing: planked walls in
    red, ochre or white, pale trim; the red one under a turf roof."""
    paint = ["#a8322a", "#d6a23c", "#ecebe4"][i]
    trim = "#f4f2ec" if i < 2 else "#3f6f8f"
    lx, ly, wh = [(7.0, 5.0, 2.6), (6.2, 4.6, 3.0), (7.6, 5.2, 2.7)][i]
    wall = dappled([paint, tone(paint, 0.94), tone(paint, 1.05)], 9700 + i, top=1.08, under=0.75)
    K.box(lit("#7a7c80", top=1.1), (lx + 0.2, ly + 0.2, 0.5), (0, 0, 0.25), skip="z")
    if i == 0:
        roof = dappled(["#5f9a4c", "#6fa852", "#528a42", "#7fae58"], 9710, top=1.12, under=0.6)       # turf
    else:
        roof = dappled(["#4a4e56", "#42464e", "#545862"], 9710 + i, top=1.15, under=0.65)             # slate
    ridge = K.gable_house(wall, roof, (lx, ly), wh, 46 if i == 1 else 40, eave=0.45, verge=0.4, roof_thick=0.3 if i == 0 else 0.16,
                          base=0.5, under=trim)
    for sx in (-1, 1):
        for sy in (-1, 1):
            K.box(trim, (0.14, 0.14, wh), (sx * lx / 2, sy * ly / 2, 0.5 + wh / 2), skip="zZ")
    front = -ly / 2 - 0.02
    door(-lx * 0.22, front, 0.5, 0.9, 1.9, ["#2f5f4f", "#7a2a22", "#3f6f8f"][i], frame=trim)
    K.box(lit("#8a8c90", top=1.12), (1.5, 0.7, 0.42), (-lx * 0.22, front - 0.33, 0.21), skip="z")        # the step
    for x in (lx * 0.1, lx * 0.33):
        K.window(x, front, 0.5 + wh * 0.55, w=0.85, h=1.05, frame=trim)
    for x in (-lx * 0.25, lx * 0.25):
        K.window(x, ly / 2 + 0.02, 0.5 + wh * 0.55, w=0.85, h=1.05, frame=trim, face=1)
    K.window(lx / 2 + 0.02, 0, 0.5 + wh + 0.55, w=0.7, h=0.8, frame=trim, face=1, along="y")            # under the gable
    K.box(lit("#8a5a4a", top=1.1), (0.5, 0.5, 1.0), (lx * 0.24, 0.3, ridge - 0.1))                         # the chimney
    if i == 2:  # a pennant on a white pole
        K.tube("#f4f2ec", [(-lx / 2 - 1.6, -1.2, 0), (-lx / 2 - 1.6, -1.2, 5.6)], [0.05, 0.035], n=4)
        K.add("#c8322c", [(-lx / 2 - 1.6, -1.2, 5.5), (-lx / 2 - 1.6, -1.2, 5.1), (-lx / 2 - 0.2, -1.3, 5.0)], [[0, 1, 2], [2, 1, 0]])
    save("fjordhouse_%d" % i)


def naust():
    """A boathouse at the water's edge: red planks, a turf roof, double
    doors in the gable facing +X, a rowing boat keel-up beside it."""
    wall = dappled(["#a8322a", "#9c2e26", "#b23a30"], 9800, top=1.08, under=0.75)
    turf = dappled(["#5f9a4c", "#6fa852", "#528a42", "#7fae58"], 9801, top=1.12, under=0.6)
    lx, ly, wh = 6.0, 4.2, 1.9
    K.box(lit("#7a7c80", top=1.1), (lx + 0.2, ly + 0.2, 0.2), (0, 0, 0.1), skip="z")
    K.gable_house(wall, turf, (lx, ly), wh, 38, eave=0.4, verge=0.45, roof_thick=0.3, base=0.2, under="#f4f2ec")
    door(lx / 2 + 0.02, 0, 0.2, 2.4, 1.85, "#ecebe4", frame="#f4f2ec", face=1, along="y", knob=BLACK)
    K.window(-lx * 0.2, -ly / 2 - 0.02, 0.2 + wh * 0.6, w=0.7, h=0.7, frame="#f4f2ec")
    log = lit("#7a6248", top=1.15, side=1.0, under=0.75)
    for y in (-0.8, 0.8):  # the slip the boat is hauled up
        K.tube(log, [(lx / 2, y, 0.1), (lx / 2 + 4.2, y, 0.08)], 0.08, n=4)
    for k in range(4):
        K.tube(log, [(lx / 2 + 0.6 + k * 1.1, -1.0, 0.16), (lx / 2 + 0.6 + k * 1.1, 1.0, 0.16)], 0.06, n=3)
    hull = lit("#e8e2d0", top=1.05, side=0.98, under=0.8)
    K.tube([hull] * 4, [(-2.0, -3.2, 0.12), (-1.3, -3.2, 0.3), (0, -3.2, 0.36), (1.3, -3.2, 0.3), (2.0, -3.2, 0.12)],
           [(0.0, 0.0), (0.3, 0.45), (0.38, 0.6), (0.3, 0.45), (0.0, 0.0)], n=6, up=(0, 0, 1), phase=math.pi / 6)
    K.box("#3f6f8f", (2.9, 0.06, 0.06), (0, -3.2, 0.74))                                                # its keel
    save("naust")


def fish_rack():
    """A rack of cod drying in the wind: A-frames of poles, the fish hung
    in rows from the rails."""
    pole = lit("#8a7458", top=1.15, side=1.0, under=0.75)
    for x in (-2.4, 0, 2.4):
        for s in (-1, 1):
            K.tube(pole, [(x, s * 1.5, 0), (x, 0, 3.0)], 0.06, n=3, caps=(False, False))
    K.tube(pole, [(-2.7, 0, 2.95), (2.7, 0, 2.95)], 0.05, n=3)
    for s in (-1, 1):
        for z in (1.5, 2.25):
            y = s * 1.5 * (1 - z / 3.0)
            K.tube(pole, [(-2.7, y, z), (2.7, y, z)], 0.045, n=3, caps=(False, False))
            for k in range(7):
                x = -2.1 + 0.7 * k
                c = ["#d8cfb8", "#cfc4a8", "#e0d8c2"][(k + int(z * 2)) % 3]
                K.add(c, [(x - 0.09, y, z), (x + 0.09, y, z), (x + 0.05, y * 0.98, z - 0.55), (x - 0.05, y * 0.98, z - 0.55)],
                      [[0, 1, 2, 3], [3, 2, 1, 0]])
    save("fishrack")


def lupin(i, far=False):
    """Lupins by the road: spires of purple, pink and blue over a clump of leaves."""
    cols = ["#7a4fb0", "#c85a9a", "#5a5ab8", "#e6b8d8", "#8f5fc0"]
    green = ["#4f9a48", "#62ab52", "#3f8440"]
    rng = random.Random(9900 + i)
    if far:
        for k in range(3):
            a = k * 2.1 + i
            blade(cols[(k + i) % 3], (0.12 * math.cos(a), 0.12 * math.sin(a), 0), (0.3 * math.cos(a), 0.3 * math.sin(a), 1.0), 0.3)
        return save("lupin_%d_far" % i)
    n = 5 if i == 0 else 4
    for k in range(n):
        a = k * 6.283 / n + rng.uniform(-0.3, 0.3)
        r = rng.uniform(0.1, 0.38)
        x, y, h = r * math.cos(a), r * math.sin(a), rng.uniform(0.75, 1.05)
        K.tube(lit(green[2]), [(x * 0.5, y * 0.5, 0), (x, y, h * 0.4)], 0.018, n=3, caps=(False, False))
        K.lathe(lit(cols[(k + 2 * i) % 5], top=1.12, side=1.0, under=0.8), [(0.03, h * 0.36), (0.085, h * 0.5), (0.06, h * 0.8), (0, h)], n=4,
                loc=(x, y, 0), caps=(False, False), phase=k)
    for k in range(7):
        a = k * 6.283 / 7 + rng.uniform(-0.2, 0.2)
        blade(green[k % 3], (0.04 * math.cos(a), 0.04 * math.sin(a), 0), (0.5 * math.cos(a), 0.5 * math.sin(a), rng.uniform(0.2, 0.34)), 0.2,
              bend=(0, 0, 0.12))
    save("lupin_%d" % i)


# ---------------------------------------------------------------- lavender and vineyards

LAVENDER = ["#8e64b2", "#9a71be", "#8259a6", "#a47dc6"]   # a red-leaning violet: the sky's light blues it
LAVENDER_LEAF = ["#93a878", "#88a074", "#9db182"]         # the grey-green of the plants under the flowers
LIMESTONE = "#e8dcc0"
ROMAN_TILE = "#cf7a4a"
SHUTTER = "#7f93c8"       # the blue of Provence's shutters
PINE_BARK = "#9a6248"
STONE_PINE = [["#3f7a3c", "#4c8a44", "#356c36"], ["#47803a", "#558f44", "#3b7034"]]


def lavender(far=False):
    """A 6.4 m row of lavender along X: six round bushes side by side,
    each a dome of grey-green leaves with the flowers over its top and
    flower spikes standing out all round it. Bare ground shows between
    one row and the next, and under the bushes' sides."""
    rng = random.Random(10000)
    if far:
        # From further off: the row as a scalloped ridge, a swell for every
        # two bushes, pinched in between them.
        def paint(centre, normal):
            return tone(LAVENDER[3], 0.98 + 0.1 * max(normal.z, 0))
        rings = []
        for k in range(7):
            x = -3.2 + 6.4 * k / 6
            f = 1.0 if k % 2 else 0.74
            rings.append([Vector((x, -0.52 * f, 0)), Vector((x, 0.52 * f, 0)), Vector((x, 0, 0.7 * f))])
        for a, b in zip(rings, rings[1:]):
            K.add(paint, a + b, [[1, 4, 5, 2], [0, 2, 5, 3]])
        K.add(paint, rings[0] + rings[-1], [[0, 1, 2], [4, 3, 5]])
        return save("lavender_far")

    for k in range(6):
        x = -3.2 + 6.4 * (k + 0.5) / 6
        y = rng.uniform(-0.05, 0.05)
        size = rng.uniform(0.94, 1.08)
        flower = LAVENDER[k % 4]
        leaf = LAVENDER_LEAF[k % 3]

        def paint(centre, normal, flower=flower, leaf=leaf, size=size):
            if centre.z < 0.12 * size:
                return tone(leaf, 0.96 + 0.06 * max(normal.z, 0))
            # The flowers: a little lighter over the crown, where the spikes are thickest.
            return tone(flower, 0.94 + 0.1 * max(normal.z, 0))
        turn = rng.uniform(0, 1)
        K.lathe(paint, [(0.47, -0.04), (0.54, 0.17), (0.38, 0.5), (0, 0.64)], n=6, loc=(x, y, 0), scale=size,
                caps=(False, False), phase=turn)
        # Flower spikes: thin slivers standing out of the dome, each along
        # the dome's own slope there, so the bush is a soft burr and not a ball.
        for j in range(6):
            a = turn + (j + 0.5) * 2 * math.pi / 6 + rng.uniform(-0.25, 0.25)
            up = rng.uniform(0.55, 1.25) if j else 1.45     # how far up the dome (radians from level); one at the crown
            r, z = 0.5 * math.cos(up) * size, (0.2 + 0.4 * math.sin(up)) * size
            foot = Vector((x + r * math.cos(a), y + r * math.sin(a), z - 0.03))
            out = Vector((math.cos(up) * math.cos(a), math.cos(up) * math.sin(a), math.sin(up) + 0.6)).normalized()
            tip = foot + out * (rng.uniform(0.24, 0.34) if j else 0.22) * size
            side = Vector((-math.sin(a), math.cos(a), 0)) * 0.035
            K.add(tone(LAVENDER[(k + j) % 4], 1.06), [foot - side, foot + side, tip], [[0, 1, 2]])
    save("lavender")


def mas(i):
    """A Provencal farmhouse: pale limestone, a low roof of Roman tiles,
    blue shutters. The second has a dovecote tower and a lean-to."""
    stone = dappled([LIMESTONE, tone(LIMESTONE, 0.95), tone(LIMESTONE, 1.04)], 10100 + i, top=1.05, under=0.82)
    tile = dappled([ROMAN_TILE, tone(ROMAN_TILE, 0.9), tone(ROMAN_TILE, 1.08), "#d98e5a"], 10110 + i, top=1.1, under=0.62)
    lx, ly, wh = [(9.0, 5.4, 4.6), (7.4, 5.0, 4.2)][i]
    ridge = K.gable_house(stone, tile, (lx, ly), wh, 17, eave=0.4, verge=0.3, roof_thick=0.2)
    K.box(tone(ROMAN_TILE, 0.82), (lx + 0.6, 0.3, 0.12), (0, 0, ridge + 0.22))
    front = -ly / 2 - 0.02
    frame = "#d8c8a4"
    door(-lx * 0.18, front, 0, 1.0, 2.0, "#6f83b8", frame=frame)
    for x in (-lx * 0.36, lx * 0.08, lx * 0.32):
        K.window(x, front, wh * 0.72, w=0.75, h=1.05, frame=frame, shutters=SHUTTER)
    for x in (lx * 0.08, lx * 0.32):
        K.window(x, front, wh * 0.3, w=0.75, h=1.0, frame=frame, shutters=SHUTTER)
    for x in (-lx * 0.25, lx * 0.25):
        K.window(x, ly / 2 + 0.02, wh * 0.72, w=0.7, h=1.0, frame=frame, shutters=SHUTTER, face=1)
    K.window(-lx / 2 - 0.02, 0, wh * 0.7, w=0.7, h=1.0, frame=frame, shutters=SHUTTER, face=-1, along="y")
    B.chimney(lx * 0.3, 0.7, wh, ridge + 0.5, stone, size=0.55)
    if i == 0:
        # A lean-to along the east end, a terrace under a vine at the front.
        K.box(stone, (3.2, ly - 0.6, 2.6), (lx / 2 + 1.6, 0.3, 1.3), skip="zx")
        K.box(tile, (3.5, ly - 0.2, 0.18), (lx / 2 + 1.7, 0.3, 2.85), rot=(0, math.radians(14), 0))
        door(lx / 2 + 1.6, -ly / 2 + 0.58, 0, 1.6, 2.0, "#8a6a48", frame=frame, knob=BLACK)
        wood = lit("#8a6a4a", top=1.15, side=1.0, under=0.8)
        for x in (-0.6, 1.6, 3.8):
            K.box(wood, (0.12, 0.12, 2.4), (x, front - 2.0, 1.2), skip="zZ")
            K.box(wood, (0.1, 2.1, 0.1), (x, front - 1.0, 2.45))
        K.box(wood, (4.6, 0.1, 0.1), (1.6, front - 2.0, 2.4))
        for k in range(4):
            K.blob(dappled(["#5d8a3a", "#6c9a40", "#4f7d34"], 10120 + k, under=0.75), 0.8, (-0.2 + 1.2 * k, front - 1.1 + 0.2 * (k % 2), 2.6),
                   subdiv=1, scale=(1, 1.3, 0.3), lumps=0.2, seed=10130 + k)
    else:
        # The dovecote: a square tower with a pyramid of tiles, holes under the eaves.
        with K.group(loc=(-lx / 2 - 1.3, 0.6, 0)):
            K.box(stone, (2.9, 2.9, 7.0), (0, 0, 3.5), skip="z")
            K.lathe(tile, [(2.4, 6.9), (0.0, 7.9)], n=4, phase=math.pi / 4, caps=(True, False))
            for x in (-0.5, 0, 0.5):
                K.box(dark("#3a332c"), (0.22, 0.05, 0.26), (x, -1.46, 6.2), skip="Y")
            K.window(0, -1.47, 4.2, w=0.6, h=0.9, frame=frame, shutters=SHUTTER)
            K.window(0, -1.47, 1.6, w=0.6, h=0.9, frame=frame, shutters=SHUTTER)
    for k, x in enumerate((-lx * 0.36, -lx * 0.3)):  # oil jars by the door
        K.lathe(lit("#c8793f", top=1.12), [(0.14, 0.0), (0.3, 0.3), (0.28, 0.55), (0.16, 0.7), (0.2, 0.76)], n=6,
                loc=(x + 0.35 * k, front - 0.55 - 0.3 * k, 0), caps=(False, False))
    save("mas_%d" % i)


def moulin():
    """A windmill on its hill: a round stone tower, a cone of a cap, four
    sails of lattice."""
    stone = dappled([LIMESTONE, tone(LIMESTONE, 0.93), tone(LIMESTONE, 1.04), "#d8c8a4"], 10200, top=1.05, under=0.8)
    K.lathe(stone, [(2.6, 0), (2.45, 2.0), (2.3, 4.0), (2.2, 6.0)], n=12, caps=(False, False), phase=math.pi / 12)
    cap = dappled(["#8a6f58", "#7c6450", "#967a60"], 10201, top=1.12, under=0.6)
    K.lathe(cap, [(2.5, 5.9), (1.4, 7.2), (0.0, 8.3)], n=12, caps=(True, False), phase=math.pi / 12)
    door(0, -2.6 * math.cos(math.pi / 12) + 0.03, 0, 0.95, 1.9, "#6f83b8", frame="#d8c8a4")
    K.window(0, -2.36, 4.0, w=0.55, h=0.8, frame="#d8c8a4", shutters=SHUTTER)
    wood = lit("#8a7458", top=1.12, side=1.0, under=0.75)
    hub = (0, -2.9, 6.5)
    K.tube(wood, [(0, -1.6, 6.6), hub], 0.14, n=5)
    for k in range(4):
        a = math.radians(22 + 90 * k)
        with K.group(loc=hub, rot=(0, a, 0)):
            K.box(wood, (0.12, 0.1, 5.2), (0, -0.05, 2.6))                     # the stock
            for z in (1.2, 2.0, 2.8, 3.6, 4.4, 5.1):
                K.box(wood, (1.15, 0.05, 0.06), (0.55, -0.06, z))                # the bars
            K.box(wood, (0.06, 0.05, 4.0), (1.1, -0.06, 3.15))
            K.add("#efe8d6", [(0.08, -0.08, 1.25), (1.05, -0.08, 1.25), (1.05, -0.08, 5.05), (0.08, -0.08, 5.05)],
                  [[0, 1, 2, 3], [3, 2, 1, 0]])                                    # the canvas
    save("moulin")


def borie():
    """A shepherd's hut of dry stone, laid without mortar into a beehive."""
    def paint(centre, normal):
        c = ["#cfc2a4", "#bfb294", "#d8ccb0", "#b0a488"][int(abs(centre.z * 5 + centre.x * 3 + centre.y * 2)) % 4]
        return tone(c, 0.82 + 0.26 * max(normal.z, 0) + (0.06 if normal.x > 0.2 else 0))
    K.lathe(paint, [(2.1, 0), (2.05, 0.8), (1.85, 1.6), (1.4, 2.4), (0.75, 3.0), (0.0, 3.25)], n=10, caps=(False, False),
            phase=math.pi / 10)
    K.box(dark("#2c2620"), (0.8, 0.1, 1.35), (0, -2.0, 0.675), skip="Yz")
    K.box(lit("#b8ac90", top=1.1), (1.2, 0.3, 0.2), (0, -1.98, 1.45))                                  # the lintel
    save("borie")


def hives():
    """Beehives in a row at the edge of the lavender, each its own colour."""
    K.box(lit("#8a7458", top=1.12), (3.4, 0.6, 0.1), (0, 0, 0.35))
    for x in (-1.5, 1.5):
        K.box(lit("#6e5c46"), (0.1, 0.5, 0.3), (x, 0, 0.15), skip="z")
    for k, c in enumerate(["#e8dcc0", "#8fb0d8", "#e6c860", "#b8d0a0"]):
        x = -1.2 + 0.8 * k
        K.box(lit(c, top=1.08, side=0.98, under=0.78), (0.56, 0.5, 0.62), (x, 0, 0.71), skip="z")
        K.box(lit("#c8c4bc", top=1.15), (0.66, 0.6, 0.06), (x, 0, 1.05))
        K.box(BLACK, (0.2, 0.02, 0.03), (x, -0.26, 0.45))
    save("hives")


def stone_pine(i, far=False):
    """An umbrella pine: a tall bare trunk, red-brown, holding up a wide
    dome of dark needles."""
    h = [8.2, 6.8][i]
    cols = STONE_PINE[i]
    lean = [0.5, -0.35][i]
    if far:
        K.tube(tone(PINE_BARK, 0.9), [(0, 0, 0), (lean, 0, h - 1.0)], [0.22, 0.12], n=3, caps=(False, False))
        K.blob(lit(cols[0], top=1.12, under=0.66), 2.9, (lean, 0, h), subdiv=1, scale=(1.2, 1.15, 0.42), lumps=0.08, seed=10300 + i)
        return save("stonepine_%d_far" % i)
    bark = lit(PINE_BARK, top=1.12, side=1.0, under=0.75)
    fork = (lean * 0.8, 0.05, h * 0.68)
    K.tube(bark, [(0, 0, 0), (lean * 0.3, 0.1, h * 0.3), fork], [0.3, 0.22, 0.17], n=6, caps=(False, False))
    pads = [[(0.0, 0.0, h + 0.1, 2.5, 2), (1.9, 0.8, h - 0.5, 1.6, 1), (-1.8, -0.7, h - 0.45, 1.6, 1), (-0.2, 1.9, h - 0.6, 1.5, 1)],
            [(0.0, 0.0, h, 2.3, 2), (1.8, -0.9, h - 0.5, 1.5, 1), (-1.7, 0.9, h - 0.45, 1.5, 1), (0.3, 1.8, h - 0.6, 1.3, 1)]][i]
    for k, (x, y, z, r, d) in enumerate(pads):
        x += lean
        K.tube(bark, [fork, ((fork[0] + x) * 0.5, (fork[1] + y) * 0.5, h * 0.84), (x * 0.9, y * 0.9, z - 0.3)], [0.12, 0.08, 0.05], n=4,
               caps=(False, False))
        K.blob(dappled(cols, 10310 + 10 * i + k, top=1.14, under=0.6), r, (x, y, z), subdiv=d, scale=(1.15, 1.1, 0.5), lumps=0.1,
               seed=10320 + 10 * i + k)
    save("stonepine_%d" % i)


def poppy(i, far=False):
    """Poppies in the verge: red cups nodding on thin stems over a tuft of grass."""
    red = ["#d83a2c", "#e2462f", "#c83228"]
    green = ["#7a9a4a", "#8aa854", "#6a8a42"]
    rng = random.Random(10400 + i)
    if far:
        for k in range(3):
            a = k * 2.1 + i
            blade(green[k % 3], (0.1 * math.cos(a), 0.1 * math.sin(a), 0), (0.3 * math.cos(a), 0.3 * math.sin(a), 0.5), 0.3)
        K.lathe(lit(red[i], top=1.2), [(0.3, 0.5), (0.0, 0.66)], n=3, caps=(True, False))
        return save("poppy_%d_far" % i)
    n = 5 if i == 0 else 4
    for k in range(n):
        a = k * 6.283 / n + rng.uniform(-0.3, 0.3)
        r = rng.uniform(0.1, 0.42)
        x, y, h = r * math.cos(a), r * math.sin(a), rng.uniform(0.42, 0.7)
        K.tube(lit(green[2]), [(x * 0.4, y * 0.4, 0), (x, y, h)], 0.012, n=3, caps=(False, False))
        K.lathe(lit(red[(k + i) % 3], top=1.2, side=1.0, under=0.75), [(0.02, h - 0.02), (0.1, h + 0.03), (0.085, h + 0.09)], n=5,
                loc=(x, y, 0), caps=(False, False), phase=k)
        K.lathe(dark("#2a2228"), [(0.03, h + 0.02), (0.0, h + 0.03)], n=3, loc=(x, y, 0), caps=(False, False))
    for k in range(8):
        a = k * 6.283 / 8 + rng.uniform(-0.2, 0.2)
        blade(green[k % 3], (0.04 * math.cos(a), 0.04 * math.sin(a), 0), (0.34 * math.cos(a), 0.34 * math.sin(a), rng.uniform(0.3, 0.46)), 0.12,
              bend=(0, 0, 0.1))
    save("poppy_%d" % i)


# ---------------------------------------------------------------- cherry blossom valley

BLOSSOM = [["#f6bfd0", "#f9d0dc", "#f0a9c2", "#fbe2ea"], ["#f9d3de", "#fbe4ec", "#f4bccd", "#ffffff"], ["#f2a6c0", "#f6bcd0", "#ea90b0", "#f9d0dc"]]
CHERRY_BARK = "#4a3530"
CEDAR = [["#2f6a3c", "#3a7a46", "#285c34"], ["#35723e", "#42824a", "#2c6236"]]
VERMILION = "#d2402c"
PLASTER = "#f0eadc"
DARK_TIMBER = "#4a3a30"
ROOF_TILE = "#4a5058"      # the blue-grey of fired tiles


def sakura(i, far=False):
    """A cherry tree in full bloom: a dark trunk forking low, boughs
    spreading wide, and clouds of pink blossom along them."""
    h = [5.0, 5.8, 4.4][i]
    cols = BLOSSOM[i]
    pads = [[(0.2, 0.0, h, 2.0, 2), (2.0, 0.7, h - 0.7, 1.5, 1), (-1.9, -0.6, h - 0.8, 1.5, 1), (-0.2, 1.9, h - 0.9, 1.4, 1)],
            [(0.0, 0.2, h, 2.2, 2), (2.2, -0.6, h - 0.8, 1.6, 1), (-2.1, 0.9, h - 0.9, 1.5, 1), (0.3, -1.9, h - 1.1, 1.3, 1)],
            [(0.0, 0.0, h, 1.9, 2), (1.8, 1.0, h - 0.7, 1.4, 1), (-1.7, -1.2, h - 0.6, 1.4, 1), (-1.0, 1.7, h - 1.0, 1.2, 1)]][i]
    if far:
        K.tube(tone(CHERRY_BARK, 0.9), [(0, 0, 0), (0, 0, h - 1.6)], [0.2, 0.12], n=3, caps=(False, False))
        K.blob(lit(cols[0], top=1.08, under=0.8), 2.8, (0, 0, h - 0.4), subdiv=1, scale=(1.25, 1.2, 0.62), lumps=0.1, seed=11000 + i)
        return save("sakura_%d_far" % i)
    bark = lit(CHERRY_BARK, top=1.2, side=1.0, under=0.8)
    lean = [0.3, -0.25, 0.2][i]
    fork = (lean, 0.05, h * 0.36)
    K.tube(bark, [(0, 0, 0), (lean * 0.5, 0.02, h * 0.2), fork], [0.28, 0.22, 0.19], n=6, caps=(False, False))
    for k, (x, y, z, r, d) in enumerate(pads):
        K.tube(bark, [fork, ((fork[0] + x) * 0.55, (fork[1] + y) * 0.55, h * 0.62), (x * 0.9, y * 0.9, z - 0.4)], [0.13, 0.09, 0.05], n=4,
               caps=(False, False))
        K.blob(dappled(cols, 11010 + 10 * i + k, top=1.08, under=0.78), r, (x, y, z), subdiv=d, scale=(1.15, 1.1, 0.7), lumps=0.14,
               seed=11020 + 10 * i + k)
    save("sakura_%d" % i)


def cedar(i, far=False):
    """A Japanese cedar: a straight red-brown trunk bare for a third of its
    height, then tier on tier of dark green, narrow as a spire."""
    h = [15.0, 12.0][i]
    cols = CEDAR[i]
    if far:
        K.tube(tone("#7a4a38", 0.9), [(0, 0, 0), (0, 0, h * 0.4)], [0.3, 0.2], n=3, caps=(False, False))
        K.lathe(lit(cols[0], top=1.1, under=0.7), [(1.9, h * 0.3), (1.2, h * 0.62), (0.0, h)], n=4, caps=(True, False))
        return save("cedar_%d_far" % i)
    K.tube(lit("#7a4a38", top=1.1, side=1.0, under=0.75), [(0, 0, 0), (0.05, 0, h * 0.2), (0, 0, h * 0.45)], [0.36, 0.3, 0.22], n=6,
           caps=(False, False))
    tiers = 4
    for k in range(tiers):
        z0 = h * (0.28 + 0.6 * k / tiers)
        z1 = h * (0.28 + 0.6 * (k + 1) / tiers) + h * 0.07
        r = (2.1 - 1.4 * k / tiers) * (1.0 if i == 0 else 0.9)
        K.lathe(dappled(cols, 11100 + 10 * i + k, top=1.12, under=0.6), [(r * 0.55, z0 - 0.3), (r, z0), (r * 0.55, (z0 + z1) / 2), (0.12 if k < tiers - 1 else 0.0, z1)],
                n=6, caps=(False, False), phase=0.5 * k, wobble=lambda s, p, k=k: 1.0 + 0.12 * (((s * 7 + k * 3) % 5) / 4.0 - 0.5))
    save("cedar_%d" % i)


def bamboo(i, far=False):
    """A clump of bamboo: jointed green canes leaning out, feathery tops."""
    rng = random.Random(11200 + i)
    cane = ["#7fae4c", "#6fa044", "#8cba58"]
    leaf = ["#8fc058", "#7fb24e", "#a0cc66"]
    n = 6 if i == 0 else 5
    if far:
        for k in range(3):
            a = k * 2.1 + i
            blade(leaf[k % 3], (0.3 * math.cos(a), 0.3 * math.sin(a), 0), (1.5 * math.cos(a), 1.5 * math.sin(a), 6.2), 1.8)
        return save("bamboo_%d_far" % i)
    for k in range(n):
        a = k * 6.283 / n + rng.uniform(-0.3, 0.3)
        r = rng.uniform(0.15, 0.55)
        x, y, h = r * math.cos(a), r * math.sin(a), rng.uniform(5.0, 6.6)
        lx, ly = x + 0.9 * math.cos(a), y + 0.9 * math.sin(a)
        K.tube([lit(cane[k % 3]), lit(cane[(k + 1) % 3]), lit(cane[k % 3])], [(x, y, 0), (x * 1.3, y * 1.3, h * 0.4), ((x + lx) / 2, (y + ly) / 2, h * 0.75), (lx, ly, h)],
               [0.055, 0.05, 0.04, 0.015], n=3, caps=(False, False))
        K.blob(dappled(leaf, 11210 + 10 * i + k, top=1.12, under=0.7), 0.75, (lx * 0.9, ly * 0.9, h * 0.86), subdiv=1, scale=(1.0, 1.0, 1.25),
               lumps=0.25, seed=11220 + 10 * i + k)
    save("bamboo_%d" % i)


def azalea(i, far=False):
    """An azalea clipped round, thick with flowers."""
    cols = [["#e8508c", "#f070a4", "#d83c7a", "#4f8a48"], ["#f58a6c", "#f8a080", "#ee7458", "#5a9650"]][i]
    if far:
        K.blob(lit(cols[0], top=1.1, under=0.75), 0.6, (0, 0, 0.32), subdiv=0, scale=(1.2, 1.2, 0.75), seed=11300 + i, floor=0.0)
        return save("azalea_%d_far" % i)
    K.blob(dappled(cols, 11310 + i, top=1.1, under=0.72), 0.62, (0, 0, 0.34), subdiv=2, scale=(1.25, 1.15, 0.78), lumps=0.12, seed=11320 + i,
           floor=0.0)
    K.blob(dappled(cols, 11330 + i, top=1.1, under=0.72), 0.4, (0.55, 0.2, 0.24), subdiv=1, scale=(1.1, 1.1, 0.8), lumps=0.12, seed=11340 + i,
           floor=0.0)
    save("azalea_%d" % i)


def _hip_roof(colour, lx, ly, z, rise, over=0.9, flare=0.25, ridge=0.45):
    """A hipped roof with upturned eaves over a hall lx by ly: the eaves at
    height z, the ridge (a share `ridge` of the length) `rise` above."""
    ex, ey = lx / 2 + over, ly / 2 + over
    mx, my = ex * 0.62, ey * 0.55
    rx = lx * ridge / 2
    pts = [(-ex, -ey, z + flare), (ex, -ey, z + flare), (ex, ey, z + flare), (-ex, ey, z + flare),
           (-mx, -my, z + rise * 0.3), (mx, -my, z + rise * 0.3), (mx, my, z + rise * 0.3), (-mx, my, z + rise * 0.3),
           (-rx, 0, z + rise), (rx, 0, z + rise),
           (0, -ey, z), (ex, 0, z), (0, ey, z), (-ex, 0, z)]
    faces = [[0, 10, 4], [10, 5, 4], [10, 1, 5], [1, 11, 5], [11, 6, 5], [11, 2, 6], [2, 12, 6], [12, 7, 6], [12, 3, 7], [3, 13, 7],
             [13, 4, 7], [13, 0, 4], [4, 5, 9, 8], [6, 7, 8, 9], [5, 6, 9], [7, 4, 8],
             [0, 1, 2, 3][::-1]]
    K.add(colour, pts, faces)


def minka(i):
    """A farmhouse of the valley: white plaster between dark posts on a
    stone footing, sliding screens; the first under a tall roof of thatch,
    the second under grey tiles."""
    lx, ly, wh = [(8.4, 5.6, 2.5), (7.4, 5.0, 2.7)][i]
    plaster = lit(PLASTER, top=1.04, side=1.0, under=0.85)
    timber = lit(DARK_TIMBER, top=1.2, side=1.0, under=0.8)
    K.box(lit("#8c8a84", top=1.1), (lx + 0.5, ly + 0.5, 0.35), (0, 0, 0.175), skip="z")
    K.box(plaster, (lx, ly, wh), (0, 0, 0.35 + wh / 2), skip="zZ")
    for k in range(6):
        x = -lx / 2 + lx * k / 5
        for s in (-1, 1):
            K.box(timber, (0.16, 0.08, wh), (x, s * (ly / 2 + 0.02), 0.35 + wh / 2), skip="zZ")
    for s in (-1, 1):
        K.box(timber, (lx + 0.1, 0.08, 0.16), (0, s * (ly / 2 + 0.02), 0.35 + wh - 0.08))
        K.box(timber, (0.08, ly, 0.16), (s * (lx / 2 + 0.02), 0, 0.35 + wh - 0.08))
        K.box(timber, (0.08, 0.16, wh), (s * (lx / 2 + 0.02), 0, 0.35 + wh / 2), skip="zZ")
    front = -ly / 2 - 0.05
    for k in (1, 2, 3):  # paper screens between the posts
        x = -lx / 2 + lx * (k + 0.5) / 5
        K.box(lit("#f8f2e0", top=1.0, side=1.05), (lx / 5 - 0.3, 0.04, wh * 0.72), (x, front, 0.35 + wh * 0.4), skip="Y")
        for dz in (0.2, 0.42, 0.64):
            K.box(timber, (lx / 5 - 0.3, 0.05, 0.035), (x, front - 0.01, 0.35 + wh * dz), skip="Y")
        K.box(timber, (0.035, 0.05, wh * 0.72), (x, front - 0.01, 0.35 + wh * 0.4), skip="Y")
    K.box(lit("#9a7a58", top=1.15), (lx * 0.62, 1.0, 0.12), (lx * 0.02, front - 0.5, 0.5))                 # the veranda
    for x in (-lx * 0.28, lx * 0.32):
        K.box(timber, (0.1, 0.1, 0.45), (x, front - 0.9, 0.225), skip="z")
    if i == 0:
        thatch = dappled(["#a89468", "#98845c", "#b8a478", "#8c7850"], 11400, top=1.1, under=0.6)
        _hip_roof(thatch, lx, ly, 0.35 + wh - 0.2, 3.6, over=0.8, flare=0.0, ridge=0.5)
        K.box(lit("#6e5e44", top=1.15), (lx * 0.56, 0.7, 0.3), (0, 0, 0.35 + wh + 3.45))
    else:
        tile = dappled([ROOF_TILE, tone(ROOF_TILE, 0.92), tone(ROOF_TILE, 1.1)], 11401, top=1.2, under=0.6)
        _hip_roof(tile, lx, ly, 0.35 + wh - 0.1, 2.3, over=0.9, flare=0.22, ridge=0.5)
        K.box(tone(ROOF_TILE, 0.8), (lx * 0.54, 0.3, 0.22), (0, 0, 0.35 + wh + 2.25))
        # A pine clipped into clouds by the door.
        K.tube(lit(CHERRY_BARK), [(lx * 0.42, front - 1.6, 0), (lx * 0.46, front - 1.5, 1.2), (lx * 0.38, front - 1.7, 2.1)], [0.1, 0.08, 0.05], n=4,
               caps=(False, False))
        for k, (dx, dz, r) in enumerate([(0.0, 2.2, 0.6), (0.35, 1.5, 0.45), (-0.3, 1.2, 0.4)]):
            K.blob(dappled(CEDAR[0], 11410 + k, top=1.15, under=0.65), r, (lx * 0.4 + dx, front - 1.65, dz), subdiv=1, scale=(1.2, 1.2, 0.5),
                   lumps=0.1, seed=11420 + k)
    save("minka_%d" % i)


def torii():
    """A shrine gate over a path, vermilion, the top beam curving up at its ends. The path runs along Y."""
    red = lit(VERMILION, top=1.1, side=1.0, under=0.75)
    black = dark("#2a2624")
    for s in (-1, 1):
        K.tube([black, red, red], [(s * 1.75, 0, 0), (s * 1.72, 0, 0.5), (s * 1.6, 0, 4.2), (s * 1.58, 0, 4.9)], [0.2, 0.19, 0.16, 0.16], n=6,
               caps=(False, True))
    K.box(red, (4.2, 0.2, 0.3), (0, 0, 3.9))                                                           # the tie beam
    K.box(red, (0.2, 0.16, 0.7), (0, 0, 4.4))
    for s in (-1, 1):  # the lintel and its black cap, in three lengths so they lift at the ends
        K.box(red, (2.0, 0.3, 0.32), (s * 1.9, 0, 5.02), rot=(0, -s * 0.11, 0))
        K.box(black, (2.15, 0.42, 0.14), (s * 2.0, 0, 5.26), rot=(0, -s * 0.11, 0))
    K.box(red, (1.9, 0.3, 0.32), (0, 0, 4.93))
    K.box(black, (1.9, 0.42, 0.14), (0, 0, 5.16))
    save("torii")


def stone_lantern():
    """A stone lantern by the road: a post, a lamp box with a window lit, a cap like a little roof."""
    stone = lit("#9a9890", top=1.15, side=1.0, under=0.75)
    moss = lit("#7f9468", top=1.15, side=1.0, under=0.75)
    K.lathe([stone, moss], [(0.38, 0), (0.34, 0.16), (0.14, 0.26)], n=6, caps=(False, False))
    K.lathe(stone, [(0.13, 0.24), (0.11, 1.0), (0.3, 1.1)], n=6, caps=(False, True))
    K.box(stone, (0.42, 0.42, 0.4), (0, 0, 1.3))
    for a in range(4):
        with K.group(rot=(0, 0, a * math.pi / 2)):
            K.box("#f6d27a", (0.2, 0.02, 0.22), (0, -0.215, 1.3), skip="Y")
    K.lathe([stone, moss], [(0.52, 1.52), (0.2, 1.74), (0.0, 1.78)], n=6, caps=(True, False), phase=math.pi / 6)
    K.lathe(stone, [(0.09, 1.76), (0.11, 1.88), (0.0, 1.98)], n=5, caps=(False, False))
    save("lantern")


def pagoda():
    """A five-storey pagoda: vermilion posts and white walls, each storey
    under a wide grey roof turned up at the corners, a spire of rings."""
    tile = dappled([ROOF_TILE, tone(ROOF_TILE, 0.92), tone(ROOF_TILE, 1.1)], 11500, top=1.2, under=0.55)
    red = lit(VERMILION, top=1.1, side=1.0, under=0.72)
    white = lit(PLASTER, top=1.04, side=1.0, under=0.85)
    K.box(lit("#8c8a84", top=1.1), (7.4, 7.4, 0.6), (0, 0, 0.3), skip="z")
    z = 0.6
    for k in range(5):
        w = 5.0 - 0.62 * k
        hgt = 2.5 - 0.15 * k
        K.box(white, (w, w, hgt), (0, 0, z + hgt / 2), skip="zZ")
        for sx in (-1, 1):
            for sy in (-1, 1):
                K.box(red, (0.24, 0.24, hgt), (sx * w / 2, sy * w / 2, z + hgt / 2), skip="zZ")
        for a in range(4):
            with K.group(rot=(0, 0, a * math.pi / 2)):
                K.box(red, (w, 0.1, 0.2), (0, -w / 2 - 0.03, z + hgt - 0.1))
                K.box(red, (w, 0.1, 0.16), (0, -w / 2 - 0.03, z + 0.3))
                K.box(lit("#5a3a2c"), (w * 0.26, 0.06, hgt * 0.62), (0, -w / 2 - 0.03, z + 0.3 + hgt * 0.31), skip="Y")
        _hip_roof(tile, w, w, z + hgt - 0.15, 1.0, over=1.5 - 0.1 * k, flare=0.38, ridge=0.0)
        z += hgt + 0.55
    brass = lit("#b89a4a", top=1.3, side=1.0, under=0.7)
    K.tube(brass, [(0, 0, z), (0, 0, z + 3.6)], [0.09, 0.04], n=4)
    for k in range(5):
        K.lathe(brass, [(0.36 - 0.05 * k, z + 0.6 + 0.5 * k), (0.36 - 0.05 * k, z + 0.72 + 0.5 * k)], n=6, caps=(True, True))
    save("pagoda")


def temple():
    """A temple hall on a stone platform: vermilion columns along the
    front, white walls, a great grey roof sweeping out over the steps."""
    tile = dappled([ROOF_TILE, tone(ROOF_TILE, 0.92), tone(ROOF_TILE, 1.1)], 11600, top=1.2, under=0.55)
    red = lit(VERMILION, top=1.1, side=1.0, under=0.72)
    white = lit(PLASTER, top=1.04, side=1.0, under=0.85)
    stone = lit("#8c8a84", top=1.12, side=1.0, under=0.8)
    lx, ly, wh = 11.0, 7.0, 3.4
    K.box(stone, (lx + 3.0, ly + 3.0, 1.0), (0, 0, 0.5), skip="z")
    for k in range(4):  # the steps
        K.box(stone, (4.0, 0.4, 1.0 - 0.25 * k), (0, -ly / 2 - 1.7 - 0.4 * k, (1.0 - 0.25 * k) / 2), skip="zY")
    K.box(white, (lx, ly, wh), (0, 0, 1.0 + wh / 2), skip="zZ")
    for k in range(7):
        x = -lx / 2 + lx * k / 6
        K.tube(red, [(x, -ly / 2 - 0.9, 1.0), (x, -ly / 2 - 0.9, 1.0 + wh)], 0.17, n=6, caps=(False, False))
        K.box(red, (0.2, 0.1, wh), (x, ly / 2 + 0.03, 1.0 + wh / 2), skip="zZ")
    K.box(red, (lx + 0.4, 0.3, 0.3), (0, -ly / 2 - 0.9, 1.0 + wh - 0.15))
    for s in (-1, 1):
        K.box(red, (0.1, ly, 0.24), (s * (lx / 2 + 0.03), 0, 1.0 + wh - 0.12))
    for x in (-lx / 6, lx / 6):  # the great doors, open on the dark inside
        K.box(lit("#5a3a2c"), (lx / 6 - 0.3, 0.06, wh * 0.78), (x * 0.5 + (-0.9 if x < 0 else 0.9), -ly / 2 - 0.03, 1.0 + wh * 0.39), skip="Y")
    K.box(dark("#2a2220"), (1.5, 0.05, wh * 0.78), (0, -ly / 2 - 0.02, 1.0 + wh * 0.39), skip="Y")
    for x in (-lx * 0.36, lx * 0.36):
        K.box(lit("#f8f2e0", top=1.0, side=1.05), (1.5, 0.05, 1.5), (x, -ly / 2 - 0.03, 1.0 + wh * 0.55), skip="Y")
        K.box(red, (1.6, 0.06, 0.08), (x, -ly / 2 - 0.04, 1.0 + wh * 0.55), skip="Y")
        K.box(red, (0.08, 0.06, 1.5), (x, -ly / 2 - 0.04, 1.0 + wh * 0.55), skip="Y")
    _hip_roof(tile, lx, ly + 1.2, 1.0 + wh - 0.1, 3.4, over=1.7, flare=0.5, ridge=0.6)
    K.box(tone(ROOF_TILE, 0.8), (lx * 0.64, 0.4, 0.35), (0, 0, 1.0 + wh + 3.4))
    for s in (-1, 1):
        K.lathe(lit("#b89a4a", top=1.3), [(0.16, 0), (0.22, 0.3), (0.0, 0.7)], n=5, loc=(s * lx * 0.32, 0, 1.0 + wh + 3.55), caps=(False, False))
    save("temple")


# ---------------------------------------------------------------- neon city by night
# Colours whose brightest channel is near full glow in the dark (see
# Light::glow and world.fs): signs, lit windows, lamps. Everything else
# here is kept dark so that it doesn't.

NEON = ["#ff3fa4", "#35e8ff", "#ffe04a", "#a05cff", "#4dff9a", "#ff6a3c"]
WARM = ["#ffd98a", "#ffe6a8", "#ffc870"]         # a room with its lights on
CONCRETE = ["#2c303e", "#34313f", "#262c38", "#30343c"]


def _lit_windows(rng, w, d, z0, floors, cols, share, floor_h=3.5, tint=None):
    """Lit windows on the four walls of a block w by d: each a small bright
    pane, `share` of them lit (the dark ones are left out: they're wall)."""
    for face in range(4):
        along = w if face % 2 == 0 else d
        out = (d if face % 2 == 0 else w) / 2 + 0.02
        pw = along / cols * 0.62
        for f in range(floors):
            z = z0 + floor_h * (f + 0.5)
            for k in range(cols):
                if rng.random() > share:
                    continue
                c = rng.choice(WARM) if rng.random() < 0.72 else (tint or rng.choice(NEON))
                u = -along / 2 + along * (k + 0.5) / cols
                q = [(u - pw / 2, z - 0.8), (u + pw / 2, z - 0.8), (u + pw / 2, z + 0.8), (u - pw / 2, z + 0.8)]
                if face == 0:
                    pts = [(x, -out, zz) for x, zz in q]
                elif face == 2:
                    pts = [(-x, out, zz) for x, zz in q]
                elif face == 1:
                    pts = [(out, -x, zz) for x, zz in q][::-1]
                else:
                    pts = [(-out, x, zz) for x, zz in q][::-1]
                K.add(c, pts, [[0, 1, 2, 3]])


def tower(i):
    """A block of the city at night: dark concrete, windows lit here and
    there, a sign or a light on the roof. Four heights, 16 to 70 m."""
    rng = random.Random(12000 + i)
    w, d, floors = [(12, 10, 4), (14, 12, 8), (16, 14, 13), (18, 16, 19)][i]
    h = floors * 3.5 + 1.5
    wall = lit(CONCRETE[i], top=1.3, side=1.0, under=0.8)
    K.box(wall, (w, d, h), (0, 0, h / 2), skip="z")
    K.box(lit(tone(CONCRETE[i], 0.8), top=1.3), (w + 0.4, d + 0.4, 0.5), (0, 0, h + 0.25))
    _lit_windows(rng, w, d, 1.0, floors, [4, 4, 5, 5][i], [0.5, 0.45, 0.4, 0.36][i], tint=NEON[(i * 2 + 1) % 6])
    c = NEON[i]
    if i == 0:  # a sign standing on the roof, over the street
        K.box(dark("#1a1c24"), (7.0, 0.3, 2.4), (0, -d / 2 + 0.6, h + 1.9))
        K.add(c, [(-3.2, -d / 2 + 0.44, h + 1.0), (3.2, -d / 2 + 0.44, h + 1.0), (3.2, -d / 2 + 0.44, h + 2.8), (-3.2, -d / 2 + 0.44, h + 2.8)],
              [[0, 1, 2, 3]])
    elif i == 1:  # a strip of light down each front corner
        for s in (-1, 1):
            K.box(c, (0.35, 0.35, h - 2), (s * (w / 2 + 0.05), -d / 2 - 0.05, h / 2 + 1), skip="zZ")
    elif i == 2:  # a crown of light round the top, a set-back storey above it
        K.box(c, (w + 0.5, d + 0.5, 0.5), (0, 0, h - 1.0), skip="zZ")
        K.box(wall, (w * 0.6, d * 0.6, 5), (0, 0, h + 2.5), skip="z")
        K.box(NEON[3], (w * 0.6 + 0.3, d * 0.6 + 0.3, 0.35), (0, 0, h + 4.6), skip="zZ")
    else:  # a spire with a red light, bands of light up the front
        K.box(wall, (w * 0.55, d * 0.55, 8), (0, 0, h + 4), skip="z")
        K.tube(lit("#3a3e4a"), [(0, 0, h + 8), (0, 0, h + 20)], [0.35, 0.1], n=4)
        K.box("#ff3a30", (0.7, 0.7, 0.7), (0, 0, h + 20.2))
        for s in (-1, 1):
            K.box(c, (0.4, 0.3, h - 6), (s * w * 0.3, -d / 2 - 0.05, h / 2), skip="zZY")
    save("tower_%d" % i)


def shop(i):
    """A shophouse on the street: the shop lit behind its glass, a sign
    over it and another hung down the corner, rooms above."""
    rng = random.Random(12100 + i)
    w, d, h = [(8.0, 7.0, 7.4), (7.0, 6.5, 10.6), (9.0, 7.0, 6.8)][i]
    wall = lit(CONCRETE[(i + 1) % 4], top=1.3, side=1.0, under=0.8)
    K.box(wall, (w, d, h), (0, 0, h / 2), skip="z")
    K.box(lit(tone(CONCRETE[i], 0.8), top=1.3), (w + 0.3, d + 0.3, 0.3), (0, 0, h + 0.15))
    f = -d / 2 - 0.03
    c, c2 = NEON[(i * 2) % 6], NEON[(i * 2 + 3) % 6]
    K.add(WARM[i], [(-w * 0.42, f, 0.5), (w * 0.2, f, 0.5), (w * 0.2, f, 2.7), (-w * 0.42, f, 2.7)], [[0, 1, 2, 3]])       # the shop window
    K.box(dark("#1a1c24"), (0.12, 0.06, 2.2), (-w * 0.11, f - 0.02, 1.6), skip="Y")
    K.add(WARM[(i + 1) % 3], [(w * 0.26, f, 0.1), (w * 0.42, f, 0.1), (w * 0.42, f, 2.4), (w * 0.26, f, 2.4)], [[0, 1, 2, 3]])  # the door
    K.box(dark("#22242e"), (w * 0.94, 1.3, 0.14), (0, f - 0.6, 3.0), rot=(math.radians(-10), 0, 0))                          # the awning
    K.box(dark("#1a1c24"), (w * 0.8, 0.25, 1.2), (0, f - 0.1, 4.0))                                                           # the sign over it
    K.add(c, [(-w * 0.37, f - 0.24, 3.55), (w * 0.37, f - 0.24, 3.55), (w * 0.37, f - 0.24, 4.45), (-w * 0.37, f - 0.24, 4.45)], [[0, 1, 2, 3]])
    for k in range(4):  # (dark marks on it: the writing)
        x = -w * 0.28 + w * 0.56 * k / 3
        K.box(dark("#1a1c24"), (w * 0.09, 0.03, 0.5), (x, f - 0.26, 4.0), skip="Y")
    # The sign down the corner: blocks of light, one over another.
    n = int((h - 4.2) / 0.9)
    K.box(dark("#1a1c24"), (0.9, 0.2, n * 0.9 + 0.3), (w / 2 + 0.5, f - 0.3, 4.4 + n * 0.45))
    for k in range(n):
        for s in (-1, 1):
            y = f - 0.3 + s * 0.11
            pts = [(w / 2 + 0.15, y, 4.5 + 0.9 * k), (w / 2 + 0.85, y, 4.5 + 0.9 * k), (w / 2 + 0.85, y, 5.2 + 0.9 * k), (w / 2 + 0.15, y, 5.2 + 0.9 * k)]
            K.add(c2, pts if s < 0 else pts[::-1], [[0, 1, 2, 3]])
    _lit_windows(rng, w, d, 3.6 if i != 1 else 4.6, 1 if i != 1 else 2, 3, 0.6, floor_h=3.0)
    if i == 2:  # lanterns on a line across the front
        for k in range(5):
            K.lathe("#ff5a3c", [(0.0, 0.0), (0.2, 0.15), (0.2, 0.4), (0.0, 0.55)], n=5, loc=(-w * 0.4 + w * 0.2 * k, f - 1.2, 2.9), caps=(False, False))
    save("shop_%d" % i)


def street_lamp():
    """A street lamp: a tall pole, an arm out over the road (+X), the light at its end."""
    pole = lit("#3a3e4a", top=1.3, side=1.0, under=0.8)
    K.tube(pole, [(0, 0, 0), (0, 0, 6.6), (0.5, 0, 7.2), (2.2, 0, 7.3)], [0.11, 0.08, 0.07, 0.06], n=5)
    K.box(pole, (0.9, 0.34, 0.14), (2.3, 0, 7.3))
    K.box("#fff0c0", (0.8, 0.28, 0.08), (2.3, 0, 7.2))
    save("streetlamp")


def vending():
    """Two vending machines side by side against a wall, glowing."""
    for k, (c, x) in enumerate((("#35e8ff", -0.6), ("#ff3fa4", 0.6))):
        K.box(lit(["#d8dce4", "#c23a4a"][k], top=1.0, side=0.6, under=0.5), (1.1, 0.8, 1.9), (x, 0, 0.95), skip="z")
        K.add("#fff6dc", [(x - 0.45, -0.41, 0.85), (x + 0.45, -0.41, 0.85), (x + 0.45, -0.41, 1.75), (x - 0.45, -0.41, 1.75)], [[0, 1, 2, 3]])
        K.add(c, [(x - 0.45, -0.41, 0.3), (x + 0.45, -0.41, 0.3), (x + 0.45, -0.41, 0.7), (x - 0.45, -0.41, 0.7)], [[0, 1, 2, 3]])
        for j in range(3):
            K.box(dark("#22242e"), (0.9, 0.02, 0.04), (x, -0.42, 1.08 + 0.22 * j), skip="Y")
    save("vending")


def billboard():
    """A great screen on a pair of legs, bright with an advertisement: blocks of colour."""
    leg = lit("#3a3e4a", top=1.3, side=1.0, under=0.8)
    for x in (-3.2, 3.2):
        K.box(leg, (0.5, 0.5, 9), (x, 0.3, 4.5), skip="z")
    K.box(dark("#1a1c24"), (11, 0.5, 6), (0, 0, 11.5))
    y = -0.27
    panes = [(-5.2, 9.0, 0.2, 14.0, "#35e8ff"), (0.2, 11.6, 5.2, 14.0, "#ff3fa4"), (0.2, 9.0, 2.6, 11.4, "#ffe04a"), (2.8, 9.0, 5.2, 11.4, "#a05cff")]
    for x0, z0, x1, z1, c in panes:
        K.add(c, [(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], [[0, 1, 2, 3]])
    K.lathe(dark("#1a1c24"), [(1.5, 0), (1.5, 0.05)], n=8, loc=(-2.5, y - 0.02, 11.5), rot=(math.pi / 2, 0, 0), caps=(True, True))   # (a dark disc on the blue: a moon, a face)
    save("billboard")


def main():
    reset_scene()
    for i in range(4):
        tower(i)
    for i in range(3):
        shop(i)
    for i in range(3):
        for far in (False, True):
            sakura(i, far)
    for i in range(2):
        minka(i)
        for far in (False, True):
            cedar(i, far), bamboo(i, far), azalea(i, far)
    for i in range(2):
        mas(i)
        for far in (False, True):
            stone_pine(i, far), poppy(i, far)
    for i in range(3):
        fjord_house(i)
    for i in range(2):
        for far in (False, True):
            lupin(i, far)
    for i in range(3):
        for far in (False, True):
            sand_rock(i, far)
    for i in range(2):
        for far in (False, True):
            date_palm(i, far), dry_grass(i, far)
            tree_fern(i, far), hibiscus(i, far), kapok(i, far), ground_fern(i, far), sav_grass(i, far)
    for i in range(3):
        for far in (False, True):
            lava_rock(i, far), jungle_tree(i, far), moss_rock(i, far), acacia(i, far), kopje(i, far)
    for build in (camel, kasbah, tent, well, fale, vent, plume, stone_head, outrigger, longhouse, macaw, mist, rondavel, termite, baobab, zebra, gazelle, giraffe, elephant, naust,
               fish_rack, lavender, lambda: lavender(True), moulin, borie, hives, torii, stone_lantern, pagoda, temple, street_lamp, vending, billboard):
        build()


if __name__ == "__main__":
    main()
