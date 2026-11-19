"""The `vehicle` pipeline kind's engine facts (M22b, D-3209): which image goes in which slot, the pitch each slope
group draws, and the heading each yaw faces. Dependency-free (stdlib only), so Blender's bundled Python, the packager,
the guards and the tests share one table.

A car's images follow the sprite groups in SpriteGroupType order (RideObject.cpp:295-329); a group holds
`rotations x ranks` images, rank-major then yaw-minor (CarEntry.cpp getSpriteOffset:
`(spriteByYaw + rotations * rank) * baseNumFrames + groupImageId`):

    slopeFlat   32 rotations x 1 rank        yaw 0..31
    slopes12     4 rotations x 2 ranks       yaw 0, 8, 16, 24 (YawToPrecision shifts by 3); rank 0 up, rank 1 down
    slopes25    32 rotations x 2 ranks       yaw 0..31

= 104 images a car, written as the new-style `spriteGroups` object (RideObject.cpp:927-941: the value is the rotation
count, a power of two). Rank 0 is pitched up: VehiclePitchUp12Unbanked and VehiclePitchUp25Unbanked read rank 0, the
Down variants rank 1 (VehiclePaint.cpp).

The rear cab draws no renders of its own (D-3209): turned half a revolution it faces the other way, and a car climbing
one way is descending the other, so its image at (group, rank, yaw) is the front cab's at (group, 1 - rank, yaw + 16).

Pitch angles are measured from the paint truth's `paths` (the engine's own subposition data), never taken as the
nominal 25 degrees (the monorail's "up25" climbs 16 z per 32 units).
"""
import math
from typing import NamedTuple

YAWS = 32  # sprite_direction resolution (Yaw.hpp kBaseRotation)
YAW_DEGREES = 360.0 / YAWS
PREVIEW_SLOTS = 3

# VehiclePitch values (ride/Angles.h) as the truth's paths record them
PITCH_FLAT, PITCH_UP12, PITCH_UP25 = 0, 1, 2

# group name (SpriteGroupType) -> (rotation count, ranks); the JSON value is the rotation count
GROUPS = (("slopeFlat", YAWS, 1), ("slopes12", 4, 2), ("slopes25", YAWS, 2))
SPRITE_GROUPS = {name: rotations for name, rotations, _ in GROUPS}
GROUP_PITCH = {"slopeFlat": PITCH_FLAT, "slopes12": PITCH_UP12, "slopes25": PITCH_UP25}

# a measured heading may differ from the line through a run's ends by this much (degrees)
YAW_FRAME_TOLERANCE_DEG = 3.0
# Path points are whole units, so a run's end-to-end heading is off by up to atan(1 / length): only runs at least
# 1 / tan(3 degrees) = 19.1 units long can fit within the tolerance. A curve's per-yaw runs are a few units long and
# do not count; straight pieces run a whole tile (31 units).
MIN_RUN_UNITS = 20.0


class Slot(NamedTuple):
    """One image of a car: its sprite group, rank (0 up, 1 down; flat has only 0) and the engine yaw it shows."""
    group: str
    rank: int
    yaw: int


class Pose(NamedTuple):
    """How a model poses for one slot: heading in world degrees (atan2(y, x)) and pitch in degrees (positive nose up),
    both in game units, where one z unit is as long as one xy unit (the slope is rise over run on the path)."""
    slot: Slot
    heading_deg: float
    pitch_deg: float


