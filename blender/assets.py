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
from mathutils import Vector  # noqa: E402
import kit as K  # noqa: E402
from common import (box, cone, cyl, export, ico, jitter, material,  # noqa: E402,F401
                    reset_scene, strut, torus)
from kit import banded, dappled, lit, mix, tone  # noqa: E402,F401

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = ARGS[0] if ARGS else "assets/models"
ONLY = ARGS[1:]  # model names (or their beginnings) to build; all of them if none are given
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


def wanted(name):
    return not ONLY or any(name.startswith(o) for o in ONLY)


def save(name):
    """Export what has been made as <name>.glb, or throw it away if this
    run was asked for other models."""
    tris = K.triangles()
    K.flush(name)
    if wanted(name):
        export(os.path.join(OUT, name + ".glb"))
        print("wrote %s (%d triangles from the kit)" % (name, tris))
    reset_scene()


# ---------------------------------------------------------------- scenery

# Trees, bushes, rocks and flowers come in two weights. The full model
# stands near the road, where the camera rides; the "_far" one, a handful
# of triangles in the same shape and colours, covers the rest of the land.

PINES = [  # height, widest radius, tiers
    (5.4, 1.75, 4),
    (6.2, 1.55, 5),
    (7.4, 1.3, 6),
]


def pine(i, far=False):
    rng = random.Random(10 + i)
    height, radius, tiers = PINES[i]
    col = P["pine"][i % 3]
    if far:
        K.tube(tone(P["trunk"], 0.9), [(0, 0, 0), (0, 0, height * 0.3)], [0.17, 0.12], n=3, caps=(False, False))
        for k in range(3):
            t = k / 3
            z0 = height * (0.14 + 0.27 * k)
            r = radius * (1 - 0.72 * t)
            K.lathe(tone(col, 0.92 + 0.14 * t), [(r, z0), (0, z0 + height * (0.44 - 0.07 * k))], n=6,
                    caps=(False, False), phase=k * 0.5)
        return save("pine_%d_far" % i)
    K.tube(lit(P["trunk"]), [(0, 0, 0), (0.02, 0.01, height * 0.25), (0, 0, height * 0.55)], [0.21, 0.16, 0.08], n=6,
           caps=(False, False))
    n = 8
    step = height * 0.8 / tiers
    for k in range(tiers):
        t = k / (tiers - 1)
        z0 = height * 0.23 + step * k
        h = step * (2.0 - 0.3 * t) if k < tiers - 1 else step * 1.25
        r = radius * (1 - t) ** 0.8 + 0.28
        phase = rng.uniform(0, math.pi)
        # A bough: a ragged, drooping rim, flaring out from a waist, then
        # steeply up to a collar hidden under the bough above. The flare
        # catches the light and the steep part is painted darker, as if
        # shaded from above, so the layers read from any distance.
        rim, waist, collar = [], [], []
        for j in range(n):
            a = phase + 2 * math.pi * j / n
            out = 1.16 if j % 2 == 0 else 0.82
            rr = r * out * rng.uniform(0.94, 1.06)
            droop = (0.2 if j % 2 == 0 else 0.02) * r + rng.uniform(-0.04, 0.04)
            c, sn = math.cos(a), math.sin(a)
            rim.append(Vector((rr * c, rr * sn, z0 - droop)))
            waist.append(Vector((0.56 * r * c, 0.56 * r * sn, z0 + h * 0.22)))
            collar.append(Vector((0.16 * r * c, 0.16 * r * sn, z0 + h)))
        shade = 0.94 + 0.16 * t
        tones = [tone(col, shade), tone(col, shade * 0.94), tone(col, shade * 1.07)]
        leaves = dappled(tones, 20 * i + k, top=1.14)
        K.loft(leaves, [rim, waist], caps=(False, False))
        if k == tiers - 1:  # the top bough runs straight up to the tip, in the light
            K.loft(leaves, [waist, [Vector((0, 0, z0 + step * 1.55))]], caps=(False, False))
        else:
            K.loft(tone(col, shade * 0.7), [waist, collar], caps=(False, False))
    save("pine_%d" % i)


def round_tree(i, far=False):
    rng = random.Random(40 + i)
    leaves = [P["leaf"][i % 3], tone(P["leaf"][i % 3], 0.92), mix(P["leaf"][i % 3], P["leaf"][(i + 1) % 3], 0.5)]
    bark = ["#6b4a32", "#d6d0c2", "#5c4634"][i]
    # Where the leaves are: (x, y, z, radius, (sx, sy, sz), detail).
    crowns = [
        [(0, 0, 3.1, 1.4, (1, 1, 0.9), 2), (0.95, 0.3, 2.7, 0.8, (1, 1, 0.9), 1), (-0.8, -0.5, 2.8, 0.85, (1, 1, 0.9), 1),
         (-0.2, 0.9, 2.6, 0.7, (1, 1, 0.9), 1)],
        [(0, 0, 3.6, 0.95, (1, 1, 1.5), 2), (0.3, 0.2, 2.5, 0.8, (1, 1, 1.1), 1), (-0.3, -0.25, 4.7, 0.6, (1, 1, 1.3), 1)],
        [(-0.7, 0.1, 2.75, 1.2, (1, 1, 0.85), 2), (0.8, -0.2, 3.0, 1.05, (1, 1, 0.85), 2), (0.1, 0.5, 3.6, 0.75, (1, 1, 0.9), 1)],
    ][i]
    trunk_top = [2.3, 3.0, 2.2][i]
    if far:
        K.tube(tone(bark, 0.9), [(0, 0, 0), (0, 0, trunk_top)], [0.19, 0.12], n=3, caps=(False, False))
        x, y, z, r, sc, _ = crowns[0]
        grow = [1.18, 1.25, 1.35][i]  # one ball standing in for the whole crown
        cx = sum(c[0] for c in crowns) / len(crowns)
        K.blob(lit(leaves[0], top=1.08, under=0.8), r * grow, (cx if i == 2 else x, y, z), subdiv=1, scale=sc,
               lumps=0.1, seed=50 + i)
        return save("tree_%d_far" % i)
    lean = rng.uniform(-0.08, 0.08)
    K.tube(lit(bark), [(0, 0, 0), (lean, 0.03, trunk_top * 0.5), (0, 0, trunk_top)], [0.26, 0.18, 0.11], n=6,
           caps=(False, False))
    K.lathe(lit(bark), [(0.36, -0.05), (0.24, 0.22)], n=6, caps=(False, False))  # the flare at the foot
    if i == 1:  # a birch: dark marks up the pale bark
        for z in (0.7, 1.3, 1.9, 2.4):
            a = rng.uniform(0, 6.28)
            K.box("#4a4038", (0.12, 0.05, 0.06), (0.17 * math.cos(a), 0.17 * math.sin(a), z), rot=(0, 0, a + math.pi / 2))
    for k, (x, y, z, r, sc, detail) in enumerate(crowns):
        if k > 0:  # a branch out to each side clump
            K.tube(lit(bark), [(0, 0, trunk_top * 0.72), (x * 0.6, y * 0.6, z - r * 0.35)], [0.09, 0.05], n=4,
                   caps=(False, False))
        K.blob(dappled(leaves, 60 + 10 * i + k), r, (x, y, z), subdiv=detail, scale=sc, lumps=0.13 if detail == 2 else 0.1,
               seed=70 + 10 * i + k)
    save("tree_%d" % i)


def bush(i, far=False):
    rng = random.Random(400 + 10 * i)
    cols = [P["leaf"][i % 3], P["leaf"][0], tone(P["leaf"][i % 3], 0.9)]
    if far:
        K.blob(lit(cols[0], under=0.8), 0.62, (0, 0, 0.18), subdiv=1, scale=(1.25, 1.1, 0.8), lumps=0.1, seed=410 + i, floor=0)
        return save("bush_%d_far" % i)
    for k in range(4):
        r = rng.uniform(0.34, 0.56)
        x, y = rng.uniform(-0.5, 0.5), rng.uniform(-0.45, 0.45)
        K.blob(dappled(cols, 420 + 10 * i + k, under=0.9), r, (x, y, r * 0.6), subdiv=1, scale=(1, 1, 0.9), lumps=0.1,
               seed=430 + 10 * i + k, floor=0)
        if i == 1:  # in blossom
            for _ in range(3):
                a, b = rng.uniform(0, 6.28), rng.uniform(0.3, 1.2)
                p = Vector((x + r * 1.02 * math.cos(a) * math.sin(b), y + r * 1.02 * math.sin(a) * math.sin(b),
                            r * 0.6 + r * 0.92 * math.cos(b)))
                K.lathe("#f7e9f0", [(0, -0.05), (0.06, 0), (0, 0.05)], n=3, loc=p)
    save("bush_%d" % i)


