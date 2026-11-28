"""Build every model the game uses and export each as a .glb.

    blender -b -P blender/assets.py -- assets/models

Everything is made from code so it can be re-run and tweaked: change a
colour or a size here, run it again, and the game picks the new file up.
Units are metres. Blender axes: X forward, Z up, Y to the rider's left.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(__file__))
import bpy  # noqa: E402
from common import (box, cone, cyl, export, ico, jitter, material,  # noqa: E402
                    reset_scene, strut, torus)

OUT = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "assets/models"
os.makedirs(OUT, exist_ok=True)

# Palette (sRGB). Kept in one place so the whole set stays in harmony.
P = {
    "pine": ["#2e6b47", "#3b7d4f", "#285a3e"],
    "leaf": ["#6fa64a", "#86b553", "#a3b84c"],
    "trunk": "#6b4a32",
    "rock": ["#8f8c86", "#a39f97", "#7b7872"],
    "snow": "#f4f6f8",
    "cloud": "#ffffff",
    "plaster": "#f1e9d8",
    "wood": "#9a6236",
    "wood_dark": "#5e3b22",
    "roof": "#7a3b2e",
    "window": "#3b4a5a",
    "flower": "#e2484a",
    "white": "#f6f4ef",
    "black": "#26262a",
    "grey": "#9aa0a6",
    "steel": "#c3c7cc",
    "red": "#d8433b",
    "yellow": "#f2c230",
    "skin": "#e6b48f",
    "jersey": "#1f8fd6",
    "jersey_trim": "#ffd23f",
    "shorts": "#24262e",
    "helmet": "#f4f4f4",
    "frame": "#e8472f",
    "tyre": "#2a2a2e",
    "rim": "#3c3f46",
    "cow_white": "#f5f1e8",
    "cow_patch": "#3a332d",
    "cow_nose": "#e8a7a0",
    "marmot": "#9c7448",
    "marmot_belly": "#c9a77a",
}


def text_mesh(body, size, colour, loc, rot=(math.pi / 2, 0, 0), depth=0.02, align="CENTER"):
    bpy.ops.object.text_add(location=loc, rotation=rot)
    t = bpy.context.active_object
    t.data.body = body
    t.data.size = size
    t.data.extrude = depth
    t.data.align_x = align
    t.data.align_y = "CENTER"
    bpy.ops.object.convert(target="MESH")
    obj = bpy.context.active_object
    obj.data.materials.clear()
    obj.data.materials.append(material(colour))
    return obj


def save(name):
    export(os.path.join(OUT, name + ".glb"))
    print("wrote", name)
    reset_scene()


# ---------------------------------------------------------------- scenery

def pine(i):
    rng = random.Random(10 + i)
    col = P["pine"][i % 3]
    cyl(P["trunk"], 0.16, 1.4, (0, 0, 0.7), verts=5)
    tiers = [(1.55, 0.9, 2.0), (1.2, 2.0, 1.9), (0.8, 3.1, 1.7)]
    if i == 2:  # a taller, slimmer one
        tiers = [(1.25, 0.9, 2.2), (1.0, 2.2, 2.1), (0.7, 3.5, 1.9), (0.42, 4.6, 1.4)]
    for k, (r, z, d) in enumerate(tiers):
        c = cone(col, r, 0.0, d, (0, 0, z + d / 2), verts=7,
                 rot=(0, 0, rng.uniform(0, math.pi)))
        jitter(c, 0.07, 100 * i + k)
    save("pine_%d" % i)


def round_tree(i):
    cyl(P["trunk"], 0.15, 1.8, (0, 0, 0.9), verts=5)
    c = ico(P["leaf"][i % 3], 1.3, (0, 0, 2.4), subdiv=1, scale=(1, 1, 1.1))
    jitter(c, 0.14, 200 + i)
    if i == 1:
        c2 = ico(P["leaf"][(i + 1) % 3], 0.85, (0.7, 0.3, 3.1), subdiv=1)
        jitter(c2, 0.1, 300 + i)
    save("tree_%d" % i)


def bush(i):
    for k in range(3):
        rng = random.Random(400 + 10 * i + k)
        b = ico(P["leaf"][(i + k) % 3], rng.uniform(0.35, 0.55),
                (rng.uniform(-0.4, 0.4), rng.uniform(-0.4, 0.4), 0.3), subdiv=1,
                scale=(1, 1, 0.8))
        jitter(b, 0.06, 500 + 10 * i + k)
    save("bush_%d" % i)


def rock(i):
    rng = random.Random(600 + i)
    r = ico(P["rock"][i % 3], 1.0, (0, 0, 0.25), subdiv=1,
            scale=(rng.uniform(0.9, 1.4), rng.uniform(0.8, 1.2), rng.uniform(0.45, 0.75)))
    jitter(r, 0.18, 700 + i)
    if i == 2:  # a boulder with a smaller one leaning on it
        r2 = ico(P["rock"][(i + 1) % 3], 0.5, (0.9, 0.5, 0.15), subdiv=1, scale=(1, 1, 0.7))
        jitter(r2, 0.1, 800)
    save("rock_%d" % i)


def cloud(i):
    rng = random.Random(900 + i)
    n = 6 + i
    for k in range(n):
        x = rng.uniform(-4.5, 4.5)
        s = rng.uniform(1.4, 2.6) * (1.0 - abs(x) / 9)
        c = ico(P["cloud"], s, (x, rng.uniform(-1.2, 1.2), rng.uniform(0.2, 1.2)), subdiv=1,
                scale=(1.2, 1, 0.8))
        jitter(c, 0.15, 950 + 10 * i + k)
    save("cloud_%d" % i)


def flowers(i):
    rng = random.Random(1000 + i)
    cols = ["#ffffff", "#f2c230", "#c56fd6", "#e2484a"]
    for k in range(7):
        x, y = rng.uniform(-0.6, 0.6), rng.uniform(-0.6, 0.6)
        strut("#5d9a42", (x, y, 0), (x, y, 0.22), 0.012, verts=3)
        cone(cols[(i + k) % 4], 0.06, 0.0, 0.07, (x, y, 0.25), verts=4, rot=(math.pi, 0, 0))
    save("flowers_%d" % i)


def km_marker(n):
    """The white-and-yellow stones that count down a col's kilometres."""
    box(P["white"], (0.4, 0.22, 0.75), (0, 0, 0.375))
    box(P["yellow"], (0.42, 0.24, 0.22), (0, 0, 0.86))
    ico(P["yellow"], 0.21, (0, 0, 0.97), subdiv=2, scale=(1.0, 0.57, 0.55))
    text_mesh(str(n), 0.22, P["black"], (0, -0.125, 0.5), depth=0.01)
    text_mesh("km", 0.1, P["black"], (0, -0.125, 0.32), depth=0.01)
    save("marker_%d" % n)


