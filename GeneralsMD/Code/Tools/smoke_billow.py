"""Draws ReforgedSmokeBillow.dds: thick folded smoke, sunlit on one side, for ParticleSystemReforged.ini.

    python smoke_billow.py <work folder> [preview.png]

Blender (BLENDER names it, else the 5.2 install) renders four puffs of sixteen frames each into the
work folder, frames already there are kept, and the script grades and packs them into the atlas
beside the INI master.  The sun stands at the upper left of the picture; FlipbookSunSide turns a
puff over where the map's sun is on the other side of the view.

A puff is one body all its life: its folds only open outward and rise, a fraction of a fold a frame,
because the renderer fades each frame into the next and a fold that jumped would show twice.  It does
not grow in the cell either, the particle's SizeRate does that without steps.
"""
import math
import os
import subprocess
import sys

import numpy as np

SEEDS = (3, 8, 14, 21)
RUN = 16
CELL = 256
FOLDS = ((0.46, 0.20), (0.22, 0.11), (0.10, 0.05))		# each fold size with its depth, coarse to fine
FOLD_OPENING = 0.30		# how much wider the folds stand at the end of the life
FOLD_RISE = 0.14		# how far they climb the body over it
DENSITY = 26.0
SUN_TRAVEL = (0.74, 0.30, -0.60)		# right, away from the camera and down

# The grade: black lift, gain and gamma, and the warmth a channel.
LIFT, GAIN, GAMMA = 0.21, 1.50, 2.0
WARMTH = (1.04, 1.0, 0.93)
# Past this share of its life a puff thins out: its edges soften from the first blur to the last, in
# texels, and the thin parts go before the thick heart.
THINS_FROM = 0.35
BLUR_BORN, BLUR_GONE = 1.6, 9.0
THINNED = 0.55

DEFAULT_BLENDER = "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe"
ATLAS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Data", "Art", "Textures", "ReforgedSmokeBillow.dds")


def frame_path(folder, seed, frame):
	return os.path.join(folder, "billow_%d_%02d.npy" % (seed, frame))


def set_scene(bpy):
	"""An orthographic view of the unit puff under one sun and a weak blue sky."""
	from mathutils import Vector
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
	scene.cycles.samples = 96
	scene.cycles.use_denoising = True
	scene.cycles.volume_bounces = 6
	scene.cycles.max_bounces = 8
	scene.render.film_transparent = True
	scene.render.resolution_x = scene.render.resolution_y = CELL
	scene.view_settings.view_transform = "Raw"
	scene.render.image_settings.file_format = "OPEN_EXR"
	scene.render.image_settings.color_mode = "RGBA"

	world = bpy.data.worlds.new("sky")
	world.use_nodes = True
	sky = world.node_tree.nodes["Background"]
	sky.inputs[0].default_value = (0.85, 0.93, 1.0, 1.0)
	sky.inputs[1].default_value = 0.20
	scene.world = world
	camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
	camera.data.type = "ORTHO"
	camera.data.ortho_scale = 1.72
	camera.location = (0.0, -6.0, 0.0)
	camera.rotation_euler = (math.pi / 2, 0.0, 0.0)
	scene.collection.objects.link(camera)
	scene.camera = camera
	sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
	sun.data.energy = 7.0
	sun.data.angle = 0.1
	sun.data.color = (1.0, 0.95, 0.87)
	sun.rotation_euler = Vector(SUN_TRAVEL).to_track_quat("-Z", "Y").to_euler()
	scene.collection.objects.link(sun)
	return scene