def rock(i, far=False):
    rng = random.Random(600 + i)
    col = P["rock"][i % 3]
    moss = mix(col, "#7f9a52", 0.55)

    def stone(c, top=1.12, mossy=False):
        base = lit(c, top=top, side=0.95, under=0.7)
        return (lambda centre, normal: tone(moss, 1.05) if mossy and normal.z > 0.82 else base(centre, normal))

    sc = (rng.uniform(1.0, 1.4), rng.uniform(0.85, 1.15), rng.uniform(0.55, 0.8))
    if far:
        K.blob(stone(col), 1.0, (0, 0, 0.2), subdiv=1, scale=sc, lumps=0.14, seed=700 + i, floor=0)
        return save("rock_%d_far" % i)
    K.blob(stone(col, mossy=i == 1), 1.0, (0, 0, 0.2), subdiv=2, scale=sc, lumps=0.05, seed=700 + i, floor=0, chops=9,
           chop_depth=(0.62, 0.88))
    extra = [[(1.0, 0.45, 0.42)], [(-0.95, -0.55, 0.36), (0.75, -0.75, 0.25)], [(0.95, 0.5, 0.55), (-0.2, -1.0, 0.3)]][i]
    for k, (x, y, r) in enumerate(extra):
        K.blob(stone(P["rock"][(i + 1 + k) % 3]), r, (x, y, r * 0.3), subdiv=1, scale=(1.1, 1, 0.8), lumps=0.08,
               seed=720 + 10 * i + k, floor=0, chops=4, chop_depth=(0.55, 0.85))
    save("rock_%d" % i)


def cloud(i):
    rng = random.Random(900 + i)
    n = 6 + i
    for k in range(n):
        x = rng.uniform(-4.5, 4.5)
        s = rng.uniform(1.5, 2.6) * (1.0 - abs(x) / 9)
        K.blob(lit("#ffffff", top=1.0, side=0.98, under=0.84), s, (x, rng.uniform(-1.2, 1.2), rng.uniform(0.2, 0.9)),
               subdiv=2, scale=(1.25, 1, 0.8), lumps=0.05, seed=950 + 10 * i + k, floor=-0.35)
    save("cloud_%d" % i)


def flowers(i, far=False):
    rng = random.Random(1000 + i)
    cols = ["#ffffff", "#f2c230", "#c56fd6", "#e2484a", "#f08fb0"]
    for k in range(9):
        x, y = rng.uniform(-0.65, 0.65), rng.uniform(-0.65, 0.65)
        h = rng.uniform(0.24, 0.36)
        c = cols[(i * 2 + k) % 5]
        lean = (rng.uniform(-0.05, 0.05), rng.uniform(-0.05, 0.05))
        a, spin = rng.uniform(0, 6.28), rng.uniform(0, 1)
        top = (x + lean[0], y + lean[1], h)
        if far:  # six of the nine, each a speck of colour on a sliver of stem
            if k % 3 != 2:
                K.lathe(c, [(0.0, h - 0.04), (0.09, h + 0.02)], n=4, caps=(False, False), loc=(x + lean[0], y + lean[1], 0))
                K.add("#5d9a42", [(x - 0.02, y, 0), (x + 0.02, y, 0), (top[0], top[1], h - 0.04)], [[0, 1, 2]])
            continue
        K.tube("#5d9a42", [(x, y, 0), top], 0.013, n=3, caps=(False, False))
        K.add("#6aa648", [(x, y, h * 0.3), (x + 0.11 * math.cos(a), y + 0.11 * math.sin(a), h * 0.55),
                          (x + 0.05 * math.cos(a + 1), y + 0.05 * math.sin(a + 1), h * 0.42)], [[0, 1, 2]])   # a leaf
        K.lathe(lit(c, top=1.0, side=1.0, under=0.8), [(0.0, 0.0), (0.095, 0.05)], n=6, caps=(False, False), loc=top,
                rot=(lean[1] * -4, lean[0] * 4, spin))
        K.lathe("#f2c230" if c != "#f2c230" else "#e8862e", [(0.035, 0.03), (0.0, 0.06)], n=4, caps=(False, False), loc=top)
    if not far:  # a few blades of grass among them
        for k in range(8):
            x, y, a = rng.uniform(-0.6, 0.6), rng.uniform(-0.6, 0.6), rng.uniform(0, 6.28)
            dx, dy = 0.035 * math.cos(a), 0.035 * math.sin(a)
            K.add(tone("#6aa648", rng.uniform(0.85, 1.05)), [(x - dx, y - dy, 0), (x + dx, y + dy, 0),
                                                             (x + dy, y - dx, rng.uniform(0.14, 0.24))], [[0, 1, 2]])
    save("flowers_%d%s" % (i, "_far" if far else ""))


def km_marker(n):
    """The white-and-yellow stones that count down a col's kilometres."""
    white, yellow = lit(P["white"], top=1.0, side=0.96, under=0.8), lit(P["yellow"], top=1.06, side=0.97, under=0.8)
    K.box(lit(P["grey"]), (0.52, 0.34, 0.08), (0, 0, 0.04))
    K.prism(white, [(-0.2, 0.06), (0.2, 0.06), (0.2, 0.62), (-0.2, 0.62)], 0.22)
    cap = [(-0.21, 0.62), (0.21, 0.62)] + [(0.21 * math.cos(a), 0.8 + 0.21 * math.sin(a)) for a in
                                             (math.pi * k / 8 for k in range(9))]
    K.prism(yellow, cap, 0.24)
    for side, turn in ((-1, 0), (1, math.pi)):  # the same on the back
        K.text(P["black"], str(n), 0.24, (0, side * 0.111, 0.42), rot=(math.pi / 2, 0, turn), depth=0.002)
        K.text(P["black"], "km", 0.1, (0, side * 0.111, 0.2), rot=(math.pi / 2, 0, turn), depth=0.002)
    save("marker_%d" % n)


def barrier():
    """One 4 m length of armco on red/white posts, for the outside of hairpins."""
    white = lit(P["white"], top=1.0, side=0.95, under=0.8)
    for x in (-1.7, 0.0, 1.7):
        K.box(white, (0.1, 0.12, 0.78), (x, 0.02, 0.39), skip="z")
        K.box(P["red"], (0.11, 0.13, 0.14), (x, 0.02, 0.2), skip="zZ")
    # The rail: a W in section, running the whole length.
    face = [(0.0, 0.42), (-0.05, 0.47), (-0.015, 0.565), (-0.05, 0.66), (0.0, 0.71)]
    outline = face + [(x + 0.018, z) for x, z in reversed(face)]
    with K.group(rot=(0, 0, math.pi / 2), loc=(0, -0.05, 0)):
        K.prism(lit(P["steel"], top=1.12, side=0.98, under=0.7), outline, 4.1)
    for x in (-1.7, 1.7):
        K.box(P["red"], (0.1, 0.01, 0.07), (x, -0.105, 0.565))                  # reflectors
    save("barrier")


def summit_arch(label, height_text):
    w = 4.2
    white, red = lit(P["white"], top=1.0, side=0.96, under=0.82), lit(P["red"], top=1.05, side=0.97, under=0.8)
    for y in (-w, w):
        K.box(lit(P["grey"]), (0.9, 0.9, 0.25), (0, y, 0.125), skip="z")
        K.box(white, (0.34, 0.34, 4.9), (0, y, 2.7))
        for z in (0.55, 1.5, 2.45):  # red hoops up the legs
            K.box(red, (0.37, 0.37, 0.45), (0, y, z), skip="zZ")
    K.box(red, (0.3, 2 * w + 0.4, 1.3), (0, 0, 4.6))
    for z in (3.93, 5.27):
        K.box(white, (0.34, 2 * w + 0.6, 0.14), (0, 0, z))
    for side in (-1, 1):
        K.text(P["white"], label, 0.6, (side * 0.151, 0, 4.6), rot=(math.pi / 2, 0, side * math.pi / 2), depth=0.003)
    # Flags on top, and bunting strung down to the ground each side.
    flags = [P["yellow"], P["jersey"], P["red"], P["white"], P["pine"][1]]
    for k, y in enumerate((-w, -w / 2, 0, w / 2, w)):
        K.tube(lit(P["grey"]), [(0, y, 5.3), (0, y, 6.4)], 0.03, n=4)
        K.add(flags[k], [(0, y, 6.38), (0, y, 5.98), (0.0, y + 0.3, 6.14), (0.05, y + 0.6, 6.22), (0.05, y + 0.6, 5.9)],
              [[0, 1, 2], [0, 2, 3], [2, 4, 3], [1, 4, 2]])
    for s in (-1, 1):
        a, b = Vector((0, s * (w + 0.1), 5.2)), Vector((0, s * (w + 3.6), 0.4))
        K.tube(P["black"], [a, b], 0.012, n=3, caps=(False, False))
        K.tube(lit(P["grey"]), [(0, s * (w + 3.6), 0), (0, s * (w + 3.6), 0.45)], 0.04, n=4)
        for k in range(9):
            p, q = a.lerp(b, (k + 0.2) / 9.4), a.lerp(b, (k + 0.75) / 9.4)
            tip = (p + q) / 2 + Vector((0, 0, -0.34))
            K.add(flags[k % 5], [p, q, tip], [[0, 1, 2]])
    # The col sign beside the road.
    y = w + 1.5
    for dy in (-0.75, 0.75):
        K.tube(lit(P["grey"]), [(0.6, y + dy, 0), (0.6, y + dy, 2.75)], 0.04, n=5)
    K.box(white, (0.06, 1.95, 1.0), (0.6, y, 2.25))
    K.box("#3a6fb0", (0.07, 1.82, 0.87), (0.6, y, 2.25))
    for side in (-1, 1):
        K.text(P["white"], label, 0.2, (0.6 + side * 0.036, y, 2.4), rot=(math.pi / 2, 0, side * math.pi / 2), depth=0.002)
        K.text(P["white"], height_text, 0.26, (0.6 + side * 0.036, y, 2.08), rot=(math.pi / 2, 0, side * math.pi / 2),
               depth=0.002)
    save("summit_arch")