def car_slots():
    """The 104 slots of a car in packaged order."""
    return [Slot(name, rank, i * (YAWS // rotations))
            for name, rotations, ranks in GROUPS for rank in range(ranks) for i in range(rotations)]


def rear_slot(slot):
    """The front-cab slot whose render the rear cab shows in `slot` (an involution)."""
    return Slot(slot.group, (1 - slot.rank) if slot.group != "slopeFlat" else 0, (slot.yaw + YAWS // 2) % YAWS)


def _climb(path, index):
    """Rise over run of the segment leaving point `index`, or None when it has no run or no successor."""
    if index + 1 >= len(path):
        return None
    (x0, y0, z0), (x1, y1, z1) = path[index][:3], path[index + 1][:3]
    run = math.hypot(x1 - x0, y1 - y0)
    return None if run == 0 else (z1 - z0) / run


def measure_pitch_deg(paths, pitch):
    """The mean climb, in degrees, of the segments that leave a path point at engine pitch value `pitch`.

    `paths` is the truth's `paths` ({"<piece>/<direction>": [[x, y, z, yaw, pitch], ...]}). Raises ValueError when no
    segment leaves a point of that pitch."""
    climbs = [c for path in paths.values() for i, point in enumerate(path) if point[4] == pitch
              for c in (_climb(path, i),) if c is not None]
    if not climbs:
        raise ValueError(f"no path segment leaves a point at pitch {pitch}")
    return math.degrees(math.atan(sum(climbs) / len(climbs)))


def _circular_mean_deg(angles):
    return math.degrees(math.atan2(sum(math.sin(math.radians(a)) for a in angles),
                                   sum(math.cos(math.radians(a)) for a in angles)))


def _angle_gap_deg(a, b):
    return abs((a - b + 180.0) % 360.0 - 180.0)


def _straight_runs(paths):
    """[(yaw, heading in degrees)] for each flat run of consecutive path points sharing a yaw, from its first point to
    its last, when the run is at least MIN_RUN_UNITS long."""
    runs = []
    for path in paths.values():
        run = []
        for point in path + [None]:
            if run and (point is None or point[3] != run[0][3] or point[4] != PITCH_FLAT):
                (x0, y0), (x1, y1) = run[0][:2], run[-1][:2]
                if math.hypot(x1 - x0, y1 - y0) >= MIN_RUN_UNITS:
                    runs.append((run[0][3], math.degrees(math.atan2(y1 - y0, x1 - x0))))
                run = []
            if point is not None and point[4] == PITCH_FLAT:
                run.append(point)
    return runs


def measure_yaw_frame(paths):
    """(heading of yaw 0 in degrees, turning sense +1 or -1) such that heading = yaw0 + sense * 11.25 * yaw.

    Fitted to the flat, straight runs of the truth's paths. Raises ValueError when the runs fit neither sense, or fit
    both (one yaw, or yaws a half turn apart, cannot tell them apart)."""
    runs = _straight_runs(paths)
    fits = []
    for sense in (1, -1):
        offsets = [heading - sense * YAW_DEGREES * yaw for yaw, heading in runs]
        if not offsets:
            break
        yaw0 = _circular_mean_deg(offsets)
        if all(_angle_gap_deg(o, yaw0) <= YAW_FRAME_TOLERANCE_DEG for o in offsets):
            fits.append((yaw0, sense))
    if len(fits) != 1:
        raise ValueError(f"the flat straight runs of the paths fit {len(fits)} yaw frames, not exactly one")
    return fits[0]


def render_poses(paths, yaw0_deg, yaw_sign):
    """A Pose for every slot of a car, in packaged order: headings from the yaw frame, pitches measured from `paths`
    (down is the measured climb mirrored, which is also what the rear cab's mapping assumes)."""
    measured = {group: (0.0 if pitch == PITCH_FLAT else measure_pitch_deg(paths, pitch))
                for group, pitch in GROUP_PITCH.items()}
    return [Pose(slot, yaw0_deg + yaw_sign * YAW_DEGREES * slot.yaw,
                 measured[slot.group] * (1 if slot.rank == 0 else -1)) for slot in car_slots()]


def packaged_images(manifest):
    """The manifest images in packaged order: three preview slots (one preview render fills them all), then each
    car's 104 images. A car entry `{"render": name}` uses its own renders, `{"render": name, "reversed": true}` the
    front cab's mapped by `rear_slot`. Raises ValueError for a missing render."""
    previews = [img for img in manifest["images"] if img["anim"] == "preview"]
    if len(previews) != 1:
        raise ValueError(f"{manifest['asset']}: a vehicle has exactly one preview render, found {len(previews)}")
    by_slot = {(img["anim"], Slot(img["group"], img["rank"], img["yaw"])): img
               for img in manifest["images"] if img["anim"] != "preview"}
    out = [previews[0]] * PREVIEW_SLOTS
    for car in manifest["cars"]:
        for slot in car_slots():
            source = rear_slot(slot) if car.get("reversed") else slot
            img = by_slot.get((car["render"], source))
            if img is None:
                raise ValueError(f"{manifest['asset']}: no render {car['render']} {source}")
            out.append(img)
    return out
