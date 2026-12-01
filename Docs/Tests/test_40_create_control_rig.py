# AnimBench test for issue #40 (Create Control Rig). Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/Rig (nothing is saved, originals are not touched):
# a Control Rig is made for Manny, put on an AnimBench Sequence with the walk as Base Animation, and checked:
#   - it is listed as a rig made for Manny that can be a layer (it has a Backwards Solve);
#   - with no keys, the export matches the walk bone by bone (the rig holds the animation exactly);
#   - a key on the left foot's IK target lifts the foot and bends the knee (legs are IK by default);
#   - a key on the left hand's IK target does nothing until the arm's IK switch is keyed to 1 (arms are FK by default);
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


def rig_global(name, element_type):
    """An element's transform in the sequence's rig instance (the same space as pose())."""
    for rig in unreal.ObjectIterator(unreal.ControlRig):
        outer = rig.get_outer()
        if outer and outer.get_class().get_name() == "MovieSceneControlRigParameterTrack" and rig.get_path_name().startswith(SEQ + ".") \
                and rig.get_class().get_name() != "FKControlRig":
            return rig.get_hierarchy().get_global_transform(unreal.RigElementKey(element_type, name), False)
    return None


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


def controls():
    names = sorted({base_name(c).split(".")[0] for c in rig_channels()})
    S["controls"] = names
    wanted = ["root_ctrl", "pelvis_ctrl", "spine_01_ctrl", "head_ctrl", "upperarm_l_ctrl", "hand_r_ctrl",
              "foot_l_ik_ctrl", "foot_r_ik_ctrl", "hand_l_ik_ctrl", "hand_r_ik_ctrl", "calf_l_pole_ctrl", "lowerarm_r_pole_ctrl", "leg_l_fk", "arm_r_ik"]
    missing = [w for w in wanted if w not in names]
    R.check("FK, IK, pole and switch controls are on the track", not missing, "missing %s" % missing if missing else "%d controls" % len(names))
    helpers = [n for n in names if n.startswith("ik_") or "twist" in n]
    R.check("No controls for helper bones (ik_*, twist)", not helpers, str(helpers))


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


def leg_before():
    ABL.set_current_frame(seq(), 10)


def leg_key():
    S["before"] = pose()
    z = channel("foot_l_ik_ctrl.Location.Z")
    R.check("foot_l_ik_ctrl has a Location.Z channel", z is not None)
    if z:
        with unreal.ScopedEditorTransaction("Key IK"):
            z.add_key(unreal.FrameNumber(10), 20.0)
    ABL.set_current_frame(seq(), 11)


def leg_frame():
    ABL.set_current_frame(seq(), 10)


def leg_check():
    after, before = pose(), S["before"]
    if not after or not before:
        R.check("Leg IK: the pose can be read", False)
        return
    # A key on a layered rig is added in the control's current frame, so the target moves 20 cm along its own (animated) Z, not
    # necessarily straight up; what matters is that the foot goes to the target.
    moved = (after["foot_l"].translation - before["foot_l"].translation).length()
    target = rig_global("foot_l_ik_ctrl", unreal.RigElementType.CONTROL)
    foot = rig_global("foot_l", unreal.RigElementType.BONE)
    miss = (target.translation - foot.translation).length() if target and foot else -1.0
    knee = (after["calf_l"].translation - before["calf_l"].translation).length()
    other = (after["foot_r"].translation - before["foot_r"].translation).length()
    R.check("Leg IK: a 20 cm key on the foot target moves the left foot 20 cm", abs(moved - 20.0) < 0.05, "%.2f cm" % moved)
    R.check("...the foot is on its target", 0.0 <= miss < 0.05, "%.4f cm away" % miss)
    R.check("...and the knee moves with it", knee > 3.0, "%.2f cm" % knee)
    R.check("...the right foot stays", other < 0.01, "%.4f cm" % other)
    switch = channel("leg_l_fk")
    R.check("The leg_l_fk switch has a channel", switch is not None)
    if switch:
        with unreal.ScopedEditorTransaction("Key leg FK"):
            switch.add_key(unreal.FrameNumber(10), 1.0)
    ABL.set_current_frame(seq(), 11)


