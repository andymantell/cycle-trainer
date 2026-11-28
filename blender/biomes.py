"""The models for the biomes beyond the alpine one, and the mountain bike.

    blender -b --factory-startup -P blender/biomes.py -- assets/models
    python3 blender/biomes.py -- assets/models      # with the bpy wheel

Kept apart from assets.py so the original set isn't rebuilt (and changed
by a newer Blender) every time a biome gets a new prop. Same conventions:
metres, Blender axes X forward, Z up, Y to the left; the front of a
building (the side that faces the road) is -Y. Long things that run beside
the road (walls, vines, the boardwalk) run along X.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(sys.argv[0] if sys.argv[0].endswith(".py") else __file__)))
import bpy  # noqa: E402
from common import box, cone, cyl, export, ico, jitter, material, reset_scene, strut, torus  # noqa: E402

OUT = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "assets/models"
os.makedirs(OUT, exist_ok=True)

ONLY = set(sys.argv[sys.argv.index("--") + 2:]) if "--" in sys.argv else set()

TRUNK = "#6b4a32"
BARK_GREY = "#7d7468"
WHITE = "#f6f4ef"
BLACK = "#26262a"
GREY = "#9aa0a6"
STEEL = "#c3c7cc"
WINDOW = "#3b4a5a"
SNOW = "#f4f6f8"


def save(name):
    export(os.path.join(OUT, name + ".glb"))
    print("wrote", name)
    reset_scene()


def blob(colour, r, loc, seed, scale=(1, 1, 1), amount=0.12, subdiv=1):
    b = ico(colour, r, loc, subdiv=subdiv, scale=scale)
    jitter(b, amount, seed)
    return b


# ---------------------------------------------------------------- autumn woods

AUTUMN = ["#d9772b", "#c44a2c", "#e3b23c", "#b8612a"]


def autumn_tree(i):
    """A broad deciduous tree in autumn colours, two or three crowns."""
    rng = random.Random(2000 + i)
    cyl(TRUNK, 0.17, 2.0, (0, 0, 1.0), verts=5)
    strut(TRUNK, (0, 0, 1.6), (0.6, 0.2, 2.4), 0.08, verts=4)
    blob(AUTUMN[i % 4], 1.35, (0, 0, 2.7), 2100 + i, scale=(1.1, 1, 1.0), amount=0.16)
    blob(AUTUMN[(i + 1) % 4], 0.9, (0.75, 0.35, 3.2), 2200 + i, amount=0.12)
    if i != 1:
        blob(AUTUMN[(i + 2) % 4], 0.8, (-0.6, -0.4, 3.3), 2300 + i, amount=0.1)
    # A few leaves on the ground under it.
    for k in range(4):
        a = rng.uniform(0, 2 * math.pi)
        box(AUTUMN[(i + k) % 4], (0.5, 0.4, 0.03), (1.3 * math.cos(a), 1.3 * math.sin(a), 0.02),
            rot=(0, 0, a))
    save("autumn_%d" % i)


def birch(i):
    """A slim white birch, yellow leaves."""
    h = 4.0 + 0.8 * i
    cyl("#ece8df", 0.1, h, (0, 0, h / 2), verts=5)
    for k in range(5):
        box("#2d2a28", (0.05, 0.21, 0.04), (0, 0, 0.5 + k * h / 6))
    for k, (x, y, z, r) in enumerate([(0, 0, h - 0.3, 0.85), (0.4, 0.2, h - 1.1, 0.7), (-0.35, -0.25, h - 1.6, 0.6)]):
        blob(["#e7c13d", "#d7a52f", "#f0d35a"][(i + k) % 3], r, (x, y, z), 2400 + 10 * i + k, scale=(0.9, 0.9, 1.25))
    save("birch_%d" % i)


def toadstool():
    for k, (x, y, s) in enumerate([(0, 0, 1.0), (0.25, 0.15, 0.6), (-0.2, 0.2, 0.75)]):
        cyl("#f1ead8", 0.04 * s, 0.22 * s, (x, y, 0.11 * s), verts=6)
        c = ico("#d6312b", 0.13 * s, (x, y, 0.23 * s), subdiv=1, scale=(1, 1, 0.55))
        jitter(c, 0.01, 2500 + k)
        for d in range(3):
            a = d * 2.1 + k
            ico(WHITE, 0.022 * s, (x + 0.07 * s * math.cos(a), y + 0.07 * s * math.sin(a), 0.28 * s), subdiv=1)
    save("toadstool")


def log():
    """A fallen log, along X."""
    cyl("#6e4c33", 0.32, 4.0, (0, 0, 0.3), verts=7, rot=(0, math.pi / 2, 0))
    cyl("#c9a27a", 0.3, 0.05, (2.01, 0, 0.3), verts=7, rot=(0, math.pi / 2, 0))
    cyl("#c9a27a", 0.3, 0.05, (-2.01, 0, 0.3), verts=7, rot=(0, math.pi / 2, 0))
    strut("#6e4c33", (0.6, 0, 0.45), (1.1, -0.5, 0.9), 0.07, verts=4)
    blob("#4f7d3a", 0.25, (-0.8, 0.1, 0.6), 2600, scale=(1.4, 1, 0.4), amount=0.04)  # moss
    save("log")


def deer():
    c = "#9b6b42"
    box(c, (1.1, 0.42, 0.5), (0, 0, 0.95))
    box("#e8dcc7", (0.2, 0.3, 0.25), (-0.55, 0, 1.0))  # white rump
    for x in (-0.4, 0.4):
        for y in (-0.15, 0.15):
            box(c, (0.09, 0.09, 0.75), (x, y, 0.37))
    strut(c, (0.45, 0, 1.05), (0.7, 0, 1.45), 0.1, verts=5)  # neck
    box(c, (0.4, 0.2, 0.22), (0.82, 0, 1.5))
    box(BLACK, (0.06, 0.12, 0.08), (1.03, 0, 1.47))
    for y in (-0.08, 0.08):
        box(c, (0.05, 0.12, 0.18), (0.68, y * 2.2, 1.66))  # ears
        strut("#d9c7a5", (0.75, y, 1.6), (0.7, y * 3, 2.05), 0.02, verts=3)  # antlers
        strut("#d9c7a5", (0.72, y * 2.2, 1.85), (0.9, y * 3.2, 2.0), 0.018, verts=3)
    save("deer")


def cottage():
    """A timber-framed cottage with a steep roof."""
    box("#efe3c8", (5.5, 4.4, 2.5), (0, 0, 1.25))
    box("#efe3c8", (5.5, 4.4, 1.6), (0, 0, 3.3))
    for x in (-2.7, -1.0, 1.0, 2.7):
        box("#4a3324", (0.18, 4.45, 4.1), (x, 0, 2.05))
    box("#4a3324", (5.55, 4.45, 0.18), (0, 0, 2.5))
    for s in (-1, 1):
        box("#7c4f2d", (6.4, 3.0, 0.3), (0, s * 1.25, 5.0), rot=(s * math.radians(48), 0, 0))
    for x in (-1.85, 1.85):
        box(WINDOW, (0.8, 0.08, 0.8), (x, -2.22, 1.4))
        box(WINDOW, (0.7, 0.08, 0.7), (x, -2.22, 3.3))
    box("#4a3324", (0.9, 0.1, 1.8), (0, -2.22, 0.9))
    box("#8b8178", (0.6, 0.6, 1.8), (1.8, 0.8, 6.0))
    for k in range(3):  # pumpkins by the door
        blob("#e07a1f", 0.22, (0.9 + 0.45 * k, -2.7, 0.18), 2700 + k, scale=(1, 1, 0.75), amount=0.02)
    save("cottage")


# ---------------------------------------------------------------- red rock canyon


def cactus(i):
    g = "#4f8a3c" if i == 0 else "#5d9446"
    h = 3.0 if i == 0 else 2.2
    cyl(g, 0.26, h, (0, 0, h / 2), verts=8)
    ico(g, 0.26, (0, 0, h), subdiv=1, scale=(1, 1, 0.8))
    arms = [(1, 1.2, 0.8), (-1, 1.6, 0.6)] if i == 0 else [(1, 0.9, 0.6)]
    for side, z, up in arms:
        strut(g, (0, 0, z), (side * 0.65, 0, z), 0.17, verts=6)
        strut(g, (side * 0.65, 0, z - 0.1), (side * 0.65, 0, z + up), 0.17, verts=6)
        ico(g, 0.17, (side * 0.65, 0, z + up), subdiv=1, scale=(1, 1, 0.8))
    if i == 1:
        ico("#f07fb0", 0.08, (0, 0, h + 0.2), subdiv=1)  # a flower
    save("cactus_%d" % i)


def hoodoo(i):
    """A stack of red rock: a spire of eroded layers with a harder cap."""
    rng = random.Random(2800 + i)
    cols = ["#c2643a", "#d98a55", "#b4532f", "#e0a06a"]
    z = 0
    layers = 5 + i * 2
    r = 1.4 + 0.3 * i
    for k in range(layers):
        hgt = rng.uniform(0.7, 1.2)
        rr = r * (1 - 0.6 * k / layers) * rng.uniform(0.85, 1.1)
        c = cyl(cols[k % 4], rr, hgt, (rng.uniform(-0.1, 0.1), rng.uniform(-0.1, 0.1), z + hgt / 2), verts=7)
        jitter(c, 0.08, 2900 + 10 * i + k)
        z += hgt
    c = cyl("#8a4a2a", r * 0.65, 0.45, (0, 0, z + 0.2), verts=7)  # the cap rock
    jitter(c, 0.1, 2990 + i)
    save("hoodoo_%d" % i)


def redrock(i):
    rng = random.Random(3000 + i)
    cols = ["#b9603a", "#cf7d4c", "#a24f30"]
    r = ico(cols[i % 3], 1.0, (0, 0, 0.3), subdiv=1,
            scale=(rng.uniform(1.0, 1.5), rng.uniform(0.8, 1.2), rng.uniform(0.5, 0.8)))
    jitter(r, 0.2, 3100 + i)
    box(cols[(i + 1) % 3], (1.2, 1.0, 0.12), (0.1, 0, 0.75), rot=(0, 0, rng.uniform(0, 3)))  # a ledge
    save("redrock_%d" % i)


def scrub(i):
    """Sagebrush: low grey-green clumps."""
    for k in range(4):
        rng = random.Random(3200 + 10 * i + k)
        blob(["#93a07a", "#7f8d68", "#a7ad83"][(i + k) % 3], rng.uniform(0.3, 0.5),
             (rng.uniform(-0.5, 0.5), rng.uniform(-0.5, 0.5), 0.25), 3300 + 10 * i + k, scale=(1, 1, 0.7), amount=0.08)
    save("scrub_%d" % i)


def adobe():
    """A flat-roofed adobe house with a ladder and poles through the walls."""
    c = "#d7a676"
    box(c, (5.0, 4.0, 2.8), (0, 0, 1.4))
    box(c, (2.8, 2.8, 1.8), (-0.8, 0.4, 3.7))
    box("#c99566", (5.2, 4.2, 0.2), (0, 0, 2.85))
    for x in (-2.0, -1.0, 0.0, 1.0, 2.0):
        cyl("#6b4a32", 0.07, 0.6, (x, -2.1, 2.5), verts=5, rot=(math.pi / 2, 0, 0))
    box("#3f5d78", (0.9, 0.08, 1.8), (1.2, -2.02, 0.9))  # turquoise door
    box(WINDOW, (0.7, 0.08, 0.6), (-1.3, -2.02, 1.6))
    box(WINDOW, (0.6, 0.08, 0.5), (-0.8, -1.02, 3.9))
    for y in (-0.25, 0.25):
        strut("#7a5536", (1.8, -2.4 + y, 0), (1.6, -2.4 + y, 3.6), 0.04, verts=4)
    for k in range(6):
        strut("#7a5536", (1.78 - 0.03 * k, -2.65, 0.5 + 0.5 * k), (1.78 - 0.03 * k, -2.15, 0.5 + 0.5 * k), 0.025, verts=3)
    for k in range(3):  # strings of chillies
        box("#b8262a", (0.12, 0.12, 0.6), (-2.2 + 0.4 * k, -2.1, 2.2))
    save("adobe")


def windpump():
    """A farm windmill on a lattice tower, with its water tank."""
    for x, y in ((-0.7, -0.7), (0.7, -0.7), (0.7, 0.7), (-0.7, 0.7)):
        strut(GREY, (x, y, 0), (x * 0.15, y * 0.15, 7.0), 0.05, verts=4)
    for z in (2.0, 4.0):
        f = 1 - 0.85 * z / 7
        for a, b in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))):
            strut(GREY, (0.7 * f * a[0], 0.7 * f * a[1], z), (0.7 * f * b[0], 0.7 * f * b[1], z), 0.03, verts=3)
    cyl(GREY, 0.15, 0.6, (0.15, 0, 7.2), verts=6, rot=(0, math.pi / 2, 0))
    for k in range(12):
        a = k * math.pi / 6
        box("#c9ccd0", (0.04, 0.32, 1.2), (-0.2, 0.75 * math.cos(a), 7.2 + 0.75 * math.sin(a)), rot=(a - math.pi / 2, 0, 0))
    box("#c43d2f", (1.4, 0.05, 0.6), (1.1, 0, 7.2))  # the tail vane
    cyl("#8c9196", 1.3, 1.2, (2.4, 1.5, 0.6), verts=12)  # tank
    cyl("#5f9fbf", 1.25, 0.05, (2.4, 1.5, 1.15), verts=12)
    save("windpump")


# ---------------------------------------------------------------- winter


def snow_pine(i):
    rng = random.Random(3400 + i)
    col = ["#2e5f47", "#356a4e", "#264f3d"][i % 3]
    cyl(TRUNK, 0.16, 1.4, (0, 0, 0.7), verts=5)
    tiers = [(1.55, 0.9, 2.0), (1.2, 2.0, 1.9), (0.8, 3.1, 1.7)]
    if i == 2:
        tiers = [(1.25, 0.9, 2.2), (1.0, 2.2, 2.1), (0.7, 3.5, 1.9), (0.42, 4.6, 1.4)]
    for k, (r, z, d) in enumerate(tiers):
        spin = rng.uniform(0, math.pi)
        c = cone(col, r, 0.0, d, (0, 0, z + d / 2), verts=7, rot=(0, 0, spin))
        jitter(c, 0.07, 3500 + 10 * i + k)
        # Snow lying on each tier: a flatter white cone just above it.
        s = cone(SNOW, r * 0.92, 0.0, d * 0.55, (0, 0, z + d * 0.62), verts=7, rot=(0, 0, spin))
        jitter(s, 0.04, 3600 + 10 * i + k)
    save("snowpine_%d" % i)


def snowman():
    blob(SNOW, 0.6, (0, 0, 0.5), 3700, scale=(1, 1, 0.9), amount=0.04)
    blob(SNOW, 0.42, (0, 0, 1.25), 3701, amount=0.03)
    blob(SNOW, 0.3, (0, 0, 1.8), 3702, amount=0.02)
    cone("#f08a32", 0.06, 0.0, 0.3, (0, -0.4, 1.8), verts=5, rot=(math.pi / 2, 0, 0))  # carrot
    for y in (-0.1, 0.1):
        ico(BLACK, 0.04, (y, -0.26, 1.92), subdiv=1)
    for z in (1.15, 1.35):
        ico(BLACK, 0.04, (0, -0.41, z), subdiv=1)
    torus("#c43d2f", 0.27, 0.07, (0, 0, 1.55), seg=10, minor_seg=4)  # scarf
    box("#c43d2f", (0.15, 0.08, 0.4), (0.2, -0.22, 1.35))
    cyl(BLACK, 0.22, 0.04, (0, 0, 2.05), verts=10)  # hat
    cyl(BLACK, 0.15, 0.3, (0, 0, 2.2), verts=10)
    for s in (-1, 1):
        strut("#6b4a32", (s * 0.38, 0, 1.3), (s * 0.9, 0, 1.6), 0.025, verts=3)
    save("snowman")


def cabin():
    """A log cabin under a thick roof of snow, a light in the window."""
    for k in range(7):
        z = 0.2 + k * 0.38
        cyl("#7a5233", 0.2, 5.6, (0, -2.0, z), verts=6, rot=(0, math.pi / 2, 0))
        cyl("#7a5233", 0.2, 5.6, (0, 2.0, z), verts=6, rot=(0, math.pi / 2, 0))
        cyl("#6c4a2e", 0.2, 4.4, (-2.6, 0, z + 0.19), verts=6, rot=(math.pi / 2, 0, 0))
        cyl("#6c4a2e", 0.2, 4.4, (2.6, 0, z + 0.19), verts=6, rot=(math.pi / 2, 0, 0))
    box("#6c4a2e", (5.0, 3.8, 2.6), (0, 0, 1.4))
    for s in (-1, 1):
        box("#5a3a24", (6.4, 2.9, 0.22), (0, s * 1.25, 3.55), rot=(s * math.radians(35), 0, 0))
        r = box(SNOW, (6.5, 2.95, 0.3), (0, s * 1.3, 3.75), rot=(s * math.radians(35), 0, 0))
        jitter(r, 0.05, 3800 + s)
    box("#f6c35a", (0.8, 0.08, 0.7), (-1.2, -2.25, 1.5))  # lit window
    box("#f6c35a", (0.8, 0.08, 0.7), (1.2, -2.25, 1.5))
    box("#4a3020", (0.9, 0.1, 1.8), (0, -2.25, 0.9))
    box("#8b8178", (0.6, 0.6, 1.6), (1.8, 0.8, 4.3))
    box(SNOW, (0.66, 0.66, 0.15), (1.8, 0.8, 5.15))
    for k in range(5):  # a stack of firewood
        cyl("#9a6236", 0.12, 1.2, (3.2, -1.4 + 0.26 * k, 0.15), verts=6, rot=(0, math.pi / 2, 0))
    save("cabin")


def sledge():
    for y in (-0.3, 0.3):
        box("#c43d2f", (1.3, 0.06, 0.05), (0, y, 0.04))
        strut("#c43d2f", (0.65, y, 0.04), (0.8, y, 0.3), 0.025, verts=3)
        for x in (-0.4, 0.3):
            box("#9a6236", (0.05, 0.05, 0.25), (x, y, 0.17))
    for x in (-0.5, -0.25, 0.0, 0.25, 0.5):
        box("#b47a45", (0.18, 0.75, 0.04), (x, 0, 0.3))
    save("sledge")


# ---------------------------------------------------------------- coast


def palm(i):
    """A palm, its trunk curving up in segments, a crown of fronds."""
    rng = random.Random(3900 + i)
    lean = 0.12 + 0.08 * i
    pts = [(lean * k * k * 0.15, 0, k * 0.9) for k in range(8)]
    for k in range(7):
        strut("#9c7a55" if k % 2 else "#8a6a48", pts[k], pts[k + 1], 0.16 - 0.01 * k, verts=6)
    top = pts[-1]
    for k in range(8):
        a = k * math.pi / 4 + rng.uniform(-0.2, 0.2)
        tip = (top[0] + 2.3 * math.cos(a), top[1] + 2.3 * math.sin(a), top[2] - 0.9)
        mid = (top[0] + 1.2 * math.cos(a), top[1] + 1.2 * math.sin(a), top[2] + 0.25)
        strut(["#3f8f3c", "#4ea245", "#367d36"][k % 3], top, mid, 0.22, verts=3)
        strut(["#4ea245", "#3f8f3c", "#5aae4c"][k % 3], mid, tip, 0.16, verts=3)
    for k in range(3):
        ico("#6b4a2b", 0.14, (top[0] + 0.2 * math.cos(k * 2.1), top[1] + 0.2 * math.sin(k * 2.1), top[2] - 0.2), subdiv=1)
    save("palm_%d" % i)


def lighthouse():
    for k in range(6):
        r0, r1 = 1.6 - 0.12 * k, 1.6 - 0.12 * (k + 1)
        cone("#d8433b" if k % 2 else WHITE, r0, r1, 2.0, (0, 0, 1.0 + 2.0 * k), verts=12)
    cyl(BLACK, 1.2, 0.2, (0, 0, 12.1), verts=12)
    cyl("#f6e7a6", 0.75, 1.3, (0, 0, 12.85), verts=10)
    cone("#d8433b", 0.95, 0.0, 1.1, (0, 0, 14.05), verts=10)
    torus(BLACK, 1.15, 0.04, (0, 0, 12.6), seg=16, minor_seg=3)
    box(WHITE, (3.2, 2.6, 2.2), (2.6, 0.5, 1.1))  # keeper's cottage
    for s in (-1, 1):
        box("#3a4a5a", (3.6, 1.6, 0.18), (2.6, 0.5 + s * 0.65, 2.55), rot=(s * math.radians(30), 0, 0))
    box("#3f6fa8", (0.8, 0.08, 1.6), (2.6, -0.82, 0.8))
    save("lighthouse")


def beach_hut(i):
    cols = [("#e5534b", WHITE), ("#3f8fd0", WHITE), ("#f2c230", "#3f8fd0"), ("#5cb37a", WHITE)][i]
    for k in range(5):
        box(cols[k % 2], (0.4, 2.0, 2.2), (-0.8 + 0.4 * k, 0, 1.4))
    box("#c9a77a", (2.6, 2.8, 0.2), (0, -0.3, 0.2))  # a deck
    for s in (-1, 1):
        box(cols[1], (1.45, 2.4, 0.12), (s * 0.55, 0, 2.85), rot=(0, s * math.radians(35), 0))
    box(cols[1], (0.9, 0.08, 1.6), (0, -1.02, 1.2))
    save("beachhut_%d" % i)


def sailboat(i):
    hull = ["#f6f4ef", "#3f6fa8"][i % 2]
    box(hull, (3.2, 1.1, 0.5), (0, 0, 0.1))
    cone(hull, 0.55, 0.0, 0.9, (2.0, 0, 0.1), verts=4, rot=(0, math.pi / 2, math.pi / 4))
    box("#c9a77a", (2.6, 0.9, 0.06), (0, 0, 0.37))
    strut("#c9a77a", (0.2, 0, 0.3), (0.2, 0, 5.0), 0.05, verts=4)
    bpy.ops.mesh.primitive_cone_add(vertices=3, radius1=1.0, depth=0.05, location=(0, 0, 0))
    sail = bpy.context.active_object
    sail.data.materials.append(material(["#f6f4ef", "#e5534b"][i % 2]))
    me = sail.data
    # Reshape the triangle into a sail: mast foot, mast head, boom end.
    tri = [(0.25, 0, 0.7), (0.25, 0, 4.9), (-1.6, 0, 0.7)]
    for v in me.vertices:
        # Snap each vertex to the nearest corner of the sail.
        best = min(range(3), key=lambda j: (v.co.x - math.cos(j * 2.094)) ** 2 + (v.co.y - math.sin(j * 2.094)) ** 2)
        v.co = tri[best]
        v.co.y += 0.03 if v.co.y >= 0 else -0.03
    save("boat_%d" % i)


def parasol(i):
    cols = [("#e5534b", WHITE), ("#3f8fd0", "#f2c230")][i]
    strut(WHITE, (0, 0, 0), (0, 0, 2.2), 0.03, verts=4)
    for k in range(8):
        a0, a1 = k * math.pi / 4, (k + 1) * math.pi / 4
        bpy.ops.mesh.primitive_cone_add(vertices=3, radius1=1.0, depth=0.02, location=(0, 0, 0))
        o = bpy.context.active_object
        o.data.materials.append(material(cols[k % 2]))
        tri = [(0, 0, 2.35), (1.3 * math.cos(a0), 1.3 * math.sin(a0), 1.85), (1.3 * math.cos(a1), 1.3 * math.sin(a1), 1.85)]
        for v in o.data.vertices:
            best = min(range(3), key=lambda j: (v.co.x - math.cos(j * 2.094)) ** 2 + (v.co.y - math.sin(j * 2.094)) ** 2)
            v.co = tri[best]
    box(cols[0], (1.6, 0.7, 0.04), (0.9, -0.4, 0.03), rot=(0, 0, 0.3))  # a towel
    save("parasol_%d" % i)


def marram():
    for k in range(9):
        rng = random.Random(4000 + k)
        x, y = rng.uniform(-0.4, 0.4), rng.uniform(-0.4, 0.4)
        strut(["#b9b46a", "#9fa65a", "#c8c07c"][k % 3], (x, y, 0), (x * 1.8, y * 1.8, rng.uniform(0.5, 0.8)), 0.03, verts=3)
    save("marram")


# ---------------------------------------------------------------- tuscan farmland


def cypress(i):
    h = 7.0 + 1.5 * i
    cyl(TRUNK, 0.13, 0.8, (0, 0, 0.4), verts=5)
    c = cone(["#2f5a35", "#355f3a"][i], 0.75, 0.05, h, (0, 0, 0.5 + h / 2), verts=7)
    jitter(c, 0.08, 4100 + i)
    c2 = ico(["#2f5a35", "#355f3a"][i], 0.72, (0, 0, 2.0), subdiv=1, scale=(1, 1, 1.6))
    jitter(c2, 0.07, 4150 + i)
    save("cypress_%d" % i)


def olive(i):
    rng = random.Random(4200 + i)
    strut(BARK_GREY, (0, 0, 0), (0.2, 0.1, 1.0), 0.17, verts=5)
    strut(BARK_GREY, (0.2, 0.1, 1.0), (-0.3, 0.3, 1.6), 0.1, verts=4)
    strut(BARK_GREY, (0.2, 0.1, 1.0), (0.7, -0.2, 1.7), 0.1, verts=4)
    for k in range(4):
        blob(["#8b9a6a", "#9ca97a", "#7c8c5e"][(i + k) % 3], rng.uniform(0.6, 0.85),
             (rng.uniform(-0.6, 0.8), rng.uniform(-0.5, 0.5), rng.uniform(1.8, 2.4)), 4300 + 10 * i + k,
             scale=(1.2, 1.2, 0.75), amount=0.1)
    save("olive_%d" % i)


def vines():
    """A 6 m row of vines on posts and wire, along X."""
    for x in (-3.0, 0.0, 3.0):
        box("#8a6a48", (0.08, 0.08, 1.5), (x, 0, 0.75))
    strut("#9aa0a6", (-3, 0, 1.2), (3, 0, 1.2), 0.01, verts=3)
    for k in range(10):
        x = -2.7 + 0.6 * k
        strut("#6b4a32", (x, 0, 0), (x, 0, 0.9), 0.04, verts=4)
        blob(["#5d8a3a", "#6c9a40", "#4f7d34"][k % 3], 0.38, (x, 0, 1.15), 4400 + k, scale=(1.2, 0.8, 0.9), amount=0.06)
        if k % 3 == 1:
            ico("#5a2c4a", 0.09, (x + 0.1, -0.25, 0.85), subdiv=1, scale=(1, 1, 1.4))  # grapes
    save("vines")


def haybale(i):
    if i == 0:  # round
        cyl("#d8b860", 0.75, 1.3, (0, 0, 0.75), verts=12, rot=(math.pi / 2, 0, 0))
        cyl("#c9a64e", 0.6, 1.32, (0, 0, 0.75), verts=12, rot=(math.pi / 2, 0, 0))
    else:  # a little stack of square ones
        for x, y, z in ((-0.55, 0, 0.25), (0.55, 0, 0.25), (0, 0, 0.75)):
            box("#dcc06a", (1.0, 0.5, 0.5), (x, y, z))
    save("haybale_%d" % i)


def farmhouse():
    """A Tuscan stone farmhouse with a terracotta roof and a little tower."""
    stone = "#e0c9a0"
    box(stone, (7.0, 5.0, 3.6), (0, 0, 1.8))
    box(stone, (2.6, 2.6, 6.2), (2.6, 0.8, 3.1))
    for s in (-1, 1):
        box("#c0603a", (7.6, 3.0, 0.22), (-0.4, s * 1.3, 4.1), rot=(s * math.radians(18), 0, 0))
        box("#c0603a", (3.0, 1.6, 0.2), (2.6, 0.8 + s * 0.68, 6.45), rot=(s * math.radians(18), 0, 0))
    for x in (-2.4, -0.8, 0.8):
        box("#6e8a4f", (0.9, 0.08, 1.1), (x, -2.52, 2.4))  # green shutters
        box(WINDOW, (0.5, 0.09, 1.0), (x, -2.52, 2.4))
    box("#6b4a32", (1.2, 0.1, 2.0), (-0.8, -2.52, 1.0))
    for k in range(3):  # pots of geraniums
        box("#c0603a", (0.4, 0.4, 0.4), (-3.0 + 0.6 * k, -2.9, 0.2))
        blob("#d8433b", 0.25, (-3.0 + 0.6 * k, -2.9, 0.5), 4500 + k, amount=0.04)
    save("farmhouse")


def sheep():
    wool = "#f1ede4"
    b = blob(wool, 0.55, (0, 0, 0.75), 4600, scale=(1.35, 0.9, 0.8), amount=0.06)
    del b
    for x in (-0.4, 0.4):
        for y in (-0.2, 0.2):
            box(BLACK, (0.09, 0.09, 0.5), (x, y, 0.25))
    box(BLACK, (0.35, 0.28, 0.3), (0.75, 0, 0.95))
    for y in (-0.17, 0.17):
        box(BLACK, (0.08, 0.18, 0.06), (0.65, y, 1.07))
    save("sheep")


# ---------------------------------------------------------------- moorland


def heather(i):
    for k in range(5):
        rng = random.Random(4700 + 10 * i + k)
        blob(["#8a4f8c", "#a25e9a", "#6f5a3e", "#9a6aa0"][(i + k) % 4], rng.uniform(0.3, 0.55),
             (rng.uniform(-0.7, 0.7), rng.uniform(-0.7, 0.7), 0.15), 4800 + 10 * i + k, scale=(1.2, 1.2, 0.5), amount=0.08)
    save("heather_%d" % i)


def stone_wall():
    """A 4 m length of dry-stone wall, along X."""
    rng = random.Random(4900)
    cols = ["#9a958c", "#857f77", "#aaa59b", "#78736b"]
    for row in range(3):
        x = -2.0 + (0.25 if row % 2 else 0)
        while x < 2.0:
            w = rng.uniform(0.35, 0.6)
            w = min(w, 2.0 - x)
            s = box(cols[rng.randrange(4)], (w, 0.55 - 0.08 * row, 0.3), (x + w / 2, 0, 0.15 + 0.3 * row))
            jitter(s, 0.03, 4950 + int(x * 100) + row)
            x += w + 0.02
    for k in range(9):  # the coping stones on edge
        box(cols[k % 4], (0.18, 0.38, 0.3), (-1.8 + 0.45 * k, 0, 1.0), rot=(0, rng.uniform(-0.2, 0.2), 0))
    save("wall")


def standing_stone(i):
    rng = random.Random(5000 + i)
    h = 2.4 + 0.8 * i
    s = box(["#8f8c86", "#7b7872", "#a39f97"][i % 3], (0.9, 0.5, h), (0, 0, h / 2 - 0.2), rot=(rng.uniform(-0.08, 0.08), rng.uniform(-0.1, 0.1), 0))
    jitter(s, 0.1, 5100 + i)
    blob("#9db36a", 0.2, (0.3, -0.2, h * 0.7), 5200 + i, scale=(1, 0.4, 1.5), amount=0.04)  # lichen
    save("standing_stone_%d" % i)


def hawthorn(i):
    """A small tree bent by the wind, leaning away from it."""
    lean = 1.0 + 0.4 * i
    strut("#5a4a3c", (0, 0, 0), (lean * 0.4, 0, 1.2), 0.12, verts=4)
    strut("#5a4a3c", (lean * 0.4, 0, 1.2), (lean * 1.2, 0, 1.8), 0.08, verts=4)
    blob(["#5e7d3c", "#6b8a44"][i], 0.85, (lean * 1.0, 0, 2.0), 5300 + i, scale=(1.8, 1.0, 0.6), amount=0.12)
    blob(["#6b8a44", "#5e7d3c"][i], 0.6, (lean * 1.5, 0.3, 1.8), 5400 + i, scale=(1.5, 1.0, 0.6), amount=0.1)
    save("hawthorn_%d" % i)


def croft():
    """A whitewashed stone cottage with a slate roof and chimneys at each end."""
    box("#eeece4", (6.0, 4.0, 2.4), (0, 0, 1.2))
    for s in (-1, 1):
        box("#4b5560", (6.4, 2.5, 0.2), (0, s * 1.05, 3.0), rot=(s * math.radians(35), 0, 0))
    for x in (-2.8, 2.8):
        bpy.ops.mesh.primitive_cone_add(vertices=3, radius1=2.3, depth=0.4, location=(x, 0, 2.95), rotation=(0, math.pi / 2, 0))
        g = bpy.context.active_object
        g.scale = (0.5, 0.9, 1)
        g.data.materials.append(material("#eeece4"))
        box("#8b8178", (0.6, 0.8, 1.4), (x, 0, 4.0))
    for x in (-1.6, 1.6):
        box(WINDOW, (0.7, 0.08, 0.8), (x, -2.02, 1.3))
    box("#3f6fa8", (0.9, 0.1, 1.8), (0, -2.02, 0.9))
    save("croft")


# ---------------------------------------------------------------- trail furniture


def trail_post(i):
    """A timber waymarker with the trail's grade colour on top (green, blue, red, black)."""
    col = ["#3c9a4a", "#2f6fc4", "#d33a32", "#222226"][i]
    box("#8a6a48", (0.16, 0.16, 1.3), (0, 0, 0.65))
    box(col, (0.17, 0.17, 0.3), (0, 0, 1.2))
    box(WHITE, (0.02, 0.1, 0.1), (0.09, 0, 1.2))
    save("trailpost_%d" % i)


