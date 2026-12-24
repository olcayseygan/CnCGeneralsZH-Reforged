"""Draws LSSkyClouds.dds: the clouds the online home's aircraft fly through (W3DModelPreview.cpp, SKY_CLOUDS).

    python stage_clouds.py <work folder> [preview.png]

Blender (BLENDER names it, else the 5.2 install) renders each cell once into the work folder, cells
already there are kept, and the script grades and packs them into the atlas: two across and four down,
three heaped banks, three low rolls of the deck and two wisps.  They stand as the stage's camera sees
them, on the atlas's left half under the dusk's low sun and on its right the same ones under the day's.
"""
import math
import os
import subprocess
import sys

import numpy as np

WIDE, TALL = 1024, 512
ACROSS, DOWN = 2, 4
SAMPLES = 256
BOUNCES = 24
SPAN = 3.3								# what the picture is wide, in Blender units; it is half as tall
# each light, from the atlas's left: the way its sun travels, its strength and colour, the sky's colour and
# strength, and the grade of the clouds' dark side and of the sun's
LIGHTS = {
	"dusk": ((-130.0, -105.0, -58.0), 9.0, (1.0, 0.62, 0.30), (0.50, 0.58, 0.80), 0.42, (0.62, 0.66, 0.80), (1.00, 0.80, 0.58)),
	"day": ((70.0, 62.0, -150.0), 5.5, (1.0, 0.98, 0.94), (0.62, 0.74, 1.00), 0.55, (0.80, 0.86, 0.98), (1.00, 0.99, 0.97)),
}
LOOK_DOWN = 8.0						# degrees, between a bank at the horizon and the deck at the foot of the screen
# each cell: its seed, how wide and tall the heap of balls is, how many, and their radii
BANK, ROLL, WISP = "bank", "roll", "wisp"
CELLS = (
	(BANK, 5, 1.20, 0.52, 30, 0.16, 0.40),
	(BANK, 11, 1.32, 0.40, 28, 0.14, 0.34),
	(BANK, 23, 1.02, 0.60, 26, 0.16, 0.42),
	(ROLL, 31, 1.40, 0.16, 38, 0.13, 0.27),
	(ROLL, 47, 1.36, 0.20, 34, 0.12, 0.30),
	(ROLL, 58, 1.38, 0.12, 40, 0.11, 0.24),
	(WISP, 64, 0.0, 0.0, 0, 0.0, 0.0),
	(WISP, 79, 0.0, 0.0, 0, 0.0, 0.0),
)
FOLDS = ((0.52, 0.20), (0.25, 0.12), (0.11, 0.055), (0.05, 0.022))		# each fold size with its depth, coarse to fine
DENSITY = 22.0
WISP_DENSITY = 2.4

DEFAULT_BLENDER = "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe"
ATLAS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Data", "Art", "Textures", "LSSkyClouds.dds")


def cell_path(folder, index):
	return os.path.join(folder, "cloud_%d.npy" % index)


