# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).
"""In-betweening for the agent tools (not tools themselves): blending two poses for a breakdown, finding the key poses, and
reviewing the motion between key poses for what in-betweens fix: paths in a straight line, every body part moving at once, even
spacing, one-frame pops, planted feet sliding, feet through the floor and limbs stretched past their length."""

import math

import unreal

from animbench_toolset import common
from animbench_toolset.common import LIBRARY

# The body parts whose motion is reviewed, and the ones that should travel on arcs.
PARTS = ("pelvis", "chest", "head", "hand_l", "hand_r", "ankle_l", "ankle_r")
ARC_PARTS = ("head", "hand_l", "hand_r", "ankle_l", "ankle_r")
MAX_FRAMES = 300


# ---- Blending ---------------------------------------------------------------------------------------------------------------------

def slerp(a, b, t):
    """Quaternion a to b at t (t outside 0..1 goes past them, for an overshoot)."""
    bx, by, bz, bw = b.x, b.y, b.z, b.w
    dot = a.x * bx + a.y * by + a.z * bz + a.w * bw
    if dot < 0.0:
        bx, by, bz, bw, dot = -bx, -by, -bz, -bw, -dot
    if dot > 0.9995:
        wa, wb = 1.0 - t, t
    else:
        theta = math.acos(min(1.0, dot))
        s = math.sin(theta)
        wa, wb = math.sin((1.0 - t) * theta) / s, math.sin(t * theta) / s
    x, y, z, w = wa * a.x + wb * bx, wa * a.y + wb * by, wa * a.z + wb * bz, wa * a.w + wb * bw
    length = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
    return unreal.Quat(x / length, y / length, z / length, w / length)


def _lerp(a, b, t):
    return unreal.Vector(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t)


def blend_transform(a, b, t):
    """Transform a to b at t: location and scale in a straight line, rotation the short way round."""
    return unreal.Transform(_lerp(a.translation, b.translation, t), slerp(a.rotation, b.rotation, t).rotator(), _lerp(a.scale3d, b.scale3d, t))


# ---- Layers and key poses -----------------------------------------------------------------------------------------------------

def key_layer(sequence, role):
    """The layer new keys go to (an unreal.AnimBenchLayerInfo), or None."""
    return next((l for l in LIBRARY.get_layers(sequence, role or "") if l.keys_go_here), None)


def key_poses_between(sequence, role, start, end):
    """The key poses from start to end: an in-betweens layer's when keys go to one, else every frame a layer that is on keys (and
    start and end)."""
    layers = list(LIBRARY.get_layers(sequence, role or ""))
    target = next((l for l in layers if l.keys_go_here), None)
    if target is not None and list(target.key_poses):
        frames = set(target.key_poses)
    else:
        frames = set()
        for layer in layers:
            if layer.on:
                frames.update(layer.frames)
    frames = {f for f in frames if start <= f <= end}
    frames.update((start, end))
    return sorted(frames)


def review_range(sequence, role, start, end):
    """start and end for review_motion: as given, else the in-betweens layer's key poses, else the playback range."""
    if start >= 0 and end >= 0:
        return start, end
    target = key_layer(sequence, role)
    if target is not None and list(target.key_poses):
        return min(target.key_poses), max(target.key_poses)
    first, last, _ = LIBRARY.get_playback_range(sequence) or (0, 0, 0.0)
    return (start if start >= 0 else first), (end if end >= 0 else last)


# ---- Review -------------------------------------------------------------------------------------------------------------------

def _distance_to_line(point, a, b):
    line = b - a
    length = line.length()
    if length < 1e-3:
        return (point - a).length()
    along = (point - a).dot(line) / (length * length)
    closest = a + unreal.Vector(line.x * along, line.y * along, line.z * along)
    return (point - closest).length()


def _limb_length(body, a, b, c):
    keys = [body.landmarks.get(k) for k in (a, b, c)]
    if not all(keys):
        return None
    rest = [body.rest[k].translation for k in keys]
    return (rest[0] - rest[1]).length() + (rest[1] - rest[2]).length()


def _runs(frames):
    """[3, 4, 5, 9] -> [[3, 5], [9, 9]]."""
    runs = []
    for frame in frames:
        if runs and frame == runs[-1][1] + 1:
            runs[-1][1] = frame
        else:
            runs.append([frame, frame])
    return runs