def boardwalk():
    """2 m of wooden boardwalk for the trail over wet ground, along X."""
    for x in (-0.75, 0.75):
        for y in (-0.9, 0.9):
            box("#6b4a32", (0.14, 0.14, 1.6), (x, y, -0.6))
    for y in (-0.8, 0.8):
        box("#7a5536", (2.02, 0.12, 0.14), (0, y, -0.05))
    for k in range(8):
        box("#a07848" if k % 2 else "#94703f", (0.22, 2.0, 0.06), (-0.875 + 0.25 * k, 0, 0.03))
    save("boardwalk")


def trailhead():
    """A trailhead board: a map under a little roof."""
    for y in (-0.9, 0.9):
        box("#6b4a32", (0.14, 0.14, 2.4), (0, y, 1.2))
    box("#8a6a48", (0.1, 2.0, 1.2), (0, 0, 1.5))
    box("#e8e1cf", (0.11, 1.8, 1.0), (0, 0, 1.5))
    for k, (y, z, c) in enumerate([(-0.4, 1.7, "#3c9a4a"), (0.1, 1.4, "#2f6fc4"), (0.5, 1.75, "#d33a32"), (-0.1, 1.2, "#222226")]):
        box(c, (0.12, 0.5, 0.06), (0, y, z), rot=(0.6 * k, 0, 0))
    for s in (-1, 1):
        box("#5a3a24", (0.8, 2.4, 0.08), (s * 0.25, 0, 2.55), rot=(0, s * math.radians(35), 0))
    for k in range(3):  # a bike rack with bars
        strut(STEEL, (0.8, -0.8 + 0.8 * k, 0), (0.8, -0.8 + 0.8 * k, 0.7), 0.025, verts=4)
    strut(STEEL, (0.8, -0.8, 0.7), (0.8, 0.8, 0.7), 0.025, verts=4)
    save("trailhead")


