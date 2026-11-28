"""A small modelling kit for the asset scripts. Run inside Blender (bpy).

common.py makes a model out of Blender's primitives, one object each.
This kit instead gathers faces into one mesh, a colour per face, from
shapes that can be bent and tapered: tubes along a path, lofts through
rings, lathes, blobs, chopped rocks, prisms. A face's colour can depend on
where it is and which way it faces, which is how the models get their
painted-in shading (darker undersides, lighter tops) at no cost to the
game: the game bakes each face's colour into its vertices.

Axes are Blender's (Z up). Everything added lands in the current mesh;
`flush()` turns it into a Blender object ready for common.export().

Windings: every shape is wound so its faces point outwards, so a colour
function can trust the normal it is given.
"""
import math
import random
from contextlib import contextmanager

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

from common import material

# ---------------------------------------------------------------- colour


def _rgb(h):
    h = h.lstrip("#")
    return [int(h[i:i + 2], 16) for i in (0, 2, 4)]


def _hex(rgb):
    return "#%02x%02x%02x" % tuple(max(0, min(255, int(round(c)))) for c in rgb)


def tone(colour, f):
    """The colour made brighter or darker, the way the game's shade() does."""
    return _hex([c * f for c in _rgb(colour)])


def mix(a, b, t):
    ra, rb = _rgb(a), _rgb(b)
    return _hex([x + (y - x) * t for x, y in zip(ra, rb)])


def _step(f, step=0.04):
    return round(f / step) * step


def lit(colour, top=1.1, side=0.97, under=0.74):
    """A colour function: lighter where a face looks up, darker underneath."""
    def fn(centre, normal):
        z = normal.z
        f = side + (top - side) * z if z > 0 else side + (side - under) * z
        return tone(colour, _step(f))
    return fn


def banded(colours, z0, z1, top=1.08, under=0.78):
    """A colour function: the colours in turn from height z0 up to z1,
    each lit as lit() does."""
    def fn(centre, normal):
        t = (centre.z - z0) / max(z1 - z0, 1e-6)
        c = colours[max(0, min(len(colours) - 1, int(t * len(colours))))]
        z = normal.z
        f = 0.97 + (top - 0.97) * z if z > 0 else 0.97 + (0.97 - under) * z
        return tone(c, _step(f))
    return fn


def dappled(colours, seed, top=1.1, under=0.72):
    """A colour function: each face one of the colours at random (leaves),
    lit as lit() does."""
    rng = random.Random(seed)

    def fn(centre, normal):
        c = rng.choice(colours)
        z = normal.z
        f = 0.96 + (top - 0.96) * z if z > 0 else 0.96 + (0.96 - under) * z
        return tone(c, _step(f))
    return fn


# ---------------------------------------------------------------- the mesh

_verts, _faces, _cols = [], [], []
_stack = [Matrix.Identity(4)]


def xf(loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    """A transform: scale, then turn (XYZ Euler, radians), then move."""
    if isinstance(scale, (int, float)):
        scale = (scale, scale, scale)
    return Matrix.LocRotScale(Vector(loc), Euler(rot, "XYZ"), Vector(scale))


@contextmanager
def group(loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1), matrix=None):
    """Everything added inside is moved together."""
    _stack.append(_stack[-1] @ (matrix if matrix is not None else xf(loc, rot, scale)))
    try:
        yield
    finally:
        _stack.pop()


def add(colour, verts, faces):
    """Add faces (lists of indices into verts). colour is a hex string or a
    function of (face centre, face normal) giving one."""
    m = _stack[-1]
    flip = m.determinant() < 0
    base = len(_verts)
    world = [m @ Vector(v) for v in verts]
    _verts.extend(world)
    for f in faces:
        f = [i for k, i in enumerate(f) if i != f[k - 1]]  # drop repeats (collapsed edges)
        if len(f) < 3:
            continue
        if flip:
            f = f[::-1]
        pts = [world[i] for i in f]
        if callable(colour):
            centre = sum(pts, Vector()) / len(pts)
            normal = Vector()
            for k in range(len(pts)):  # Newell's method: fine for any polygon
                a, b = pts[k], pts[(k + 1) % len(pts)]
                normal += Vector(((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)))
            if normal.length < 1e-12:
                continue
            c = colour(centre, normal.normalized())
        else:
            c = colour
        _faces.append([base + i for i in f])
        _cols.append(c)


def triangles():
    """How many triangles the current mesh will be."""
    return sum(len(f) - 2 for f in _faces)


def flush(name="model"):
    """Turn what has been added into a Blender object, and start afresh."""
    if not _faces:
        return None
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([tuple(v) for v in _verts], [], _faces)
    slots = {}
    for c in _cols:
        if c not in slots:
            slots[c] = len(slots)
            mesh.materials.append(material(c))
    for poly, c in zip(mesh.polygons, _cols):
        poly.material_index = slots[c]
        poly.use_smooth = False
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    _verts.clear(), _faces.clear(), _cols.clear()
    return obj