def set_scene(bpy, light):
	"""That light's sun, its sky all round, an orthographic eye."""
	from mathutils import Vector
	travel, energy, warmth, air, glow, _, _ = LIGHTS[light]
	scene = bpy.context.scene
	for thing in list(bpy.data.objects):
		bpy.data.objects.remove(thing)
	scene.render.engine = "CYCLES"
	cycles = bpy.context.preferences.addons["cycles"].preferences
	cycles.compute_device_type = "OPTIX"
	cycles.get_devices()
	for device in cycles.devices:
		device.use = device.type == "OPTIX"
	scene.cycles.device = "GPU"
	scene.cycles.samples = SAMPLES
	scene.cycles.use_denoising = True
	scene.cycles.volume_bounces = scene.cycles.max_bounces = BOUNCES
	scene.render.film_transparent = True
	scene.render.resolution_x, scene.render.resolution_y = WIDE, TALL
	scene.view_settings.view_transform = "Raw"
	scene.render.image_settings.file_format = "OPEN_EXR"
	scene.render.image_settings.color_mode = "RGBA"

	world = bpy.data.worlds.new("sky")
	world.use_nodes = True
	sky = world.node_tree.nodes["Background"]
	sky.inputs[0].default_value = air + (1.0,)
	sky.inputs[1].default_value = glow
	scene.world = world
	camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
	camera.data.type = "ORTHO"
	camera.data.ortho_scale = SPAN
	down = math.radians(LOOK_DOWN)
	camera.location = (0.0, -8.0 * math.cos(down), 8.0 * math.sin(down))
	camera.rotation_euler = (math.pi / 2 - down, 0.0, 0.0)
	scene.collection.objects.link(camera)
	scene.camera = camera
	sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
	sun.data.energy = energy
	sun.data.angle = 0.05
	sun.data.color = warmth
	sun.rotation_euler = Vector(travel).to_track_quat("-Z", "Y").to_euler()
	scene.collection.objects.link(sun)
	return scene


def math_node(nodes, links, operation, *values):
	node = nodes.new("ShaderNodeMath")
	node.operation = operation
	for index, value in enumerate(values):
		if isinstance(value, float):
			node.inputs[index].default_value = value
		else:
			links.new(value, node.inputs[index])
	return node.outputs[0]


def noise_node(nodes, links, coordinates, shift, scale, detail, distortion):
	place = nodes.new("ShaderNodeMapping")
	place.inputs["Location"].default_value = shift
	place.inputs["Scale"].default_value = scale
	noise = nodes.new("ShaderNodeTexNoise")
	noise.inputs["Scale"].default_value = 1.0
	noise.inputs["Detail"].default_value = detail
	noise.inputs["Distortion"].default_value = distortion
	links.new(coordinates, place.inputs["Vector"])
	links.new(place.outputs[0], noise.inputs["Vector"])
	return noise.outputs[0]


def cloud_material(bpy, seed, wisp):
	"""Bright vapour, forward scattering so the low sun rims it.  A heap thins toward its foot, where it
	melts into the haze under it; a wisp is streaks along the wind inside a soft ellipsoid."""
	material = bpy.data.materials.new("cloud")
	material.use_nodes = True
	nodes, links = material.node_tree.nodes, material.node_tree.links
	nodes.clear()
	volume = nodes.new("ShaderNodeVolumeScatter")
	volume.inputs["Color"].default_value = (0.985, 0.985, 0.985, 1.0)
	volume.inputs["Anisotropy"].default_value = 0.45
	place = nodes.new("ShaderNodeTexCoord").outputs["Object"]
	shift = tuple(np.random.default_rng(seed).uniform(-20.0, 20.0, 3))
	split = nodes.new("ShaderNodeSeparateXYZ")
	links.new(place, split.inputs[0])
	if wisp:
		streaks = noise_node(nodes, links, place, shift, (1.5, 3.0, 6.5), 9.0, 1.1)
		squares = [math_node(nodes, links, "POWER", math_node(nodes, links, "ABSOLUTE",
			math_node(nodes, links, "DIVIDE", split.outputs[axis], half)), 2.0) for axis, half in enumerate((1.6, 0.6, 0.7))]
		out = math_node(nodes, links, "ADD", math_node(nodes, links, "ADD", squares[0], squares[1]), squares[2])
		# torn: a broad noise eats into the ellipsoid from its edge
		tears = math_node(nodes, links, "MULTIPLY", noise_node(nodes, links, place, shift[::-1], (0.9, 1.2, 2.2), 3.0, 0.6), 2.6)
		body = math_node(nodes, links, "MAXIMUM", math_node(nodes, links, "SUBTRACT", math_node(nodes, links, "SUBTRACT", 1.9, tears), out), 0.0)
		cut = math_node(nodes, links, "MAXIMUM", math_node(nodes, links, "SUBTRACT", streaks, 0.45), 0.0)
		density = math_node(nodes, links, "MULTIPLY", math_node(nodes, links, "MULTIPLY", body, cut), WISP_DENSITY * 9.0)
	else:
		patches = noise_node(nodes, links, place, shift, (4.0, 4.0, 4.0), 6.0, 0.5)
		solid = math_node(nodes, links, "MAXIMUM", math_node(nodes, links, "SUBTRACT", patches, 0.41), 0.0)
		foot = nodes.new("ShaderNodeMapRange")
		foot.interpolation_type = "SMOOTHSTEP"
		foot.inputs["From Min"].default_value = -0.60
		foot.inputs["From Max"].default_value = 0.12
		links.new(split.outputs[2], foot.inputs["Value"])
		density = math_node(nodes, links, "MULTIPLY", math_node(nodes, links, "MULTIPLY", solid, foot.outputs[0]), DENSITY * 5.0)
	end = nodes.new("ShaderNodeOutputMaterial")
	links.new(density, volume.inputs["Density"])
	links.new(volume.outputs[0], end.inputs["Volume"])
	return material