def berm_board():
    """Timber edging for the outside of a berm, along X."""
    for x in (-1.0, 0.0, 1.0):
        box("#6b4a32", (0.12, 0.12, 0.7), (x, 0, 0.2))
    box("#8a6a48", (2.1, 0.08, 0.3), (0, 0, 0.35))
    save("bermboard")


# ---------------------------------------------------------------- the mountain bike and its rider
#
# Same pivots as the road bike in assets.py so the game assembles it the
# same way, with its own geometry (see kMtb in src/rider.cpp):
#   rear axle (-0.54, 0.36), front axle (0.56, 0.36), bottom bracket (-0.07, 0.31)

M_REAR = (-0.54, 0, 0.36)
M_FRONT = (0.56, 0, 0.36)
M_BB = (-0.07, 0, 0.31)
M_SEAT = (-0.24, 0, 0.78)
M_HEAD_TOP = (0.42, 0, 0.86)
M_HEAD_BOT = (0.46, 0, 0.72)
M_BAR = (0.38, 0, 1.0)
M_GRIP_Y = 0.36


def mtb_frame():
    c, r = "#2e9e5b", 0.03
    strut(c, M_BB, M_SEAT, r)                           # seat tube
    strut(c, (-0.2, 0, 0.72), M_HEAD_TOP, r)            # sloping top tube
    strut(c, M_BB, M_HEAD_BOT, r * 1.5)                 # fat down tube
    strut(c, M_HEAD_BOT, M_HEAD_TOP, r * 1.3)           # head tube
    for y in (-0.07, 0.07):
        strut(c, (M_BB[0], y * 0.6, M_BB[2]), (M_REAR[0], y, M_REAR[2]), r * 0.7)   # chainstays
        strut(c, (M_SEAT[0] + 0.02, y * 0.4, 0.68), (M_REAR[0], y, M_REAR[2]), r * 0.6)
        # Suspension fork: fat stanchions into lowers.
        strut(STEEL, (M_HEAD_BOT[0], y, M_HEAD_BOT[2]), (0.5, y, 0.55), 0.022)
        strut(BLACK, (0.5, y, 0.58), (M_FRONT[0], y, M_FRONT[2]), 0.03)
    box(BLACK, (0.05, 0.16, 0.05), (M_HEAD_BOT[0] + 0.01, 0, M_HEAD_BOT[2] - 0.02))   # crown
    # Rear shock between the top tube and the seat stays.
    strut(BLACK, (-0.1, 0, 0.68), (-0.3, 0, 0.6), 0.03)
    box("#f2c230", (0.1, 0.07, 0.05), (-0.2, 0, 0.64))
    strut(BLACK, M_SEAT, (-0.29, 0, 0.96), 0.017)       # dropper post
    box(BLACK, (0.26, 0.13, 0.05), (-0.3, 0, 0.98))     # saddle
    strut(BLACK, M_HEAD_TOP, M_BAR, 0.02)               # stem and riser
    strut(BLACK, (M_BAR[0], -M_GRIP_Y, M_BAR[2] + 0.02), (M_BAR[0], M_GRIP_Y, M_BAR[2] + 0.02), 0.014)  # flat bar
    for y in (-M_GRIP_Y, M_GRIP_Y):
        strut("#3a3a40", (M_BAR[0], y * 0.85, M_BAR[2] + 0.02), (M_BAR[0], y, M_BAR[2] + 0.02), 0.02)  # grips
    cyl(GREY, 0.035, 0.1, M_BB, verts=8, rot=(math.pi / 2, 0, 0))
    cyl(BLACK, 0.08, 0.02, (M_REAR[0], -0.08, M_REAR[2]), verts=10, rot=(math.pi / 2, 0, 0))  # big cassette
    save("mtb_frame")


