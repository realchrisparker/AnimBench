# AnimBench test for issue #40 (Create Control Rig). Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/Rig (nothing is saved, originals are not touched):
# a Control Rig is made for Manny, put on an AnimBench Sequence with the walk as Base Animation, and checked:
#   - it is listed as a rig made for Manny that can be a layer (it has a Backwards Solve);
#   - its controls have the parents, shapes, colors and places of CR_Mannequin_Body's, under global_ctrl;
#   - with no keys, the export matches the walk bone by bone (the rig holds the animation exactly), and so does every switch by itself;
#   - the controls work: global, body, hips, fingers, arm and leg IK, foot roll, stretch, softness, spine and neck IK, the local switches;
#   - FK and IK controls show by their switch;
#   - on Quinn, its Construction Event moves the controls to her bones;
#   - making it again at the same path rebuilds it in place.
# It takes a few seconds, then shows the results and leaves the AnimBench tab open. Delete /Game/_AnimBenchTest afterwards (don't save).
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import math
import os
import re
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
ANIMS = "/Game/Characters/Mannequins/Anims/Unarmed"
MESH = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
QUINN = "/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple"
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/Rig")
RESTORE_GROUPS_FOLDER = abtest.keep_control_groups_in(FOLDER + "/ControlGroups")  # Create Control Rig makes Control Groups (#42)
ABL = unreal.AnimBenchEditorLibrary
R = abtest.Results("AnimBench #40: Create Control Rig")
lib = unreal.EditorAssetLibrary
editors = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
SEQ = FOLDER + "/AB_Rig"
RIG = FOLDER + "/CR_TestManny"
S = {}


def seq():
    return unreal.load_asset(SEQ)


def rig_channels():
    out = []
    for binding in unreal.MovieSceneSequenceExtensions.get_bindings(seq()):
        for track in unreal.MovieSceneBindingExtensions.get_tracks(binding):
            if track.get_class().get_name() == "MovieSceneControlRigParameterTrack":
                for section in unreal.MovieSceneTrackExtensions.get_sections(track):
                    out += list(unreal.MovieSceneSectionExtensions.get_all_channels(section))
    return out


def base_name(channel_object):
    """Sequencer numbers channel names (foot_l_ik_ctrl.Location.Z_6); this drops the number."""
    return re.sub(r"_\d+$", "", str(channel_object.get_name()))


def channel(name):
    for c in rig_channels():
        if base_name(c) == name:
            return c
    return None


def preview():
    for c in unreal.ObjectIterator(unreal.SkeletalMeshComponent):
        ai = c.get_anim_instance()
        if c.get_owner() and c.get_world() is not None and ai and "ControlRigLayerInstance" in ai.get_class().get_name():
            return c
    return None


def pose(bones=("foot_l", "calf_l", "thigh_l", "hand_l", "lowerarm_l", "foot_r", "head")):
    c = preview()
    return {b: c.get_socket_transform(b, unreal.RelativeTransformSpace.RTS_COMPONENT) for b in bones} if c else {}


def rig_hierarchy(path=None):
    """The hierarchy of the sequence's rig instance (the same space as pose())."""
    for rig in unreal.ObjectIterator(unreal.ControlRig):
        outer = rig.get_outer()
        if outer and outer.get_class().get_name() == "MovieSceneControlRigParameterTrack" and rig.get_path_name().startswith((path or SEQ) + ".") \
                and rig.get_class().get_name() != "FKControlRig":
            return rig.get_hierarchy()
    return None


CONTROL, BONE = unreal.RigElementType.CONTROL, unreal.RigElementType.BONE


def rig_global(name, element_type, initial=False, path=None):
    h = rig_hierarchy(path)
    return h.get_global_transform(unreal.RigElementKey(element_type, name), initial) if h else None


def angle_between(q0, q1):
    dot = min(1.0, abs(q0.x * q1.x + q0.y * q1.y + q0.z * q1.z + q0.w * q1.w))
    return math.degrees(2.0 * math.acos(dot))