def _window(x, y, z, w=0.9, h=1.0, face=-1, shutters="#3f6b4f", flowers=True, along="x"):
    """A window on a wall: frame, panes, shutters, a box of flowers.
    face is which way the wall looks (-1 for -Y or -X, +1 for +Y or +X)."""
    with K.group(loc=(x, y, z), rot=(0, 0, {("x", -1): 0, ("x", 1): math.pi, ("y", -1): -math.pi / 2,
                                            ("y", 1): math.pi / 2}[(along, face)])):
        K.box(P["white"], (w + 0.14, 0.06, h + 0.14), (0, -0.03, 0), skip="Y")
        K.box(P["window"], (w, 0.03, h), (0, -0.065, 0), skip="Y")
        K.box(P["white"], (0.05, 0.03, h), (0, -0.075, 0), skip="Y")
        K.box(P["white"], (w, 0.03, 0.05), (0, -0.075, 0.05), skip="Y")
        if shutters:
            for s in (-1, 1):
                K.box(lit(shutters), (w * 0.48, 0.05, h + 0.08), (s * (w * 0.74 + 0.07), -0.03, 0), skip="Y")
                K.box(tone(shutters, 0.8), (w * 0.3, 0.02, 0.05), (s * (w * 0.74 + 0.07), -0.06, h * 0.2), skip="Y")
        if flowers:
            K.box(lit(P["wood_dark"]), (w + 0.1, 0.24, 0.16), (0, -0.16, -h / 2 - 0.12))
            rng = random.Random(int(x * 10 + z * 100))
            for k in range(5):
                c = [P["flower"], "#f08fb0", P["flower"], "#f6f4ef", "#e2484a"][k]
                K.lathe(c, [(0.0, -0.02), (0.085, 0.05), (0.0, 0.13)], n=4,
                        loc=((k - 2) * w / 5 + rng.uniform(-0.03, 0.03), -0.17 + rng.uniform(-0.04, 0.04), -h / 2 - 0.05))


def chalet():
    """A farmhouse: stone foot, plastered ground floor, timber above, a
    wide roof. The front (-Y) faces the road."""
    stone = lit("#a9a297", top=1.05, side=0.96, under=0.8)
    plaster = lit(P["plaster"], top=1.0, side=0.97, under=0.85)
    wood, dark = lit(P["wood"], top=1.08, side=0.97, under=0.75), lit(P["wood_dark"], top=1.15, side=1.0, under=0.8)
    roof = lit(P["roof"], top=1.06, side=0.9, under=0.6)
    K.box(stone, (6.3, 5.3, 0.55), (0, 0, 0.275), skip="z")
    K.box(plaster, (6.0, 5.0, 2.3), (0, 0, 1.7), skip="zZ")
    K.box(wood, (6.12, 5.12, 1.9), (0, 0, 3.8), skip="Z")
    for z in (3.3, 3.78, 4.26):  # the lines between the boards
        for y in (-2.565, 2.565):
            K.box(tone(P["wood"], 0.78), (6.12, 0.01, 0.045), (0, y, z), skip="xXzZ")
        for x in (-3.065, 3.065):
            K.box(tone(P["wood"], 0.78), (0.01, 5.12, 0.045), (x, 0, z), skip="yYzZ")
    for x in (-3.02, 3.02):  # timber corner posts
        for y in (-2.52, 2.52):
            K.box(dark, (0.2, 0.2, 4.2), (x, y, 2.65), skip="zZ")
    pitch = math.tan(math.radians(33))
    ridge = 4.75 + 2.56 * pitch
    with K.group(rot=(0, 0, math.pi / 2)):  # shapes drawn across the house, run along it
        K.prism(wood, [(-2.56, 4.75), (2.56, 4.75), (0, ridge)], 6.12)                       # gables
        K.prism(dark, [(-0.5, ridge - 0.9), (0.5, ridge - 0.9), (0, ridge - 0.25)], 6.2)     # a dark peak to each
        eave, top = 3.35, ridge + 0.22
        low = top - eave * pitch
        K.prism(roof, [(-eave, low - 0.2), (0, top - 0.24), (eave, low - 0.2), (eave, low), (0, top), (-eave, low)], 7.4)
        K.prism(lit(P["wood_dark"]), [(-eave, low - 0.2), (-eave + 0.25, low - 0.2 + 0.25 * pitch),
                                      (-eave + 0.25, low + 0.25 * pitch - 0.33), (-eave, low - 0.33)], 7.42)   # eave boards
        K.prism(lit(P["wood_dark"]), [(eave, low - 0.2), (eave, low - 0.33), (eave - 0.25, low + 0.25 * pitch - 0.33),
                                      (eave - 0.25, low - 0.2 + 0.25 * pitch)], 7.42)
        for yy in (-2.0, 2.0):  # purlin ends under the eaves
            K.prism(dark, [(yy - 0.1, 4.6 + (2.56 - abs(yy)) * pitch), (yy + 0.1, 4.6 + (2.56 - abs(yy)) * pitch),
                           (yy + 0.1, 4.82 + (2.56 - abs(yy)) * pitch), (yy - 0.1, 4.82 + (2.56 - abs(yy)) * pitch)], 7.0)
    K.box(tone(P["roof"], 0.8), (7.44, 0.3, 0.12), (0, 0, ridge + 0.24))                    # ridge cap
    K.box(plaster, (0.6, 0.6, 1.5), (-1.9, 1.1, ridge - 0.3), skip="z")                      # chimney
    K.box(stone, (0.76, 0.76, 0.14), (-1.9, 1.1, ridge + 0.5))
    K.box(tone(P["black"], 1.0), (0.4, 0.4, 0.02), (-1.9, 1.1, ridge + 0.575))
    # Front: door, two windows, a balcony across the upper floor with three more.
    for x in (-1.95, -0.25):
        _window(x, -2.5, 1.75)
    K.box(dark, (1.25, 0.1, 2.1), (1.75, -2.52, 1.6), skip="Y")
    K.box(lit(P["wood"]), (1.0, 0.06, 1.9), (1.75, -2.57, 1.52), skip="Y")
    K.box(P["yellow"], (0.07, 0.05, 0.07), (1.4, -2.61, 1.5))
    K.box(stone, (1.6, 0.7, 0.3), (1.75, -2.9, 0.15), skip="z")
    K.box(stone, (1.6, 0.4, 0.55), (1.75, -2.75, 0.275), skip="z")
    for x in (-1.9, 0, 1.9):
        _window(x, -2.56, 3.85, w=0.8, h=0.95, flowers=False)
    K.box(dark, (5.6, 0.95, 0.12), (0, -3.0, 2.9))
    for x in (-2.7, 2.7):
        K.box(dark, (0.12, 0.12, 0.6), (x, -2.75, 2.55), rot=(0.75, 0, 0))                   # brackets
    K.box(dark, (5.6, 0.09, 0.1), (0, -3.42, 3.82))
    for k in range(15):
        x = -2.73 + k * 0.39
        K.box(wood, (0.16, 0.05, 0.84), (x, -3.42, 3.38), skip="zZ")
    for k in range(6):  # flowers along the balcony rail
        K.lathe([P["flower"], "#f08fb0"][k % 2], [(0.0, -0.03), (0.13, 0.06), (0.0, 0.17)], n=4, loc=(-2.4 + k * 0.96, -3.5, 3.88))
    # Sides and back.
    for y in (-1.0, 1.2):
        _window(-3.0, y, 1.75, face=-1, along="y", flowers=False)
        _window(3.0, y, 1.75, face=1, along="y", flowers=False)
    _window(-3.06, 0, 3.85, w=0.8, h=0.95, face=-1, along="y", flowers=False)
    _window(3.06, 0, 3.85, w=0.8, h=0.95, face=1, along="y", flowers=False)
    for x in (-1.6, 1.6):
        _window(x, 2.5, 1.75, face=1, flowers=False)
        _window(x, 2.56, 3.85, w=0.8, h=0.95, face=1, flowers=False)
    # A woodpile under the eaves and a bench by the door.
    rng = random.Random(77)
    for row in range(3):
        for k in range(6 - row):
            y = -1.3 + (k + row * 0.5) * 0.27
            K.tube([tone(P["wood"], rng.uniform(0.85, 1.1))], [(3.2, y, 0.14 + row * 0.235), (4.2, y, 0.14 + row * 0.235)],
                   0.13, n=5)
    K.box(wood, (1.4, 0.4, 0.07), (-1.1, -2.85, 0.5))
    for x in (-1.7, -0.5):
        K.box(dark, (0.08, 0.36, 0.5), (x, -2.85, 0.25), skip="z")
    save("chalet")


