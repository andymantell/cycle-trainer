"""The landmarks of the named routes (courses/*.json): the banner a route
starts under and its finish line, churches, a mountain refuge, a ruined
castle, a rock arch to ride through, and the like. One or two to a stage,
each on ground of its own.

    python3 blender/routes.py -- assets/models               # with the bpy wheel
    python3 blender/routes.py -- assets/models church abbey  # only the models whose names start so

Same conventions as biomes.py: metres, Blender axes, Z up; the front of a
building is -Y. Things that stand astride the road (the start and finish,
the town gate, the rock arch) have the road running along X through them,
6 m wide; over a trail the game draws them at 0.42 of their size.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(sys.argv[0] if sys.argv[0].endswith(".py") else __file__)))
import bpy  # noqa: E402,F401
from mathutils import Vector  # noqa: E402
import kit as K  # noqa: E402
from biomes import BLACK, RED, WHITE, WINDOW, YELLOW, chimney, dark, door, save  # noqa: E402,F401
from common import reset_scene  # noqa: E402
from kit import dappled, lit, mix, tone  # noqa: E402,F401

SLATE = "#4f5966"
TERRACOTTA = "#c0683e"
GREY_STONE = "#a39c90"
WARM_STONE = "#d6bc8c"
LIMESTONE = "#d9cdb0"
TIMBER = "#7a5a3c"
TAR = "#3d2f28"            # tarred timber
MOSS = "#6f8a4a"


def stone(base, seed, top=1.06, under=0.78):
    """Coursed stone: each face one of a few shades of the same colour."""
    return dappled([base, tone(base, 0.93), tone(base, 1.05), tone(base, 0.88)], seed, top=top, under=under)


def arched(colour, x, y, z0, w, h, face=-1, along="x", depth=0.1, steps=5):
    """A round-headed opening painted on a wall: a door, a window, a belfry's louvre."""
    turn = {("x", -1): 0, ("x", 1): math.pi, ("y", -1): -math.pi / 2, ("y", 1): math.pi / 2}[(along, face)]
    r = w / 2
    outline = [(-r, 0), (r, 0), (r, h - r)]
    outline += [(r * math.cos(math.pi * k / steps), h - r + r * math.sin(math.pi * k / steps)) for k in range(1, steps)]
    outline.append((-r, h - r))
    with K.group(loc=(x, y, z0), rot=(0, 0, turn)):
        K.prism(colour, outline, depth, loc=(0, -depth / 2, 0), caps=(True, False))


def crenels(colour, x0, x1, y, z, depth=0.7, size=0.9, height=0.8):
    """Battlements along X from x0 to x1 at y, standing on z."""
    n = max(2, int((x1 - x0) / (2 * size)))
    step = (x1 - x0) / (2 * n - 1)
    for k in range(n):
        K.box(colour, (step, depth, height), (x0 + step / 2 + 2 * k * step, y, z + height / 2), skip="z")


def flag(colour, x, y, z0, z1, pole="#cfd3d6", length=1.5, drop=0.9, toward=1):
    """A flag on a pole, flying towards +X (or -X)."""
    K.tube(lit(pole), [(x, y, z0), (x, y, z1)], 0.045, n=4)
    t = toward
    K.add(colour, [(x, y, z1 - 0.05), (x, y, z1 - 0.05 - drop), (x + t * length * 0.5, y + 0.12, z1 - 0.2 - drop),
                   (x + t * length, y, z1 - 0.1 - drop), (x + t * length, y, z1 - 0.12), (x + t * length * 0.5, y + 0.12, z1 - 0.18)],
          [[0, 1, 2, 5], [5, 2, 3, 4], [5, 2, 1, 0], [4, 3, 2, 5]])


# ---------------------------------------------------------------- start and finish


def banner(name, word, colour, trim, chequered=False):
    """A banner over the road between two posts, the word on both faces."""
    half, top = 4.4, 5.6
    post = lit("#e9ebee", top=1.0, side=0.96, under=0.82)
    body, band = lit(colour, top=1.05, side=0.98, under=0.8), lit(trim, top=1.0, side=0.96, under=0.82)
    for y in (-half, half):
        K.box(lit("#8c8f94"), (1.0, 1.0, 0.3), (0, y, 0.15), skip="z")
        K.box(post, (0.3, 0.3, top), (0, y, top / 2 + 0.2), skip="z")
        for z in (0.9, 2.0, 3.1):
            K.box(body, (0.33, 0.33, 0.5), (0, y, z), skip="zZ")
    K.box(body, (0.26, 2 * half + 0.3, 1.5), (0, 0, top - 0.7))
    for z in (top - 1.5, top + 0.08):
        K.box(band, (0.3, 2 * half + 0.5, 0.14), (0, 0, z))
    for side in (-1, 1):
        K.text(WHITE, word, 0.82, (side * 0.132, 0, top - 0.72), rot=(math.pi / 2, 0, side * math.pi / 2), depth=0.003)
    if chequered:
        # A band of black and white squares under the word, on both faces, and a clock on top.
        n, sq = 22, 2 * half / 22
        for side in (-1, 1):
            for row in range(2):
                for k in range(n):
                    if (k + row) % 2:
                        continue
                    y0, z0 = -half + k * sq, top - 1.95 + row * sq
                    x = side * 0.14
                    quad = [(x, y0, z0), (x, y0 + sq, z0), (x, y0 + sq, z0 + sq), (x, y0, z0 + sq)]
                    K.add("#1c1e22", quad, [[0, 1, 2, 3] if side > 0 else [3, 2, 1, 0]])
        K.box(WHITE, (0.2, 2 * half, 2 * sq), (0, 0, top - 1.95 + sq))
        K.box(dark("#23262c"), (0.5, 2.2, 0.9), (0, 0, top + 0.6))
        for side in (-1, 1):
            K.text(YELLOW, "00:00", 0.5, (side * 0.26, 0, top + 0.6), rot=(math.pi / 2, 0, side * math.pi / 2), depth=0.003)
    flags = [YELLOW, colour, WHITE, trim, "#3f8f5a"]
    for k, y in enumerate((-half, -half / 2, half / 2, half)):
        flag(flags[k % 5], 0, y, top, top + 1.5, length=0.8, drop=0.5)
    for s in (-1, 1):  # bunting down to the ground each side
        a, b = Vector((0, s * (half + 0.1), top)), Vector((0, s * (half + 3.4), 0.4))
        K.tube(BLACK, [a, b], 0.012, n=3, caps=(False, False))
        K.tube(lit("#8c8f94"), [(0, s * (half + 3.4), 0), (0, s * (half + 3.4), 0.45)], 0.04, n=4)
        for k in range(9):
            p, q = a.lerp(b, (k + 0.2) / 9.4), a.lerp(b, (k + 0.75) / 9.4)
            K.add(flags[k % 5], [p, q, (p + q) / 2 + Vector((0, 0, -0.34))], [[0, 1, 2], [2, 1, 0]])
    save(name)