def setup():
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_Rig", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset(MESH))
    ABL.set_control_rig(a, None)
    editors.open_editor_for_assets([a])


def create():
    mesh = unreal.load_asset(MESH)
    rig = ABL.create_control_rig(mesh, RIG)
    S["rig"] = rig
    R.check("Create Control Rig made a rig", rig is not None, rig.get_class().get_name() if rig else "None")
    listed = ABL.find_control_rigs(mesh, True)
    R.check("...listed as made for Manny, and it can be a layer (Backwards Solve)", any(p.startswith(RIG) for p in listed), str(listed))


def use():
    R.check("The sequence uses it", ABL.set_control_rig(seq(), S["rig"]) and ABL.get_control_rig(seq()) == S["rig"], str(ABL.get_control_rig(seq())))
    R.check("Walk set as the base animation", ABL.set_base_animation(seq(), unreal.load_asset(FOLDER + "/MF_Walk")))


# control: parent, shape, color, where it is (a bone, or None), as on CR_Mannequin_Body
LOOKS = {
    "global_ctrl": ("None", "Hexagon_Thin", (1.0, 0.965, 0.0), "root"),
    "root_ctrl": ("global_ctrl", "Arrow_Thin", (1.0, 0.965, 0.0), "root"),
    "body_offset_ctrl": ("global_ctrl", "Square_Thick", (1.0, 0.965, 0.0), "root"),
    "body_ctrl": ("body_offset_ctrl", "Octagon_Thin", (1.0, 0.07, 0.0), None),
    "hips_ctrl": ("body_ctrl", "Circle_Thick", (1.0, 0.499, 0.093), "spine_01"),
    "spine_01_ctrl": ("body_ctrl", "RoundedSquare_Thick", (1.0, 0.212, 0.0), "spine_02"),
    "spine_03_ctrl": ("spine_02_ctrl", "RoundedSquare_Thick", (1.0, 0.777, 0.0), "spine_04"),
    "chest_ctrl": ("body_ctrl", "Circle_Thick", (1.0, 0.499, 0.093), "spine_04"),
    "neck_02_ctrl": ("neck_01_ctrl", "Circle_Thick", (1.0, 0.965, 0.0), "neck_02"),
    "head_ctrl": ("head_fk_space", "Arrow4_Thick", (1.0, 0.965, 0.0), "head"),
    "clavicle_l_ctrl": ("chest_space", "Arrow_Solid", (0.0, 0.023, 0.411), "clavicle_l"),
    "upperarm_l_fk_ctrl": ("upperarm_l_fk_ctrl_space", "Circle_Thick", (0.0, 0.023, 0.411), "upperarm_l"),
    "hand_r_ik_ctrl": ("arm_r_controls_space", "Box_Thick", (0.51, 0.0, 0.0), "hand_r"),
    "arm_r_pv_ik_ctrl": ("arm_r_controls_space", "Sphere_Solid", (0.51, 0.0, 0.0), None),
    "thigh_r_fk_ctrl": ("thigh_r_fk_ctrl_space", "Circle_Thick", (1.0, 0.0, 0.0), "thigh_r"),
    "foot_l_ik_ctrl": ("leg_l_controls_space", "Box_Thick", (0.0, 0.023, 0.411), "foot_l"),
    "foot_roll_l_ctrl": ("foot_roll_l_bfr", "Sphere_Thick", (0.084, 0.102, 0.6), "foot_l"),
    "ball_l_ik_ctrl": ("tip_l", "Circle_Thick", (0.0, 0.023, 0.411), "ball_l"),
    "index_01_l_ctrl": ("index_metacarpal_l_ctrl", "Arrow_Thick", (0.0, 0.023, 0.411), "index_01_l"),
}


