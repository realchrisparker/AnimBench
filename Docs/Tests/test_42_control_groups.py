# AnimBench test for issue #42 (Control Groups). Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/Groups (nothing is saved). Project Settings > AnimBench >
# Control Groups Folder is pointed there while it runs, so the groups assets it makes stay in the test folder. It checks, on
# CR_Mannequin_Body and on the Basic FK rig:
#   - Starter Groups: the expected groups, each control in at most one group, arms without fingers, sides right; a second click makes none;
#   - select a group (replace, add, remove, mirrored), make a group by name and from the selection, a taken name is refused, delete,
#     and Undo of making and deleting;
#   - the groups are the rig's: a second sequence with the same rig has them, the Basic FK rig has its own;
#   - Create Control Rig makes the starter groups for the new rig.
# It takes about half a minute, then shows the results. Delete /Game/_AnimBenchTest afterwards.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/Groups")
SEQ = FOLDER + "/AB_Groups"
SEQ2 = FOLDER + "/AB_Groups2"
ABL = unreal.AnimBenchEditorLibrary
R = abtest.Results("AnimBench #42: Control Groups")
CR_BODY = "/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body"
MANNY = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
STARTERS = ["Root", "Torso", "Legs", "Head", "Left Arm", "Right Arm", "Left Fingers", "Right Fingers", "Hands", "Left Leg", "Right Leg", "Feet"]
BOTH_SIDES = ("Hands", "Legs", "Feet")  # these share their controls with the one-side groups
FINGER_WORDS = ("thumb", "index", "middle", "ring", "pinky", "metacarpal")
S = {}
EDITORS = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)


def seq(path=SEQ):
    return unreal.load_asset(path)


def groups(path=SEQ):
    return list(ABL.get_control_groups(seq(path)))


def members(name, path=SEQ):
    return sorted(str(n) for n in ABL.get_control_group_controls(seq(path), name))


def selected():
    return sorted(str(n) for n in ABL.get_selected_controls(seq()))


def wait():
    pass


def make_sequence(name):
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset(MANNY))
    return a


def setup():
    abtest.close_animbench_tabs()
    S["restore_folder"] = abtest.keep_control_groups_in(FOLDER + "/ControlGroups")
    EDITORS.open_editor_for_assets([make_sequence("AB_Groups")])


