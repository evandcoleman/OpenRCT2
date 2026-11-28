"""Render sprite frames for one asset to RGBA PNGs plus manifest.json.

  Blender -b <asset>.blend -P tools/zoo-art/render_sprites.py -- --spec art/zoo/<asset>.sprite.json --out build/zoo-art/<asset>/
  Blender -b -P tools/zoo-art/render_sprites.py -- --calibrate --out build/zoo-art/_calibration/

Camera (PLAN 5.1, D-115): orthographic, elevation 30 deg, fixed azimuth so that rotation-0 game axes
project to x -> (-1,+1/2), y -> (+1,+1/2) px/unit. The model's Z is scaled by sqrt(2/3) so one z
unit = 1 px. View d (image index offset d) shows the model facing engine direction d
(0=-x, 1=+y, 2=+x, 3=-y): the model is yawed by -90*d degrees about Z while the camera stays fixed
(equivalent to PLAN's rotating camera, and exactly how the engine indexes sprites by direction).
"""
import argparse
import importlib
import json
import math
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vehicle_kind as vk  # noqa: E402
import zoo_common as zc  # noqa: E402

Z_SCALE = math.sqrt(2.0 / 3.0)
CAMERA_ELEVATION_DEG = 30.0
CAMERA_AZIMUTH_DEG = 135.0  # view direction (-1,-1) in the x,y plane: +x/+y toward the viewer


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--spec")
    ap.add_argument("--out", required=True)
    ap.add_argument("--calibrate", action="store_true")
    return ap.parse_args(argv)


def setup_scene(size, flat, exposure=0.0):
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.render.resolution_percentage = 100
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.render.image_settings.color_depth = "8"
    sc.render.filter_size = 0.0
    sc.display.render_aa = "OFF"
    sc.view_settings.view_transform = "Standard"
    sc.view_settings.look = "None"
    # Exposure in stops (M10, D-2013): the studio light peaks near 70% of a material's colour, which dulls light
    # coats into the palette's tans and greys; a final model lifts it to keep its identity colours.
    sc.view_settings.exposure = exposure
    sc.display_settings.display_device = "sRGB"
    shading = sc.display.shading
    shading.light = "FLAT" if flat else "STUDIO"
    shading.color_type = "MATERIAL"
    shading.show_cavity = False
    shading.show_shadows = False
    shading.show_object_outline = False
    shading.show_specular_highlight = False
    shading.background_type = "THEME"
    return sc


