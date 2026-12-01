# AnimBench test for issue #36 (Key Pose from Animation: Key Pose and Remove Clips). Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/KeyPose (nothing is saved): an AnimBench Sequence with Manny
# takes two poses from two animations, the way a pose-to-pose animation is started:
#   - the unarmed idle as base animation, Key Pose and Remove Clips on frame 0: the character keeps the idle pose;
#   - the pistol idle as base animation, Key Pose and Remove Clips on frame 30: the character takes the pistol pose there, although
#     the frame 0 key holds into frame 30 (it used to key the idle pose again, so nothing moved between the keys);
#   - frame 0 keeps the idle pose, frame 15 is between the two; Undo takes the second pose away again.
# Both on CR_Mannequin_Body (a layered rig) and on the Basic FK rig. It takes about half a minute, then shows the results.
# Delete /Game/_AnimBenchTest afterwards.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/KeyPose")
SEQ = FOLDER + "/AB_KeyPose"
ABL = unreal.AnimBenchEditorLibrary
R = abtest.Results("AnimBench #36: Key Pose and Remove Clips")
CR_BODY = "/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body"
IDLE = "/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle"
PISTOL = "/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS"
BONES = ["pelvis", "spine_03", "head", "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r", "hand_l", "thigh_l", "calf_l", "foot_l", "ball_r"]
S = {}


def seq():
    return unreal.load_asset(SEQ)


def pose():
    """Component-space bone transforms of the preview character (the mesh the Control Rig layer drives)."""
    for c in unreal.ObjectIterator(unreal.SkeletalMeshComponent):
        ai = c.get_anim_instance()
        if c.get_owner() and c.get_world() is not None and ai and "ControlRigLayerInstance" in ai.get_class().get_name():
            return {b: c.get_socket_transform(b, unreal.RelativeTransformSpace.RTS_COMPONENT) for b in BONES}
    return {}


def gap(a, b):
    """The largest distance between the same bone in two poses, in cm."""
    return max([(a[n].translation - b[n].translation).length() for n in BONES if n in a and n in b] or [999.0])


def wait():
    pass


def setup():
    abtest.close_animbench_tabs()
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_KeyPose", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"))
    unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([a])


def run(rig_name, rig_path):
    """The steps for one rig: fresh rig, the two clips' own poses, then the two Key Pose and Remove Clips."""
    def set_rig():
        ABL.remove_animation_clips(seq())
        R.check("%s: rig set" % rig_name, ABL.set_control_rig(seq(), unreal.load_asset(rig_path) if rig_path else None))

    def pistol_alone():
        ABL.set_base_animation(seq(), unreal.load_asset(PISTOL))
        ABL.set_current_frame(seq(), 30)

    def read_pistol():
        S["pistol"] = pose()
        ABL.set_base_animation(seq(), unreal.load_asset(IDLE))
        ABL.set_current_frame(seq(), 0)

    def read_idle():
        S["idle"] = pose()
        R.check("%s: the two clips give different poses" % rig_name, gap(S["idle"], S["pistol"]) > 30.0, "%.1f cm" % gap(S["idle"], S["pistol"]))
        R.check("%s: Key Pose and Remove Clips on frame 0" % rig_name, ABL.key_pose_and_remove_clips(seq()))

    def first_check():
        R.check("%s: frame 0 keeps the idle pose" % rig_name, gap(pose(), S["idle"]) < 0.5, "%.2f cm" % gap(pose(), S["idle"]))
        ABL.set_base_animation(seq(), unreal.load_asset(PISTOL))
        ABL.set_current_frame(seq(), 30)

    def second():
        R.check("%s: Key Pose and Remove Clips on frame 30 (the frame 0 key holds into it)" % rig_name, ABL.key_pose_and_remove_clips(seq()))

    def second_check():
        R.check("%s: frame 30 has the pistol pose" % rig_name, gap(pose(), S["pistol"]) < 3.0,
                "%.2f cm from the pistol pose, %.2f cm from the idle" % (gap(pose(), S["pistol"]), gap(pose(), S["idle"])))
        ABL.set_current_frame(seq(), 0)

    def frame0_check():
        R.check("%s: frame 0 still has the idle pose" % rig_name, gap(pose(), S["idle"]) < 0.5, "%.2f cm" % gap(pose(), S["idle"]))
        ABL.set_current_frame(seq(), 15)

    def between_check():
        to_idle, to_pistol = gap(pose(), S["idle"]), gap(pose(), S["pistol"])
        R.check("%s: frame 15 is between the two poses" % rig_name, to_idle > 10.0 and to_pistol > 10.0, "%.1f cm from idle, %.1f from pistol" % (to_idle, to_pistol))
        abtest.undo()
        ABL.set_current_frame(seq(), 30)

    def undo_check():
        R.check("%s: Undo takes the frame 30 pose away (the idle holds again)" % rig_name, gap(pose(), S["idle"]) < 3.0, "%.2f cm from the idle" % gap(pose(), S["idle"]))

    return [set_rig, wait, wait, pistol_alone, wait, read_pistol, wait, read_idle, wait, first_check, wait, second, wait, second_check, wait,
            frame0_check, wait, between_check, wait, undo_check]


def finish():
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_KeyPose is open (Basic FK rig).\nDelete /Game/_AnimBenchTest when you are done.")


abtest.run_steps([setup, wait, wait] + run("CR_Mannequin_Body", CR_BODY) + [wait] + run("Basic FK rig", None) + [finish])