def controls():
    names = sorted({base_name(c).split(".")[0] for c in rig_channels()})
    S["controls"] = names
    wanted = ["hips_tan_ctrl", "chest_tan_ctrl", "head_ik_ctrl", "leg_l_pv_ik_ctrl", "heel_l_ctrl", "tip_r_ctrl", "foot_bk1_l_ctrl", "leg_l_fk_ik_switch", "arm_r_fk_ik_switch",
              "spine_fk_ik_switch", "neck_fk_ik_switch", "ShowBodyControls", "arm_l_fk_local", "head_local", "leg_l_softness", "leg_l_stretch_switch", "roll_blend_l_ctrl"]
    missing = [w for w in wanted + list(LOOKS) if w not in names]
    R.check("Every control and switch is on the track", not missing, "missing %s" % missing if missing else "%d controls" % len(names))
    helpers = [n for n in names if n.startswith("ik_") or "twist" in n]
    R.check("No controls for helper bones (ik_*, twist)", not helpers, str(helpers))
    h, wrong = rig_hierarchy(), []
    for name, (parent, shape, color, bone) in LOOKS.items():
        key = unreal.RigElementKey(CONTROL, name)
        text = h.get_control_settings(key).export_text()
        got_shape = re.search(r'ShapeName="?(\w+)', text).group(1)
        got_color = [float(v) for v in re.search(r"ShapeColor=\(R=([\d.]+),G=([\d.]+),B=([\d.]+)", text).groups()]
        got_parent = str(h.get_first_parent(key).name)
        away = (h.get_global_transform(key, True).translation - rig_global(bone, BONE, True).translation).length() if bone else 0.0
        if got_parent != parent or got_shape != shape or max(abs(g - c) for g, c in zip(got_color, color)) > 0.002 or away > 0.01:
            wrong.append((name, got_parent, got_shape, got_color, round(away, 3)))
    R.check("...with CR_Mannequin_Body's parents, shapes, colors and places", not wrong, str(wrong) if wrong else "%d checked" % len(LOOKS))
    shown = {n: h.get_control_settings(unreal.RigElementKey(CONTROL, n)).get_editor_property("shape_visible") for n in
             ("foot_l_ik_ctrl", "thigh_l_fk_ctrl", "hand_l_ik_ctrl", "upperarm_l_fk_ctrl", "chest_ctrl", "spine_01_ctrl")}
    R.check("Legs show their IK controls, arms and spine their FK controls", list(shown.values()) == [True, False, False, True, False, True], str(shown))


def new_anim(name):
    mesh = unreal.load_asset(MESH)
    factory = unreal.AnimSequenceFactory()
    factory.set_editor_property("target_skeleton", mesh.get_editor_property("skeleton"))
    factory.set_editor_property("preview_skeletal_mesh", mesh)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.AnimSequence, factory)


def baseline_setup():
    # The same walk under the Basic FK rig: the export the new rig must match. (The walk asset itself is not the reference: every
    # export differs from it on helper bones such as weapon_r and the twist correctives, whatever the rig.)
    abtest.close_animbench_tabs()
    lib.duplicate_asset(ANIMS + "/Walk/MF_Unarmed_Walk_Fwd", FOLDER + "/MF_Walk")
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_FK", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset(MESH))
    ABL.set_control_rig(a, None)
    editors.open_editor_for_assets([a])


def baseline_export():
    fk = unreal.load_asset(FOLDER + "/AB_FK")
    ABL.set_base_animation(fk, unreal.load_asset(FOLDER + "/MF_Walk"))
    S["fk_out"] = new_anim("AS_FKNoKeys")
    R.check("Baseline: the walk under the Basic FK rig exports", ABL.export_to_anim_sequence(fk, S["fk_out"]))
    editors.close_all_editors_for_asset(fk)


def export_check():
    out = new_anim("AS_RigNoKeys")
    R.check("Export with no keys", ABL.export_to_anim_sequence(seq(), out))
    baseline = S["fk_out"]
    worst_t, worst_r, where = 0.0, 0.0, ""
    for time in (0.0, 0.25, 0.5, 0.75):
        for bone in unreal.AnimationLibrary.get_animation_track_names(baseline):
            a = unreal.AnimationLibrary.get_bone_pose_for_time(baseline, bone, time, False)
            b = unreal.AnimationLibrary.get_bone_pose_for_time(out, bone, time, False)
            dt = (a.translation - b.translation).length()
            dr = angle_between(a.rotation, b.rotation)
            if dt > worst_t or dr > worst_r:
                where = "%s at %.2fs" % (bone, time)
            worst_t, worst_r = max(worst_t, dt), max(worst_r, dr)
    R.check("...matches the walk under the Basic FK rig on every bone (0.01 cm, 0.01 deg), IK legs included", worst_t < 0.01 and worst_r < 0.01,
            "worst %.4f cm, %.4f deg (%s)" % (worst_t, worst_r, where))


