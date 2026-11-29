"""The undergrowth that crowds a mountain bike's singletrack: ferns, bracken,
tufts of grass and tree stumps, planted in thousands right at the trail's
edge, so each is only a few dozen triangles.

    python3 blender/woods.py -- assets/models          # with the bpy wheel
    python3 blender/woods.py -- assets/models fern      # only the models whose names start so

Made with the kit (kit.py), as biomes.py's are: metres, Z up, each face
carrying its own painted-in light and shade.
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
from kit import lit, mix, tone  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = ARGS[0] if ARGS else "assets/models"
ONLY = ARGS[1:]
os.makedirs(OUT, exist_ok=True)


def save(name):
    tris = K.triangles()
    K.flush(name)
    if not ONLY or any(name.startswith(o) for o in ONLY):
        export(os.path.join(OUT, name + ".glb"))
        print("wrote %s (%d triangles)" % (name, tris))
    reset_scene()


def frond(colour, az, reach, rise, width, droop):
    """One arching frond from the middle of the plant: up and out, widest
    half way along, its tip drooping. Two faces along the spine, lit and
    shaded, so it reads as a shallow V."""
    out = Vector((math.cos(az), math.sin(az), 0))
    side = Vector((-math.sin(az), math.cos(az), 0))
    foot = out * 0.03
    mid = out * reach * 0.5 + Vector((0, 0, rise))
    tip = out * reach + Vector((0, 0, rise - droop))
    keel = Vector((0, 0, -0.045))
    for sgn, shade in ((1, 1.06), (-1, 0.9)):
        edge = mid + side * sgn * width / 2
        verts = [foot + keel, mid + keel, tip, edge]
        faces = [[0, 3, 1], [1, 3, 2]]
        K.add(tone(colour, shade), verts, faces if sgn > 0 else [f[::-1] for f in faces])


def fern(name, i, colours):
    """A fern: a shuttlecock of fronds. `colours` are picked from in turn."""
    rng = random.Random(3100 + 7 * i + len(name))
    n = 6 if i == 0 else 5
    for k in range(n):
        az = k * 2 * math.pi / n + rng.uniform(-0.25, 0.25)
        reach = rng.uniform(0.42, 0.62) * (1.0 if i == 0 else 0.85)
        frond(colours[k % len(colours)], az, reach, rng.uniform(0.3, 0.46), rng.uniform(0.24, 0.32), rng.uniform(0.1, 0.24))
    save("%s_%d" % (name, i))


def tuft(name, i, colours):
    """A tuft of long grass: a few blades leaning out from one foot."""
    rng = random.Random(3200 + 5 * i + len(name))
    n = 6 if i == 0 else 5
    for k in range(n):
        az = k * 2 * math.pi / n + rng.uniform(-0.4, 0.4)
        lean, h = rng.uniform(0.08, 0.24), rng.uniform(0.28, 0.5)
        foot = Vector((math.cos(az) * 0.04, math.sin(az) * 0.04, 0))
        tip = Vector((math.cos(az) * lean, math.sin(az) * lean, h))
        across = Vector((-math.sin(az), math.cos(az), 0)) * 0.035
        mid = foot.lerp(tip, 0.5) + Vector((math.cos(az), math.sin(az), 0)) * 0.03
        c = colours[k % len(colours)]
        K.add(tone(c, 0.9), [foot - across, foot + across, mid + across * 0.8, mid - across * 0.8], [[0, 1, 2, 3]])
        K.add(tone(c, 1.08), [mid - across * 0.8, mid + across * 0.8, tip], [[0, 1, 2]])
    save("%s_%d" % (name, i))


def stump():
    """A sawn stump with its roots spreading, moss up one side."""
    bark = lit("#6a4a34", top=1.05, side=0.96, under=0.75)

    def mossy(centre, normal):
        if normal.y > 0.3 and centre.z < 0.3:
            return tone("#5d8a3a", 1.0 + 0.08 * math.sin(centre.x * 14))
        return bark(centre, normal)
    K.lathe(mossy, [(0.36, 0.0), (0.25, 0.14), (0.22, 0.42)], n=7, caps=(False, False))
    K.lathe(["#c9a27a", "#b58a60"], [(0.22, 0.42), (0.12, 0.425), (0.0, 0.43)], n=7, caps=(False, False))
    for k in range(3):  # roots running out into the ground
        az = 0.6 + k * 2.2
        c, s = math.cos(az), math.sin(az)
        K.tube(bark, [(c * 0.24, s * 0.24, 0.1), (c * 0.5, s * 0.5, 0.03), (c * 0.72, s * 0.72, -0.03)], [0.07, 0.05, 0.025], n=4,
               caps=(False, False))
    save("stump")


def main():
    reset_scene()
    green = ["#4f8a3c", "#5c9a44", "#467a38"]
    russet = ["#b9783a", "#c98f45", "#9c6a35", "#7f8f3f"]   # bracken turning in the autumn
    for i in range(2):
        fern("fern", i, green)
        fern("bracken", i, russet)
        tuft("tuft", i, ["#6f9a48", "#7fa850", mix("#6f9a48", "#b9b25a", 0.4)])
        tuft("drygrass", i, ["#c9b877", "#b8a565", "#d6c88a"])
    stump()


main()