def review(body, sequence, role, start, end, key_poses):
    """What the motion does between the key poses, and what an in-betweener would fix (JSON-ready dict)."""
    if end - start < 2:
        raise ValueError("Review a range of at least 3 frames (from %d to %d is too short)." % (start, end))
    if end - start + 1 > MAX_FRAMES:
        raise ValueError("Review at most %d frames at a time (from %d to %d is %d)." % (MAX_FRAMES, start, end, end - start + 1))
    _, _, fps = LIBRARY.get_playback_range(sequence) or (0, 0, 30.0)
    fps = fps or 30.0
    parts = [p for p in PARTS if p in body.landmarks]
    extra = [k for k in ("hip_l", "hip_r", "knee_l", "knee_r", "shoulder_l", "shoulder_r", "elbow_l", "elbow_r", "toes_l", "toes_r")
             if k in body.landmarks]
    bones = sorted({body.landmarks[k] for k in parts + extra})
    frames = list(range(start, end + 1))
    at = {f: body.bones_at(f, bones) for f in frames}

    def where(frame, key):
        return at[frame][body.landmarks[key]].translation

    out = {"range": [start, end], "frame_rate": fps, "key_poses": key_poses, "gaps": [], "problems": []}

    # Between each pair of key poses: how each body part travels.
    for a, b in zip(key_poses, key_poses[1:]):
        if b - a < 2:
            continue
        gap = {"from": a, "to": b, "frames_between": b - a - 1, "moving": {}, "notes": []}
        peaks = {}
        part_steps = {}
        for part in parts:
            path = [where(f, part) for f in range(a, b + 1)]
            steps = [(q - p).length() for p, q in zip(path, path[1:])]
            travel = sum(steps)
            if travel < 2.0:
                continue
            chord = (path[-1] - path[0]).length()
            arc = max(_distance_to_line(p, path[0], path[-1]) for p in path)
            fastest = max(range(len(steps)), key=lambda i: steps[i])
            peaks[part] = (a + fastest, travel)
            part_steps[part] = steps
            gap["moving"][part] = {"cm": round(travel, 1), "start_to_end_cm": round(chord, 1), "arc_cm": round(arc, 1),
                                   "fastest_from_frame": a + fastest, "top_speed_cm_per_s": round(steps[fastest] * fps)}
            if part in ARC_PARTS and chord >= 10.0 and arc < 0.05 * chord:
                gap["notes"].append("%s moves in a straight line (%.0f cm, %.1f cm off the line): limbs and the head travel on arcs; "
                                    "key a breakdown off the line." % (part, chord, arc))
        if b - a >= 6 and peaks:
            most = max(peaks, key=lambda k: peaks[k][1])
            steps = part_steps[most]
            if peaks[most][1] >= 5.0 and min(steps) > 0.7 * max(steps):
                gap["notes"].append("%s moves at an even speed from %d to %d: ease out of %d and into %d (slower near the key poses), "
                                    "unless it should keep going through them." % (most, a, b, a, b))
        big = {p: v for p, v in peaks.items() if v[1] >= 5.0}
        if len(big) >= 3:
            fastest_frames = [v[0] for v in big.values()]
            if max(fastest_frames) - min(fastest_frames) <= 1:
                gap["notes"].append("%s all move fastest at frame %d: nothing leads or follows. Let the part that drives the motion "
                                    "lead and the others (head, hands) arrive 1 to 4 frames later and settle." % (", ".join(sorted(big)), fastest_frames[0]))
        out["gaps"].append(gap)

    # Pops: one step much faster than the steps around it.
    for part in parts:
        steps = [(where(f + 1, part) - where(f, part)).length() for f in frames[:-1]]
        for i in range(1, len(steps) - 1):
            around = max(steps[i - 1], steps[i + 1])
            if steps[i] * fps > 60.0 and steps[i] > 2.5 * max(around, 0.2):
                out["problems"].append({"pop": part, "from_frame": frames[i], "cm": round(steps[i], 1),
                                        "hint": "a jump from one frame to the next; smooth the keys around it"})

    # Feet: planted feet that slide, feet through the floor.
    for side in "lr":
        ankle = body.landmarks.get("ankle_" + side)
        if not ankle:
            continue
        foot_keys = [k for k in ("ankle_" + side, "toes_" + side) if k in body.landmarks]
        rest_z = {k: body.rest[body.landmarks[k]].translation.z for k in foot_keys}
        lift = {f: min(where(f, k).z - rest_z[k] for k in foot_keys) for f in frames}
        tip = "toes_" + side if "toes_" + side in body.landmarks else "ankle_" + side
        sliding = []
        for f in frames[:-1]:
            if lift[f] < 2.0 and lift[f + 1] < 2.0:
                move = where(f + 1, tip) - where(f, tip)
                if unreal.Vector(move.x, move.y, 0.0).length() > 0.5:
                    sliding.append(f)
        for first, last in _runs(sliding):
            moved = where(last + 1, tip) - where(first, tip)
            out["problems"].append({"planted_foot_slides": side, "frames": [first, last + 1], "cm": round(unreal.Vector(moved.x, moved.y, 0.0).length(), 1),
                                    "hint": "key the foot's control with the same place on these frames, or lift it if it should step"})
        for first, last in _runs([f for f in frames if lift[f] < -2.0]):
            out["problems"].append({"foot_through_floor": side, "frames": [first, last], "cm": round(min(lift[f] for f in range(first, last + 1)), 1)})

    # Limbs stretched past their length (an IK limb pops straight).
    for side in "lr":
        for limb, (a, b, c) in (("leg", ("hip", "knee", "ankle")), ("arm", ("shoulder", "elbow", "hand"))):
            keys = [k + "_" + side for k in (a, b, c)]
            length = _limb_length(body, *keys)
            if not length:
                continue
            stretched = [f for f in frames if (where(f, keys[0]) - where(f, keys[2])).length() > length * 1.002]
            for first, last in _runs(stretched):
                out["problems"].append({"stretched": "%s_%s" % (limb, side), "frames": [first, last],
                                        "hint": "the %s reaches past its length: bring the %s closer or move the body toward it" % (limb, c)})

    notes = sum(len(g["notes"]) for g in out["gaps"])
    out["summary"] = "%d key poses, %d gaps to fill, %d notes, %d problems" % (len(key_poses), len(out["gaps"]), notes, len(out["problems"]))
    return out