def barrier():
    """One 4 m length of armco on red/white posts, for the outside of hairpins."""
    for x in (-2.0, 0.0, 2.0):
        box(P["white"], (0.12, 0.12, 0.8), (x, 0, 0.4))
        box(P["red"], (0.13, 0.13, 0.15), (x, 0, 0.62))
    box(P["steel"], (4.1, 0.06, 0.28), (0, -0.08, 0.6))
    save("barrier")


def summit_arch(label, height_text):
    w = 4.2
    for y in (-w, w):
        box(P["white"], (0.35, 0.35, 5.0), (0, y, 2.5))
        box(P["red"], (0.38, 0.38, 0.4), (0, y, 0.2))
    box(P["red"], (0.3, 2 * w + 0.4, 1.3), (0, 0, 4.6))
    box(P["white"], (0.32, 2 * w + 0.5, 0.12), (0, 0, 3.95))
    box(P["white"], (0.32, 2 * w + 0.5, 0.12), (0, 0, 5.25))
    for side in (-1, 1):
        text_mesh(label, 0.55, P["white"], (side * 0.17, 0, 4.62),
                  rot=(math.pi / 2, 0, -side * math.pi / 2), depth=0.02)
    # Little flags on top.
    for k, y in enumerate((-w, -w / 2, 0, w / 2, w)):
        strut(P["grey"], (0, y, 5.3), (0, y, 6.3), 0.03, verts=4)
        box([P["yellow"], P["jersey"], P["red"], P["white"], P["pine"][0]][k],
            (0.04, 0.45, 0.3), (0, y + 0.23, 6.1))
    # The col sign beside the road.
    strut(P["grey"], (0.6, w + 1.2, 0), (0.6, w + 1.2, 2.6), 0.04, verts=4)
    box(P["white"], (0.05, 1.8, 0.9), (0.6, w + 1.2, 2.3))
    box("#3a6fb0", (0.06, 1.7, 0.8), (0.6, w + 1.2, 2.3))
    text_mesh(label, 0.2, P["white"], (0.63, w + 1.2, 2.42),
              rot=(math.pi / 2, 0, math.pi / 2), depth=0.01)
    text_mesh(height_text, 0.2, P["white"], (0.63, w + 1.2, 2.14),
              rot=(math.pi / 2, 0, math.pi / 2), depth=0.01)
    save("summit_arch")