# ---------------------------------------------------------------- churches


def church(i):
    """A village church: a nave with a steep roof, round-headed windows, and
    a square tower with a spire at its west end. 0: grey stone and slate,
    for the mountains. 1: pale limestone under terracotta with a low
    pyramid on the tower, for the south."""
    wall = stone([GREY_STONE, LIMESTONE][i], 21000 + i)
    roof = dappled([[SLATE, tone(SLATE, 0.9), tone(SLATE, 1.1)], [TERRACOTTA, tone(TERRACOTTA, 0.9), "#cf7a4c"]][i], 21010 + i,
                   top=1.15, under=0.6)
    lx, ly, wh = 12.0, 6.6, 5.0
    K.box(lit("#8c8880"), (lx + 0.6, ly + 0.6, 0.3), (0, 0, 0.15), skip="z")
    K.gable_house(wall, roof, (lx, ly), wh, [52, 34][i], eave=0.35, verge=0.3, roof_thick=0.22, base=0.3)
    for k in range(4):  # windows along both sides
        x = -lx / 2 + 1.8 + k * 2.6
        for s in (-1, 1):
            arched(WINDOW, x, s * (ly / 2 + 0.02), 1.9, 0.8, 2.3, face=s)
    # The apse at the east end.
    K.lathe(wall, [(2.6, 0.3), (2.6, 4.0)], n=8, loc=(lx / 2, 0, 0), caps=(False, False), phase=math.pi / 8)
    K.lathe(roof, [(2.85, 3.95), (0.0, 5.6)], n=8, loc=(lx / 2, 0, 0), caps=(True, False), phase=math.pi / 8)
    # The tower.
    tw, th = 3.8, [12.5, 10.5][i]
    tx = -lx / 2 - tw / 2 + 0.4
    K.box(wall, (tw, tw, th), (tx, 0, th / 2 + 0.3), skip="z")
    K.box(lit("#8c8880"), (tw + 0.5, tw + 0.5, 0.3), (tx, 0, 0.15), skip="z")
    for z in (th * 0.45, th + 0.1):
        K.box(tone([GREY_STONE, LIMESTONE][i], 0.85), (tw + 0.16, tw + 0.16, 0.2), (tx, 0, z))
    for a in range(4):  # the belfry's openings, and a clock under the one that faces the road
        with K.group(loc=(tx, 0, 0), rot=(0, 0, a * math.pi / 2)):
            arched("#2a2f38", -0.55, -tw / 2 - 0.02, th - 2.6, 0.7, 1.9)
            arched("#2a2f38", 0.55, -tw / 2 - 0.02, th - 2.6, 0.7, 1.9)
    K.lathe(lit("#f3efe2"), [(0.62, 0), (0.62, 0.06)], n=10, loc=(tx, -tw / 2 - 0.02, th * 0.6), rot=(math.pi / 2, 0, 0))
    K.box(BLACK, (0.05, 0.03, 0.45), (tx, -tw / 2 - 0.1, th * 0.6 + 0.18))
    K.box(BLACK, (0.32, 0.03, 0.05), (tx + 0.14, -tw / 2 - 0.1, th * 0.6))
    arched(lit("#5a3f2c"), tx, -tw / 2 - 0.02, 0.3, 1.5, 2.9)
    top = th + 0.3
    if i == 0:  # a tall slate spire, eight-sided on a square foot
        K.lathe(roof, [(tw * 0.74, top), (tw * 0.5, top + 1.3), (0.12, top + 8.4), (0.0, top + 8.5)], n=8, caps=(True, False),
                loc=(tx, 0, 0), phase=math.pi / 8)
        peak = top + 8.5
    else:
        K.add(roof, [(tx - tw / 2 - 0.3, -tw / 2 - 0.3, top), (tx + tw / 2 + 0.3, -tw / 2 - 0.3, top), (tx + tw / 2 + 0.3, tw / 2 + 0.3, top),
                     (tx - tw / 2 - 0.3, tw / 2 + 0.3, top), (tx, 0, top + 2.2)], [[0, 1, 4], [1, 2, 4], [2, 3, 4], [3, 0, 4], [3, 2, 1, 0]])
        peak = top + 2.2
    iron = dark()
    K.tube(iron, [(tx, 0, peak - 0.1), (tx, 0, peak + 1.3)], 0.04, n=4)
    K.box(iron, (0.06, 0.7, 0.06), (tx, 0, peak + 0.9))
    K.blob(lit("#d9b24a", top=1.3), 0.14, (tx, 0, peak + 0.2), subdiv=0)
    save("church_%d" % i)


def chapel():
    """A little whitewashed chapel for a col or a headland: a porch, a bell
    in a bell-cote on the gable, a cross."""
    white = lit("#f1eee6", top=1.03, side=0.98, under=0.84)
    roof = dappled([SLATE, tone(SLATE, 0.9), tone(SLATE, 1.1)], 21100, top=1.15, under=0.6)
    K.box(lit("#8c8880"), (4.6, 6.4, 0.25), (0, 0, 0.125), skip="z")
    with K.group(rot=(0, 0, math.pi / 2)):  # the ridge runs back from the door
        ridge = K.gable_house(white, roof, (6.0, 4.2), 2.9, 46, eave=0.3, verge=0.3, roof_thick=0.18, base=0.25)
    arched(lit("#3f6fa8"), 0, -3.02, 0.25, 1.1, 2.2)
    for s in (-1, 1):
        arched(WINDOW, s * 2.12, 0.4, 1.3, 0.6, 1.3, face=s, along="y")
    # The bell-cote on the front gable.
    K.box(white, (1.5, 0.5, 1.6), (0, -2.85, ridge + 0.75), skip="z")
    arched("#2a2f38", 0, -3.11, ridge + 0.2, 0.6, 1.0)
    K.lathe(lit("#b8963c", top=1.3), [(0.2, ridge + 0.5), (0.14, ridge + 0.8), (0.0, ridge + 0.85)], n=6, loc=(0, -3.13, 0), caps=(True, False))
    K.add(roof, [(-0.95, -3.2, ridge + 1.55), (0.95, -3.2, ridge + 1.55), (0.95, -2.5, ridge + 1.55), (-0.95, -2.5, ridge + 1.55),
                 (0, -3.2, ridge + 2.1), (0, -2.5, ridge + 2.1)], [[0, 1, 4], [2, 3, 5], [1, 2, 5, 4], [3, 0, 4, 5], [3, 2, 1, 0]])
    iron = dark()
    K.box(iron, (0.07, 0.07, 0.9), (0, -2.85, ridge + 2.5))
    K.box(iron, (0.5, 0.07, 0.07), (0, -2.85, ridge + 2.65))
    save("chapel")