ALL = ["root", "pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "neck_01", "neck_02", "head", "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "index_01_l",
       "index_02_l", "thigh_l", "calf_l", "foot_l", "ball_l", "thigh_r", "calf_r", "foot_r", "ball_r"]


def moved(p, q, bone):
    return (p[bone].translation - q[bone].translation).length()


def turned(p, q, bone):
    return angle_between(p[bone].rotation, q[bone].rotation)


def apart(p, a, b):
    return (p[a].translation - p[b].translation).length()


def worst(p, q):
    return max(max(moved(p, q, b), turned(p, q, b)) for b in ALL)


def miss(control, bone):
    return (rig_global(control, CONTROL).translation - rig_global(bone, BONE).translation).length()


def lengths(p, q, pairs):
    return max(abs(apart(p, a, b) - apart(q, a, b)) for a, b in pairs)


LEG = [("thigh_l", "calf_l"), ("calf_l", "foot_l")]
SPINE = [("spine_01", "spine_02"), ("spine_02", "spine_03"), ("spine_03", "spine_04")]
NECK = [("neck_01", "neck_02"), ("neck_02", "head")]

# What is keyed on frame 10, and what must come of it: (name, {channel: value}, check(before, now) -> (ok, detail)).
CASES = [
    ("global_ctrl moves everything", {"global_ctrl.Location.Z": 10.0}, lambda p, q: (all(abs(moved(p, q, b) - 10.0) < 0.02 for b in ALL), "%.3f cm" % moved(p, q, "hand_l"))),
    ("body_ctrl down bends the legs; the feet stay", {"body_ctrl.Location.Z": -8.0},
     lambda p, q: (abs(moved(p, q, "pelvis") - 8.0) < 0.02 and max(moved(p, q, "foot_l"), moved(p, q, "foot_r")) < 0.05, "feet %.3f / %.3f cm" % (moved(p, q, "foot_l"), moved(p, q, "foot_r")))),
    ("hips_ctrl turns the pelvis; the back above stays", {"hips_ctrl.Rotation.X": 12.0},
     lambda p, q: (abs(turned(p, q, "pelvis") - 12.0) < 0.05 and moved(p, q, "spine_02") < 0.01 and moved(p, q, "head") < 0.01, "pelvis %.2f deg, head %.4f cm" % (turned(p, q, "pelvis"), moved(p, q, "head")))),
    ("spine_02_ctrl turns the chest and what hangs from it", {"spine_02_ctrl.Rotation.X": 10.0},
     lambda p, q: (abs(turned(p, q, "spine_04") - 10.0) < 0.05 and moved(p, q, "head") > 3.0, "%.2f deg" % turned(p, q, "spine_04"))),
    ("A finger control turns its finger", {"index_01_l_ctrl.Rotation.Z": 30.0}, lambda p, q: (abs(turned(p, q, "index_01_l") - 30.0) < 0.05 and moved(p, q, "hand_l") < 0.01, "%.2f deg" % turned(p, q, "index_01_l"))),
    ("Leg IK: a 15 cm key on foot_l_ik_ctrl moves the foot 15 cm and bends the knee; the right leg stays", {"foot_l_ik_ctrl.Location.Z": 15.0},
     lambda p, q: (abs(moved(p, q, "foot_l") - 15.0) < 0.05 and moved(p, q, "calf_l") > 3.0 and moved(p, q, "foot_r") < 0.01 and miss("foot_l_ik_ctrl", "foot_l") < 0.05, "%.2f cm" % moved(p, q, "foot_l"))),
    ("...with leg_l_fk_ik_switch off it does nothing (FK)", {"foot_l_ik_ctrl.Location.Z": 15.0, "leg_l_fk_ik_switch": False}, lambda p, q: (worst(p, q) < 0.05, "%.4f" % worst(p, q))),
    ("...and calf_l_fk_ctrl bends the knee", {"calf_l_fk_ctrl.Rotation.Z": 20.0, "leg_l_fk_ik_switch": False}, lambda p, q: (abs(turned(p, q, "calf_l") - 20.0) < 0.05, "%.2f deg" % turned(p, q, "calf_l"))),
    ("The knee's pole turns the leg; the foot stays", {"leg_l_pv_ik_ctrl.Location.X": 30.0}, lambda p, q: (moved(p, q, "calf_l") > 0.5 and moved(p, q, "foot_l") < 0.05, "knee %.2f, foot %.4f cm" % (moved(p, q, "calf_l"), moved(p, q, "foot_l")))),
    ("foot_roll_l_ctrl -30: the foot turns over the ball, the toes stay down", {"foot_roll_l_ctrl.Rotation.Z": -30.0},
     lambda p, q: (moved(p, q, "ball_l") < 0.05 and turned(p, q, "ball_l") < 0.1 and abs(turned(p, q, "foot_l") - 30.0) < 0.1, "ball %.3f cm, foot %.2f deg" % (moved(p, q, "ball_l"), turned(p, q, "foot_l")))),
    ("foot_roll_l_ctrl -70: past the ball, onto the toe tip", {"foot_roll_l_ctrl.Rotation.Z": -70.0},
     lambda p, q: (abs(turned(p, q, "ball_l") - 30.0) < 0.5 and abs(turned(p, q, "foot_l") - 70.0) < 0.5, "ball %.2f, foot %.2f deg" % (turned(p, q, "ball_l"), turned(p, q, "foot_l")))),
    ("foot_roll_l_ctrl +20: the toes lift, the foot stands on the heel", {"foot_roll_l_ctrl.Rotation.Z": 20.0},
     lambda p, q: (q["ball_l"].translation.z - p["ball_l"].translation.z > 2.0 and abs(turned(p, q, "foot_l") - 20.0) < 0.1, "ball up %.2f cm" % (q["ball_l"].translation.z - p["ball_l"].translation.z))),
    ("ball_l_ik_ctrl turns the toes", {"ball_l_ik_ctrl.Rotation.X": 25.0}, lambda p, q: (abs(turned(p, q, "ball_l") - 25.0) < 0.05 and moved(p, q, "foot_l") < 0.01, "%.2f deg" % turned(p, q, "ball_l"))),
    ("Out of reach, the leg goes straight and keeps its length", {"foot_l_ik_ctrl.Location.Z": -40.0}, lambda p, q: (lengths(p, q, LEG) < 0.01 and miss("foot_l_ik_ctrl", "foot_l") > 5.0, "%.2f cm short" % miss("foot_l_ik_ctrl", "foot_l"))),
    ("...with softness 2 it stays a little bent", {"foot_l_ik_ctrl.Location.Z": -5.0, "leg_l_softness": 2.0},
     lambda p, q: (lengths(p, q, LEG) < 0.01 and apart(q, "thigh_l", "calf_l") + apart(q, "calf_l", "foot_l") - apart(q, "thigh_l", "foot_l") > 0.02, "%.3f cm from straight" % (apart(q, "thigh_l", "calf_l") + apart(q, "calf_l", "foot_l") - apart(q, "thigh_l", "foot_l")))),
    ("...with stretch on it reaches", {"foot_l_ik_ctrl.Location.Z": -40.0, "leg_l_stretch_switch": True}, lambda p, q: (lengths(p, q, LEG) > 3.0 and miss("foot_l_ik_ctrl", "foot_l") < 0.05, "%.4f cm away" % miss("foot_l_ik_ctrl", "foot_l"))),
    ("Arm: hand_l_ik_ctrl does nothing while the arm is FK", {"hand_l_ik_ctrl.Location.X": -10.0}, lambda p, q: (worst(p, q) < 0.01, "%.4f" % worst(p, q))),
    ("...arm_l_fk_ik_switch by itself changes nothing", {"arm_l_fk_ik_switch": True}, lambda p, q: (worst(p, q) < 0.05, "%.4f" % worst(p, q))),
    ("...with both, the hand goes to its target", {"hand_l_ik_ctrl.Location.X": -10.0, "arm_l_fk_ik_switch": True},
     lambda p, q: (abs(moved(p, q, "hand_l") - 10.0) < 0.05 and miss("hand_l_ik_ctrl", "hand_l") < 0.05 and lengths(p, q, [("upperarm_l", "lowerarm_l"), ("lowerarm_l", "hand_l")]) < 0.01, "%.2f cm" % moved(p, q, "hand_l"))),
    ("The arm keeps its angle when the shoulder turns", {"clavicle_l_ctrl.Rotation.Y": 15.0}, lambda p, q: (turned(p, q, "upperarm_l") < 0.05 and abs(turned(p, q, "clavicle_l") - 15.0) < 0.05, "%.3f deg" % turned(p, q, "upperarm_l"))),
    ("...with its local switch on it turns too", {"clavicle_l_ctrl.Rotation.Y": 15.0, "arm_l_fk_local": True}, lambda p, q: (abs(turned(p, q, "upperarm_l") - 15.0) < 0.05, "%.3f deg" % turned(p, q, "upperarm_l"))),
    ("...which by itself changes nothing", {"arm_l_fk_local": True}, lambda p, q: (worst(p, q) < 0.01, "%.4f" % worst(p, q))),
    ("The head turns with the neck", {"neck_01_ctrl.Rotation.X": 15.0}, lambda p, q: (abs(turned(p, q, "head") - 15.0) < 0.05, "%.3f deg" % turned(p, q, "head"))),
    ("...with its local switch off it keeps its angle", {"neck_01_ctrl.Rotation.X": 15.0, "head_local": False}, lambda p, q: (turned(p, q, "head") < 0.05, "%.3f deg" % turned(p, q, "head"))),
    ("...which by itself changes nothing", {"head_local": False}, lambda p, q: (worst(p, q) < 0.01, "%.4f" % worst(p, q))),
    ("spine_fk_ik_switch by itself changes nothing", {"spine_fk_ik_switch": True}, lambda p, q: (worst(p, q) < 0.02, "%.4f" % worst(p, q))),
    ("Spine IK: chest_ctrl bends the back, which keeps its length", {"spine_fk_ik_switch": True, "chest_ctrl.Location.Y": 6.0, "chest_ctrl.Rotation.X": 10.0},
     lambda p, q: (moved(p, q, "spine_04") > 3.0 and moved(p, q, "spine_02") > 0.1 and lengths(p, q, SPINE) < 0.01 and abs(turned(p, q, "spine_04") - 10.0) < 0.1, "chest %.2f cm, %.2f deg" % (moved(p, q, "spine_04"), turned(p, q, "spine_04")))),
    ("...with stretch on the chest reaches it", {"spine_fk_ik_switch": True, "chest_ctrl.Location.Z": 6.0, "spine_stretch_switch": True}, lambda p, q: (miss("chest_ctrl", "spine_04") < 0.02 and abs(moved(p, q, "spine_04") - 6.0) < 0.02, "%.4f cm away" % miss("chest_ctrl", "spine_04"))),
    ("...and the tangents bend it", {"spine_fk_ik_switch": True, "hips_tan_ctrl.Location.Y": 10.0, "spine_stretch_switch": True}, lambda p, q: (moved(p, q, "spine_02") > 2.0 and moved(p, q, "spine_04") < 0.02, "%.2f cm" % moved(p, q, "spine_02"))),
    ("neck_fk_ik_switch by itself changes nothing", {"neck_fk_ik_switch": True}, lambda p, q: (worst(p, q) < 0.02, "%.4f" % worst(p, q))),
    ("Neck IK: head_ik_ctrl moves the head; the neck keeps its length", {"neck_fk_ik_switch": True, "head_ik_ctrl.Location.Y": 4.0},
     lambda p, q: (moved(p, q, "head") > 2.0 and lengths(p, q, NECK) < 0.01 and turned(p, q, "head") < 0.05, "%.2f cm" % moved(p, q, "head"))),
    ("...with stretch on it reaches", {"neck_fk_ik_switch": True, "head_ik_ctrl.Location.Z": 4.0, "head_stretch": True}, lambda p, q: (miss("head_ik_ctrl", "head") < 0.02, "%.4f cm away" % miss("head_ik_ctrl", "head"))),
]