def chalet():
    box(P["plaster"], (6.0, 5.0, 2.6), (0, 0, 1.3))
    box(P["wood"], (6.0, 5.0, 2.0), (0, 0, 3.6))
    # Gable roof: two slabs meeting on the ridge along X.
    for s in (-1, 1):
        box(P["roof"], (7.2, 3.3, 0.25), (0, s * 1.45, 5.15), rot=(s * math.radians(33), 0, 0))
    # Gable ends.
    for x in (-3.0, 3.0):
        bpy.ops.mesh.primitive_cone_add(vertices=3, radius1=2.95, depth=0.15, location=(x, 0, 4.6),
                                        rotation=(0, math.pi / 2, 0))
        g = bpy.context.active_object
        g.scale = (0.55, 1, 1)
        g.data.materials.append(material(P["wood_dark"]))
    # Balcony and windows on the front (-Y faces the road in the game).
    box(P["wood_dark"], (5.0, 0.8, 0.1), (0, -2.9, 2.75))
    box(P["wood_dark"], (5.0, 0.08, 0.7), (0, -3.25, 3.1))
    for x in (-1.8, 0, 1.8):
        box(P["window"], (0.9, 0.08, 0.9), (x, -2.52, 1.5))
        box(P["flower"], (0.9, 0.25, 0.18), (x, -2.62, 1.0))
        box(P["window"], (0.8, 0.08, 0.9), (x, -2.52, 3.7))
    box(P["wood_dark"], (1.0, 0.1, 1.9), (2.8, -2.52, 0.95))
    box(P["white"], (0.5, 0.5, 1.6), (-2.2, 1.0, 6.0))  # chimney
    # Woodpile.
    for k in range(4):
        cyl(P["wood"], 0.12, 1.3, (3.6, -1.6 + k * 0.26, 0.15), verts=6, rot=(0, math.pi / 2, 0))
    save("chalet")


def cow():
    box(P["cow_white"], (1.6, 0.7, 0.75), (0, 0, 1.05))
    box(P["cow_patch"], (0.55, 0.72, 0.5), (-0.3, 0, 1.15))
    box(P["cow_patch"], (0.35, 0.72, 0.35), (0.45, 0, 1.2))
    for x in (-0.6, 0.6):
        for y in (-0.25, 0.25):
            box(P["cow_white"], (0.18, 0.18, 0.7), (x, y, 0.35))
            box(P["cow_patch"], (0.2, 0.2, 0.1), (x, y, 0.05))
    box(P["cow_white"], (0.5, 0.45, 0.45), (1.0, 0, 1.35))
    box(P["cow_nose"], (0.2, 0.4, 0.25), (1.3, 0, 1.25))
    for y in (-0.2, 0.2):
        strut(P["white"], (1.0, y, 1.58), (1.0, y * 1.8, 1.8), 0.035, verts=4)
        box(P["cow_patch"], (0.08, 0.25, 0.12), (0.95, y * 1.6, 1.5))
    box(P["yellow"], (0.15, 0.15, 0.18), (0.95, 0, 1.0))  # the bell
    strut(P["cow_patch"], (-0.8, 0, 1.3), (-0.95, 0, 0.7), 0.03, verts=4)
    save("cow")


def marmot():
    """A marmot sitting up on a rock, as they do on alpine passes."""
    c = ico(P["marmot"], 0.16, (0, 0, 0.2), subdiv=1, scale=(1, 1, 1.4))
    jitter(c, 0.015, 1200)
    ico(P["marmot_belly"], 0.11, (0.07, 0, 0.17), subdiv=1, scale=(0.7, 1, 1.3))
    ico(P["marmot"], 0.1, (0.02, 0, 0.45), subdiv=1)
    ico(P["black"], 0.02, (0.11, 0, 0.47), subdiv=1)
    for y in (-0.06, 0.06):
        ico(P["marmot"], 0.03, (0.0, y, 0.54), subdiv=1)
    save("marmot")