def make_camera(size_px):
    cam_data = bpy.data.cameras.new("zoo_cam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = max(size_px) * math.sqrt(2.0) / 64.0  # = W / (64/sqrt2 px per BU)
    cam_data.clip_start, cam_data.clip_end = 0.01, 100.0
    cam = bpy.data.objects.new("zoo_cam", cam_data)
    bpy.context.scene.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    return cam


def aim_camera(cam, look_at_bu):
    el, az = math.radians(CAMERA_ELEVATION_DEG), math.radians(CAMERA_AZIMUTH_DEG)
    cam.rotation_euler = (math.radians(90.0 - CAMERA_ELEVATION_DEG), 0.0, az)
    # view direction of a camera with euler (90-el, 0, az): (-sin(az)*cos(el), cos(az)*cos(el), -sin(el))
    d = (-math.sin(az) * math.cos(el), math.cos(az) * math.cos(el), -math.sin(el))
    dist = 20.0
    cam.location = (look_at_bu[0] - d[0] * dist, look_at_bu[1] - d[1] * dist, look_at_bu[2] - d[2] * dist)


def build_rig(model_root):
    zs = bpy.data.objects.new("ZSCALE", None)
    yaw = bpy.data.objects.new("YAW", None)
    for o in (zs, yaw):
        bpy.context.scene.collection.objects.link(o)
    zs.scale = (1.0, 1.0, Z_SCALE)
    yaw.parent = zs
    model_root.parent = yaw
    return zs, yaw


def geometry_stats(anchor_world, anchor_px, ground=None):
    """Ground truth from the model geometry itself (not from the render): the analytic screen bbox of
    every visible vertex, the lowest world z, and the ground-contact vertices projected to pixels. With `ground`
    (centred world x, y -> ground z; a sloped wall variant, M25b) z is measured above that ground, not above z 0."""
    bpy.context.view_layer.update()
    # Evaluated meshes, so a modifier's result (the swim waterline cut, M21b) is what the truth describes; without
    # modifiers the evaluated mesh is the mesh itself.
    depsgraph = bpy.context.evaluated_depsgraph_get()
    pts = []
    heights = []  # each vertex's height above the ground under it
    for o in bpy.data.objects:
        if o.type != "MESH" or o.hide_render or o.name == "marker":
            continue
        evaluated = o.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        mw = evaluated.matrix_world
        for v in mesh.vertices:
            w = mw @ v.co
            pts.append((w.x * 32.0 - anchor_world[0], w.y * 32.0 - anchor_world[1], w.z / Z_SCALE * 32.0))
            heights.append(pts[-1][2] - (ground(w.x * 32.0, w.y * 32.0) if ground is not None else 0.0))
        evaluated.to_mesh_clear()
    z_min = min(heights)
    # A flat ride's anchor stands above its ground (M22a: the carousel is painted at track height + 7), so project
    # relative to the anchor's own z; every other asset's anchor is on the ground (z 0).
    anchor_z = anchor_world[2] if len(anchor_world) > 2 else 0.0
    proj = [zc.project(x, y, z - anchor_z) for x, y, z in pts]
    bbox = [min(q[0] for q in proj), min(q[1] for q in proj), max(q[0] for q in proj), max(q[1] for q in proj)]
    contacts = sorted({(round(x, 3), round(y, 3)) for (x, y, _), h in zip(pts, heights) if h <= z_min + 0.01 and h <= 0.5})
    return {"bboxRel": bbox, "zMin": z_min,  # relative to the anchor, so the verifier adds the manifest anchor
            "contactsWorld": [list(c) for c in contacts]}


def render_to(path):
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


# Recolour masks (M10, D-2012): flat ID colours per remap channel; every other material renders black.
MASK_COLOURS = {"primary": (1.0, 0.0, 0.0), "secondary": (0.0, 1.0, 0.0), "tertiary": (0.0, 0.0, 1.0)}


def has_remap_materials():
    return any(m.get("zoo_remap") for m in bpy.data.materials)


def render_mask_to(path):
    """Render the current pose again with each material flat in its mask colour, then restore the scene."""
    sc = bpy.context.scene
    saved = {m.name: tuple(m.diffuse_color) for m in bpy.data.materials}
    light = sc.display.shading.light
    for m in bpy.data.materials:
        m.diffuse_color = (*MASK_COLOURS.get(m.get("zoo_remap"), (0.0, 0.0, 0.0)), 1.0)
    exposure = sc.view_settings.exposure
    sc.display.shading.light = "FLAT"
    sc.view_settings.exposure = 0.0
    try:
        render_to(path)
    finally:
        sc.display.shading.light = light
        sc.view_settings.exposure = exposure
        for m in bpy.data.materials:
            m.diffuse_color = saved[m.name]


def render_image(out, fname, masked):
    """Colour render plus, for an asset with remap materials, its mask; returns the manifest fields for it."""
    render_to(os.path.join(out, fname))
    if not masked:
        return {}
    mask = f"mask_{fname}"
    render_mask_to(os.path.join(out, mask))
    return {"mask": mask}


def set_marker_visible(marker, visible, others):
    marker.hide_render = not visible
    for o in others:
        o.hide_render = visible


def make_marker(tiles):
    """Flat 1-tile (or w x h) quad at z=0 centred on the origin, flat red."""
    hx, hy = tiles[0] * 0.5, tiles[1] * 0.5
    mesh = bpy.data.meshes.new("marker")
    mesh.from_pydata([(-hx, -hy, 0), (hx, -hy, 0), (hx, hy, 0), (-hx, hy, 0)], [], [(0, 1, 2, 3)])
    obj = bpy.data.objects.new("marker", mesh)
    mat = bpy.data.materials.new("marker_mat")
    mat.diffuse_color = (1, 0, 0, 1)
    mesh.materials.append(mat)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def run_calibration(out):
    """Render a 1x1x1-tile cube (32 units tall) with a red top and blue sides."""
    size = (128, 128)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = setup_scene(size, flat=True)
    cam = make_camera(size)
    aim_camera(cam, (0, 0, 0))
    root = zoo_root = bpy.data.objects.new("MODEL", None)
    bpy.context.scene.collection.objects.link(root)
    zs, yaw = build_rig(root)
    mesh = bpy.data.meshes.new("cube")
    v = [(-0.5, -0.5, 0), (0.5, -0.5, 0), (0.5, 0.5, 0), (-0.5, 0.5, 0),
         (-0.5, -0.5, 1), (0.5, -0.5, 1), (0.5, 0.5, 1), (-0.5, 0.5, 1)]
    f = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    mesh.from_pydata(v, [], f)
    red = bpy.data.materials.new("red"); red.diffuse_color = (1, 0, 0, 1)
    blue = bpy.data.materials.new("blue"); blue.diffuse_color = (0, 0, 1, 1)
    mesh.materials.append(red); mesh.materials.append(blue)
    for i, p in enumerate(mesh.polygons):
        p.material_index = 0 if i == 1 else 1
    cube = bpy.data.objects.new("cube", mesh)
    bpy.context.scene.collection.objects.link(cube)
    cube.parent = root
    root.scale = (1.0, 1.0, 1.0)
    os.makedirs(out, exist_ok=True)
    render_to(os.path.join(out, "cube.png"))
    manifest = {"kind": "calibration", "renderSize": list(size), "anchor": [size[0] // 2, size[1] // 2],
                "cube": "cube.png"}
    with open(os.path.join(out, "manifest.json"), "w") as fh:
        json.dump(manifest, fh, indent=2)
    print("calibration cube rendered")


def parse_model_scale(value, spec_path):
    """`modelScale` as an (sx, sy, sz) tuple; each factor in (0, 4]."""
    factors = [value] * 3 if isinstance(value, (int, float)) else value
    if not isinstance(factors, list) or len(factors) != 3:
        raise SystemExit(f"{spec_path}: modelScale must be a number or [sx, sy, sz], got {value!r}")
    if not all(isinstance(k, (int, float)) and 0.0 < k <= 4.0 for k in factors):
        raise SystemExit(f"{spec_path}: modelScale factors must be in (0, 4], got {value!r}")
    return tuple(float(k) for k in factors)


def load_model_objects():
    return {o.name: o for o in bpy.data.objects}


JUVENILE_PREFIX = "juvenile_"


WATERLINE_CUTTER = "waterline_cutter"
WATERLINE_MODIFIER = "zoo_waterline"
WATERLINE_HALF_EXTENT_BU = 4.0  # the cutter reaches 4 tiles out and 4 tiles down: far past any animal


def cut_at_waterline(enabled):
    """Swim frames (M21b, D-3117): every visible mesh loses what lies below world z = 0, the water surface the engine
    draws the swimmer at, by a boolean against a box whose top face is that plane. The box never renders."""
    meshes = [o for o in bpy.data.objects if o.type == "MESH" and o.name not in ("marker", WATERLINE_CUTTER)]
    for o in meshes:
        modifier = o.modifiers.get(WATERLINE_MODIFIER)
        if modifier is not None:
            o.modifiers.remove(modifier)
    if not enabled:
        return
    cutter = bpy.data.objects.get(WATERLINE_CUTTER)
    if cutter is None:
        extent = WATERLINE_HALF_EXTENT_BU
        bpy.ops.mesh.primitive_cube_add(size=2.0 * extent, location=(0.0, 0.0, -extent))  # top face on z = 0
        cutter = bpy.context.active_object
        cutter.name = WATERLINE_CUTTER
        cutter.hide_render = True
    for o in meshes:
        modifier = o.modifiers.new(WATERLINE_MODIFIER, "BOOLEAN")
        modifier.operation = "DIFFERENCE"
        modifier.solver = "EXACT"
        modifier.object = cutter


def render_animations(spec, module, objs, yaw, aw, anchor_px, out, manifest, prefix):
    """Every animation, frame and direction of the spec at the model's current scale; images named `prefix + anim`.
    An animation with `"waterline": true` is cut at the water surface (z = 0) and recorded as such; one with
    `"appended": true` is packaged after the dung pile (D-3610), and its own `rampAllowlist` overrides the asset's."""
    dirs = spec.get("directions", 4)
    masked = has_remap_materials()
    for anim, a in spec["animations"].items():
        name = prefix + anim
        waterline = bool(a.get("waterline", False))
        for key, flagged in (("waterline", waterline), ("appended", bool(a.get("appended", False)))):
            if flagged and name not in manifest.setdefault(key, []):
                manifest[key].append(name)
        if "rampAllowlist" in a:
            manifest.setdefault("animationRamps", {})[name] = list(a["rampAllowlist"])
        cut_at_waterline(waterline)
        for frame in range(a["frames"]):
            module.pose(objs, anim, frame, a["frames"])
            for d in range(a.get("directions", dirs)):
                yaw.rotation_euler = (0.0, 0.0, math.radians(-90.0 * (a.get("facing", d))))
                fname = f"{name}_f{frame:02d}_d{d}.png"
                extra = render_image(out, fname, masked)
                manifest["images"].append({"file": fname, "anim": name, "frame": frame, "dir": d,
                                           "anchorWorld": list(aw), "marker": 0,
                                           "geometry": geometry_stats(aw, anchor_px), **extra})
    cut_at_waterline(False)


FACADE_PROP = "zoo_facade"
SIGN_PROP = "zoo_sign"
SIGN_COLOURS = {"field": (0.0, 1.0, 0.0), "glyph": (1.0, 0.0, 0.0)}  # every other part renders black


def render_sign_mask_to(path):
    """Render the current pose flat with each sign part in its SIGN_COLOURS colour, then restore the scene (M20):
    the readability guard reads where the glyph and its field land in each packaged view."""
    sc = bpy.context.scene
    flats = {key: bpy.data.materials.new(f"sign_mask_{key}") for key in ("field", "glyph", None)}
    for key, mat in flats.items():
        mat.diffuse_color = (*SIGN_COLOURS.get(key, (0.0, 0.0, 0.0)), 1.0)
    saved = {}
    for o in bpy.data.objects:
        if o.type == "MESH" and o.name != "marker":
            saved[o.name] = [slot.material for slot in o.material_slots]
            for slot in o.material_slots:
                slot.material = flats[o.get(SIGN_PROP)]
    light, exposure = sc.display.shading.light, sc.view_settings.exposure
    sc.display.shading.light, sc.view_settings.exposure = "FLAT", 0.0
    try:
        render_to(path)
    finally:
        sc.display.shading.light, sc.view_settings.exposure = light, exposure
        for name, mats in saved.items():
            for slot, mat in zip(bpy.data.objects[name].material_slots, mats):
                slot.material = mat
        for mat in flats.values():
            bpy.data.materials.remove(mat)


def render_stall_extras(spec, spec_path, module, objs, root, authored_scale, model_scale, cam, yaw, aw, anchor_px,
                        out, manifest):
    """A stall's door overlays and new-ride preview (M20, D-3001, D-3007).

    Facility.cpp draws, for directions 2 and 1 (the door facing the viewer), the facade again with a bounding box at
    roof height, so a guest walking in sorts behind it: the door pass renders only the mesh objects a model tags
    `zoo_facade`. The preview is one render at `preview.modelScale` times the asset scale, facing `preview.dir`,
    aimed at the model's middle; the packager centres it in the 112 px list cell."""
    for img in manifest["images"]:
        if img["anim"] == "stall":
            module.pose(objs, "stall", 0, 1)
            yaw.rotation_euler = (0.0, 0.0, math.radians(-90.0 * img["dir"]))
            img["signMask"] = f"sign_{img['file']}"
            render_sign_mask_to(os.path.join(out, img["signMask"]))
    if manifest["facility"]:
        mesh = [o for o in bpy.data.objects if o.type == "MESH" and o.name != "marker"]
        facade = [o for o in mesh if o.get(FACADE_PROP)]
        if not facade:
            raise SystemExit(f"{spec_path}: a facility needs mesh objects tagged {FACADE_PROP} for its door overlays")
        hidden = [o for o in mesh if not o.get(FACADE_PROP)]
        for o in hidden:
            o.hide_render = True
        for d in (2, 1):
            module.pose(objs, "stall", 0, 1)
            yaw.rotation_euler = (0.0, 0.0, math.radians(-90.0 * d))
            fname = f"door_f00_d{d}.png"
            render_to(os.path.join(out, fname))
            manifest["images"].append({"file": fname, "anim": "door", "frame": 0, "dir": d, "anchorWorld": list(aw),
                                       "marker": 0, "geometry": geometry_stats(aw, anchor_px)})
        for o in hidden:
            o.hide_render = False
    preview = spec.get("preview", {})
    scale = parse_model_scale(preview.get("modelScale", 1.0), spec_path)
    d = preview.get("dir", 1)
    root.scale = tuple(c * k * p for c, k, p in zip(authored_scale, model_scale, scale))
    yaw.rotation_euler = (0.0, 0.0, math.radians(-90.0 * d))
    aim_camera(cam, (0.0, 0.0, preview.get("aimZ", 16.0) * Z_SCALE / 32.0))
    module.pose(objs, "stall", 0, 1)
    render_to(os.path.join(out, f"preview_f00_d{d}.png"))
    manifest["images"].append({"file": f"preview_f00_d{d}.png", "anim": "preview", "frame": 0, "dir": d,
                               "preview": True, "previewScale": list(scale)})
    root.scale = tuple(c * k for c, k in zip(authored_scale, model_scale))
    aim_camera(cam, (aw[0] / 32.0, aw[1] / 32.0, 0.0))


def anchor_aim(aw):
    """The camera target for anchor world point `aw` (units, z optional): the anchor projects to the image centre."""
    return (aw[0] / 32.0, aw[1] / 32.0, (aw[2] if len(aw) > 2 else 0.0) * Z_SCALE / 32.0)


def render_flatride(spec, spec_path, module, objs, root, authored_scale, model_scale, cam, aw, anchor_px, out,
                    manifest):
    """A flat ride (M22a, the carousel): the structure at each rotation frame with no riders, then each rider frame as
    the whole scene with the rider pair seated (its `base` is the structure render the engine draws under it; the
    packager keeps the difference), then one preview. The model poses itself: `structure` frame f, `riders` frame k
    (zoo_common.carousel_* place both on the same mount steps)."""
    masked = has_remap_materials()
    for f in range(zc.CAROUSEL_ROTATION_FRAMES):
        module.pose(objs, "structure", f, zc.CAROUSEL_ROTATION_FRAMES)
        fname = f"structure_f{f:02d}_d0.png"
        render_to(os.path.join(out, fname))
        manifest["images"].append({"file": fname, "anim": "structure", "frame": f, "dir": 0, "anchorWorld": list(aw),
                                   "marker": 0, "geometry": geometry_stats(aw, anchor_px)})
    for k in range(zc.CAROUSEL_RIDER_FRAMES):
        module.pose(objs, "riders", k, zc.CAROUSEL_RIDER_FRAMES)
        fname = f"riders_f{k:02d}_d0.png"
        extra = render_image(out, fname, masked)
        base = f"structure_f{zc.carousel_structure_frame_for_rider(k):02d}_d0.png"
        manifest["images"].append({"file": fname, "anim": "riders", "frame": k, "dir": 0, "anchorWorld": list(aw),
                                   "marker": 0, "base": base, "geometry": geometry_stats(aw, anchor_px), **extra})
    preview = spec.get("preview", {})
    scale = parse_model_scale(preview.get("modelScale", 1.0), spec_path)
    root.scale = tuple(c * k * p for c, k, p in zip(authored_scale, model_scale, scale))
    aim_camera(cam, (0.0, 0.0, preview.get("aimZ", 16.0) * Z_SCALE / 32.0))
    module.pose(objs, "structure", 0, zc.CAROUSEL_ROTATION_FRAMES)
    render_to(os.path.join(out, "preview_f00_d1.png"))
    manifest["images"].append({"file": "preview_f00_d1.png", "anim": "preview", "frame": 0, "dir": 1, "preview": True,
                               "previewScale": list(scale)})
    root.scale = tuple(c * k for c, k in zip(authored_scale, model_scale))
    aim_camera(cam, anchor_aim(aw))


def render_vehicle(spec, spec_path, module, objs, root, authored_scale, model_scale, cam, aw, anchor_px, out, manifest):
    """A vehicle (M22b): every car the spec names with `render` (not the reversed rear cab, which reuses the front's
    frames, D-3209) at each of the 104 slots (vehicle_kind.car_slots). The truth's `paths` give the poses: the heading
    of each yaw (vehicle_kind.measure_yaw_frame) and the measured pitch of each slope group (measure_pitch_deg). The
    model poses itself: `module.pose_vehicle(objs, car, heading_deg, pitch_deg)` points the car along `heading_deg`
    (world atan2(y, x), game axes) and tilts it nose up by `pitch_deg` (negative is nose down) about its reference
    point, the anchor (the car's engine path point, z included), and sits its wheels `zc.RAIL_TOP_BELOW_PATH` under it."""
    with open(spec["truth"], encoding="utf-8") as handle:
        paths = json.load(handle)["paths"]
    poses = vk.render_poses(paths, *vk.measure_yaw_frame(paths))
    manifest["cars"] = spec["cars"]
    manifest["pitchDeg"] = {group: vk.measure_pitch_deg(paths, pitch) for group, pitch in vk.GROUP_PITCH.items()
                            if pitch != vk.PITCH_FLAT}
    masked = has_remap_materials()
    renders = [c["render"] for c in spec["cars"] if not c.get("reversed")]
    for car in dict.fromkeys(renders):
        for index, pose in enumerate(poses):
            slot = pose.slot
            module.pose_vehicle(objs, car, pose.heading_deg, pose.pitch_deg)
            fname = f"{car}_{slot.group}_r{slot.rank}_y{slot.yaw:02d}.png"
            extra = render_image(out, fname, masked)
            manifest["images"].append({"file": fname, "anim": car, "group": slot.group, "rank": slot.rank,
                                       "yaw": slot.yaw, "frame": index, "dir": 0, "anchorWorld": list(aw),
                                       "marker": 0, "geometry": geometry_stats(aw, anchor_px), **extra})
    preview = spec.get("preview", {})
    scale = parse_model_scale(preview.get("modelScale", 1.0), spec_path)
    root.scale = tuple(c * k * p for c, k, p in zip(authored_scale, model_scale, scale))
    aim_camera(cam, (0.0, 0.0, preview.get("aimZ", 16.0) * Z_SCALE / 32.0))
    module.pose_vehicle(objs, preview.get("car", renders[0]), preview_heading(preview, poses), 0.0)
    render_to(os.path.join(out, "preview_f00_d1.png"))
    manifest["images"].append({"file": "preview_f00_d1.png", "anim": "preview", "frame": 0, "dir": 1, "preview": True,
                               "previewScale": list(scale)})
    root.scale = tuple(c * k for c, k in zip(authored_scale, model_scale))
    aim_camera(cam, anchor_aim(aw))


TILE_CUTTER = "tile_cutter"
TILE_MODIFIER = "zoo_tile_column"
CUT_REACH_BU = 8.0  # an edge tile's column reaches this far out, and every column this far up and down


def cut_to_tile_column(tile):
    """A building's slice (M24c, D-3420): every visible mesh keeps only what lies in one tile's column, by a boolean
    intersect with a box fixed to the camera (not the yawed model), so the column is the tile at that screen position
    whatever the view. An edge tile's column reaches past the footprint, so only the seams inside it cut. None clears
    the cut."""
    meshes = [o for o in bpy.data.objects if o.type == "MESH" and o.name not in ("marker", TILE_CUTTER)]
    for o in meshes:
        modifier = o.modifiers.get(TILE_MODIFIER)
        if modifier is not None:
            o.modifiers.remove(modifier)
    if tile is None:
        return
    ox, oy = zc.BUILDING_TILE_OFFSETS[tile]
    half = zc.TILE_UNITS / 2.0
    bounds = []
    for o in (ox, oy):  # the tile's corner offset from the centre tile's corner, the model origin at that tile's centre
        lo, hi = (o - half) / 32.0, (o + half) / 32.0
        bounds.append((lo if o >= 0 else -CUT_REACH_BU, hi if o <= 0 else CUT_REACH_BU))
    (x0, x1), (y0, y1) = bounds
    cutter = bpy.data.objects.get(TILE_CUTTER)
    if cutter is None:
        bpy.ops.mesh.primitive_cube_add(size=1.0)
        cutter = bpy.context.active_object
        cutter.name = TILE_CUTTER
        cutter.hide_render = True
    cutter.location = ((x0 + x1) / 2.0, (y0 + y1) / 2.0, 0.0)
    cutter.scale = (x1 - x0, y1 - y0, 2.0 * CUT_REACH_BU)
    bpy.context.view_layer.update()
    for o in meshes:
        modifier = o.modifiers.new(TILE_MODIFIER, "BOOLEAN")
        modifier.operation = "INTERSECT"
        modifier.solver = "EXACT"
        modifier.object = cutter


def render_building(spec, spec_path, module, objs, root, authored_scale, model_scale, cam, yaw, aw, anchor_px, out,
                    manifest):
    """A building (M24c, the aquarium house): for each view, the whole house and its sign mask, then the house cut to
    each tile's column (render_sprites.cut_to_tile_column), all anchored on the centre tile's top corner; then one
    preview. The packager checks the slices drawn back to front give back the whole render."""
    module.pose(objs, "building", 0, 1)
    for view in range(zc.BUILDING_VIEWS):
        yaw.rotation_euler = (0.0, 0.0, math.radians(-90.0 * view))
        cut_to_tile_column(None)
        whole = f"whole_v{view}.png"
        render_to(os.path.join(out, whole))
        sign = f"sign_{whole}"
        render_sign_mask_to(os.path.join(out, sign))
        manifest["images"].append({"file": whole, "anim": "whole", "frame": 0, "dir": view, "anchorWorld": list(aw),
                                   "signMask": sign, "geometry": geometry_stats(aw, anchor_px)})
        for tile in range(zc.BUILDING_TILES):
            cut_to_tile_column(tile)
            fname = f"slice_v{view}_t{tile}.png"
            render_to(os.path.join(out, fname))
            manifest["images"].append({"file": fname, "anim": "slice", "frame": 0, "dir": view, "tile": tile,
                                       "anchorWorld": list(aw)})
    cut_to_tile_column(None)
    preview = spec.get("preview", {})
    scale = parse_model_scale(preview.get("modelScale", 1.0), spec_path)
    root.scale = tuple(c * k * p for c, k, p in zip(authored_scale, model_scale, scale))
    yaw.rotation_euler = (0.0, 0.0, math.radians(-90.0 * preview.get("dir", 0)))
    aim_camera(cam, (0.0, 0.0, preview.get("aimZ", 16.0) * Z_SCALE / 32.0))
    render_to(os.path.join(out, "preview.png"))
    manifest["images"].append({"file": "preview.png", "anim": "preview", "frame": 0, "dir": preview.get("dir", 0),
                               "preview": True, "previewScale": list(scale)})
    root.scale = tuple(c * k for c, k in zip(authored_scale, model_scale))
    aim_camera(cam, anchor_aim(aw))


def icon_camera(cell, elevation_deg, azimuth_deg):
    """An orthographic camera for one window icon (M24b): the cell's resolution, looking from `elevation_deg` above the
    horizon at azimuth `azimuth_deg` (the game's own view is 135), with no z squash: an icon is a picture, not a
    world sprite."""
    sc = bpy.context.scene
    sc.render.resolution_x, sc.render.resolution_y = cell
    cam = sc.camera
    el, az = math.radians(elevation_deg), math.radians(azimuth_deg)
    cam.rotation_euler = (math.radians(90.0) - el, 0.0, az)
    return cam


def fit_icon_camera(cam, meshes, cell, margin_px):
    """Centre the camera on the visible meshes and scale it so they fill the cell less `margin_px` on every side (the
    packager's outline goes there)."""
    bpy.context.view_layer.update()
    depsgraph = bpy.context.evaluated_depsgraph_get()
    rot = cam.rotation_euler.to_matrix()
    inv = rot.inverted()
    pts = []
    for o in meshes:
        evaluated = o.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        mw = evaluated.matrix_world
        pts += [inv @ (mw @ v.co) for v in mesh.vertices]
        evaluated.to_mesh_clear()
    x0, x1 = min(p.x for p in pts), max(p.x for p in pts)
    y0, y1 = min(p.y for p in pts), max(p.y for p in pts)
    z_near = max(p.z for p in pts)
    w, h = cell
    # Blender fits ortho_scale to the larger render side.
    scale = max((x1 - x0) / (w - 2 * margin_px) * max(w, h), (y1 - y0) / (h - 2 * margin_px) * max(w, h))
    cam.data.ortho_scale = scale
    centre = rot @ type(pts[0])(((x0 + x1) / 2.0, (y0 + y1) / 2.0, z_near + 10.0))
    cam.location = centre
    cam.data.clip_start, cam.data.clip_end = 0.01, 10.0 + (z_near - min(p.z for p in pts)) + 10.0


ICON_MARGIN_PX = 1


def render_icons(spec, module, objs, out, manifest):
    """Window icons (M24b, D-3419): each of the model's icons (module.icons()) alone, at its own cell size and camera,
    fitted to fill the cell less a 1 px margin. The packager quantises each to its ramps, outlines it and merges it into
    its target object (package_parkobj.package_icons)."""
    cam = make_camera(tuple(spec["renderSize"]))
    for index, icon in enumerate(module.icons()):
        module.pose(objs, icon.name, 0, 1)
        icon_camera(icon.cell, icon.elevation, icon.azimuth)
        fit_icon_camera(cam, module.icon_objects(objs, icon.name), icon.cell, ICON_MARGIN_PX)
        fname = f"icon_{icon.name}.png"
        render_to(os.path.join(out, fname))
        manifest["images"].append({"file": fname, "anim": icon.name, "frame": index, "dir": 0, "icon": True,
                                   "cell": list(icon.cell), "target": icon.target, "slot": icon.slot,
                                   "group": icon.group, "rampAllowlist": list(icon.ramps)})


def preview_heading(preview, poses):
    """The heading the new-ride preview shows the car at: the spec's `yaw` (an engine yaw, default 4), as posed."""
    yaw = preview.get("yaw", 4)
    return next(p.heading_deg for p in poses if p.slot.group == "slopeFlat" and p.slot.yaw == yaw)


def run_asset(spec_path, out):
    spec = json.load(open(spec_path))
    name = spec["asset"]
    size = tuple(spec["renderSize"])
    anchor_px = (size[0] // 2, size[1] // 2)
    tiles = tuple(spec.get("footprintTiles", (1, 1)))
    module = importlib.import_module(f"models.{name}")
    objs = load_model_objects()
    root = objs["MODEL"]
    # Per-asset size (D-1601, D-1602): the camera is locked to the game projection, so an asset is sized by scaling
    # its model about the model origin (feet stay on z=0). A number scales uniformly; [sx, sy, sz] lets a wall keep
    # its tile-edge length and change only its height. The .blend keeps the authored size.
    model_scale = parse_model_scale(spec.get("modelScale", 1.0), spec_path)
    authored_scale = tuple(root.scale)
    root.scale = tuple(c * k for c, k in zip(authored_scale, model_scale))
    exposure = spec.get("exposure", 0.0)
    if isinstance(exposure, bool) or not isinstance(exposure, (int, float)) or not 0.0 <= exposure <= 2.0:
        raise SystemExit(f"{spec_path}: exposure must be a number of stops in [0, 2], got {exposure!r}")
    sc = setup_scene(size, flat=False, exposure=float(exposure))
    # Stalls (M20) render without Blender's 8-bit output dither: on a large flat face whose colour falls between two
    # palette entries the dither noise speckles the face after quantising. Older assets keep their renders.
    if spec["kind"] in ("stall", "flatride", "vehicle", "icon", "building"):
        sc.render.dither_intensity = 0.0
    if spec["kind"] == "icon":
        os.makedirs(out, exist_ok=True)
        manifest = {"asset": name, "kind": "icon", "renderSize": list(size), "anchorPx": [0, 0],
                    "footprintTiles": [1, 1], "images": [], "markers": []}
        render_icons(spec, module, objs, out, manifest)
        with open(os.path.join(out, "manifest.json"), "w") as fh:
            json.dump(manifest, fh, indent=2)
        print(f"rendered {len(manifest['images'])} icons for {name}")
        return
    cam = make_camera(size)
    zs, yaw = build_rig(root)
    os.makedirs(out, exist_ok=True)
    manifest = {"asset": name, "kind": spec["kind"], "renderSize": list(size), "anchorPx": list(anchor_px),
                "footprintTiles": list(tiles), "images": [], "markers": []}
    manifest["modelScale"] = list(model_scale)
    if "centroidStepMax" in spec:
        manifest["centroidStepMax"] = spec["centroidStepMax"]  # per-animation override of the verifier frame-step limit
    if "paintOffset" in spec:
        manifest["paintOffset"] = spec["paintOffset"]  # engine tile-local paint offset the anchor mirrors
    if spec["kind"] == "stall":
        manifest["facility"] = bool(spec.get("facility", False))  # toilets and first aid (Facility.cpp)
        manifest["paintOffset"] = [0, 0]  # Shop.cpp / Facility.cpp paint at the tile's own origin, offset (0, 0)
    if "rampAllowlist" in spec:
        manifest["rampAllowlist"] = spec["rampAllowlist"]  # palette ramps the quantiser may use (M14, D-2403)
    model_objs = [o for o in bpy.data.objects if o.name not in ("ZSCALE", "YAW", "zoo_cam")]

    # footprint-marker pass: only the marker visible, per view
    marker = make_marker(tiles)
    marker.parent = zs
    for o in model_objs:
        o.hide_render = True
    marker.hide_render = False
    anchors = {a["name"]: a for a in spec.get("variants", [])} if spec["kind"] == "wall" else {}
    marker_anchor_worlds = [tuple(spec.get("anchorWorld", (0, 0, 0)))] if not anchors else [
        (*zc.tile_local_to_centered(*a["anchorTile"]), 0.0) for a in anchors.values()]
    for mi, aw in enumerate(marker_anchor_worlds):
        aim_camera(cam, anchor_aim(aw))
        fname = f"marker_{mi}.png"
        render_to(os.path.join(out, fname))
        manifest["markers"].append({"file": fname, "anchorWorld": list(aw)})
    marker.hide_render = True
    for o in model_objs:
        o.hide_render = False

    # sprite passes
    if spec["kind"] == "wall":
        from models import wall_helpers  # the sloped variants' ground (M25b)
        for vi, (vname, v) in enumerate(anchors.items()):
            aw = (*zc.tile_local_to_centered(*v["anchorTile"]), 0.0)
            aim_camera(cam, (aw[0] / 32.0, aw[1] / 32.0, 0.0))
            module.pose(objs, vname, 0, 1)
            fname = f"{vname}.png"
            extra = render_image(out, fname, has_remap_materials())
            if spec.get("signMask"):
                # a wall with a sign (M23b encounter kiosk): where its glyph and field land, for kiosk_guards.py
                extra["signMask"] = f"sign_{fname}"
                render_sign_mask_to(os.path.join(out, extra["signMask"]))
            manifest["images"].append({"file": fname, "anim": vname, "frame": 0, "dir": 0,
                                       "anchorWorld": list(aw), "marker": vi,
                                       "geometry": geometry_stats(aw, anchor_px, wall_helpers.ground_under(vname)),
                                       **extra})
    elif spec["kind"] == "flatride":
        aw = tuple(spec.get("anchorWorld", (0, 0, 0)))
        aim_camera(cam, anchor_aim(aw))
        render_flatride(spec, spec_path, module, objs, root, authored_scale, model_scale, cam, aw, anchor_px, out,
                        manifest)
    elif spec["kind"] == "building":
        aw = tuple(spec.get("anchorWorld", (0, 0, 0)))
        aim_camera(cam, anchor_aim(aw))
        render_building(spec, spec_path, module, objs, root, authored_scale, model_scale, cam, yaw, aw, anchor_px, out,
                        manifest)
    elif spec["kind"] == "vehicle":
        aw = tuple(spec.get("anchorWorld", (0, 0, 0)))
        aim_camera(cam, anchor_aim(aw))
        render_vehicle(spec, spec_path, module, objs, root, authored_scale, model_scale, cam, aw, anchor_px, out,
                       manifest)
    else:
        aw = tuple(spec.get("anchorWorld", (0, 0, 0)))
        aim_camera(cam, anchor_aim(aw))
        render_animations(spec, module, objs, yaw, aw, anchor_px, out, manifest, prefix="")
        if spec["kind"] == "stall":
            render_stall_extras(spec, spec_path, module, objs, root, authored_scale, model_scale, cam, yaw, aw,
                                anchor_px, out, manifest)
        # Juveniles (M9, D-1907): the same animations and frames again at the authored juvenile size, named
        # `juvenile_<anim>`, packaged after the adult set.
        juvenile = spec.get("juvenile")
        if juvenile is not None:
            if spec["kind"] != "animal":
                raise SystemExit(f"{spec_path}: only animals have a juvenile set")
            juvenile_scale = parse_model_scale(juvenile.get("modelScale"), spec_path)
            root.scale = tuple(c * k for c, k in zip(authored_scale, juvenile_scale))
            # Baby proportions (M10, D-2007): a model may reshape itself for its juvenile set, e.g. a bigger head.
            if hasattr(module, "juvenile"):
                module.juvenile(objs)
            manifest["juvenileModelScale"] = list(juvenile_scale)
            render_animations(spec, module, objs, yaw, aw, anchor_px, out, manifest, prefix=JUVENILE_PREFIX)
    manifest["zScale"] = Z_SCALE
    with open(os.path.join(out, "manifest.json"), "w") as fh:
        json.dump(manifest, fh, indent=2)
    print(f"rendered {len(manifest['images'])} images for {name}")


def main():
    args = parse_args()
    if args.calibrate:
        run_calibration(args.out)
    else:
        run_asset(args.spec, args.out)


main()