def cow():
    """A dairy cow, head up, facing +X."""
    white = lit(P["cow_white"], top=1.0, side=0.96, under=0.8)
    patch = lit(P["cow_patch"], top=1.3, side=1.0, under=0.8)
    spots = [(-0.45, 0.3, 1.3, 0.34), (0.3, -0.3, 1.25, 0.3), (-0.15, -0.38, 1.0, 0.24), (0.55, 0.25, 1.3, 0.22),
             (-0.75, -0.1, 1.2, 0.2)]

    def hide(centre, normal):
        for x, y, z, r in spots:
            if (centre - Vector((x, y, z))).length < r:
                return patch(centre, normal)
        return white(centre, normal)
    K.tube(hide, [(-0.86, 0, 1.1), (-0.74, 0, 1.12), (-0.35, 0, 1.1), (0.15, 0, 1.08), (0.52, 0, 1.13), (0.74, 0, 1.2)],
           [(0.16, 0.16), (0.37, 0.33), (0.41, 0.39), (0.42, 0.38), (0.36, 0.31), (0.22, 0.19)], n=8, up=(0, 0, 1),
           phase=math.pi / 8)
    K.tube([white, white, patch, lit(P["cow_nose"])],
           [(0.68, 0, 1.22), (0.9, 0, 1.4), (1.06, 0, 1.47), (1.22, 0, 1.4), (1.36, 0, 1.33)],
           [(0.22, 0.18), (0.18, 0.15), (0.17, 0.16), (0.13, 0.13), (0.1, 0.115)], n=8, up=(0, 0, 1), phase=math.pi / 8)
    for s in (-1, 1):
        K.add(patch, [(1.0, s * 0.14, 1.52), (0.96, s * 0.34, 1.56), (1.04, s * 0.3, 1.46), (1.06, s * 0.15, 1.46)],
              [[0, 1, 2], [0, 2, 3]])                                                         # ears
        K.tube(lit("#e9e2cf"), [(1.02, s * 0.1, 1.6), (1.02, s * 0.2, 1.68), (1.05, s * 0.23, 1.8)], [0.035, 0.03, 0.0], n=5)
        K.box(P["black"], (0.03, 0.02, 0.04), (1.15, s * 0.125, 1.5))                         # eyes
        K.box(P["black"], (0.02, 0.03, 0.03), (1.365, s * 0.05, 1.35))                        # nostrils
        for x, lean in ((-0.58, -0.04), (0.5, 0.03)):
            K.tube([hide, white, patch], [(x, s * 0.2, 0.95), (x + lean, s * 0.21, 0.5), (x + lean, s * 0.21, 0.13),
                                           (x + lean + 0.01, s * 0.21, 0.0)],
                   [(0.13, 0.11), (0.075, 0.07), (0.06, 0.06), (0.075, 0.07)], n=6, up=(1, 0, 0), caps=(False, True))
    K.blob(lit(P["cow_nose"]), 0.17, (-0.38, 0, 0.74), subdiv=1, scale=(1.2, 1, 0.75))        # udder
    K.tube([white, white, patch], [(-0.84, 0, 1.24), (-0.97, 0, 1.05), (-0.99, 0, 0.62), (-0.98, 0, 0.42)],
           [0.035, 0.028, 0.022, 0.05], n=5)
    K.tube(lit("#8a3a2e"), [(0.8, 0, 1.3), (0.86, 0, 1.35)], [(0.215, 0.18), (0.2, 0.17)], n=8, up=(0, 0, 1),
           phase=math.pi / 8, caps=(False, False))                                            # collar
    K.lathe(lit(P["yellow"]), [(0.095, 0.0), (0.08, 0.1), (0.035, 0.15)], n=6, loc=(0.88, 0, 1.0))  # bell
    save("cow")


def marmot():
    """A marmot sitting up on its haunches, as they do on alpine passes."""
    fur = P["marmot"]

    def coat(centre, normal):
        if normal.x > 0.55 and centre.z < 0.4:
            return P["marmot_belly"]
        return tone(fur, 1.06 if normal.z > 0.3 else 0.94)
    K.tube(coat, [(-0.03, 0, 0.0), (-0.035, 0, 0.1), (-0.01, 0, 0.25), (0.015, 0, 0.36), (0.03, 0, 0.42)],
           [(0.13, 0.14), (0.165, 0.175), (0.135, 0.145), (0.095, 0.105), (0.07, 0.08)], n=8, up=(1, 0, 0),
           phase=math.pi / 8, caps=(False, True))
    K.blob(lit(fur, top=1.08, side=1.0, under=0.85), 0.092, (0.045, 0, 0.47), subdiv=1, scale=(1.2, 1, 0.95))
    K.blob(lit(P["marmot_belly"]), 0.045, (0.135, 0, 0.455), subdiv=1, scale=(1.1, 1, 0.8))   # muzzle
    K.box(P["black"], (0.02, 0.035, 0.02), (0.178, 0, 0.47))
    for s in (-1, 1):
        K.box(P["black"], (0.015, 0.012, 0.02), (0.11, s * 0.066, 0.5))                       # eyes
        K.lathe(tone(fur, 0.8), [(0.0, -0.02), (0.028, 0.0), (0.0, 0.03)], n=4, loc=(0.02, s * 0.075, 0.54))  # ears
        K.tube(tone(fur, 0.85), [(0.07, s * 0.09, 0.33), (0.14, s * 0.06, 0.27), (0.17, s * 0.03, 0.28)], [0.03, 0.025, 0.02],
               n=4)                                                                           # paws held up
        K.box(tone(fur, 0.8), (0.14, 0.07, 0.05), (0.09, s * 0.12, 0.025))                    # feet
    K.tube(tone(fur, 0.75), [(-0.12, 0, 0.05), (-0.25, 0.03, 0.03), (-0.36, 0.06, 0.035)], [(0.05, 0.03), (0.045, 0.025), 0.0],
           n=5, up=(0, 1, 0))
    save("marmot")