def spectator(i):
    """Fans by the road near the summit. Variant 3 is the polka-dot fan."""
    rng = random.Random(1400 + i)
    shirts = ["#d8433b", "#f2c230", "#2e9e5b", "#f6f4ef", "#1f6fd6", "#f08a32"]
    pants = ["#2c3e66", "#3a3a40", "#6b5440", "#2c3e66", "#d9cfb8", "#3a3a40"]
    skin = ["#e6b48f", "#c98d63", "#8d5a3b", "#f0c6a0", "#b97a55", "#e6b48f"][i]
    shirt, pant = shirts[i], pants[i]
    for y in (-0.1, 0.1):
        box(pant, (0.13, 0.13, 0.8), (0, y, 0.4))
        box(P["black"], (0.2, 0.13, 0.07), (0.03, y, 0.035))
    body = box(shirt, (0.26, 0.42, 0.58), (0, 0, 1.08))
    if i == 3:  # polka dots
        for k in range(9):
            ico(P["red"], 0.045, (-0.13 if k % 2 else 0.13, rng.uniform(-0.18, 0.18), rng.uniform(0.85, 1.3)), subdiv=1)
    ico(skin, 0.13, (0, 0, 1.5), subdiv=1)
    if i in (1, 4):  # a cap
        box(shirt if i == 1 else P["white"], (0.24, 0.24, 0.08), (0, 0, 1.62))
        box(shirt if i == 1 else P["white"], (0.14, 0.2, 0.03), (0.14, 0, 1.59))
    arms_up = i % 2 == 0
    for y in (-0.25, 0.25):
        if arms_up:
            strut(shirt, (0, y * 0.9, 1.3), (0.05, y * 1.2, 1.85), 0.055, verts=5)
            ico(skin, 0.06, (0.05, y * 1.2, 1.9), subdiv=1)
        else:
            strut(shirt, (0, y * 0.9, 1.3), (0.05, y, 0.85), 0.055, verts=5)
    if i == 5:  # waving a flag
        strut(P["grey"], (0.05, 0.25, 0.8), (0.05, 0.3, 2.4), 0.02, verts=4)
        box(P["yellow"], (0.03, 0.7, 0.45), (0.05, 0.66, 2.15))
    if i == 3:
        box(P["white"], (0.02, 0.9, 0.5), (0.25, 0, 1.95))  # a sign held up
        for y in (-0.25, 0.25):
            strut(shirt, (0, y * 0.9, 1.3), (0.2, y * 0.9, 1.75), 0.055, verts=5)
    save("fan_%d" % i)


def gantry(name, colour, trim):
    """An inflatable arch over the road: red where an effort starts, blue for recovery."""
    import bmesh
    torus(colour, 4.7, 0.55, (0, 0, 0), rot=(0, math.pi / 2, 0), seg=24, minor_seg=8)
    obj = bpy.context.active_object
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
    bmesh.ops.bisect_plane(bm, geom=geom, plane_co=(0, 0, 0), plane_no=(0, 0, 1), clear_inner=True)
    bm.to_mesh(obj.data)
    bm.free()
    for y in (-4.7, 4.7):
        cyl(trim, 0.6, 0.3, (0, y, 0.15), verts=10)
    for k in range(5):
        a = math.radians(20 + k * 35)
        box(trim, (0.15, 0.5, 0.5), (0, 4.75 * math.cos(a), 4.75 * math.sin(a)),
            rot=(math.pi / 2 - a, 0, 0))
    save(name)


def camper():
    """A camper van parked by the road for the race, awning out."""
    box(P["white"], (5.2, 2.1, 2.2), (0, 0, 1.45))
    box(P["white"], (1.2, 2.0, 1.2), (2.9, 0, 1.0))
    box(P["window"], (0.08, 1.8, 0.6), (3.5, 0, 1.25))
    box("#e7c46a", (5.2, 2.12, 0.25), (0, 0, 1.0))
    for x in (-1.6, 0.4, 2.2):
        box(P["window"], (0.9, 0.06, 0.5), (x - 0.6, -1.06, 1.9))
    for x in (-1.6, 2.4):
        for y in (-0.95, 0.95):
            cyl(P["tyre"], 0.38, 0.25, (x, y, 0.38), verts=10, rot=(math.pi / 2, 0, 0))
    box("#d8433b", (3.2, 1.6, 0.06), (-0.6, -1.9, 2.3), rot=(math.radians(-12), 0, 0))
    for x in (-2.1, 0.9):
        strut(P["grey"], (x, -2.6, 0), (x, -2.6, 2.15), 0.03, verts=4)
    box(P["white"], (0.8, 0.8, 0.05), (-0.6, -3.3, 0.7))  # a table
    strut(P["grey"], (-0.6, -3.3, 0), (-0.6, -3.3, 0.7), 0.03, verts=4)
    save("camper")