def smoke_material(bpy, anchor):
	"""Thick smoke that thins to wisps in patches; the patches ride on the anchor with the folds."""
	material = bpy.data.materials.new("smoke")
	material.use_nodes = True
	nodes, links = material.node_tree.nodes, material.node_tree.links
	nodes.clear()
	volume = nodes.new("ShaderNodeVolumePrincipled")
	volume.inputs["Color"].default_value = (0.72, 0.72, 0.72, 1.0)
	volume.inputs["Anisotropy"].default_value = 0.1
	place = nodes.new("ShaderNodeTexCoord")
	place.object = anchor
	noise = nodes.new("ShaderNodeTexNoise")
	noise.inputs["Scale"].default_value = 5.5
	noise.inputs["Detail"].default_value = 5.0
	noise.inputs["Distortion"].default_value = 0.6
	band = nodes.new("ShaderNodeMapRange")
	band.inputs["From Min"].default_value = 0.44
	band.inputs["From Max"].default_value = 0.60
	band.inputs["To Min"].default_value = 0.0
	band.inputs["To Max"].default_value = DENSITY * 1.6
	end = nodes.new("ShaderNodeOutputMaterial")
	links.new(place.outputs["Object"], noise.inputs["Vector"])
	links.new(noise.outputs[0], band.inputs["Value"])
	links.new(band.outputs[0], volume.inputs["Density"])
	links.new(volume.outputs[0], end.inputs["Volume"])
	return material


def add_puff(bpy, seed, age, anchor):
	"""One cluster of balls skinned into a body, its folds hung on the anchor."""
	rng = np.random.default_rng(seed)
	count = int(rng.integers(8, 12))
	direction = rng.standard_normal((count, 3))
	direction /= np.linalg.norm(direction, axis=1, keepdims=True)
	direction[:, 1] *= 0.7
	direction[:, 2] = direction[:, 2] * 0.9 + 0.12
	reach = rng.uniform(0.16, 0.36, count)
	radius = rng.uniform(0.20, 0.34, count)
	shift = rng.uniform(-20, 20, 3)
	balls = []
	for ball in range(count):
		bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3, radius=float(radius[ball] * (0.86 + 0.08 * age)),
			location=direction[ball] * reach[ball] * (1.0 + 0.12 * age))
		balls.append(bpy.context.object)
	for ball in balls:
		ball.select_set(True)
	bpy.context.view_layer.objects.active = balls[0]
	bpy.ops.object.join()
	puff = bpy.context.object
	bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
	skin = puff.modifiers.new("skin", "REMESH")
	skin.mode = "VOXEL"
	skin.voxel_size = 0.018
	puff.modifiers.new("soft", "SMOOTH").iterations = 6

	# The folds are read in the anchor's space: it widens about the body's middle and climbs, so they
	# open and roll upward together.  The seed's shift goes into each texture's own offset.
	opening = 1.0 + FOLD_OPENING * age
	anchor.scale = (opening, opening, opening)
	anchor.location = (0.0, 0.0, FOLD_RISE * age)
	pattern = bpy.data.objects.new("pattern", None)
	bpy.context.scene.collection.objects.link(pattern)
	pattern.parent = anchor
	pattern.location = shift
	for index, (size, depth) in enumerate(FOLDS):
		texture = bpy.data.textures.new("fold%d" % index, "VORONOI")
		texture.noise_scale = size
		texture.noise_intensity = 1.0
		texture.distance_metric = "DISTANCE_SQUARED"
		fold = puff.modifiers.new("fold%d" % index, "DISPLACE")
		fold.texture = texture
		fold.texture_coords = "OBJECT"
		fold.texture_coords_object = pattern
		fold.strength = -depth * 2.0
		fold.mid_level = 0.35
	seal = puff.modifiers.new("seal", "REMESH")		# closes the folds' self-crossings
	seal.mode = "VOXEL"
	seal.voxel_size = 0.012
	return puff, pattern