def leg_fk_check():
    back = (pose()["foot_l"].translation - S["before"]["foot_l"].translation).length()
    R.check("...keying leg_l_fk to 1 puts the leg back on FK (the foot goes back down)", back < 0.05, "%.4f cm from the unkeyed pose" % back)


def arm_key():
    # Move the hand's target a third of the way towards the shoulder (always within reach). The key is in the target's own frame, so
    # the world move is turned into it first.
    S["arm_before"] = pose()
    target = rig_global("hand_l_ik_ctrl", unreal.RigElementType.CONTROL)
    shoulder = rig_global("upperarm_l", unreal.RigElementType.BONE)
    delta = (shoulder.translation - target.translation) * 0.33
    S["arm_move"] = delta.length()
    local = target.rotation.unrotate_vector(delta)
    with unreal.ScopedEditorTransaction("Key arm IK"):
        for axis, value in (("X", local.x), ("Y", local.y), ("Z", local.z)):
            c = channel("hand_l_ik_ctrl.Location." + axis)
            if c:
                c.add_key(unreal.FrameNumber(10), value)
    ABL.set_current_frame(seq(), 11)


def arm_frame():
    ABL.set_current_frame(seq(), 10)


def arm_check_fk():
    moved = (pose()["hand_l"].translation - S["arm_before"]["hand_l"].translation).length()
    R.check("Arm: a key on the hand's IK target does nothing while the arm is FK", moved < 0.01, "%.4f cm" % moved)
    switch = channel("arm_l_ik")
    R.check("The arm_l_ik switch has a channel", switch is not None, str([base_name(c) for c in rig_channels() if "_ik" in base_name(c) and "ctrl" not in base_name(c)]))
    if switch:
        with unreal.ScopedEditorTransaction("Key arm switch"):
            switch.add_key(unreal.FrameNumber(10), 1.0)
    ABL.set_current_frame(seq(), 11)


def arm_check_ik():
    moved = (pose()["hand_l"].translation - S["arm_before"]["hand_l"].translation).length()
    target = rig_global("hand_l_ik_ctrl", unreal.RigElementType.CONTROL)
    hand = rig_global("hand_l", unreal.RigElementType.BONE)
    miss = (target.translation - hand.translation).length() if target and hand else -1.0
    R.check("...with arm_l_ik keyed to 1, the hand moves onto its IK target", abs(moved - S["arm_move"]) < 0.05 and 0.0 <= miss < 0.05,
            "moved %.2f of %.2f cm, %.4f cm from the target" % (moved, S["arm_move"], miss))


def rebuild():
    rig = ABL.create_control_rig(unreal.load_asset(MESH), RIG)
    R.check("Making it again at the same path rebuilds the same asset", rig is not None and rig == S["rig"])


def rebuild_check():
    R.check("...the sequence still has its rig and controls", ABL.get_control_rig(seq()) == S["rig"] and len(rig_channels()) > 0)


def finish():
    RESTORE_GROUPS_FOLDER()
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_Rig is open with CR_TestManny: frame 10 has the left foot lifted by its IK target and the left arm on IK.\n"
                          "Delete /Game/_AnimBenchTest when you are done (don't save it).")


wait = lambda: None  # noqa: E731
abtest.run_steps([baseline_setup, wait, wait, baseline_export, setup, wait, wait, create, use, wait, wait, controls, export_check, leg_before, wait, leg_key, wait, leg_frame, wait, leg_check,
                  leg_frame, wait, leg_fk_check, arm_key, wait, arm_frame, wait, arm_check_fk, wait, arm_frame, wait, arm_check_ik, rebuild, wait, wait, rebuild_check, finish])
