# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).
"""Helpers shared by the AnimBench toolsets (not tools themselves)."""

import json

import unreal

LIBRARY = unreal.AnimBenchEditorLibrary

# Control types whose value is one number rather than a transform.
NUMBER_TYPES = {"Float", "ScaleFloat", "Integer", "Bool"}


def open_sequences():
    """The AnimBench Sequences open in a tab."""
    return list(LIBRARY.get_open_sequences())


def resolve(sequence, open_tab=True):
    """The sequence to work on: the one given (its tab opened when open_tab), or the only AnimBench Sequence open in a tab."""
    if sequence is None:
        sequences = open_sequences()
        if len(sequences) == 1:
            return sequences[0]
        if not sequences:
            raise ValueError("No AnimBench Sequence is open. Pass one, or open one with open_sequence or create_sequence.")
        raise ValueError(
            "%d AnimBench Sequences are open (%s); pass the one to use." % (len(sequences), ", ".join(s.get_path_name() for s in sequences))
        )
    if not isinstance(sequence, unreal.AnimBenchSequence):
        raise ValueError("%s is not an AnimBench Sequence." % sequence.get_path_name())
    if open_tab and sequence not in open_sequences():
        unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([sequence])
    return sequence


def start():
    """Call before an AnimBench library call, so fail() reports that call's warning and not an older one."""
    LIBRARY.take_last_warning()


def fail(what):
    """Raises the error for a library call that returned False or 0, with the reason AnimBench logged."""
    reason = LIBRARY.take_last_warning()
    raise RuntimeError("%s: %s" % (what, reason) if reason else what)


def role_name(role):
    return role if role else "None"


def rounded(values, digits=3):
    return [round(float(v), digits) for v in values]


def transform_to_dict(transform):
    """Location (cm), rotation (degrees about X, Y and Z: roll, pitch, yaw) and scale of a transform."""
    rotator = transform.rotation.rotator()
    return {
        "location": rounded([transform.translation.x, transform.translation.y, transform.translation.z]),
        "rotation": rounded([rotator.roll, rotator.pitch, rotator.yaw]),
        "scale": rounded([transform.scale3d.x, transform.scale3d.y, transform.scale3d.z]),
    }


def dict_to_transform(values, base):
    """A transform from a dict with any of location, rotation (X, Y, Z degrees) and scale; what is left out comes from base."""
    current = transform_to_dict(base)
    location = values.get("location", current["location"])
    rotation = values.get("rotation", current["rotation"])
    scale = values.get("scale", current["scale"])
    for key, value in (("location", location), ("rotation", rotation), ("scale", scale)):
        if not isinstance(value, (list, tuple)) or len(value) != 3:
            raise ValueError("%s must be a list of three numbers, got %r" % (key, value))
    return unreal.Transform(
        unreal.Vector(*[float(v) for v in location]),
        unreal.Rotator(roll=float(rotation[0]), pitch=float(rotation[1]), yaw=float(rotation[2])),
        unreal.Vector(*[float(v) for v in scale]),
    )


def value_to_dict(value):
    if value.type in NUMBER_TYPES:
        number = float(value.number)
        if value.type == "Bool":
            return {"type": value.type, "value": bool(number > 0.5)}
        if value.type == "Integer":
            return {"type": value.type, "value": int(round(number))}
        return {"type": value.type, "value": round(number, 4)}
    entry = {"type": value.type}
    entry.update(transform_to_dict(value.transform))
    return entry


def to_json(data):
    return json.dumps(data, separators=(",", ":"))


def asset_path(asset):
    return asset.get_path_name() if asset else None
