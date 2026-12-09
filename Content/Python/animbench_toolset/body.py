# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).
"""The character's body for the motion tools (not tools themselves): its axes (forward, left, up), its landmarks (pelvis, hands,
feet...) found from bone names, and conversion between body terms and the values a rig's controls take."""

import math

import unreal

from animbench_toolset import common
from animbench_toolset.common import LIBRARY

# Landmark, candidate bone names (lower case, letters and digits only), and whether there is one per side.
LANDMARKS = [
    ("pelvis", ["pelvis", "hips", "hip"], False),
    ("chest", ["spine05", "spine04", "spine03", "chest", "upperchest", "spine2"], False),
    ("neck", ["neck01", "neck"], False),
    ("head", ["head"], False),
    ("shoulder", ["upperarm", "arm"], True),
    ("elbow", ["lowerarm", "forearm"], True),
    ("hand", ["hand"], True),
    ("hip", ["thigh", "upleg", "upperleg"], True),
    ("knee", ["calf", "leg", "lowerleg", "shin"], True),
    ("ankle", ["foot"], True),
    ("toes", ["ball", "toebase", "toe"], True),
]
SIDES = {"l": ("l", "left"), "r": ("r", "right")}
BASIC_FK_SUFFIX = "_CONTROL"


def _normalized(name):
    text = str(name).split(":")[-1].lower()
    return "".join(ch for ch in text if ch.isalnum())


def find_landmarks(bone_names):
    """Landmark key (pelvis, hand_l, ankle_r...) -> bone name, for the landmarks this skeleton has."""
    by_normalized = {}
    for name in bone_names:
        by_normalized.setdefault(_normalized(name), str(name))
    found = {}
    for key, candidates, sided in LANDMARKS:
        if not sided:
            for candidate in candidates:
                if candidate in by_normalized:
                    found[key] = by_normalized[candidate]
                    break
            continue
        for side, tokens in SIDES.items():
            for candidate in candidates:
                forms = [candidate + t for t in tokens] + [t + candidate for t in tokens]
                match = next((by_normalized[f] for f in forms if f in by_normalized), None)
                if match:
                    found["%s_%s" % (key, side)] = match
                    break
    return found


def _horizontal(vector):
    flat = unreal.Vector(vector.x, vector.y, 0.0)
    return flat.normal() if flat.length() > 1e-3 else None


def _scaled(vector, factor):
    return unreal.Vector(vector.x * factor, vector.y * factor, vector.z * factor)


def _axis_quat(axis, degrees):
    half = math.radians(degrees) * 0.5
    s = math.sin(half)
    return unreal.Quat(axis.x * s, axis.y * s, axis.z * s, math.cos(half))