def start_cases():
    ABL.set_current_frame(seq(), 10)


def read_before():
    S["before"] = pose(ALL)


def case_steps(name, keys, check):
    keyed = []

    def add():
        with unreal.ScopedEditorTransaction("Key"):
            for channel_name, value in keys.items():
                c = channel(channel_name)
                if c:
                    keyed.append((c, c.add_key(unreal.FrameNumber(10), value)))
        ABL.set_current_frame(seq(), 11)

    def back():
        ABL.set_current_frame(seq(), 10)

    def look():
        if len(keyed) != len(keys):
            R.check(name, False, "only %d of %d channels found: %s" % (len(keyed), len(keys), list(keys)))
        else:
            ok, detail = check(S["before"], pose(ALL))
            R.check(name, ok, detail)
        with unreal.ScopedEditorTransaction("Remove keys"):
            for c, key in keyed:
                c.remove_key(key)
        ABL.set_current_frame(seq(), 11)

    return [add, wait, back, wait, look, wait]


def after_cases():
    R.check("With the keys removed, the pose is back", worst(S["before"], pose(ALL)) < 0.01, "%.4f" % worst(S["before"], pose(ALL)))
    # A key to leave on screen.
    with unreal.ScopedEditorTransaction("Key IK"):
        channel("foot_l_ik_ctrl.Location.Z").add_key(unreal.FrameNumber(10), 15.0)