def abbey():
    """A Romanesque abbey of warm stone: a long nave with a lower aisle, a
    round apse, blind arcades, and a tall bell tower with open arches under
    a low tiled roof."""
    wall = stone(WARM_STONE, 21200)
    roof = dappled([TERRACOTTA, tone(TERRACOTTA, 0.9), "#cf7a4c"], 21201, top=1.15, under=0.6)
    lx, ly, wh = 17.0, 7.0, 7.0
    K.box(lit("#b9a888"), (lx + 1.0, ly + 5.5, 0.3), (0, 0.8, 0.15), skip="z")
    K.gable_house(wall, roof, (lx, ly), wh, 28, eave=0.3, verge=0.2, roof_thick=0.22, base=0.3)
    # The aisle along the back, under a lean-to roof.
    K.box(wall, (lx, 2.6, 3.6), (0, ly / 2 + 1.3, 2.1), skip="zy")
    K.add(roof, [(-lx / 2 - 0.2, ly / 2 - 0.05, 5.6), (lx / 2 + 0.2, ly / 2 - 0.05, 5.6), (lx / 2 + 0.2, ly / 2 + 2.9, 3.8),
                 (-lx / 2 - 0.2, ly / 2 + 2.9, 3.8)], [[0, 1, 2, 3], [3, 2, 1, 0]])
    for k in range(6):  # a blind arcade along the front, a window in every other bay
        x = -lx / 2 + 1.7 + k * 2.75
        arched(tone(WARM_STONE, 0.9), x, -ly / 2 - 0.01, 0.6, 1.9, 4.6, depth=0.06)
        if k % 2 == 0:
            arched(WINDOW, x, -ly / 2 - 0.03, 2.6, 0.6, 1.8)
    arched(lit("#5a3f2c"), -lx / 2 + 4.45, -ly / 2 - 0.04, 0.3, 1.6, 3.0)
    K.lathe(WINDOW, [(0.75, 0), (0.75, 0.06)], n=10, loc=(-lx / 2 - 0.02, 0, wh - 0.4), rot=(0, -math.pi / 2, 0))   # the west rose
    K.lathe(wall, [(3.0, 0.3), (3.0, 5.2)], n=10, loc=(lx / 2, 0, 0), caps=(False, False), phase=math.pi / 10)
    K.lathe(roof, [(3.25, 5.15), (0.0, 6.9)], n=10, loc=(lx / 2, 0, 0), caps=(True, False), phase=math.pi / 10)
    # The bell tower, at the back by the east end.
    tw, th = 4.2, 21.0
    tx, ty = lx / 2 - 3.2, ly / 2 + 2.6
    K.box(wall, (tw, tw, th), (tx, ty, th / 2 + 0.3), skip="z")
    for z in (7.0, 11.5, 16.0, th + 0.15):
        K.box(tone(WARM_STONE, 0.86), (tw + 0.18, tw + 0.18, 0.22), (tx, ty, z))
    for a in range(4):
        with K.group(loc=(tx, ty, 0), rot=(0, 0, a * math.pi / 2)):
            arched("#2a2f38", 0, -tw / 2 - 0.02, 12.4, 0.7, 2.4)                # one light, then two, then three
            for x in (-0.6, 0.6):
                arched("#2a2f38", x, -tw / 2 - 0.02, 16.8, 0.75, 2.8)
    top = th + 0.3
    K.add(roof, [(tx - tw / 2 - 0.4, ty - tw / 2 - 0.4, top), (tx + tw / 2 + 0.4, ty - tw / 2 - 0.4, top),
                 (tx + tw / 2 + 0.4, ty + tw / 2 + 0.4, top), (tx - tw / 2 - 0.4, ty + tw / 2 + 0.4, top), (tx, ty, top + 1.9)],
          [[0, 1, 4], [1, 2, 4], [2, 3, 4], [3, 0, 4], [3, 2, 1, 0]])
    K.tube(dark(), [(tx, ty, top + 1.8), (tx, ty, top + 3.0)], 0.04, n=4)
    K.box(dark(), (0.06, 0.6, 0.06), (tx, ty, top + 2.6))
    save("abbey")


def stave_church():
    """A stave church: tarred timber in tiers of steep shingled roofs, a
    turret and spire on top, dragons' heads on the gables."""
    tar = lit(TAR, top=1.35, side=1.0, under=0.8)
    shingle = dappled(["#4a3a30", "#54433a", "#3f322a", "#5c4a3e"], 21300, top=1.3, under=0.6)
    K.box(lit("#8a857c"), (11.0, 8.0, 0.4), (0, 0, 0.2), skip="z")
    # The gallery round the foot, the nave, and the raised middle.
    tiers = [(10.0, 7.0, 0.4, 2.0, 56), (7.4, 4.6, 3.4, 2.6, 60), (4.4, 2.6, 7.6, 2.0, 62)]
    tops = []
    for lx, ly, z, wh, pitch in tiers:
        tops.append(K.gable_house(tar, shingle, (lx, ly), wh, pitch, eave=0.45, verge=0.35, roof_thick=0.2, base=z))
    for x in (-4.0, -2.4, 2.4, 4.0):  # the gallery's posts and its openings
        K.box(lit("#2a211c"), (0.7, 0.05, 1.0), (x, -3.53, 1.5), skip="Y")
    arched(lit("#5a3324"), 0, -3.53, 0.4, 1.1, 1.9)
    K.box(lit("#b8963c", top=1.3), (0.08, 0.04, 0.5), (0.3, -3.6, 1.3))
    # The turret and its spire.
    z = tops[2] - 0.3
    K.box(tar, (1.5, 1.5, 1.7), (0, 0, z + 0.85), skip="z")
    K.lathe(shingle, [(1.35, z + 1.6), (0.75, z + 2.3), (0.1, z + 6.2), (0.0, z + 6.3)], n=4, caps=(True, False), phase=math.pi / 4)
    K.tube(dark(), [(0, 0, z + 6.2), (0, 0, z + 7.2)], 0.035, n=4)
    K.box(dark(), (0.5, 0.05, 0.05), (0, 0, z + 6.9))
    # Dragons' heads rearing off the ends of the upper ridges.
    for k, (lx, _ly, _z, _wh, _p) in enumerate(tiers[1:]):
        for s in (-1, 1):
            x0 = s * (lx / 2 + 0.3)
            K.tube(tar, [(x0, 0, tops[k + 1] + 0.1), (x0 + s * 0.6, 0, tops[k + 1] + 0.75), (x0 + s * 1.25, 0, tops[k + 1] + 0.95)],
                   [0.11, 0.09, 0.04], n=4)
    save("stavechurch")


# ---------------------------------------------------------------- the mountains