# ---------------------------------------------------------------- shapes


def ring(centre, tangent, rx, ry=None, n=6, up=None, phase=0.0):
    """n points round centre, in the plane across tangent, anticlockwise
    seen from where the tangent points. rx lies along `up` (as near as the
    plane allows), ry across it."""
    ry = rx if ry is None else ry
    t = Vector(tangent).normalized()
    ref = Vector(up) if up is not None else (Vector((1, 0, 0)) if abs(t.x) < 0.9 else Vector((0, 0, 1)))
    u = ref - t * ref.dot(t)
    if u.length < 1e-6:
        u = t.orthogonal()
    u.normalize()
    v = t.cross(u)
    c = Vector(centre)
    return [c + u * (rx * math.cos(phase + 2 * math.pi * k / n)) + v * (ry * math.sin(phase + 2 * math.pi * k / n))
            for k in range(n)]


def loft(colour, rings, caps=(True, True)):
    """A skin through rings of points (each anticlockwise seen from the far
    end). A ring of one point is a tip. colour can be a list, one for each
    gap between rings (the caps take the first and last)."""
    per = colour if isinstance(colour, (list, tuple)) else [colour] * (len(rings) - 1)
    for i in range(len(rings) - 1):
        a, b = rings[i], rings[i + 1]
        if len(a) == 1 and len(b) == 1:
            continue
        n = max(len(a), len(b))
        verts = list(a) + list(b)
        sb = len(a)
        faces = []
        for k in range(n):
            k2 = (k + 1) % n
            if len(a) == 1:
                faces.append([0, sb + k2, sb + k])
            elif len(b) == 1:
                faces.append([k, k2, sb])
            else:
                faces.append([k, k2, sb + k2, sb + k])
        add(per[i], verts, faces)
    if caps[0] and len(rings[0]) > 2:
        add(per[0], list(rings[0]), [list(range(len(rings[0])))[::-1]])
    if caps[1] and len(rings[-1]) > 2:
        add(per[-1], list(rings[-1]), [list(range(len(rings[-1])))])


def tube(colour, path, radii, n=6, caps=(True, True), up=None, phase=0.0):
    """A tube along a path of points. radii is one radius, or one per
    point; a radius can be (rx, ry) for an oval (rx along `up`). Radius 0
    closes the tube to a tip. colour can be a list, one per stretch."""
    pts = [Vector(p) for p in path]
    if isinstance(radii, (int, float)):
        radii = [radii] * len(pts)
    if up is None:
        d = (pts[-1] - pts[0]).normalized()
        up = min((Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))), key=lambda a: abs(a.dot(d)))
    rings = []
    for i, p in enumerate(pts):
        t = pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]
        r = radii[i]
        rx, ry = r if isinstance(r, (tuple, list)) else (r, r)
        rings.append([p] if rx == 0 and ry == 0 else ring(p, t, rx, ry, n, up, phase))
    loft(colour, rings, caps)


def lathe(colour, profile, n=8, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1), caps=(True, True), phase=0.0,
          wobble=None):
    """A profile of (radius, height) points, bottom to top, spun round Z.
    wobble(k, i) can scale the radius of point i on spoke k (for stars and
    ragged edges)."""
    rings = []
    for i, (r, z) in enumerate(profile):
        if r == 0:
            rings.append([Vector((0, 0, z))])
        else:
            rings.append([Vector((r * (wobble(k, i) if wobble else 1) * math.cos(phase + 2 * math.pi * k / n),
                                  r * (wobble(k, i) if wobble else 1) * math.sin(phase + 2 * math.pi * k / n), z))
                          for k in range(n)])
    with group(loc, rot, scale):
        loft(colour, rings, caps)


def box(colour, size, loc=(0, 0, 0), rot=(0, 0, 0), taper=(1, 1), skip=""):
    """A box of the given size centred on loc. taper scales the top face in
    x and y. skip names faces to leave out: any of 'x', 'X', 'y', 'Y',
    'z', 'Z' (lower case for the low side)."""
    sx, sy, sz = size[0] / 2, size[1] / 2, size[2] / 2
    tx, ty = taper
    v = [(-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz),
         (-sx * tx, -sy * ty, sz), (sx * tx, -sy * ty, sz), (sx * tx, sy * ty, sz), (-sx * tx, sy * ty, sz)]
    f = {"z": [0, 3, 2, 1], "Z": [4, 5, 6, 7], "y": [0, 1, 5, 4], "Y": [2, 3, 7, 6], "x": [0, 4, 7, 3],
         "X": [1, 2, 6, 5]}
    with group(loc, rot):
        add(colour, v, [face for key, face in f.items() if key not in skip])