def add_heap(bpy, seed, half_wide, tall, count, smallest, largest):
	"""Balls heaped on a flat foot, the big ones toward the middle, skinned and folded like a cauliflower."""
	rng = np.random.default_rng(seed)
	balls = []
	for _ in range(count):
		across = float(np.clip(rng.normal(0.0, 0.5), -1.0, 1.0))
		room = 1.0 - across * across
		radius = smallest + (largest - smallest) * room * rng.uniform(0.35, 1.0)
		at = (across * (half_wide - 0.5 * radius), rng.uniform(-0.45, 0.45) * (0.4 + 0.6 * room), tall * room * rng.uniform(-0.25, 1.0) - 0.36)
		bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3, radius=float(radius), location=at)
		balls.append(bpy.context.object)
	for ball in balls:
		ball.select_set(True)
	bpy.context.view_layer.objects.active = balls[0]
	bpy.ops.object.join()
	heap = bpy.context.object
	bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
	skin = heap.modifiers.new("skin", "REMESH")
	skin.mode = "VOXEL"
	skin.voxel_size = 0.02
	heap.modifiers.new("soft", "SMOOTH").iterations = 5
	pattern = bpy.data.objects.new("pattern", None)
	bpy.context.scene.collection.objects.link(pattern)
	pattern.location = rng.uniform(-20.0, 20.0, 3)
	for index, (size, depth) in enumerate(FOLDS):
		texture = bpy.data.textures.new("fold%d" % index, "VORONOI")
		texture.noise_scale = size
		texture.distance_metric = "DISTANCE_SQUARED"
		fold = heap.modifiers.new("fold%d" % index, "DISPLACE")
		fold.texture = texture
		fold.texture_coords = "OBJECT"
		fold.texture_coords_object = pattern
		fold.strength = -depth * 2.0
		fold.mid_level = 0.35
	seal = heap.modifiers.new("seal", "REMESH")		# closes the folds' self-crossings
	seal.mode = "VOXEL"
	seal.voxel_size = 0.012
	return heap


def render_missing(folder, light):
	"""Inside Blender: every cell the light's folder does not hold yet."""
	import bpy
	scene = set_scene(bpy, light)
	exr = os.path.join(folder, "cell.exr")
	for index, (kind, seed, half_wide, tall, count, smallest, largest) in enumerate(CELLS):
		if os.path.exists(cell_path(folder, index)):
			continue
		if kind == WISP:
			bpy.ops.mesh.primitive_cube_add(size=1.0)
			body = bpy.context.object
			body.scale = (3.8, 1.3, 1.3)
			bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
		else:
			body = add_heap(bpy, seed, half_wide, tall, count, smallest, largest)
		body.data.materials.clear()
		body.data.materials.append(cloud_material(bpy, seed, kind == WISP))
		scene.render.filepath = exr
		bpy.ops.render.render(write_still=True)
		image = bpy.data.images.load(exr)
		image.colorspace_settings.name = "Non-Color"
		pixels = np.empty(WIDE * TALL * 4, np.float32)
		image.pixels.foreach_get(pixels)
		np.save(cell_path(folder, index), pixels.reshape(TALL, WIDE, 4)[::-1].astype(np.float16))
		bpy.data.images.remove(image)
		bpy.data.objects.remove(body)