def run(rig_name, rig_path):
    def set_rig():
        R.check("%s: rig set" % rig_name, ABL.set_control_rig(seq(), unreal.load_asset(rig_path) if rig_path else None))

    def starter():
        before = groups()
        if before:
            R.note("%s: the rig already had groups %s (an asset outside the test folder?)" % (rig_name, before))
        R.check("%s: no groups before" % rig_name, before == [], str(before))
        made = ABL.create_starter_control_groups(seq())
        names = groups()
        R.check("%s: Starter Groups made the twelve groups" % rig_name, made == 12 and names == STARTERS, "%d made: %s" % (made, names))
        asset = ABL.get_control_groups_asset(seq())
        R.check("%s: ...in the Control Groups folder" % rig_name, asset is not None and asset.get_path_name().startswith(FOLDER + "/ControlGroups/"),
                asset.get_path_name() if asset else "none")
        S["asset"] = asset.get_path_name() if asset else ""
        for name in names:
            R.note("%s: %s: %s" % (rig_name, name, ", ".join(members(name))))

        everything = [c for name in names if name not in BOTH_SIDES for c in members(name)]
        R.check("%s: no control is in two one-side groups" % rig_name, len(everything) == len(set(everything)))
        fingers_r, leg_r, feet = members("Right Fingers"), members("Right Leg"), members("Feet")
        R.check("%s: Hands is both hands' fingers" % rig_name, members("Hands") == sorted(members("Left Fingers") + fingers_r), str(len(members("Hands"))))
        R.check("%s: Legs is both legs" % rig_name, members("Legs") == sorted(members("Left Leg") + leg_r), str(len(members("Legs"))))
        R.check("%s: Feet has both feet and balls, from the legs" % rig_name,
                all(any(w in c for c in feet) for w in ("foot_l", "foot_r", "ball_l", "ball_r")) and set(feet) <= set(members("Legs")), str(feet))
        R.check("%s: ...and no thigh, calf or knee" % rig_name, not any(w in c for c in feet for w in ("thigh", "calf", "knee", "pv")), str(feet))
        arm_l, arm_r, fingers_l, leg_l = members("Left Arm"), members("Right Arm"), members("Left Fingers"), members("Left Leg")
        R.check("%s: Left Arm has the hand and upper arm, no fingers" % rig_name,
                any("hand_l" in c for c in arm_l) and any("upperarm_l" in c for c in arm_l) and not any(w in c for c in arm_l for w in FINGER_WORDS), str(arm_l))
        R.check("%s: Left Arm is all left side" % rig_name, all("_l" in c and "_r_" not in c for c in arm_l), str(arm_l))
        R.check("%s: Left Fingers has the five fingers" % rig_name, all(any(w in c for c in fingers_l) for w in ("thumb", "index", "middle", "ring", "pinky")), str(fingers_l))
        R.check("%s: Left Leg has the thigh and the foot" % rig_name, any("thigh_l" in c for c in leg_l) and any("foot_l" in c for c in leg_l), str(leg_l))
        R.check("%s: Torso has the pelvis (or hips) and the spine" % rig_name,
                any("pelvis" in c or "hips" in c for c in members("Torso")) and any("spine" in c for c in members("Torso")), str(members("Torso")))
        R.check("%s: Head has the neck and the head" % rig_name, any("neck" in c for c in members("Head")) and any(c.startswith("head") for c in members("Head")), str(members("Head")))
        R.check("%s: arms mirror each other" % rig_name, len(arm_l) == len(arm_r) and len(arm_l) > 0, "%d / %d" % (len(arm_l), len(arm_r)))
        R.check("%s: a second Starter Groups makes none" % rig_name, ABL.create_starter_control_groups(seq()) == 0 and groups() == STARTERS)

    def is_selection(expected):
        # Control Rig also selects an IK control's animation channels (Softness, Keep Aligned): extras are fine when they are in no group.
        grouped = set(c for name in STARTERS for c in members(name))  # the both-sides groups add no controls of their own
        sel = set(selected())
        extras = sel - set(expected)
        return set(expected) <= sel and not (extras & grouped), "%d selected, extras %s" % (len(sel), sorted(extras)[:6])

    def select():
        arm_l, arm_r, leg_l = members("Left Arm"), members("Right Arm"), members("Left Leg")
        n = ABL.select_control_group(seq(), "Left Arm")
        ok, detail = is_selection(arm_l)
        R.check("%s: select Left Arm" % rig_name, n == len(arm_l) and ok, detail)
        ABL.select_control_group(seq(), "left leg", True)  # names are not case sensitive
        R.check("%s: Shift: add Left Leg" % rig_name, *is_selection(arm_l + leg_l))
        ABL.select_control_group(seq(), "Left Arm", False, False, True)
        R.check("%s: Ctrl: take Left Arm out (with its channels)" % rig_name, *is_selection(leg_l))
        R.check("%s: ...no left arm control stays selected" % rig_name, not (set(selected()) & set(arm_l)), str(sorted(set(selected()) - set(leg_l))[:6]))
        ABL.select_control_group(seq(), "Left Arm", False, True)
        R.check("%s: Alt: mirrored Left Arm is Right Arm" % rig_name, *is_selection(arm_r))
        R.check("%s: an unknown group selects nothing" % rig_name, ABL.select_control_group(seq(), "No Such Group") == -1)

    def edit():
        foot = [c for c in members("Left Leg") if "foot_l" in c][:1] + [c for c in members("Right Leg") if "foot_r" in c][:1]
        R.check("%s: make Feet IK by name" % rig_name, ABL.create_control_group(seq(), "Feet IK", foot) and members("Feet IK") == sorted(foot), str(members("Feet IK")))
        R.check("%s: a taken name is refused" % rig_name, not ABL.create_control_group(seq(), "feet ik", foot))
        ABL.select_control_group(seq(), "Right Leg")
        R.check("%s: make Legs R from the selection" % rig_name, ABL.create_control_group(seq(), "Legs R", []) and members("Legs R") == members("Right Leg"))
        abtest.undo()

    def edit_check():
        R.check("%s: Undo takes Legs R away again" % rig_name, "Legs R" not in groups() and "Feet IK" in groups(), str(groups()))
        R.check("%s: delete Feet IK" % rig_name, ABL.delete_control_group(seq(), "Feet IK") and "Feet IK" not in groups())
        abtest.undo()

    def delete_check():
        R.check("%s: Undo brings Feet IK back" % rig_name, "Feet IK" in groups(), str(groups()))
        ABL.delete_control_group(seq(), "Feet IK")

    return [set_rig, wait, wait, starter, wait, select, wait, edit, wait, edit_check, wait, delete_check, wait]