def prism(colour, outline, depth, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1), caps=(True, True), taper=1.0):
    """An outline of (x, z) points, anticlockwise seen from -Y (so x to the
    right, z up, as you'd draw a side view), given thickness `depth` along
    Y, centred. taper scales the +Y face about the origin of the outline."""
    n = len(outline)
    front = [(x, -depth / 2, z) for x, z in outline]
    back = [(x * taper, depth / 2, z * taper) for x, z in outline]
    faces = [[k, n + k, n + (k + 1) % n, (k + 1) % n] for k in range(n)]
    if caps[0]:
        faces.append(list(range(n)))
    if caps[1]:
        faces.append([n + k for k in range(n)][::-1])
    with group(loc, rot, scale):
        add(colour, front + back, faces)


def _ico(subdiv):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=1.0)
    bm.verts.ensure_lookup_table()
    verts = [v.co.copy() for v in bm.verts]
    faces = [[v.index for v in f.verts] for f in bm.faces]
    bm.free()
    # Blender's icosphere winds outwards already; make sure of it.
    out = []
    for f in faces:
        a, b, c = (verts[i] for i in f)
        out.append(f if (b - a).cross(c - a).dot(a + b + c) > 0 else f[::-1])
    return verts, out


def blob(colour, r, loc=(0, 0, 0), subdiv=1, scale=(1, 1, 1), rot=(0, 0, 0), lumps=0.0, seed=0, floor=None,
         chops=0, chop_depth=(0.6, 0.9)):
    """A ball of triangles: the body of a bush, a tree's leaves, a head.
    lumps pushes each corner in or out by up to that share of the radius.
    chops slices that many flat faces off it (a boulder). floor, a height
    in the model, flattens whatever would go below it and drops the faces
    left lying on it."""
    rng = random.Random(seed)
    verts, faces = _ico(subdiv)
    if lumps:
        verts = [v * (1 + rng.uniform(-lumps, lumps)) for v in verts]
    for _ in range(chops):
        d = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-0.3, 1))).normalized()
        h = rng.uniform(*chop_depth)
        verts = [v - d * max(0.0, v.dot(d) - h) for v in verts]
    if isinstance(scale, (int, float)):
        scale = (scale, scale, scale)
    m = xf(loc, rot, [r * s for s in scale])
    verts = [m @ v for v in verts]
    if floor is not None:
        top = _stack[-1]
        low = [(top @ v).z <= floor + 1e-6 for v in verts]
        # Only upright groups are used with floors, so the model's Z is the group's Z.
        dz = top.translation.z
        verts = [Vector((v.x, v.y, floor - dz)) if l else v for v, l in zip(verts, low)]
        faces = [f for f in faces if not all(low[i] for i in f)]
    add(colour, verts, faces)


def text(colour, body, size, loc, rot=(math.pi / 2, 0, 0), depth=0.01, resolution=2):
    """Flat lettering standing up, centred on loc, facing -Y unless turned."""
    bpy.ops.object.text_add()
    t = bpy.context.active_object
    t.data.body = body
    t.data.size = size
    t.data.extrude = 0
    t.data.resolution_u = resolution
    t.data.align_x = "CENTER"
    t.data.align_y = "CENTER"
    bpy.ops.object.convert(target="MESH")
    obj = bpy.context.active_object
    verts = [v.co.copy() for v in obj.data.vertices]
    faces = [list(p.vertices) for p in obj.data.polygons]
    bpy.data.objects.remove(obj, do_unlink=True)
    with group(loc, rot):
        with group((0, 0, depth)):
            add(colour, verts, faces)


def hoop(colour, radius, section, n=24, loc=(0, 0, 0), rot=(0, 0, 0), a0=0.0, a1=2 * math.pi):
    """A ring round Z (a tyre, a rim): a cross-section of (out, up) points,
    `out` measured from the radius, anticlockwise seen with out to the
    right and up up, swept round in n steps. Less than a full turn (a0 to
    a1) leaves the ends open."""
    full = abs((a1 - a0) - 2 * math.pi) < 1e-6
    steps = n if full else n + 1
    rings = []
    for k in range(steps):
        a = a0 + (a1 - a0) * k / n
        c, s = math.cos(a), math.sin(a)
        rings.append([Vector(((radius + o) * c, (radius + o) * s, u)) for o, u in section])
    if full:
        rings.append(rings[0])
    with group(loc, rot):
        # Sweeping anticlockwise seen from above, each section must be
        # anticlockwise seen from the far end: mirror it.
        loft(colour, [r[::-1] for r in rings], caps=(False, False))


def arc(centre, radius, a0, a1, steps, plane="xz"):
    """Points along an arc from angle a0 to a1 (radians), for tube paths."""
    pts = []
    for k in range(steps + 1):
        a = a0 + (a1 - a0) * k / steps
        c, s = radius * math.cos(a), radius * math.sin(a)
        if plane == "xz":
            pts.append((centre[0] + c, centre[1], centre[2] + s))
        elif plane == "yz":
            pts.append((centre[0], centre[1] + c, centre[2] + s))
        else:
            pts.append((centre[0] + c, centre[1] + s, centre[2]))
    return pts