def _person(shirt, pants, skin, hair, arms, hat=None, sleeves=True, height=1.0):
    """A fan standing at the origin facing +X. arms is a pair (right, left)
    of poses: "up", "down", "out" (pointing at the road), "clap", "hip".
    Returns where each hand ended up, for things to hold."""
    cloth = lit(shirt, top=1.04, side=0.98, under=0.82)
    legs = lit(pants, top=1.2, side=1.0, under=0.85)
    flesh = lit(skin, top=1.04, side=1.0, under=0.86)
    hands = []
    with K.group(scale=(height, height, height)):
        for s in (-1, 1):
            K.tube(legs, [(0, s * 0.1, 0.9), (0.01, s * 0.105, 0.5), (0, s * 0.1, 0.1)], [0.1, 0.075, 0.06], n=5,
                   caps=(False, False))
            K.box(lit(P["black"], top=1.6, side=1.2, under=1.0), (0.27, 0.11, 0.1), (0.045, s * 0.1, 0.05), taper=(0.85, 0.8),
                  skip="z")
        K.tube([legs, cloth, cloth, cloth, cloth],
               [(0, 0, 0.82), (0, 0, 0.98), (0.01, 0, 1.12), (0.02, 0, 1.32), (0.01, 0, 1.44), (0.01, 0, 1.49)],
               [(0.105, 0.19), (0.11, 0.2), (0.1, 0.18), (0.125, 0.215), (0.1, 0.2), (0.05, 0.07)], n=6, up=(1, 0, 0),
               phase=math.pi / 6)
        K.tube(flesh, [(0.01, 0, 1.47), (0.015, 0, 1.56)], 0.05, n=5, caps=(False, False))
        K.blob(flesh, 0.132, (0.025, 0, 1.655), subdiv=1, scale=(0.95, 0.9, 1.08))
        if hat == "cap":
            K.lathe(lit(shirt), [(0.128, 0.0), (0.11, 0.07), (0.0, 0.1)], n=6, loc=(0.02, 0, 1.69))
            K.box(lit(shirt), (0.13, 0.17, 0.02), (0.17, 0, 1.7))
        elif hat == "sun":
            K.lathe(lit("#e8d9a8"), [(0.24, 0.0), (0.125, 0.02), (0.11, 0.09), (0.0, 0.11)], n=7, loc=(0.02, 0, 1.7))
        else:  # hair: over the crown and down the back of the head
            K.blob(lit(hair, top=1.25, side=1.0, under=0.85), 0.135, (-0.012, 0, 1.69), subdiv=1, scale=(1.0, 0.95, 0.95),
                   rot=(0, 0.3, 0.4))
        for s, pose in zip((-1, 1), arms):
            sh = Vector((0.015, s * 0.215, 1.39))
            el, ha = {
                "up": (Vector((0.04, s * 0.33, 1.6)), Vector((0.08, s * 0.3, 1.9))),
                "down": (Vector((0.0, s * 0.27, 1.1)), Vector((0.05, s * 0.26, 0.84))),
                "out": (Vector((0.2, s * 0.26, 1.3)), Vector((0.46, s * 0.22, 1.36))),
                "clap": (Vector((0.15, s * 0.25, 1.17)), Vector((0.33, s * 0.035, 1.3))),
                "hip": (Vector((-0.03, s * 0.37, 1.15)), Vector((0.02, s * 0.2, 0.98))),
            }[pose]
            K.tube([cloth, cloth if sleeves else flesh, flesh, flesh],
                   [sh, sh.lerp(el, 0.7), el, ha.lerp(el, 0.12), ha + (ha - el).normalized() * 0.07],
                   [0.062, 0.05, 0.043, 0.036, 0.042], n=5, caps=(False, True))
            hands.append(ha * height)
    return hands


def spectator(i):
    """Fans by the road near the summit, each their own person."""
    if i == 0:    # cheering, both arms up
        _person("#d8433b", "#2c3e66", "#e6b48f", "#5a3b25", ("up", "up"))
    elif i == 1:  # clapping, in a cap
        _person("#f2c230", "#3a3a40", "#c98d63", "#2a2a2e", ("clap", "clap"), hat="cap", sleeves=False)
    elif i == 2:  # ringing a cowbell
        hands = _person("#2e9e5b", "#6b5440", "#8d5a3b", "#1f1b18", ("up", "hip"))
        K.lathe(lit(P["yellow"]), [(0.075, -0.13), (0.06, -0.03), (0.02, 0.0)], n=6, loc=hands[0] + Vector((0.02, 0, 0.1)),
                rot=(0.5, 0, 0))
    elif i == 3:  # the polka-dot fan, holding a sign up
        hands = _person("#f6f4ef", "#2c3e66", "#f0c6a0", "#b5762f", ("up", "up"), hat="cap")
        for k in range(10):  # dots front and back
            y, z = [(-0.1, 1.05), (0.08, 1.12), (-0.02, 1.25), (0.11, 1.33), (-0.12, 1.36)][k % 5]
            x = 0.118 if k < 5 else -0.098
            K.lathe(P["red"], [(0.04, 0.0), (0.0, 0.004)], n=6, loc=(x, y, z), rot=(0, math.pi / 2 if k < 5 else -math.pi / 2, 0),
                    caps=(False, False))
        K.box(lit(P["white"]), (0.03, 0.95, 0.5), (0.09, 0, 2.12))
        K.text(P["red"], "ALLEZ", 0.2, (0.106, 0, 2.12), rot=(math.pi / 2, 0, math.pi / 2), depth=0.001)
    elif i == 4:  # a child on tiptoe, waving a little flag
        hands = _person("#1f6fd6", "#d9cfb8", "#b97a55", "#3a2a1c", ("up", "down"), sleeves=False, height=0.72)
        h = hands[0]
        K.tube(lit(P["grey"]), [h + Vector((0, 0, -0.08)), h + Vector((0.02, -0.05, 0.5))], 0.012, n=3)
        K.add(P["red"], [h + Vector((0.02, -0.045, 0.48)), h + Vector((0.02, -0.03, 0.26)), h + Vector((0.03, -0.4, 0.37))],
              [[0, 1, 2]])
    else:         # sun hat, a big flag on a pole
        hands = _person("#f08a32", "#3a3a40", "#e6b48f", "#7a5a3a", ("out", "down"), hat="sun")
        h = hands[0]
        K.tube(lit(P["grey"]), [h + Vector((-0.02, 0, -0.5)), h + Vector((0.06, 0, 1.25))], 0.018, n=4)
        top = h + Vector((0.06, 0, 1.22))
        pts = []
        for k in range(5):  # a flag caught mid-ripple
            y = k * 0.2
            x = 0.07 * math.sin(k * 1.6)
            pts += [top + Vector((x, y, 0)), top + Vector((x, y, -0.5))]
        for k in range(4):
            K.add([P["yellow"], tone(P["yellow"], 0.9)][k % 2], pts[2 * k:2 * k + 4], [[0, 1, 3, 2]])
    save("fan_%d" % i)


def gantry(name, colour, trim, word):
    """An inflatable arch over the road: red where an effort starts, blue
    where it ends. The road runs along X through it."""
    half, leg, rise = 4.7, 1.9, 3.3
    path = [(0, -half, 0), (0, -half, leg)]
    steps = 14
    for k in range(1, steps):
        a = math.pi * k / steps
        path.append((0, -half * math.cos(a), leg + rise * math.sin(a)))
    path += [(0, half, leg), (0, half, 0)]
    body, band = lit(colour, top=1.08, side=0.97, under=0.78), lit(trim, top=1.0, side=0.95, under=0.8)
    cols = [band if k in (1, 5, 6, 9, 10, 14) else body for k in range(len(path) - 1)]
    K.tube(cols, path, 0.55, n=8, up=(1, 0, 0), phase=math.pi / 8, caps=(False, False))
    for y in (-half, half):
        K.lathe(band, [(0.85, 0.0), (0.8, 0.22), (0.6, 0.3)], n=10, loc=(0, y, 0), caps=(False, True))   # feet
        K.box(lit(P["grey"]), (0.5, 0.45, 0.4), (-0.75, y, 0.2), skip="z")                              # the blower
        for x in (-1, 1):  # guy ropes
            K.tube(P["black"], [(0, y * 0.98, 3.3), (x * 2.6, y * 1.25, 0)], 0.012, n=3, caps=(False, False))
    # A banner hung under the top, its ends tucked up against the arch.
    mid = leg + rise - 1.08
    K.box(band, (0.06, 4.6, 0.95), (0, 0, mid))
    for side in (-1, 1):
        K.text(colour, word, 0.62, (side * 0.032, 0, mid), rot=(math.pi / 2, 0, side * math.pi / 2), depth=0.002)
    save(name)


