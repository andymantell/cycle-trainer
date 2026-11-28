"""Shared helpers for the asset scripts. Run inside Blender (bpy).

Conventions, in Blender's own axes (Z up). The glTF exporter turns these
into the game's axes (Y up): Blender +X stays +X, Blender +Z becomes +Y,
Blender +Y becomes -Z.

Colours are given as sRGB hex (as you'd pick them in a palette) and stored
in the material as linear values, which is what glTF and Blender expect.
The game turns them back into sRGB when it loads them.
"""
import math
import random

import bmesh
import bpy


def reset_scene():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete()
    for block in (bpy.data.meshes, bpy.data.materials):
        for item in list(block):
            if item.users == 0:
                block.remove(item)


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


_materials = {}


def material(hex_colour, rough=0.8):
    key = hex_colour.lower()
    mat = _materials.get(key)
    if mat is not None:
        try:
            if mat.name in bpy.data.materials:
                return mat
        except ReferenceError:
            pass
    h = key.lstrip("#")
    rgb = [srgb_to_linear(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4)]
    mat = bpy.data.materials.new("c_" + h)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*rgb, 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    mat.diffuse_color = (*rgb, 1.0)
    _materials[key] = mat
    return mat


def _finish(obj, colour, name):
    obj.name = name or obj.name
    obj.data.materials.clear()
    obj.data.materials.append(material(colour))
    for poly in obj.data.polygons:
        poly.use_smooth = False
    return obj


def cone(colour, r1, r2, depth, loc, verts=7, rot=(0, 0, 0), name=None):
    bpy.ops.mesh.primitive_cone_add(vertices=verts, radius1=r1, radius2=r2, depth=depth,
                                    location=loc, rotation=rot)
    return _finish(bpy.context.active_object, colour, name)


def cyl(colour, r, depth, loc, verts=6, rot=(0, 0, 0), name=None):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=depth,
                                        location=loc, rotation=rot)
    return _finish(bpy.context.active_object, colour, name)


def box(colour, size, loc, rot=(0, 0, 0), name=None):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc, rotation=rot)
    obj = bpy.context.active_object
    obj.scale = size
    return _finish(obj, colour, name)


def ico(colour, r, loc, subdiv=1, scale=(1, 1, 1), name=None):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=subdiv, radius=r, location=loc)
    obj = bpy.context.active_object
    obj.scale = scale
    return _finish(obj, colour, name)


def torus(colour, major, minor, loc, rot=(0, 0, 0), seg=16, minor_seg=4, name=None):
    bpy.ops.mesh.primitive_torus_add(major_radius=major, minor_radius=minor,
                                     major_segments=seg, minor_segments=minor_seg,
                                     location=loc, rotation=rot)
    return _finish(bpy.context.active_object, colour, name)


def strut(colour, a, b, r, verts=5, name=None):
    """A thin cylinder from point a to point b (a tube for bike frames, limbs)."""
    ax, ay, az = a
    bx, by, bz = b
    dx, dy, dz = bx - ax, by - ay, bz - az
    length = math.sqrt(dx * dx + dy * dy + dz * dz)
    mid = ((ax + bx) / 2, (ay + by) / 2, (az + bz) / 2)
    obj = cyl(colour, r, length, mid, verts=verts, name=name)
    # Point the cylinder's local Z along (dx, dy, dz).
    from mathutils import Vector
    obj.rotation_mode = "QUATERNION"
    obj.rotation_quaternion = Vector((0, 0, 1)).rotation_difference(Vector((dx, dy, dz)))
    return obj


def jitter(obj, amount, seed, keep_z_below=None):
    """Nudge every vertex a little, for a hand-made low-poly feel."""
    rng = random.Random(seed)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    for v in bm.verts:
        if keep_z_below is not None and v.co.z <= keep_z_below:
            continue
        v.co.x += rng.uniform(-amount, amount)
        v.co.y += rng.uniform(-amount, amount)
        v.co.z += rng.uniform(-amount, amount)
    bm.to_mesh(obj.data)
    bm.free()


def apply_all():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


def export(path):
    """Export everything in the scene as one .glb, transforms applied."""
    apply_all()
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True,
                              export_apply=True, export_yup=True, export_normals=True,
                              export_materials="EXPORT", export_animations=False)
