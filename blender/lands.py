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


def main():
    reset_scene()
    for i in range(3):
        for far in (False, True):
            sand_rock(i, far)
    for i in range(2):
        for far in (False, True):
            date_palm(i, far), dry_grass(i, far)
    for build in (camel, kasbah, tent, well):
        build()


if __name__ == "__main__":
    main()