def camper():
    """A camper van parked by the road for the race, awning out on its -Y side."""
    white = lit(P["white"], top=1.0, side=0.96, under=0.78)
    glass = lit(P["window"], top=1.3, side=1.0, under=0.8)
    # The body in side view: cab at the front (+X), a bed over it.
    side = [(-2.7, 0.5), (2.55, 0.5), (3.42, 0.55), (3.5, 1.05), (3.02, 1.28), (2.62, 1.9), (3.0, 1.98), (3.0, 2.7), (2.7, 2.85),
            (-2.6, 2.85), (-2.7, 2.7)]
    K.prism(white, side, 2.16)
    K.prism(lit("#e7c46a"), [(-2.71, 1.0), (3.47, 1.0), (3.49, 1.12), (-2.71, 1.12)], 2.18)       # the stripe
    K.prism(lit("#d8433b"), [(-2.71, 1.14), (3.3, 1.14), (3.26, 1.19), (-2.71, 1.19)], 2.18)
    K.prism(glass, [(3.03, 1.31), (2.66, 1.88), (2.645, 1.87), (3.015, 1.3)], 1.9)                  # windscreen
    K.box(lit(P["black"], top=1.5), (0.12, 2.2, 0.16), (3.47, 0, 0.6))                              # bumpers
    K.box(lit(P["black"], top=1.5), (0.1, 2.2, 0.16), (-2.72, 0, 0.6))
    for s in (-1, 1):
        K.box(glass, (0.5, 0.02, 0.42), (2.55, s * 1.085, 1.55), taper=(0.6, 1), skip="yY"[s < 0])    # cab windows
        K.box("#fff3c4", (0.03, 0.26, 0.14), (3.5, s * 0.75, 0.9))                                   # headlights
        K.box(P["red"], (0.03, 0.18, 0.3), (-2.71, s * 0.85, 1.3))                                   # tail lights
        K.box(lit(P["black"], top=1.5), (0.06, 0.12, 0.2), (3.0, s * 1.2, 1.6))                      # mirrors
        for x in (-1.75, 2.45):
            K.lathe(lit(P["tyre"], top=1.5), [(0.4, -0.13), (0.4, 0.13)], n=12, loc=(x, s * 0.99, 0.4), rot=(math.pi / 2, 0, 0))
            K.lathe(lit(P["steel"]), [(0.21, 0.0), (0.17, 0.035), (0.0, 0.045)], n=8, loc=(x, s * 1.12, 0.4),
                    rot=(-s * math.pi / 2, 0, 0), caps=(False, False))
            K.hoop(tone(P["black"], 1.2), 0.47, [(0.0, -0.01), (0.0, 0.01), (-0.07, 0.01), (-0.07, -0.01)], n=6,
                   loc=(x, s * 1.092, 0.4), rot=(math.pi / 2, 0, 0), a0=0, a1=math.pi)                # wheel arch
    for x, w in ((-1.9, 0.9), (-0.55, 1.1), (1.35, 0.7)):                                            # living-room windows
        K.box(lit(P["grey"]), (w + 0.1, 0.02, 0.62), (x, -1.085, 2.0), skip="Y")
        K.box(glass, (w, 0.02, 0.52), (x, -1.095, 2.0), skip="Y")
    for x, w in ((-1.5, 1.2), (0.6, 1.2)):
        K.box(lit(P["grey"]), (w + 0.1, 0.02, 0.62), (x, 1.085, 2.0), skip="y")
        K.box(glass, (w, 0.02, 0.52), (x, 1.095, 2.0), skip="y")
    K.box(lit(P["grey"]), (0.72, 0.02, 1.75), (0.45, -1.085, 1.45), skip="Y")                        # the door, ajar
    K.box(white, (0.66, 0.03, 1.68), (0.45, -1.1, 1.45), skip="Y")
    K.box(glass, (0.4, 0.02, 0.5), (0.45, -1.12, 1.95), skip="Y")
    K.box(lit(P["grey"]), (0.5, 0.3, 0.06), (0.45, -1.25, 0.42))                                     # step
    K.box(lit(P["grey"]), (0.7, 0.7, 0.14), (-1.2, 0, 2.92))                                         # roof vent
    K.box(white, (1.6, 0.9, 0.2), (0.9, 0, 2.95), taper=(0.9, 0.8))                                  # roof box
    # The awning, striped, on two poles; a table and two chairs under it.
    for k in range(8):
        K.box([lit("#d8433b"), lit("#f6f4ef")][k % 2], (0.45, 1.9, 0.04), (-2.0 + 0.225 + k * 0.45, -2.0, 2.52),
              rot=(math.radians(-10), 0, 0), skip="xX" if 0 < k < 7 else "")
        K.add([P["red"], P["white"]][k % 2], [(-2.0 + k * 0.45, -2.94, 2.35), (-1.55 + k * 0.45, -2.94, 2.35),
                                               (-1.775 + k * 0.45, -2.95, 2.2)], [[0, 1, 2]])           # scalloped edge
    for x in (-1.95, 1.55):
        K.tube(lit(P["grey"]), [(x, -2.9, 0), (x, -2.9, 2.36)], 0.03, n=4)
    K.box(white, (0.9, 0.75, 0.05), (-0.6, -2.3, 0.72))
    for x in (-0.95, -0.25):
        for y in (-2.6, -2.0):
            K.tube(lit(P["grey"]), [(x, y, 0), (x, y, 0.7)], 0.02, n=3, caps=(False, False))
    for x, face in ((-1.55, 1), (0.35, -1)):
        col = lit(["#2f7fd0", "#2e9e5b"][face > 0])
        K.box(col, (0.45, 0.48, 0.04), (x, -2.3, 0.42))
        K.box(col, (0.04, 0.48, 0.5), (x - face * 0.24, -2.3, 0.68), rot=(0, -face * 0.2, 0))
        for dx in (-0.2, 0.2):
            for dy in (-0.2, 0.2):
                K.tube(lit(P["grey"]), [(x + dx, -2.3 + dy, 0), (x + dx, -2.3 + dy, 0.42)], 0.015, n=3, caps=(False, False))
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
#   rider_foot               at an ankle, kept level; the pedal axle is 0.065 m ahead and 0.075 m below

REAR = (-0.5, 0, 0.34)
FRONT = (0.5, 0, 0.34)
BB = (-0.08, 0, 0.27)
SEAT_CLUSTER = (-0.22, 0, 0.84)
# The head tube leans back at 73 degrees and sits far enough behind the
# front axle that the tyre (0.34 m) clears the fork crown and the down tube.
HEAD_TOP = (0.31, 0, 0.835)
HEAD_BOT = (0.352, 0, 0.695)
BAR = (0.43, 0, 0.897)             # where the stem holds the handlebar
HOODS_X, HOODS_Z = 0.49, 0.912     # the brake hoods, where the hands rest