def quinn_setup():
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_Quinn", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset(QUINN))
    ABL.set_control_rig(a, S["rig"])
    editors.open_editor_for_assets([a])


def quinn_check():
    path = FOLDER + "/AB_Quinn"
    worst_miss, manny = 0.0, 0.0
    for name, (_, _, _, bone) in LOOKS.items():
        if bone:
            place = rig_global(name, CONTROL, True, path).translation
            worst_miss = max(worst_miss, (place - rig_global(bone, BONE, True, path).translation).length())
            manny = max(manny, (place - rig_global(name, CONTROL, True).translation).length())
    R.check("On Quinn, the Construction Event puts the controls on her bones", worst_miss < 0.01 and manny > 0.5, "%.4f cm off; up to %.2f cm from Manny's" % (worst_miss, manny))
    editors.close_all_editors_for_asset(unreal.load_asset(path))


def rebuild():
    rig = ABL.create_control_rig(unreal.load_asset(MESH), RIG)
    R.check("Making it again at the same path rebuilds the same asset", rig is not None and rig == S["rig"])


def rebuild_check():
    R.check("...the sequence still has its rig and controls", ABL.get_control_rig(seq()) == S["rig"] and len(rig_channels()) > 0)


def finish():
    RESTORE_GROUPS_FOLDER()
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_Rig is open with CR_TestManny: frame 10 has the left foot lifted by its IK target.\n"
                          "Delete /Game/_AnimBenchTest when you are done (don't save it).")


wait = lambda: None  # noqa: E731
case_list = [step for case in CASES for step in case_steps(*case)]
abtest.run_steps([baseline_setup, wait, wait, baseline_export, setup, wait, wait, create, use, wait, wait, controls, export_check, start_cases, wait, wait, read_before] + case_list
                 + [start_cases, wait, wait, after_cases, quinn_setup, wait, wait, wait, quinn_check, rebuild, wait, wait, rebuild_check, finish])