# ---------------------------------------------------------------- bike and rider
#
# The bike's origin is on the ground, midway between the wheels. Pivoting
# parts are exported on their own, each with its origin at its pivot, and
# the game puts them together every frame:
#   bike_frame, rider_body   at the bike origin
#   bike_wheel               at an axle        (front (0.5, 0.34), rear (-0.5, 0.34))
#   bike_crank               at the bottom bracket (-0.08, 0.27)
#   bike_pedal               at a pedal axle
#   rider_thigh              at a hip, hanging down -Z, 0.44 m long
#   rider_shin               at a knee, hanging down -Z, 0.45 m to the ankle

REAR = (-0.5, 0, 0.34)
FRONT = (0.5, 0, 0.34)
BB = (-0.08, 0, 0.27)
SEAT_CLUSTER = (-0.22, 0, 0.84)
HEAD_TOP = (0.4, 0, 0.83)
HEAD_BOT = (0.43, 0, 0.68)
HOODS_X, HOODS_Z = 0.56, 0.9


def bike_frame():
    c, r = P["frame"], 0.022
    strut(c, BB, SEAT_CLUSTER, r)                       # seat tube
    strut(c, SEAT_CLUSTER, HEAD_TOP, r)                 # top tube
    strut(c, BB, HEAD_BOT, r * 1.3)                     # down tube
    strut(c, HEAD_BOT, HEAD_TOP, r * 1.2)               # head tube
    for y in (-0.06, 0.06):
        strut(c, (BB[0], y * 0.6, BB[2]), (REAR[0], y, REAR[2]), r * 0.7)        # chainstays
        strut(c, (SEAT_CLUSTER[0], y * 0.4, SEAT_CLUSTER[2] - 0.02), (REAR[0], y, REAR[2]), r * 0.6)
        strut(c, (HEAD_BOT[0], y * 0.5, HEAD_BOT[2]), (FRONT[0], y, FRONT[2]), r * 0.7)  # fork
    strut(P["black"], SEAT_CLUSTER, (-0.27, 0, 0.95), 0.015)                     # seatpost
    box(P["black"], (0.26, 0.11, 0.04), (-0.28, 0, 0.97))                        # saddle
    strut(P["black"], HEAD_TOP, (0.5, 0, 0.88), 0.017)                           # stem
    strut(P["black"], (0.5, -0.2, 0.88), (0.5, 0.2, 0.88), 0.014)                # bar top
    for y in (-0.2, 0.2):
        strut(P["black"], (0.5, y, 0.88), (0.6, y, 0.84), 0.013)
        strut(P["black"], (0.6, y, 0.84), (0.6, y, 0.74), 0.013)                 # drops
        strut(P["black"], (0.6, y, 0.74), (0.53, y, 0.72), 0.013)
        box(P["black"], (0.06, 0.04, 0.07), (HOODS_X, y, HOODS_Z - 0.03))        # hoods
    cyl(P["grey"], 0.03, 0.09, BB, verts=8, rot=(math.pi / 2, 0, 0))
    box(P["black"], (0.06, 0.03, 0.12), (-0.07, -0.05, 0.53))                    # bottle cage
    cyl(P["jersey_trim"], 0.035, 0.2, (-0.07, -0.05, 0.53), verts=8, rot=(0, math.radians(-15), 0))
    save("bike_frame")


def bike_wheel():
    rot = (math.pi / 2, 0, 0)
    torus(P["tyre"], 0.318, 0.022, (0, 0, 0), rot=rot, seg=20, minor_seg=4)
    torus(P["rim"], 0.29, 0.016, (0, 0, 0), rot=rot, seg=20, minor_seg=4)
    cyl(P["grey"], 0.025, 0.1, (0, 0, 0), verts=8, rot=rot)
    for k in range(8):
        a = k * math.pi / 4
        strut(P["steel"], (0, 0, 0), (0.28 * math.cos(a), 0, 0.28 * math.sin(a)), 0.004, verts=3)
    # A coloured band so the spin reads even when the spokes blur.
    box(P["jersey_trim"], (0.05, 0.03, 0.02), (0, 0, 0.29))
    save("bike_wheel")


def bike_crank():
    cyl(P["steel"], 0.105, 0.01, (0, -0.07, 0), verts=16, rot=(math.pi / 2, 0, 0))
    cyl(P["black"], 0.06, 0.012, (0, -0.075, 0), verts=5, rot=(math.pi / 2, 0, 0))
    strut(P["black"], (0, -0.085, 0), (0, -0.085, -0.17), 0.012, verts=4)        # right arm, down
    strut(P["black"], (0, 0.085, 0), (0, 0.085, 0.17), 0.012, verts=4)           # left arm, up
    save("bike_crank")