def _lerp(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def bike_frame():
    c = lit(P["frame"], top=1.08, side=0.98, under=0.8)
    black = lit(P["black"], top=1.5, side=1.0, under=0.8)
    steel = lit(P["steel"])
    K.tube(c, [BB, SEAT_CLUSTER], [0.021, 0.018], n=8)                           # seat tube
    K.tube(c, [SEAT_CLUSTER, HEAD_TOP], [(0.016, 0.018), (0.018, 0.02)], n=8)    # top tube
    K.tube(c, [BB, _lerp(HEAD_BOT, HEAD_TOP, 0.2)], [(0.027, 0.025), (0.025, 0.024)], n=8)  # down tube
    K.tube(c, [_lerp(HEAD_BOT, HEAD_TOP, -0.08), _lerp(HEAD_BOT, HEAD_TOP, 1.15)], 0.026, n=8)  # head tube
    K.tube(black, [_lerp(HEAD_BOT, HEAD_TOP, 1.15), _lerp(HEAD_BOT, HEAD_TOP, 1.38)], 0.02, n=8)  # headset
    for s in (-1, 1):
        K.tube(c, [(BB[0], s * 0.03, BB[2]), (-0.3, s * 0.05, 0.3), (REAR[0], s * 0.065, REAR[2])],
               [0.013, 0.011, 0.009], n=6)                                       # chainstay
        K.tube(c, [(SEAT_CLUSTER[0], s * 0.018, SEAT_CLUSTER[2] - 0.03), (REAR[0], s * 0.065, REAR[2])],
               [0.01, 0.008], n=6)                                               # seatstay
        K.box(steel, (0.035, 0.008, 0.045), (REAR[0], s * 0.066, REAR[2]))       # dropout
        K.tube(c, [(HEAD_BOT[0] + 0.008, s * 0.035, HEAD_BOT[2] - 0.028), (0.4, s * 0.05, 0.56),
                   (0.455, s * 0.052, 0.43), (FRONT[0], s * 0.052, FRONT[2])],
               [0.017, 0.014, 0.011, 0.008], n=6)                                # fork blade
    K.box(c, (0.04, 0.1, 0.03), (HEAD_BOT[0] + 0.008, 0, HEAD_BOT[2] - 0.028), rot=(0, 0.3, 0))   # fork crown
    K.box(c, (0.02, 0.05, 0.02), (-0.325, 0, 0.66))                              # seatstay bridge
    K.box(black, (0.022, 0.08, 0.035), (HEAD_BOT[0] + 0.03, 0, HEAD_BOT[2] - 0.012))   # brakes
    K.box(black, (0.03, 0.085, 0.04), (-0.335, 0, 0.645))
    # Seatpost and a saddle with a nose.
    K.tube(black, [SEAT_CLUSTER, (-0.262, 0, 0.955)], 0.0135, n=6)
    K.tube(black, [(-0.415, 0, 0.982), (-0.375, 0, 0.984), (-0.29, 0, 0.976), (-0.19, 0, 0.972), (-0.135, 0, 0.966)],
           [(0.01, 0.045), (0.018, 0.072), (0.016, 0.05), (0.013, 0.024), (0.007, 0.012)], n=8, up=(0, 0, 1))
    for s in (-1, 1):
        K.tube(steel, [(-0.34, s * 0.025, 0.968), (-0.262, s * 0.02, 0.952), (-0.2, s * 0.015, 0.962)], 0.004, n=3)
    # Stem and drop bars, with hoods and brake levers.
    K.tube(black, [_lerp(HEAD_BOT, HEAD_TOP, 1.27), BAR], 0.016, n=6)
    with K.group(loc=(BAR[0] - 0.5, 0, BAR[2] - 0.885)):  # drawn for a bar at (0.5, 0.885)
        for s in (-1, 1):
            y = s * 0.205
            K.tube(black, [(0.5, 0, 0.885), (0.5, s * 0.16, 0.885), (0.512, s * 0.195, 0.885), (0.55, y, 0.884),
                           (0.592, y, 0.87), (0.617, y, 0.832), (0.61, y, 0.785), (0.578, y, 0.752), (0.5, y, 0.742)],
                   0.012, n=6)
            K.tube(black, [(0.535, y, 0.888), (0.575, y, 0.895), (0.61, y, 0.925), (0.622, y, 0.94)],
                   [(0.016, 0.014), (0.02, 0.016), (0.019, 0.015), (0.01, 0.01)], n=6, up=(0, 0, 1))      # hood
            K.tube(steel, [(0.622, y, 0.915), (0.642, y, 0.85), (0.632, y, 0.79)], [0.007, 0.006, 0.004], n=4)  # lever
    # Bottom bracket, two bottle cages, one bottle.
    K.tube(steel, [(BB[0], -0.04, BB[2]), (BB[0], 0.04, BB[2])], 0.031, n=10)
    d = Vector(HEAD_BOT) - Vector(BB)
    d.normalize()
    out = Vector((-d.z, 0, d.x))  # off the down tube, towards the rider
    base = Vector(BB) + d * 0.2 + out * 0.062
    K.tube(lit("#f4f4f2"), [base, base + d * 0.02, base + d * 0.13, base + d * 0.15, base + d * 0.165, base + d * 0.19],
           [0.028, 0.034, 0.034, 0.026, 0.017, 0.014], n=8)
    K.tube(black, [base + d * 0.19, base + d * 0.21], 0.012, n=6)
    K.tube(black, [base - d * 0.01 - out * 0.03, base + d * 0.1 - out * 0.03], 0.008, n=4)
    up = Vector(SEAT_CLUSTER) - Vector(BB)
    up.normalize()
    fwd = Vector((up.z, 0, -up.x))
    cage = Vector(BB) + up * 0.17 + fwd * 0.03
    K.tube(black, [cage, cage + up * 0.14], 0.008, n=4)
    K.tube(black, [cage + fwd * 0.03, cage + fwd * 0.07 + up * 0.01, cage + fwd * 0.03 + up * 0.03], 0.005, n=3)
    # Drivetrain on the right (-Y): cassette, derailleur, chain. The
    # chainrings turn with the cranks and are in bike_crank.
    K.lathe(steel, [(0.058, 0.0), (0.05, 0.012), (0.04, 0.022), (0.03, 0.032)], n=12, loc=(REAR[0], -0.022, REAR[2]),
            rot=(math.pi / 2, 0, 0))
    K.box(black, (0.03, 0.02, 0.05), (REAR[0] + 0.005, -0.07, REAR[2] - 0.045))
    K.box(black, (0.016, 0.008, 0.1), (REAR[0] + 0.02, -0.062, REAR[2] - 0.11), rot=(0, -0.35, 0))
    for x, z in ((REAR[0] + 0.005, REAR[2] - 0.075), (REAR[0] + 0.037, REAR[2] - 0.15)):
        K.lathe(steel, [(0.018, -0.004), (0.018, 0.004)], n=8, loc=(x, -0.062, z), rot=(math.pi / 2, 0, 0))
    chain = tone(P["steel"], 0.55)
    K.tube(chain, [(BB[0], -0.07, BB[2] + 0.1), (REAR[0], -0.05, REAR[2] + 0.045)], 0.005, n=4)
    K.tube(chain, [(BB[0], -0.07, BB[2] - 0.1), (REAR[0] + 0.045, -0.062, REAR[2] - 0.165),
                   (REAR[0] + 0.02, -0.062, REAR[2] - 0.085), (REAR[0], -0.05, REAR[2] - 0.045)], 0.005, n=4)
    K.box(black, (0.05, 0.025, 0.03), (BB[0] - 0.02, -0.065, BB[2] + 0.125))     # front derailleur
    save("bike_frame")


def bike_wheel():
    """One wheel, axle along Y, used for both ends of the bike."""
    turn = (math.pi / 2, 0, 0)
    n = 24
    tyre = [(0.0125 * math.cos(a), 0.0115 * math.sin(a)) for a in (k * math.pi / 3 for k in range(6))]
    K.hoop(lit(P["tyre"], top=1.5, side=1.0, under=0.8), 0.3255, tyre, n=n, rot=turn)

    def rim(centre, normal):
        # Three pale blocks on the rim, as makers' names are, so the spin shows.
        a = math.degrees(math.atan2(centre.z, centre.x)) % 360
        if any(abs((a - m + 180) % 360 - 180) < 16 for m in (90, 210, 330)) and abs(normal.y) > 0.5:
            return P["white"]
        return tone(P["rim"], 1.1 if abs(normal.y) > 0.5 else 0.9)
    K.hoop(rim, 0.313, [(0.0, -0.0105), (0.0, 0.0105), (-0.042, 0.0)], n=n, rot=turn)
    K.tube(lit(P["grey"]), [(0, -0.05, 0), (0, 0.05, 0)], 0.013, n=8)
    for y in (-0.032, 0.032):
        K.lathe(lit(P["grey"]), [(0.024, -0.003), (0.024, 0.003)], n=10, loc=(0, y, 0), rot=turn)
    spokes = 20
    for k in range(spokes):
        a = 2 * math.pi * k / spokes
        side = 1 if k % 2 else -1
        b = a + side * 0.9  # laced, not radial: each leaves the hub a little round from where it lands
        K.tube(P["steel"], [(0.022 * math.cos(b), side * 0.032, 0.022 * math.sin(b)), (0.272 * math.cos(a), 0, 0.272 * math.sin(a))],
               0.0022, n=3, caps=(False, False))
    K.tube(P["steel"], [(0, 0, 0.275), (0, 0, 0.235)], 0.004, n=4)                # valve
    save("bike_wheel")


def bike_crank():
    """Cranks and chainrings, at the bottom bracket; the right arm points down."""
    turn = (math.pi / 2, 0, 0)
    steel, black = lit(P["steel"]), lit(P["black"], top=1.5, side=1.1, under=0.8)
    ring = [(0.0, -0.002), (0.0, 0.002), (-0.016, 0.002), (-0.016, -0.002)]
    K.hoop(steel, 0.105, ring, n=20, loc=(0, -0.072, 0), rot=turn)
    K.hoop(tone(P["steel"], 0.8), 0.082, ring, n=16, loc=(0, -0.062, 0), rot=turn)
    for k in range(5):  # the spider
        a = 2 * math.pi * (k + 0.5) / 5
        K.tube(black, [(0, -0.068, 0), (0.092 * math.cos(a), -0.068, 0.092 * math.sin(a))], [(0.015, 0.005), (0.009, 0.004)],
               n=4, up=(0, 1, 0), phase=math.pi / 4)
    K.tube(black, [(0, -0.095, 0), (0, 0.095, 0)], 0.015, n=8)
    for s in (-1, 1):  # right arm (-Y) down, left arm up
        y = s * 0.09
        K.tube(black, [(0, y, s * -0.022), (0, y, s * 0.085), (0, y, s * 0.19)], [(0.021, 0.008), (0.016, 0.008), (0.014, 0.007)],
               n=6, up=(1, 0, 0))
        K.tube(steel, [(0, y, s * 0.17), (0, y + s * 0.02, s * 0.17)], 0.007, n=6)
    save("bike_crank")


def bike_pedal():
    black = lit(P["black"], top=1.6, side=1.1, under=0.8)
    K.box(black, (0.085, 0.07, 0.016), (0.005, 0, 0), taper=(0.8, 0.85))
    K.box(lit(P["grey"]), (0.03, 0.074, 0.012), (-0.01, 0, 0))
    save("bike_pedal")


# The kit colours the game swaps for a profile's own are P["jersey"] and
# P["jersey_trim"], each also at KIT_SHADE of its brightness (the creases
# and undersides); src/rider.cpp swaps both.
KIT_SHADE = 0.86


def _kit(colour):
    return lambda centre, normal: tone(colour, KIT_SHADE) if normal.z < -0.25 else colour


def rider_body():
    jersey, trim, skin = _kit(P["jersey"]), _kit(P["jersey_trim"]), lit(P["skin"], top=1.05, side=1.0, under=0.86)
    shorts = lit(P["shorts"], top=1.6, side=1.15, under=0.9)
    black = lit(P["black"], top=1.5, side=1.1, under=0.9)
    side = (0, 1, 0)  # ovals are given as (half width, half depth)
    # Shorts over the saddle, then the back rising in a curve to the shoulders.
    K.tube(shorts, [(-0.335, 0, 0.985), (-0.3, 0, 1.0), (-0.24, 0, 1.035), (-0.17, 0, 1.085)],
           [(0.07, 0.05), (0.135, 0.085), (0.155, 0.105), (0.15, 0.105)], n=8, up=side, caps=(True, False))
    spine = [(-0.17, 0, 1.085), (-0.14, 0, 1.11), (-0.05, 0, 1.2), (0.02, 0, 1.262), (0.05, 0, 1.288), (0.13, 0, 1.345),
             (0.2, 0, 1.385), (0.245, 0, 1.41)]
    K.tube([trim, jersey, jersey, trim, jersey, jersey, jersey], spine,
           [(0.15, 0.105), (0.152, 0.108), (0.16, 0.112), (0.168, 0.112), (0.172, 0.11), (0.182, 0.1), (0.17, 0.08),
            (0.075, 0.055)], n=8, up=side, caps=(False, True))
    for k in (-1, 0, 1):  # three back pockets, as a line each
        K.box(tone(P["jersey"], KIT_SHADE), (0.004, 0.075, 0.07), (-0.115 + 0.012, k * 0.085, 1.215), rot=(0, -0.72, 0))
    K.tube(skin, [(0.225, 0, 1.4), (0.3, 0, 1.47)], [0.05, 0.043], n=6)            # neck
    K.blob(skin, 0.098, (0.338, 0, 1.528), subdiv=2, scale=(1.08, 0.9, 1.1), rot=(0, 0.35, 0))   # head
    K.blob(skin, 0.05, (0.375, 0, 1.47), subdiv=1, scale=(1.0, 1.05, 0.8))          # jaw
    K.add(skin, [(0.425, -0.014, 1.515), (0.425, 0.014, 1.515), (0.452, 0, 1.495), (0.428, 0, 1.478)],
          [[0, 2, 1], [0, 3, 2], [1, 2, 3]])                                       # nose
    for s in (-1, 1):
        K.blob(skin, 0.022, (0.335, s * 0.088, 1.51), subdiv=0, scale=(1, 0.5, 1.4))  # ears
    # Helmet: a shell over the head, vents down each side, the kit's
    # colour across the back. Glasses under its brim.
    helmet = lit(P["helmet"], top=1.0, side=0.94, under=0.8)

    def shell(centre, normal):
        if centre.x < 0.262:
            return P["jersey"]
        if 0.27 < centre.x < 0.41 and 0.035 < abs(centre.y) < 0.085 and normal.z > 0.2:
            return P["black"]
        return helmet(centre, normal)
    K.tube(shell, [(0.2, 0, 1.56), (0.23, 0, 1.585), (0.275, 0, 1.605), (0.33, 0, 1.615), (0.385, 0, 1.607), (0.43, 0, 1.585),
                   (0.455, 0, 1.56)],
           [(0.02, 0.03), (0.062, 0.075), (0.078, 0.102), (0.083, 0.108), (0.078, 0.103), (0.058, 0.085), (0.02, 0.04)],
           n=10, up=(0, 0, 1), phase=math.pi / 10)
    for s in (-1, 1):  # straps
        K.tube(black, [(0.33, s * 0.092, 1.57), (0.365, s * 0.07, 1.455)], 0.006, n=3, caps=(False, False))
    K.tube(black, [(0.385, -0.094, 1.538), (0.428, -0.05, 1.536), (0.44, 0, 1.535), (0.428, 0.05, 1.536), (0.385, 0.094, 1.538)],
           [(0.008, 0.004), (0.02, 0.005), (0.016, 0.005), (0.02, 0.005), (0.008, 0.004)], n=4, up=(0, 0, 1),
           phase=math.pi / 4)
    # Arms: sleeve, cuff, bare forearm, glove on the hood.
    for s in (-1, 1):
        shoulder = (0.19, s * 0.165, 1.365)
        hand = (HOODS_X + 0.01, s * 0.2, HOODS_Z + 0.022)
        wrist = (hand[0] - 0.035, s * 0.2, hand[2] + 0.028)
        elbow = (0.335, s * 0.218, 1.15)
        K.blob(jersey, 0.062, (shoulder[0], s * 0.158, shoulder[2] - 0.004), subdiv=1, scale=(1.0, 0.9, 0.9),
               rot=(0.4, 0.3, 0.2))
        K.tube([jersey, trim, skin, skin, skin], [shoulder, _lerp(shoulder, elbow, 0.5), _lerp(shoulder, elbow, 0.6),
                                                  elbow, _lerp(elbow, wrist, 0.35), wrist],
               [0.058, 0.05, 0.047, 0.037, 0.04, 0.03], n=6, caps=(False, False))
        K.tube(black, [wrist, _lerp(wrist, hand, 0.5), hand, (hand[0] + 0.035, hand[1], hand[2] - 0.012)],
               [0.031, 0.036, (0.03, 0.036), (0.016, 0.03)], n=6, up=(0, 0, 1))
        K.blob(shorts, 0.085, (-0.25, s * 0.09, 1.0), subdiv=1, scale=(1.1, 0.8, 1.0))   # hip
    save("rider_body")


def rider_thigh():
    """From the hip (the origin) down -Z to the knee, 0.44 m."""
    shorts = lit(P["shorts"], top=1.6, side=1.15, under=0.9)
    skin = lit(P["skin"], top=1.05, side=1.0, under=0.86)
    K.tube([shorts, shorts, tone(P["shorts"], 1.9), skin, skin],
           [(0, 0, 0.03), (0.012, 0, -0.1), (0.012, 0, -0.27), (0.01, 0, -0.29), (0.004, 0, -0.39), (0, 0, -0.45)],
           [(0.08, 0.075), (0.086, 0.078), (0.07, 0.066), (0.067, 0.063), (0.054, 0.052), (0.047, 0.047)], n=8, up=(1, 0, 0))
    K.blob(skin, 0.053, (0.006, 0, -0.44), subdiv=1, scale=(1.05, 0.95, 1.0))        # knee
    save("rider_thigh")


def rider_shin():
    """From the knee (the origin) down -Z to the ankle, 0.45 m."""
    skin = lit(P["skin"], top=1.05, side=1.0, under=0.86)
    white = lit(P["white"], top=1.0, side=0.95, under=0.8)
    K.tube([skin, skin, skin, white, white],
           [(0, 0, 0.0), (-0.012, 0, -0.1), (-0.008, 0, -0.22), (0, 0, -0.33), (0, 0, -0.345), (0, 0, -0.455)],
           [(0.047, 0.045), (0.054, 0.048), (0.043, 0.04), (0.031, 0.03), (0.033, 0.032), (0.033, 0.032)], n=8, up=(1, 0, 0))

    save("rider_shin")

def rider_foot():
    """A shoe, from the ankle (the origin). The game keeps it level on the
    pedal, whose axle is 0.065 m ahead of the ankle and 0.075 m below, so
    the sole (with its cleat) comes down to the pedal's top and no lower."""
    white = lit(P["white"], top=1.0, side=0.95, under=0.8)
    K.blob(white, 0.037, (0, 0, -0.005), subdiv=1)                                   # the ankle, in its sock

    def shoe(centre, normal):
        if normal.z < -0.6:
            return P["black"]                                   # the sole
        if 0.02 < centre.x < 0.05 or 0.085 < centre.x < 0.105:
            return P["black"] if normal.z > 0.2 else white(centre, normal)   # straps
        return white(centre, normal)
    K.tube(shoe, [(-0.078, 0, -0.012), (-0.06, 0, -0.008), (-0.02, 0, -0.005), (0.02, 0, -0.008), (0.05, 0, -0.014),
                  (0.085, 0, -0.022), (0.105, 0, -0.027), (0.14, 0, -0.035), (0.172, 0, -0.043)],
           [(0.018, 0.022), (0.04, 0.038), (0.05, 0.042), (0.047, 0.044), (0.041, 0.046), (0.034, 0.047), (0.03, 0.046),
            (0.022, 0.04), (0.01, 0.022)], n=8, up=(0, 0, 1), phase=math.pi / 8)
    K.box(P["red"], (0.05, 0.05, 0.012), (0.07, 0, -0.061))                         # cleat
    save("rider_foot")


def main():
    reset_scene()
    for i in range(3):
        for far in (False, True):
            pine(i, far)
            round_tree(i, far)
            rock(i, far)
    for i in range(2):
        for far in (False, True):
            bush(i, far)
            flowers(i, far)
        cloud(i)
    for n in range(1, 10):
        km_marker(n)
    for i in range(6):
        spectator(i)
    camper()
    gantry("gantry_red", P["red"], P["white"], "GO!")
    gantry("gantry_blue", "#2f7fd0", P["white"], "EASY")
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
    rider_foot()


main()