class Body:
    """A character of an AnimBench Sequence, in body terms. Built from the mesh's reference pose, so the axes are the character's own
    (its facing before any animation) and stay the same at every frame."""

    def __init__(self, sequence, role=""):
        self.sequence = sequence
        self.role = role or ""
        common.start()
        reference = LIBRARY.get_bone_transforms(sequence, [], -1, True, self.role)
        if not reference:
            common.fail("Could not read the character's skeleton")
        self.parents = {str(b.name): (str(b.parent) if str(b.parent) != "None" else None) for b in reference}
        self.rest = {str(b.name): b.transform for b in reference}
        self.landmarks = find_landmarks(list(self.rest))
        self.fk_rig = LIBRARY.get_control_rig(sequence, self.role) is None

        def rest_location(key):
            bone = self.landmarks.get(key)
            return self.rest[bone].translation if bone else None

        self.up = unreal.Vector(0.0, 0.0, 1.0)
        left = None
        for a, b in (("hip_l", "hip_r"), ("shoulder_l", "shoulder_r"), ("hand_l", "hand_r"), ("ankle_l", "ankle_r")):
            if rest_location(a) is not None and rest_location(b) is not None:
                left = _horizontal(rest_location(a) - rest_location(b))
                if left:
                    break
        forward = None
        toes = [(rest_location("toes_" + s), rest_location("ankle_" + s)) for s in "lr"]
        toes = [t - a for t, a in toes if t is not None and a is not None]
        if toes:
            total = toes[0]
            for t in toes[1:]:
                total = total + t
            forward = _horizontal(total)
        if forward is None and left is not None:
            forward = self.up.cross(left)
        if forward is None:
            forward = unreal.Vector(0.0, 1.0, 0.0)  # Unreal mannequins face +Y.
        if left is None:
            left = forward.cross(self.up)
        # Square left to forward (the hips can be a little ahead of or behind each other).
        left = (left - _scaled(forward, left.dot(forward))).normal()
        self.forward = forward
        self.left = left

        # Positive bend tips the top forward, positive lean tips it to the character's left, positive twist turns it to the left.
        self._signs = {
            "bend": 1.0 if _axis_quat(self.left, 90.0).rotate_vector(self.up).dot(self.forward) > 0 else -1.0,
            "lean": 1.0 if _axis_quat(self.forward, 90.0).rotate_vector(self.up).dot(self.left) > 0 else -1.0,
            "twist": 1.0 if _axis_quat(self.up, 90.0).rotate_vector(self.forward).dot(self.left) > 0 else -1.0,
        }

    # ---- Conversions -------------------------------------------------------------------------------------------------------------

    def to_body(self, vector):
        """[forward, left, up] of a vector in the mesh's space."""
        return common.rounded([vector.dot(self.forward), vector.dot(self.left), vector.dot(self.up)], 1)

    def from_body(self, values, what="a position"):
        if not isinstance(values, (list, tuple)) or len(values) != 3:
            raise ValueError("%s must be [forward, left, up] in centimetres, got %r" % (what, values))
        f, l, u = [float(v) for v in values]
        return _scaled(self.forward, f) + _scaled(self.left, l) + _scaled(self.up, u)

    def turn_quat(self, turn):
        """The rotation for {"bend": deg, "lean": deg, "twist": deg} about the character's axes (bend first, then lean, then twist)."""
        if not isinstance(turn, dict) or not turn or set(turn) - {"bend", "lean", "twist"}:
            raise ValueError('turn must be an object with any of "bend", "lean" and "twist" in degrees, got %r' % (turn,))
        result = unreal.Quat(0.0, 0.0, 0.0, 1.0)
        for key, axis in (("bend", self.left), ("lean", self.forward), ("twist", self.up)):
            degrees = float(turn.get(key, 0.0))
            if degrees:
                result = _axis_quat(axis, degrees * self._signs[key]) * result
        return result

    def yaw_of(self, direction):
        """How far a horizontal direction is turned from forward, in degrees; positive is to the character's left."""
        return round(math.degrees(math.atan2(direction.dot(self.left), direction.dot(self.forward))), 1)

    # ---- Bones and controls ------------------------------------------------------------------------------------------------------

    def bones_at(self, frame, names=None):
        """Bone name -> transform in the mesh's space at a frame, with the base animation and keys applied."""
        common.start()
        bones = LIBRARY.get_bone_transforms(self.sequence, [unreal.Name(n) for n in (names or [])], frame, False, self.role)
        if not bones:
            common.fail("Could not read the character's bones at frame %d" % frame)
        return {str(b.name): b.transform for b in bones}

    def control_bone(self, control):
        """The bone a Basic FK rig control drives."""
        return control[:-len(BASIC_FK_SUFFIX)] if control.endswith(BASIC_FK_SUFFIX) else control

    def landmark_controls(self, control_names):
        """Landmark -> the rig's controls named after its bone (hand_l -> hand_l_ik_ctrl, hand_l_fk_ctrl...)."""
        result = {}
        lowered = [(c, c.lower()) for c in control_names]
        for key, bone in sorted(self.landmarks.items()):
            prefix = bone.lower()
            matches = [c for c, low in lowered if low == prefix or low.startswith(prefix + "_")]
            if matches:
                result[key] = matches
        return result