def refuge():
    """A mountain refuge: two storeys of stone under a steel roof, red and
    white shutters, benches against the wall, a flag on a pole."""
    wall = stone("#9c948a", 21400)
    roof = lit("#7d8791", top=1.25, side=0.95, under=0.6)
    lx, ly, wh = 10.0, 6.4, 5.2
    K.box(lit("#8c8880"), (lx + 3.0, ly + 3.4, 0.25), (0, -0.8, 0.125), skip="z")
    ridge = K.gable_house(wall, roof, (lx, ly), wh, 30, eave=0.6, verge=0.5, roof_thick=0.14, base=0.25)
    door(-0.4, -ly / 2, 0.25, 1.0, 2.0, "#b13a30", frame="#efe9dc")
    for z in (1.6, 4.0):
        for x in (-3.6, -2.0, 1.4, 3.0):
            if z < 2 and -1.2 < x < 0.6:
                continue
            K.window(x, -ly / 2, z, w=0.8, h=0.95, shutters="#b13a30", frame="#efe9dc")
    for s in (-1, 1):
        K.window(s * lx / 2, 0, 4.0, w=0.8, h=0.95, face=s, along="y", shutters="#b13a30", frame="#efe9dc")
    chimney(3.2, 0.6, wh, ridge + 0.7, "#8f877d", size=0.6, pot=None)
    wood = lit("#8a6a48", top=1.12, side=1.0, under=0.75)
    for x in (-3.1, 2.3):  # a bench and table each side of the door
        K.box(wood, (2.0, 0.8, 0.08), (x, -ly / 2 - 1.7, 0.98))
        for dx in (-0.8, 0.8):
            K.box(wood, (0.1, 0.7, 0.75), (x + dx, -ly / 2 - 1.7, 0.6), skip="z")
        for dy in (-0.65, 0.65):
            K.box(wood, (2.0, 0.3, 0.06), (x, -ly / 2 - 1.7 + dy, 0.68))
            for dx in (-0.8, 0.8):
                K.box(wood, (0.08, 0.26, 0.42), (x + dx, -ly / 2 - 1.7 + dy, 0.44), skip="z")
    K.box(lit("#2f4a6a", top=1.4), (2.4, 0.06, 1.3), (1.6, -1.75, ridge - 1.3), rot=(math.radians(-30), 0, 0))   # a solar panel
    flag("#d8433b", lx / 2 + 1.6, -ly / 2 - 1.2, 0.2, 7.2, length=1.7, drop=1.1)
    K.add(WHITE, [(lx / 2 + 1.6 + 0.6, -ly / 2 - 1.17, 6.6), (lx / 2 + 1.6 + 1.1, -ly / 2 - 1.17, 6.6), (lx / 2 + 1.6 + 1.1, -ly / 2 - 1.17, 6.75),
                  (lx / 2 + 1.6 + 0.6, -ly / 2 - 1.17, 6.75)], [[0, 1, 2, 3], [3, 2, 1, 0]])
    save("refuge")


def cross():
    """A summit cross on a cairn of stones, a book-box at its foot."""
    rock = lit("#8f8a84", top=1.15, side=0.95, under=0.7)
    for k in range(9):
        a, r = k * 0.7, 0.95 - 0.08 * k
        K.blob(rock, 0.42 - 0.02 * k, (r * math.cos(a) * 0.8, r * math.sin(a) * 0.8, 0.22 + 0.1 * k), subdiv=0, lumps=0.2,
               seed=21500 + k, scale=(1, 1, 0.7), floor=0.0 if k < 5 else None)
    K.blob(rock, 0.6, (0, 0, 0.7), subdiv=0, lumps=0.2, seed=21520, scale=(1, 1, 0.8))
    wood = lit("#6b5138", top=1.2, side=1.0, under=0.75)
    K.box(wood, (0.2, 0.2, 4.4), (0, 0, 2.9), skip="z")
    K.box(wood, (0.2, 2.3, 0.2), (0, 0, 4.1))
    K.box(lit("#c9ccd0", top=1.2), (0.3, 0.26, 0.32), (0, -0.2, 1.5))
    save("cross")


def lookout():
    """A viewing platform: a timber deck on posts with a rail round three
    sides, steps up from the road side, a bench, a board that names the
    peaks, a flag."""
    wood = lit("#96744e", top=1.12, side=1.0, under=0.72)
    dark_wood = lit("#6f5438", top=1.15, side=1.0, under=0.72)
    lx, ly, h = 6.0, 4.4, 1.3
    K.box(wood, (lx, ly, 0.14), (0, 0, h))
    for x in (-lx / 2 + 0.2, 0, lx / 2 - 0.2):
        for y in (-ly / 2 + 0.2, ly / 2 - 0.2):
            K.box(dark_wood, (0.2, 0.2, h), (x, y, h / 2), skip="zZ")
    for k in range(5):  # the steps
        K.box(wood, (1.5, 0.32, 0.07), (0, -ly / 2 - 0.2 - 0.32 * k, h - 0.24 * (k + 0.5)))
    for s in (-1, 1):
        K.box(dark_wood, (0.08, 1.8, 0.2), (s * 0.75, -ly / 2 - 0.95, h / 2 - 0.05), rot=(math.radians(-37), 0, 0))
    rail = h + 1.05
    posts = [(x, ly / 2 - 0.08) for x in (-2.9, -1.45, 0, 1.45, 2.9)] + [(s * (lx / 2 - 0.08), y) for s in (-1, 1) for y in (-2.1, -0.7, 0.7)]
    for x, y in posts:
        K.box(dark_wood, (0.1, 0.1, 1.05), (x, y, h + 0.53), skip="z")
    for z in (rail, h + 0.55):
        K.box(wood, (lx, 0.07, 0.09), (0, ly / 2 - 0.08, z))
        for s in (-1, 1):
            K.box(wood, (0.07, ly, 0.09), (s * (lx / 2 - 0.08), 0, z))
    K.box(wood, (2.0, 0.45, 0.07), (-1.4, 0.9, h + 0.5))
    for dx in (-0.8, 0.8):
        K.box(dark_wood, (0.08, 0.4, 0.44), (-1.4 + dx, 0.9, h + 0.27), skip="z")
    K.box(lit("#e8e2cf", top=1.1), (1.6, 0.5, 0.05), (1.5, ly / 2 - 0.45, h + 0.95), rot=(math.radians(35), 0, 0))    # the board
    K.box(dark_wood, (0.1, 0.1, 0.9), (1.5, ly / 2 - 0.3, h + 0.5), skip="z")
    flag(RED, lx / 2 - 0.1, ly / 2 - 0.1, h, h + 5.0, length=1.5, drop=0.95)
    save("lookout")


def cairn():
    """A waymarking cairn: stones piled to a point, shoulder high."""
    rock = lit("#958f88", top=1.15, side=0.95, under=0.68)
    for k in range(7):
        a = k * 2.4
        r = 0.55 * (1 - k / 8)
        K.blob(rock if k % 2 else lit("#a59e94", top=1.15, under=0.7), 0.5 - 0.045 * k,
               (r * math.cos(a) * 0.6, r * math.sin(a) * 0.6, 0.25 + 0.21 * k), subdiv=0, lumps=0.22, seed=21600 + k,
               scale=(1, 1, 0.62), floor=0.0 if k < 2 else None)
    save("cairn")