def bike_pedal():
    box(P["black"], (0.1, 0.08, 0.02), (0, 0, 0))
    box(P["grey"], (0.04, 0.04, 0.025), (0, 0, 0))
    save("bike_pedal")


def rider_body():
    jersey, trim, skin = P["jersey"], P["jersey_trim"], P["skin"]
    hip = (-0.25, 0, 1.0)
    shoulder = (0.2, 0, 1.38)
    strut(P["shorts"], (-0.3, 0, 0.99), (-0.12, 0, 1.08), 0.13, verts=6)          # pelvis
    # Torso: a rounded body leaning along the back, from hips to shoulders.
    back = math.atan2(shoulder[2] - 1.06, shoulder[0] + 0.17)
    t = ico(jersey, 0.15, ((-0.17 + shoulder[0]) / 2, 0, (1.06 + shoulder[2]) / 2), subdiv=2,
            scale=(1.75, 1.15, 0.95))
    t.rotation_euler = (0, -back, 0)
    jitter(t, 0.006, 1310)
    band = ico(trim, 0.152, (0.02, 0, 1.235), subdiv=2, scale=(0.35, 1.16, 0.97))
    band.rotation_euler = (0, -back, 0)
    ico(jersey, 0.16, shoulder, subdiv=1, scale=(0.8, 1.25, 0.7))                  # shoulders
    ico(skin, 0.06, (0.27, 0, 1.45), subdiv=1)                                     # neck
    ico(skin, 0.105, (0.34, 0, 1.53), subdiv=1, scale=(1.05, 0.95, 1.0))           # head
    h = ico(P["helmet"], 0.12, (0.32, 0, 1.58), subdiv=1, scale=(1.25, 1.0, 0.75))  # helmet
    jitter(h, 0.008, 1300)
    box(jersey, (0.18, 0.2, 0.03), (0.32, 0, 1.66))                                # helmet stripe
    box(P["black"], (0.03, 0.2, 0.035), (0.43, 0, 1.53))                           # glasses
    for y in (-0.19, 0.19):
        elbow = (0.36, y * 1.05, 1.13)
        hand = (HOODS_X, y * 1.0, HOODS_Z + 0.01)
        strut(jersey, (0.2, y, 1.38), (0.28, y * 1.03, 1.25), 0.05, verts=5)       # sleeve
        strut(skin, (0.28, y * 1.03, 1.25), elbow, 0.04, verts=5)
        strut(skin, elbow, hand, 0.035, verts=5)
        ico(P["black"], 0.04, hand, subdiv=1)                                      # glove
    ico(P["shorts"], 0.07, (hip[0], 0.09, hip[2]), subdiv=1)
    ico(P["shorts"], 0.07, (hip[0], -0.09, hip[2]), subdiv=1)
    save("rider_body")


def rider_thigh():
    strut(P["shorts"], (0, 0, 0), (0, 0, -0.28), 0.07, verts=6)
    strut(P["skin"], (0, 0, -0.27), (0, 0, -0.44), 0.052, verts=6)
    ico(P["skin"], 0.055, (0, 0, -0.44), subdiv=1)
    save("rider_thigh")


def rider_shin():
    strut(P["skin"], (0, 0, 0), (0, 0, -0.33), 0.048, verts=6)
    strut(P["white"], (0, 0, -0.32), (0, 0, -0.42), 0.042, verts=6)                # sock
    box(P["black"], (0.23, 0.085, 0.075), (0.05, 0, -0.46))                        # shoe
    box(P["white"], (0.1, 0.087, 0.02), (0.03, 0, -0.44))                          # strap
    save("rider_shin")


def main():
    reset_scene()
    for i in range(3):
        pine(i)
        round_tree(i)
        rock(i)
    for i in range(2):
        bush(i)
        cloud(i)
        flowers(i)
    for n in range(1, 10):
        km_marker(n)
    for i in range(6):
        spectator(i)
    camper()
    gantry("gantry_red", P["red"], P["white"])
    gantry("gantry_blue", "#2f7fd0", P["white"])
    barrier()
    summit_arch("COL DES MARMOTTES", "1 842 m")
    chalet()
    cow()
    marmot()
    bike_frame()
    bike_wheel()
    bike_crank()
    bike_pedal()
    rider_body()
    rider_thigh()
    rider_shin()


main()