def render_missing(folder):
	"""Inside Blender: every frame the folder does not hold yet."""
	import bpy
	scene = set_scene(bpy)
	anchor = bpy.data.objects.new("anchor", None)
	scene.collection.objects.link(anchor)
	material = smoke_material(bpy, anchor)
	exr = os.path.join(folder, "frame.exr")
	for seed in SEEDS:
		for frame in range(RUN):
			if os.path.exists(frame_path(folder, seed, frame)):
				continue
			puff, pattern = add_puff(bpy, seed, frame / (RUN - 1), anchor)
			puff.data.materials.clear()
			puff.data.materials.append(material)
			scene.render.filepath = exr
			bpy.ops.render.render(write_still=True)
			image = bpy.data.images.load(exr)
			image.colorspace_settings.name = "Non-Color"
			pixels = np.empty(CELL * CELL * 4, np.float32)
			image.pixels.foreach_get(pixels)
			np.save(frame_path(folder, seed, frame), pixels.reshape(CELL, CELL, 4)[::-1].astype(np.float16))
			bpy.data.images.remove(image)
			bpy.data.objects.remove(pattern)
			bpy.data.objects.remove(puff)


def grade(render, age, rim):
	"""One linear render to the atlas's premultiplied look, thinned by its age."""
	import sprite_flipbook as book
	from scipy.ndimage import gaussian_filter
	alpha = np.clip(render[..., 3:], 0.0, 1.0)
	light = render[..., :3] / np.maximum(render[..., 3:], 1e-3)
	light = 0.25 * light + 0.75 * light.mean(-1, keepdims=True)
	colour = np.clip(LIFT + (light - 0.04) * GAIN, 0.012, None) ** (1.0 / GAMMA) * 0.95
	colour = np.clip(colour * np.array(WARMTH), 0.0, 1.0)
	thinning = book.smoothstep(THINS_FROM, 1.0, age)
	blur = BLUR_BORN + (BLUR_GONE - BLUR_BORN) * thinning
	cell = gaussian_filter(np.concatenate((colour * alpha, alpha), -1), (blur, blur, 0))
	gone = THINNED * thinning
	kept = np.clip((cell[..., 3] - gone) / (1.0 - gone), 0.0, 1.0) * (1.0 - gone)
	return cell * (kept / np.maximum(cell[..., 3], 1e-3) * rim)[..., None]


def largest_step(frames):
	"""The largest change from one frame of a puff to its next, as a share of the puff's own weight."""
	runs = frames.reshape(len(SEEDS), RUN, CELL, CELL, 4)
	steps = np.abs(np.diff(runs, axis=1)).mean(axis=(2, 3, 4))
	return float((steps / np.maximum(runs[:, :-1].mean(axis=(2, 3, 4)), 1e-6)).max())


def pack(folder, preview):
	import sprite_flipbook as book
	axis = (np.arange(CELL) + 0.5) / CELL * 2.0 - 1.0
	rim = book.smoothstep(1.0, 0.88, np.maximum(np.abs(axis[None]), np.abs(axis[:, None])))
	premultiplied = np.stack([grade(np.load(frame_path(folder, seed, frame)).astype(float), frame / (RUN - 1), rim)
		for seed in SEEDS for frame in range(RUN)])
	image = book.sheet(book.straight(premultiplied))
	with open(ATLAS, "wb") as atlas:
		atlas.write(book.dds(image, CELL, False))
	print("wrote %s, largest step between frames %.3f of a puff" % (os.path.normpath(ATLAS), largest_step(premultiplied)))
	if preview:
		from PIL import Image
		sand = np.array((0.47, 0.40, 0.29))
		over = np.clip(image[..., :3] * image[..., 3:] + sand * (1.0 - image[..., 3:]), 0.0, 1.0)
		Image.fromarray((over * 255.0).astype(np.uint8)).resize((1024, 1024)).save(preview)


def main():
	if "--" in sys.argv:
		render_missing(sys.argv[sys.argv.index("--") + 1])
		return
	if len(sys.argv) < 2:
		sys.exit(__doc__)
	folder = os.path.abspath(sys.argv[1])
	os.makedirs(folder, exist_ok=True)
	blender = os.environ.get("BLENDER", DEFAULT_BLENDER)
	subprocess.run([blender, "-b", "--factory-startup", "--python-exit-code", "1", "-P", os.path.abspath(__file__), "--", folder],
		check=True, stdout=subprocess.DEVNULL)
	pack(folder, sys.argv[2] if len(sys.argv) > 2 else None)


main()