# ---------------------------------------------------------------- towns


def fountain():
    """A village fountain: an eight-sided stone basin of water, a column
    in the middle with four spouts and a ball on top."""
    st = stone("#b8ae9c", 21700)
    K.lathe(st, [(2.5, 0), (2.5, 0.25), (2.2, 0.25), (2.2, 0.95), (1.95, 0.95), (1.95, 0.5)], n=8, caps=(False, False), phase=math.pi / 8)
    K.lathe("#6fa8c8", [(1.95, 0.72), (0.0, 0.72)], n=8, caps=(False, False), phase=math.pi / 8)
    K.lathe(st, [(0.5, 0.5), (0.42, 1.2), (0.32, 2.3), (0.55, 2.45), (0.55, 2.6), (0.2, 2.75)], n=8, caps=(False, False))
    K.blob(st, 0.3, (0, 0, 2.95), subdiv=1)
    for a in range(4):
        with K.group(rot=(0, 0, a * math.pi / 2 + math.pi / 4)):
            K.tube(dark("#4a4640"), [(0.3, 0, 1.75), (0.75, 0, 1.75)], 0.045, n=4)
            K.tube("#bfe0f0", [(0.75, 0, 1.73), (0.95, 0, 1.4), (1.05, 0, 0.74)], [0.03, 0.035, 0.05], n=3, caps=(False, False))
    save("fountain")


def stall(i):
    """A market stall: a striped awning on four poles over a table of
    crates. 0: fruit and vegetables. 1: cheeses and bread."""
    stripe = [("#d8433b", "#f6f0e0"), ("#3f7fb8", "#f6f0e0")][i]
    pole = lit("#7a6248", top=1.1)
    w, d, h = 3.2, 2.2, 2.3
    for x in (-w / 2, w / 2):
        for y, z in ((-d / 2, h - 0.35), (d / 2, h)):
            K.tube(pole, [(x, y, 0), (x, y, z)], 0.045, n=4)
    n = 8
    for k in range(n):
        x0, x1 = -w / 2 - 0.15 + (w + 0.3) * k / n, -w / 2 - 0.15 + (w + 0.3) * (k + 1) / n
        c = lit(stripe[k % 2], top=1.05, side=0.95, under=0.8)
        K.add(c, [(x0, -d / 2 - 0.3, h - 0.42), (x1, -d / 2 - 0.3, h - 0.42), (x1, d / 2 + 0.1, h + 0.03), (x0, d / 2 + 0.1, h + 0.03)],
              [[0, 1, 2, 3], [3, 2, 1, 0]])
        K.add(c, [(x0, -d / 2 - 0.3, h - 0.42), (x1, -d / 2 - 0.3, h - 0.42), ((x0 + x1) / 2, -d / 2 - 0.3, h - 0.72)], [[0, 2, 1], [0, 1, 2]])
    K.box(lit("#9a7a52", top=1.1), (w - 0.3, 1.1, 0.08), (0, -0.2, 0.9))
    for x in (-w / 2 + 0.3, w / 2 - 0.3):
        K.box(pole, (0.08, 1.0, 0.86), (x, -0.2, 0.43), skip="z")
    K.box(lit(stripe[0], top=1.0, side=0.9), (w - 0.3, 0.03, 0.5), (0, -0.76, 0.62), skip="Y")
    goods = [["#e0752e", "#c8323a", "#7fae3e", "#e8c53a", "#8e3f7a"], ["#e8d48a", "#d9b25c", "#c98f4a", "#f0e2b0", "#b9773c"]][i]
    rng = random.Random(21800 + i)
    for k in range(5):
        x = -w / 2 + 0.55 + k * (w - 1.1) / 4
        K.box(lit("#b89a6a", top=1.05), (0.5, 0.75, 0.16), (x, -0.2, 1.02), skip="z")
        for j in range(3):
            K.blob(lit(goods[k], top=1.15, under=0.8), 0.13, (x + rng.uniform(-0.12, 0.12), -0.42 + 0.22 * j, 1.14), subdiv=0, floor=1.1)
    save("stall_%d" % i)


def town_gate():
    """A town's gate astride the road: a round arch in a wall between two
    square towers, battlements along the top, a shield over the arch."""
    wall = stone(WARM_STONE, 21900)
    trim = tone(WARM_STONE, 0.86)
    inner, tw, th = 3.9, 3.4, 10.5       # half the opening; a tower's width and height
    for s in (-1, 1):
        y = s * (inner + tw / 2)
        K.box(wall, (4.0, tw, th), (0, y, th / 2), skip="z")
        K.box(trim, (4.2, tw + 0.2, 0.25), (0, y, th - 1.2))
        crenels(wall, -2.0, 2.0, y - s * 0 - (tw / 2 - 0.3), th, depth=0.6)
        crenels(wall, -2.0, 2.0, y + (tw / 2 - 0.3), th, depth=0.6)
        for x in (-1.7, 1.7):
            K.box(wall, (0.6, tw - 1.2, 0.8), (x, y, th + 0.4), skip="z")
        for face in (-1, 1):
            arched("#2a2f38", face * 2.02, y, 6.4, 0.5, 1.5, face=face, along="y")
    # The wall over the road, and the arch under it: stones round a half circle.
    span, z0, z1 = 2 * inner, 5.2, 8.2
    steps = 8
    for k in range(steps):
        a0, a1 = math.pi * k / steps, math.pi * (k + 1) / steps
        y0, y1 = inner * math.cos(a0), inner * math.cos(a1)
        h0, h1 = z0 - 3.2 + 3.2 * math.sin(a0), z0 - 3.2 + 3.2 * math.sin(a1)
        # (Each piece: from the arch's curve up to the wall's top.)
        K.add(wall, [(-1.1, y0, h0), (-1.1, y1, h1), (-1.1, y1, z1), (-1.1, y0, z1), (1.1, y0, h0), (1.1, y1, h1), (1.1, y1, z1), (1.1, y0, z1)],
              [[0, 1, 2, 3], [7, 6, 5, 4], [4, 5, 1, 0], [3, 2, 6, 7]])
    with K.group(rot=(0, 0, math.pi / 2)):
        for x in (-0.8, 0.8):
            crenels(wall, -inner, inner, x, z1, depth=0.6)
    for face in (-1, 1):  # a shield over the arch, on both faces
        x = face * 1.13
        pts = [(x, -0.5, 7.4), (x, 0.5, 7.4), (x, 0.5, 6.8), (x, 0, 6.3), (x, -0.5, 6.8)]
        K.add("#b13a30", pts, [[0, 1, 2, 3, 4] if face > 0 else [4, 3, 2, 1, 0]])
        K.add("#f1e6c8", [(x * 1.01, -0.5, 7.0), (x * 1.01, 0.5, 7.0), (x * 1.01, 0.5, 6.8), (x * 1.01, -0.5, 6.8)],
              [[0, 1, 2, 3] if face > 0 else [3, 2, 1, 0]])
    save("town_gate")