def mtb_wheel():
    rot = (math.pi / 2, 0, 0)
    torus("#2a2a2e", 0.33, 0.045, (0, 0, 0), rot=rot, seg=20, minor_seg=5)  # fat tyre
    # Knobs round the tread.
    for k in range(20):
        a = k * math.pi / 10
        box("#333338", (0.04, 0.1, 0.03), (0.375 * math.cos(a), 0, 0.375 * math.sin(a)), rot=(0, -a, 0))
    torus("#3c3f46", 0.29, 0.018, (0, 0, 0), rot=rot, seg=20, minor_seg=4)
    cyl(GREY, 0.03, 0.12, (0, 0, 0), verts=8, rot=rot)
    cyl("#9aa0a6", 0.08, 0.01, (0, -0.05, 0), verts=10, rot=rot)  # disc rotor
    for k in range(8):
        a = k * math.pi / 4
        strut(STEEL, (0, 0, 0), (0.28 * math.cos(a), 0, 0.28 * math.sin(a)), 0.004, verts=3)
    box("#f2c230", (0.05, 0.03, 0.02), (0, 0, 0.29))
    save("mtb_wheel")


def mtb_body():
    """The rider sat up, hands wide on a flat bar, baggy shorts, a visor on the helmet."""
    jersey, trim, skin, baggies = "#1f8fd6", "#ffd23f", "#e6b48f", "#4a4e57"
    hip = (-0.25, 0, 1.0)
    shoulder = (0.12, 0, 1.45)
    strut(baggies, (-0.32, 0, 0.98), (-0.12, 0, 1.08), 0.15, verts=6)
    back = math.atan2(shoulder[2] - 1.06, shoulder[0] + 0.17)
    t = ico(jersey, 0.16, ((-0.17 + shoulder[0]) / 2, 0, (1.06 + shoulder[2]) / 2), subdiv=2, scale=(1.6, 1.2, 1.0))
    t.rotation_euler = (0, -back, 0)
    jitter(t, 0.006, 5500)
    band = ico(trim, 0.162, (-0.02, 0, 1.25), subdiv=2, scale=(0.35, 1.21, 1.02))
    band.rotation_euler = (0, -back, 0)
    ico(jersey, 0.17, shoulder, subdiv=1, scale=(0.8, 1.3, 0.7))
    ico(skin, 0.06, (0.18, 0, 1.53), subdiv=1)
    ico(skin, 0.105, (0.24, 0, 1.62), subdiv=1, scale=(1.05, 0.95, 1.0))
    h = ico("#f4f4f4", 0.125, (0.22, 0, 1.67), subdiv=1, scale=(1.25, 1.02, 0.78))
    jitter(h, 0.008, 5501)
    box(jersey, (0.2, 0.2, 0.03), (0.22, 0, 1.76))
    box("#3a3a40", (0.14, 0.24, 0.025), (0.36, 0, 1.71), rot=(0, math.radians(-15), 0))  # visor
    box(BLACK, (0.03, 0.2, 0.04), (0.33, 0, 1.62))  # goggles
    box("#3a3a40", (0.16, 0.2, 0.22), (-0.05, 0, 1.38))  # a little hydration pack
    for y in (-0.2, 0.2):
        hand = (M_BAR[0], M_GRIP_Y * (1 if y > 0 else -1) * 0.92, M_BAR[2] + 0.03)
        elbow = (0.28, y * 1.45, 1.22)
        strut(jersey, (0.12, y, 1.45), (0.2, y * 1.2, 1.33), 0.055, verts=5)
        strut(skin, (0.2, y * 1.2, 1.33), elbow, 0.042, verts=5)
        strut(skin, elbow, hand, 0.037, verts=5)
        ico(BLACK, 0.045, hand, subdiv=1)
    ico(baggies, 0.08, (hip[0], 0.09, hip[2]), subdiv=1)
    ico(baggies, 0.08, (hip[0], -0.09, hip[2]), subdiv=1)
    save("mtb_body")