def grade(render, light):
	"""One linear render premultiplied: the sun's side warm, the shade blue-grey, the rim of the cell clear."""
	shade, sunlit = LIGHTS[light][5:]
	import sprite_flipbook as book
	from scipy.ndimage import gaussian_filter
	render = gaussian_filter(render, (0.6, 0.6, 0.0))		# the denoiser leaves the cover its grain
	alpha = np.clip(render[..., 3:], 0.0, 1.0)
	seen = render[..., :3] / np.maximum(render[..., 3:], 1e-3)
	lit = book.smoothstep(0.25, 1.1, seen.mean(axis=-1, keepdims=True))
	colour = (1.0 - np.exp(-1.25 * seen)) * (np.array(shade) * (1.0 - lit) + np.array(sunlit) * lit)
	across = np.abs((np.arange(WIDE) + 0.5) / WIDE * 2.0 - 1.0)
	up = np.abs((np.arange(TALL) + 0.5) / TALL * 2.0 - 1.0)
	rim = book.smoothstep(1.0, 0.90, across)[None, :] * book.smoothstep(1.0, 0.84, up)[:, None]
	alpha = alpha * rim[..., None]
	return np.concatenate((np.clip(colour, 0.0, 1.0) ** (1.0 / 2.2) * alpha, alpha), axis=-1)


def pack(folder, preview):
	import sprite_flipbook as book
	halves = [np.stack([book.straight(grade(np.load(cell_path(os.path.join(folder, light), index)).astype(float), light)[None])[0]
		for index in range(len(CELLS))]) for light in LIGHTS]
	image = np.concatenate([cells.reshape(DOWN, ACROSS, TALL, WIDE, 4).transpose(0, 2, 1, 3, 4).reshape(DOWN * TALL, ACROSS * WIDE, 4)
		for cells in halves], axis=1)
	with open(ATLAS, "wb") as atlas:
		atlas.write(book.dds(image, WIDE, False))		# a cell's own rim is clear, so the rings only cross between cells
	print("wrote %s, the rows a cloud fills in either light (SKY_CELL_FILLED):" % os.path.normpath(ATLAS))
	for cell in np.maximum(*halves):
		filled = np.where(cell[..., 3].max(axis=1) > 1.0 / 255.0)[0]
		print("  %.2f %.2f" % (filled[0] / TALL, (filled[-1] + 1) / TALL))
	if preview:
		from PIL import Image
		dusk = np.linspace((0.24, 0.27, 0.40), (0.62, 0.44, 0.34), DOWN * TALL)[:, None]
		over = image[..., :3] * image[..., 3:] + dusk * (1.0 - image[..., 3:])
		Image.fromarray((np.clip(over, 0.0, 1.0) * 255.0).astype(np.uint8)).save(preview)


def main():
	if "--" in sys.argv:
		render_missing(*sys.argv[sys.argv.index("--") + 1:])
		return
	if len(sys.argv) < 2:
		sys.exit(__doc__)
	folder = os.path.abspath(sys.argv[1])
	blender = os.environ.get("BLENDER", DEFAULT_BLENDER)
	for light in LIGHTS:
		cells = os.path.join(folder, light)
		os.makedirs(cells, exist_ok=True)
		subprocess.run([blender, "-b", "--factory-startup", "--python-exit-code", "1", "-P", os.path.abspath(__file__), "--", cells, light],
			check=True, stdout=subprocess.DEVNULL)
	pack(folder, sys.argv[2] if len(sys.argv) > 2 else None)


main()