def chateau():
    """A small chateau: a pale block under a tall slate roof, a round tower
    with a pointed cap at each front corner, blue shutters, steps to the door."""
    wall = lit("#e6d9bc", top=1.04, side=0.98, under=0.84)
    roof = dappled([SLATE, tone(SLATE, 0.9), tone(SLATE, 1.1)], 22000, top=1.2, under=0.6)
    lx, ly, wh = 15.0, 8.0, 7.2
    K.box(lit("#b8ae9c"), (lx + 4.0, ly + 3.0, 0.4), (0, -0.4, 0.2), skip="z")
    K.box(wall, (lx, ly, wh), (0, 0, 0.4 + wh / 2), skip="zZ")
    K.box(tone("#e6d9bc", 0.88), (lx + 0.2, ly + 0.2, 0.3), (0, 0, 0.4 + wh))
    # A hipped roof with a flat ridge.
    z = 0.4 + wh + 0.15
    ex, ey, rx = lx / 2 + 0.4, ly / 2 + 0.4, lx / 2 - 3.2
    K.add(roof, [(-ex, -ey, z), (ex, -ey, z), (ex, ey, z), (-ex, ey, z), (-rx, 0, z + 3.6), (rx, 0, z + 3.6)],
          [[0, 1, 5, 4], [1, 2, 5], [2, 3, 4, 5], [3, 0, 4], [3, 2, 1, 0]])
    for x in (-2.6, 2.6):
        chimney(x, 0.6, z + 2.0, z + 4.6, "#d9ccae", size=0.8, pot=None)
    for zz in (2.4, 5.4):
        for k in range(5):
            x = -5.0 + 2.5 * k
            if zz < 3 and k == 2:
                continue
            K.window(x, -ly / 2, zz, w=1.0, h=1.7, shutters="#6f83b8", frame="#f3eee0")
    door(0, -ly / 2, 0.4, 1.5, 2.7, "#5a6f9c", frame="#f3eee0")
    for k in range(3):
        K.box(lit("#b8ae9c"), (3.2 + 0.7 * k, 0.4, 0.4 - 0.13 * k), (0, -ly / 2 - 0.3 - 0.4 * k, (0.4 - 0.13 * k) / 2), skip="z")
    for s in (-1, 1):  # the towers
        x, y = s * lx / 2, -ly / 2
        K.lathe(wall, [(1.9, 0), (1.9, 9.2)], n=10, loc=(x, y, 0), caps=(False, False))
        K.lathe(tone("#e6d9bc", 0.88), [(2.02, 9.1), (2.02, 9.35)], n=10, loc=(x, y, 0), caps=(False, False))
        K.lathe(roof, [(2.2, 9.3), (0.0, 13.6)], n=10, loc=(x, y, 0), caps=(True, False))
        K.tube(dark(), [(x, y, 13.5), (x, y, 14.5)], 0.03, n=4)
        K.add("#d8433b", [(x, y, 14.5), (x, y, 14.1), (x + 0.6, y, 14.3)], [[0, 1, 2], [2, 1, 0]])
        for zz in (2.6, 5.6):
            K.box(WINDOW, (0.5, 0.1, 1.1), (x + s * 1.33, y - 1.33, zz), rot=(0, 0, s * math.pi / 4))
    save("chateau")


# ---------------------------------------------------------------- the moor


def castle_ruin():
    """A ruined tower house: three walls of a square keep still standing to
    different heights, the fourth fallen, a stub of curtain wall with an
    archway, rubble in the grass, ivy on the shaded side."""
    wall = stone("#8f8a80", 22100, top=1.1, under=0.72)
    ivy = lit("#4f7038", top=1.15, side=1.0, under=0.8)
    w, t = 8.0, 1.2
    # Each wall as a ragged outline, thick as the wall.
    back = [(-w / 2, 0), (w / 2, 0), (w / 2, 12.5), (w / 2 - 1.2, 13.4), (w / 2 - 2.4, 11.2), (0.4, 11.6), (-1.0, 9.0), (-2.6, 9.8), (-w / 2, 7.6)]
    K.prism(wall, back, t, loc=(0, w / 2 - t / 2, 0))
    side_a = [(-w / 2, 0), (w / 2, 0), (w / 2, 7.4), (2.0, 8.6), (0.6, 6.4), (-1.4, 7.2), (-w / 2, 12.6)]
    with K.group(loc=(w / 2 - t / 2, 0, 0), rot=(0, 0, math.pi / 2)):
        K.prism(wall, side_a, t)
    side_b = [(-w / 2, 0), (w / 2, 0), (w / 2, 3.4), (2.2, 4.8), (0.8, 3.0), (-1.6, 5.6), (-w / 2, 7.4)]
    with K.group(loc=(-w / 2 + t / 2, 0, 0), rot=(0, 0, math.pi / 2)):
        K.prism(wall, side_b, t)
    front = [(-w / 2, 0), (-1.2, 0), (-1.2, 2.6), (-2.0, 3.8), (-w / 2, 3.0)]
    K.prism(wall, front, t, loc=(0, -w / 2 + t / 2, 0))
    for x, z in ((1.5, 4.0), (-1.5, 4.2), (1.2, 8.2)):  # window slits in the back wall, the sky through them
        K.box("#2a2f38", (0.5, 0.06, 1.4), (x, w / 2 - t - 0.01, z), skip="Y")
    # The curtain wall off to one side, with its gate.
    with K.group(loc=(w / 2 + 4.6, -w / 2 + 0.6, 0)):
        K.prism(wall, [(-4.6, 0), (-1.2, 0), (-1.2, 2.4), (-0.6, 3.3), (0.6, 3.3), (1.2, 2.4), (1.2, 0), (4.4, 0), (4.4, 2.2), (3.0, 3.6), (1.6, 4.6),
                       (-4.6, 4.8)], 0.9)
    K.add(ivy, [(-w / 2 - 0.02, -1.0, 0), (-w / 2 - 0.02, 2.6, 0), (-w / 2 - 0.02, 2.0, 4.6), (-w / 2 - 0.02, 0.2, 5.4), (-w / 2 - 0.02, -1.4, 3.0)],
          [[0, 1, 2, 3, 4]])
    K.add(ivy, [(-0.5, w / 2 + 0.02, 0), (-3.4, w / 2 + 0.02, 0), (-3.0, w / 2 + 0.02, 5.6), (-1.6, w / 2 + 0.02, 7.2), (-0.2, w / 2 + 0.02, 4.0)],
          [[0, 1, 2, 3, 4]])
    rubble = lit("#89847a", top=1.15, side=0.95, under=0.7)
    rng = random.Random(22100)
    for k in range(9):
        K.blob(rubble, rng.uniform(0.35, 0.8), (rng.uniform(-3.4, 2.0), rng.uniform(-6.5, -2.6), 0.2), subdiv=0, lumps=0.2, seed=22110 + k,
               scale=(1, 1, 0.6), chops=1, floor=0.0)
    save("castle_ruin")