def mtb_thigh():
    strut("#4a4e57", (0, 0, 0), (0, 0, -0.36), 0.08, verts=6)  # baggies to the knee
    strut("#e6b48f", (0, 0, -0.35), (0, 0, -0.44), 0.052, verts=6)
    ico("#2a2a2e", 0.065, (0, 0, -0.44), subdiv=1)  # knee pad
    save("mtb_thigh")


def mtb_shin():
    strut("#2a2a2e", (0, 0, 0), (0, 0, -0.14), 0.056, verts=6)  # pad
    strut("#e6b48f", (0, 0, -0.13), (0, 0, -0.33), 0.048, verts=6)
    strut("#3c9a4a", (0, 0, -0.32), (0, 0, -0.42), 0.044, verts=6)  # sock
    box("#3a3a40", (0.25, 0.1, 0.09), (0.05, 0, -0.46))  # flat-pedal shoe
    save("mtb_shin")


def mtb_pedal():
    box("#3a3a40", (0.11, 0.1, 0.025), (0, 0, 0))
    for x in (-0.04, 0.04):
        for y in (-0.04, 0.04):
            box(STEEL, (0.01, 0.01, 0.035), (x, y, 0))
    save("mtb_pedal")


BUILDERS = {
    "autumn": lambda: [autumn_tree(i) for i in range(4)],
    "birch": lambda: [birch(i) for i in range(2)],
    "toadstool": toadstool, "log": log, "deer": deer, "cottage": cottage,
    "cactus": lambda: [cactus(i) for i in range(2)],
    "hoodoo": lambda: [hoodoo(i) for i in range(2)],
    "redrock": lambda: [redrock(i) for i in range(3)],
    "scrub": lambda: [scrub(i) for i in range(2)],
    "adobe": adobe, "windpump": windpump,
    "snowpine": lambda: [snow_pine(i) for i in range(3)],
    "snowman": snowman, "cabin": cabin, "sledge": sledge,
    "palm": lambda: [palm(i) for i in range(2)],
    "lighthouse": lighthouse,
    "beachhut": lambda: [beach_hut(i) for i in range(4)],
    "boat": lambda: [sailboat(i) for i in range(2)],
    "parasol": lambda: [parasol(i) for i in range(2)],
    "marram": marram,
    "cypress": lambda: [cypress(i) for i in range(2)],
    "olive": lambda: [olive(i) for i in range(2)],
    "vines": vines,
    "haybale": lambda: [haybale(i) for i in range(2)],
    "farmhouse": farmhouse, "sheep": sheep,
    "heather": lambda: [heather(i) for i in range(2)],
    "wall": stone_wall,
    "standing_stone": lambda: [standing_stone(i) for i in range(2)],
    "hawthorn": lambda: [hawthorn(i) for i in range(2)],
    "croft": croft,
    "trailpost": lambda: [trail_post(i) for i in range(4)],
    "boardwalk": boardwalk, "trailhead": trailhead, "bermboard": berm_board,
    "mtb": lambda: [f() for f in (mtb_frame, mtb_wheel, mtb_body, mtb_thigh, mtb_shin, mtb_pedal)],
}


def main():
    reset_scene()
    for name, build in BUILDERS.items():
        if not ONLY or name in ONLY:
            build()


main()