def shared():
    # A second sequence with CR_Mannequin_Body has the groups made in the first.
    abtest.close_animbench_tabs()
    EDITORS.open_editor_for_assets([make_sequence("AB_Groups2")])


def shared_rig():
    ABL.set_control_rig(seq(SEQ2), unreal.load_asset(CR_BODY))


def shared_check():
    R.check("Another sequence with the same rig has the groups", groups(SEQ2) == STARTERS, str(groups(SEQ2)))
    asset = ABL.get_control_groups_asset(seq(SEQ2))
    R.check("...from the same asset", asset is not None and asset.get_path_name() == S.get("asset"), asset.get_path_name() if asset else "none")
    abtest.close_animbench_tabs()
    EDITORS.open_editor_for_assets([seq()])


def fk_asset_check():
    asset = ABL.get_control_groups_asset(seq())
    R.check("Basic FK rig: its own asset, per skeleton", asset is not None and asset.get_path_name() != S.get("cr_asset") and asset.get_name().endswith("_FK"),
            asset.get_path_name() if asset else "none")


def remember_cr_asset():
    S["cr_asset"] = S.get("asset")


def create_rig():
    rig = ABL.create_control_rig(unreal.load_asset(MANNY), FOLDER + "/CR_GroupsTest")
    R.check("Create Control Rig made a rig", rig is not None)
    if rig:
        ABL.set_control_rig(seq(), rig)


def create_rig_check():
    names = groups()
    R.check("Create Control Rig made the starter groups for it", names == STARTERS, str(names))
    arm = members("Left Arm")
    R.check("...Left Arm has the IK hand, the pole and the switch", any("hand_l_ik" in c for c in arm) and "arm_l_pv_ik_ctrl" in arm and "arm_l_fk_ik_switch" in arm, str(arm))
    feet = members("Feet")
    R.check("...Feet has the foot pivots, heel and toe tip", all(c in feet for c in ("foot_l_ik_ctrl", "foot_roll_l_ctrl", "heel_l_ctrl", "tip_r_ctrl", "ball_r_fk_ctrl")), str(feet))
    R.check("...Root has global_ctrl and root_ctrl", all(c in members("Root") for c in ("global_ctrl", "root_ctrl")), str(members("Root")))


def finish():
    S["restore_folder"]()
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_Groups is open (the rig made by Create Control Rig).\nDelete /Game/_AnimBenchTest when you are done.")


abtest.run_steps([setup, wait, wait]
                 + run("CR_Mannequin_Body", CR_BODY)
                 + [remember_cr_asset, shared, wait, wait, shared_rig, wait, wait, shared_check, wait, wait]
                 + run("Basic FK rig", None) + [fk_asset_check, wait]
                 + [create_rig, wait, wait, create_rig_check, wait, finish])