def inn():
    """A moorland inn: a long whitewashed house under slate, a porch, a
    chimney smoking at each end, a painted sign hanging from a post, benches."""
    white = lit("#efece4", top=1.03, side=0.98, under=0.84)
    roof = dappled([SLATE, tone(SLATE, 0.9), tone(SLATE, 1.1)], 22200, top=1.15, under=0.6)
    lx, ly, wh = 15.0, 6.2, 4.9
    K.box(lit("#8a857c"), (lx + 0.4, ly + 0.4, 0.3), (0, 0, 0.15), skip="z")
    ridge = K.gable_house(white, roof, (lx, ly), wh, 40, eave=0.3, verge=0.25, roof_thick=0.18, base=0.3)
    for x in (-lx / 2 + 0.5, lx / 2 - 0.5):
        chimney(x, 0, wh, ridge + 1.0, "#e6e2d8", size=0.8)
    K.box(white, (2.6, 1.6, 2.5), (0, -ly / 2 - 0.8, 1.55), skip="zY")
    K.add(roof, [(-1.6, -ly / 2 - 1.8, 2.75), (1.6, -ly / 2 - 1.8, 2.75), (1.6, -ly / 2, 3.7), (-1.6, -ly / 2, 3.7)], [[0, 1, 2, 3], [3, 2, 1, 0]])
    door(0, -ly / 2 - 1.6, 0.3, 1.1, 2.1, "#2f5a3c", frame="#efece4")
    for z in (1.75, 4.1):
        for x in (-5.6, -3.4, 3.4, 5.6):
            K.window(x, -ly / 2, z, w=1.0, h=1.15 if z < 2 else 0.95, frame="#2f5a3c", glass="#c9a85a" if z < 2 else WINDOW)
    wood = lit("#7a5f42", top=1.12, side=1.0, under=0.75)
    for x in (-4.5, 4.5):
        K.box(wood, (2.4, 0.45, 0.07), (x, -ly / 2 - 0.5, 0.75))
        for dx in (-1.0, 1.0):
            K.box(wood, (0.08, 0.4, 0.45), (x + dx, -ly / 2 - 0.5, 0.52), skip="z")
    # The sign: a post by the road with a painted board swinging from an arm.
    px, py = lx / 2 - 1.0, -ly / 2 - 5.0
    K.box(wood, (0.2, 0.2, 4.4), (px, py, 2.2), skip="z")
    K.box(wood, (1.7, 0.14, 0.14), (px + 0.75, py, 4.1))
    K.box(lit("#2f5a3c"), (1.15, 0.08, 1.35), (px + 0.9, py, 3.25))
    for f in (-1, 1):
        K.lathe("#e8d48a", [(0.33, 0), (0.33, 0.02)], n=8, loc=(px + 0.9, py + f * 0.045, 3.3), rot=(f * math.pi / 2, 0, 0))
    save("inn")


def stone_circle():
    """A ring of standing stones on the moor, 15 m across: eleven still up,
    one fallen, a flat slab in the middle."""
    rng = random.Random(22300)
    for k in range(12):
        a = 2 * math.pi * k / 12 + rng.uniform(-0.08, 0.08)
        x, y = 7.5 * math.cos(a), 7.5 * math.sin(a)
        h = rng.uniform(1.6, 2.9)
        col = lit(mix("#8b8a84", "#a09a8c", rng.random()), top=1.15, side=0.96, under=0.7)
        if k == 7:  # the fallen one
            K.blob(col, 1.0, (x * 1.12, y * 1.12, 0.28), subdiv=0, scale=(1.5, 0.55, 0.3), rot=(0, 0, a), lumps=0.12, seed=22310 + k, floor=0.0)
            continue
        with K.group(loc=(x, y, 0), rot=(rng.uniform(-0.08, 0.08), rng.uniform(-0.08, 0.08), a)):
            w, t = rng.uniform(0.75, 1.15), rng.uniform(0.35, 0.5)
            K.loft(col, [K.ring((0, 0, -0.1), (0, 0, 1), t, w, n=5, phase=0.3), K.ring((0, 0, h * 0.55), (0, 0, 1), t * 0.95, w * 0.92, n=5, phase=0.5),
                         K.ring((0.05, 0.1, h), (0, 0, 1), t * 0.6, w * 0.55, n=5, phase=0.9)], caps=(False, True))
    K.blob(lit("#8f8d86", top=1.15, under=0.7), 1.0, (0, 0, 0.2), subdiv=0, scale=(1.5, 0.9, 0.34), lumps=0.1, seed=22330, floor=0.0)
    save("stone_circle")


# ---------------------------------------------------------------- red rock, jungle, blossom


def rock_arch():
    """A natural arch of red sandstone astride the road: two thick legs and
    a span worn thin in the middle, banded in the rock's layers."""
    bands = ["#b9583a", "#c96f48", "#a84c34", "#d4865a", "#b4603e", "#c27850"]

    def paint(centre, normal):
        c = bands[int((centre.z + 0.35 * math.sin(centre.y * 0.7)) / 1.25) % len(bands)]
        return tone(c, 0.74 + 0.36 * max(normal.z, 0) + (0.08 if normal.x > 0.3 else 0))
    rng = random.Random(22400)
    half, rise = 8.2, 9.5
    path, radii = [], []
    steps = 14
    for k in range(steps + 1):
        a = math.pi * k / steps
        y, z = -half * math.cos(a), rise * math.sin(a) ** 0.8
        path.append((rng.uniform(-0.35, 0.35), y, z - (1.4 if k in (0, steps) else 0)))
        thick = 3.1 - 1.75 * math.sin(a) ** 1.6
        radii.append((thick * rng.uniform(0.9, 1.12), thick * rng.uniform(0.82, 1.0)))
    K.tube(paint, path, radii, n=7, up=(1, 0, 0), phase=0.3, caps=(False, False))
    for s in (-1, 1):  # the feet spread into the ground, with fallen blocks about them
        K.blob(paint, 3.6, (0.3 * s, s * (half + 0.6), 0.6), subdiv=1, scale=(1.05, 1.0, 0.75), lumps=0.14, seed=22410 + s, chops=3, floor=0.0)
        for k in range(3):
            K.blob(paint, rng.uniform(0.6, 1.2), (rng.uniform(-3.4, 3.4), s * (half + rng.uniform(2.6, 5.0)), 0.4), subdiv=0, lumps=0.2,
                   seed=22420 + 3 * s + k, scale=(1, 1, 0.7), chops=2, floor=0.0)
    save("natural_arch")


