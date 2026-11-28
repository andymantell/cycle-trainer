"""Render a contact sheet of every model in assets/models, with Cycles.

    blender -b --factory-startup -P blender/preview.py -- assets/models docs/shots/models.png
"""
import math
import os
import sys

import bpy

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
SRC = args[0] if args else "assets/models"
OUT = args[1] if len(args) > 1 else "docs/shots/models.png"

bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete()

# What to show, in rows, and how big each is (most are metres; small
# things scaled up so they read).
ROWS = [
    [("pine_0", 1), ("pine_1", 1), ("pine_2", 1), ("tree_0", 1), ("tree_1", 1), ("tree_2", 1), ("chalet", 0.55)],
    [("rock_0", 1.2), ("rock_1", 1.2), ("rock_2", 1.2), ("bush_0", 2), ("flowers_0", 3), ("cow", 1.6), ("marmot", 6)],
    [("summit_arch", 0.45), ("barrier", 0.9), ("marker_3", 3), ("cloud_0", 0.35), ("camper", 0.7)],
    [("fan_%d" % i, 2.4) for i in range(6)],
]
BIKE = ["bike_frame", "rider_body", "bike_crank"]

SPACING = 6.5
for r, row in enumerate(ROWS):
    for c, (name, scale) in enumerate(row):
        bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, name + ".glb"))
        for obj in bpy.context.selected_objects:
            obj.scale = (scale, scale, scale)
            obj.location = ((c - (len(row) - 1) / 2) * SPACING, -r * SPACING * 1.1, 0)
            obj.rotation_euler[2] = math.radians(-25)

# The bike and rider, assembled roughly as the game does, big, out front.
bx, by, s = -9, -SPACING * 3.0, 3.4
for name in BIKE:
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, name + ".glb"))
    for obj in bpy.context.selected_objects:
        obj.scale = (s, s, s)
        obj.location = (bx, by, 0)
        if name == "bike_crank":
            obj.location = (bx - 0.08 * s, by, 0.27 * s)
for x in (-0.5, 0.5):
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, "bike_wheel.glb"))
    for obj in bpy.context.selected_objects:
        obj.scale = (s, s, s)
        obj.location = (bx + x * s, by, 0.34 * s)
# Legs in a mid-stroke pose.
for side, (thigh, shin) in ((1, (35, -20)), (-1, (-5, 5))):
    hip = (bx - 0.25 * s, by + side * -0.09 * s, 1.0 * s)
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, "rider_thigh.glb"))
    for obj in bpy.context.selected_objects:
        obj.scale = (s, s, s)
        obj.location = hip
        obj.rotation_euler = (0, math.radians(-thigh), 0)
    kx = hip[0] + math.sin(math.radians(thigh)) * 0.44 * s
    kz = hip[2] - math.cos(math.radians(thigh)) * 0.44 * s
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, "rider_shin.glb"))
    for obj in bpy.context.selected_objects:
        obj.scale = (s, s, s)
        obj.location = (kx, hip[1], kz)
        obj.rotation_euler = (0, math.radians(-shin), 0)

# A soft ground and a warm sun.
bpy.ops.mesh.primitive_plane_add(size=200, location=(0, 0, 0))
ground = bpy.context.active_object
mat = bpy.data.materials.new("ground")
mat.use_nodes = True
mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.83, 0.86, 0.78, 1)
ground.data.materials.append(mat)

bpy.ops.object.light_add(type="SUN", rotation=(math.radians(50), math.radians(10), math.radians(-35)))
sun = bpy.context.active_object
sun.data.energy = 3.5
sun.data.angle = math.radians(8)
sun.data.color = (1.0, 0.94, 0.85)
world = bpy.context.scene.world or bpy.data.worlds.new("w")
bpy.context.scene.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.62, 0.74, 0.9, 1)
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.9

bpy.ops.object.camera_add(location=(10, -62, 34), rotation=(math.radians(56), 0, math.radians(8)))
cam = bpy.context.active_object
cam.data.lens = 50
bpy.context.scene.camera = cam

scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = 48
scene.cycles.use_denoising = True
scene.render.resolution_x = 1920
scene.render.resolution_y = 1080
scene.view_settings.view_transform = "AgX"
scene.render.filepath = os.path.abspath(OUT)
bpy.ops.render.render(write_still=True)
print("wrote", OUT)