def jungle_ruin():
    """An overgrown stepped pyramid: four tiers of grey stone gone green, a
    stair up the front to a little temple on top, a tree's roots down one corner."""
    def paint(centre, normal):
        h = math.sin(centre.x * 1.7 + centre.z * 2.3) * math.cos(centre.y * 1.3 + centre.z)
        base = ["#8d8c80", "#7f7f74", "#9a988a"][int(abs(centre.z * 3 + centre.x)) % 3]
        if normal.z > 0.5 or h > 0.25:
            base = mix(base, MOSS, 0.75 if normal.z > 0.5 else 0.5)
        return tone(base, 0.8 + 0.3 * max(normal.z, 0))
    z = 0.0
    sizes = [15.0, 11.6, 8.4, 5.6]
    for k, w in enumerate(sizes):
        hgt = 2.4 if k < 3 else 2.0
        K.box(paint, (w, w, hgt), (0, 0, z + hgt / 2), taper=(0.93, 0.93), skip="z")
        z += hgt
    # The stair up the front.
    steps = 12
    for k in range(steps):
        zz = z * (k + 1) / steps
        y0 = -sizes[0] / 2 - 0.9 + (sizes[0] / 2 - sizes[3] / 2 + 0.9) * k / steps
        K.box(lit("#a09e90", top=1.12, side=0.95, under=0.75), (2.6, 0.9, zz), (0, y0 + 0.45, zz / 2), skip="zY")
    for s in (-1, 1):
        K.box(paint, (0.5, 5.6, 1.0), (s * 1.6, -sizes[0] / 2 + 2.4, 0.5), skip="z")
    # The temple on top: a doorway, a comb of stone on its roof.
    K.box(paint, (4.0, 3.2, 2.6), (0, 0.4, z + 1.3), skip="z")
    K.box("#22261f", (1.1, 0.1, 1.9), (0, -1.21, z + 0.95), skip="Y")
    K.box(paint, (4.4, 3.6, 0.5), (0, 0.4, z + 2.85))
    K.box(paint, (3.0, 0.7, 1.8), (0, 0.6, z + 4.0), taper=(0.8, 0.7))
    # Roots and creepers.
    bark = lit("#6a5540", top=1.15, side=1.0, under=0.75)
    for k, (x0, y0) in enumerate([(5.2, 4.4), (4.4, 5.2), (5.4, 5.4)]):
        K.tube(bark, [(x0 * 0.72, y0 * 0.72, 7.0), (x0 * 0.9, y0 * 0.9, 4.6), (x0 * 1.1, y0 * 1.1, 2.3), (x0 * 1.45, y0 * 1.45, -0.1)],
               [0.3, 0.24, 0.2, 0.3], n=4, caps=(False, False))
    leaf = lit("#3f7a36", top=1.15, side=1.0, under=0.75)
    K.blob(leaf, 2.6, (3.6, 3.6, 9.4), subdiv=1, scale=(1.2, 1.2, 0.8), lumps=0.2, seed=22500)
    K.tube(bark, [(3.7, 3.7, 6.8), (3.6, 3.6, 9.0)], [0.4, 0.25], n=5, caps=(False, False))
    for k, (x, zz) in enumerate([(-4.5, 2.4), (-2.6, 4.8), (3.0, 4.8), (-1.2, 7.2)]):
        y = -sizes[0] / 2 * (1 - 0.115 * (zz / 2.4))   # creepers hanging down the front from each ledge
        K.add(leaf, [(x, y - 0.05, zz), (x + 1.3, y - 0.05, zz), (x + 0.9, y - 0.4, zz - 1.7), (x + 0.3, y - 0.4, zz - 1.3)],
              [[0, 3, 2, 1], [0, 1, 2, 3]])
    save("lost_temple")


def fox():
    """A stone fox, the shrine's guardian, sitting upright on a plinth: a
    red bib round its neck, a tail curled up behind. It faces -Y."""
    st = lit("#b9b5aa", top=1.12, side=0.97, under=0.74)
    K.box(lit("#9d998e", top=1.1), (0.95, 1.25, 0.7), (0, 0, 0.35), skip="z")
    K.box(lit("#a9a59a", top=1.1), (1.1, 1.4, 0.12), (0, 0, 0.76))
    z = 0.82
    K.blob(st, 0.36, (0, 0.18, z + 0.3), subdiv=1, scale=(0.85, 1.05, 0.9))                     # haunches
    K.tube(st, [(0, 0.1, z + 0.35), (0, -0.12, z + 0.8), (0, -0.2, z + 1.08)], [0.3, 0.24, 0.17], n=6, caps=(False, False))   # chest
    for s in (-1, 1):
        K.tube(st, [(s * 0.13, -0.3, z), (s * 0.13, -0.26, z + 0.7)], [0.075, 0.09], n=4, caps=(True, False))       # forelegs
    K.blob(st, 0.2, (0, -0.26, z + 1.22), subdiv=1, scale=(0.9, 1.05, 0.9))                     # head
    K.tube(st, [(0, -0.38, z + 1.2), (0, -0.62, z + 1.13)], [0.11, 0.035], n=5)                 # muzzle
    for s in (-1, 1):
        K.add(st, [(s * 0.06, -0.2, z + 1.36), (s * 0.19, -0.2, z + 1.36), (s * 0.14, -0.17, z + 1.66), (s * 0.12, -0.08, z + 1.38)],
              [[0, 1, 2], [1, 3, 2], [3, 0, 2]] if s > 0 else [[2, 1, 0], [2, 3, 1], [2, 0, 3]])
    K.tube(st, [(0, 0.42, z + 0.15), (0, 0.72, z + 0.5), (0, 0.66, z + 1.0), (0, 0.5, z + 1.3)], [0.1, 0.16, 0.15, 0.03], n=5)   # tail
    K.lathe(lit("#d23a2c", top=1.05, side=0.95, under=0.8), [(0.3, z + 0.62), (0.21, z + 0.98)], n=7, loc=(0, -0.13, 0), caps=(False, False))
    K.add("#d23a2c", [(-0.2, -0.36, z + 0.7), (0.2, -0.36, z + 0.7), (0.13, -0.4, z + 0.36), (-0.13, -0.4, z + 0.36)], [[0, 3, 2, 1], [0, 1, 2, 3]])
    save("fox")


def main():
    reset_scene()
    banner("route_start", "START", "#2f9a5c", "#ffd23f")
    banner("route_finish", "FINISH", "#d8433b", "#1c1e22", chequered=True)
    for i in range(2):
        church(i)
        stall(i)
    for build in (chapel, abbey, stave_church, refuge, cross, lookout, cairn, fountain, town_gate, chateau, castle_ruin, inn, stone_circle,
                  rock_arch, jungle_ruin, fox):
        build()


if __name__ == "__main__":
    main()
