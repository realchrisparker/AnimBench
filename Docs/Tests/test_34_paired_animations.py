# AnimBench test for issue #34 (paired animations: two characters in one sequence). Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/Pair (only that folder is saved; originals are not touched):
# an AnimBench Sequence with Manny (the Attacker) gets Quinn as a second character (the Victim), and it checks that
#   - the Victim stands at its Start Placement (in front, facing the Attacker), with its controls on its mesh; Undo and Redo work;
#   - moving the placement moves the Victim; a walk under the Victim starts there and travels the turned way;
#   - the Attacker's walk travels too, and both characters keep their placement through Remove Clips, a rig change to
#     CR_Mannequin_Body, a new base animation and Bake Clips to Rig Keys (the placement is never applied twice);
#   - export writes AS_Pair_Attacker and AS_Pair_Victim (and their Montages) in one shared space, with the Victim's own root motion;
#   - onion skin shows both characters, selecting a Victim control makes the Victim the active character;
#   - Save and reopen keep both characters; removing the Victim gives a one-character sequence again, and Undo brings it back;
#   - Match to Other Character puts the Victim's hand on the Attacker's chest: on the Basic FK rig by bending the arm (bones keep their
#     length), with the rotation too when asked, undoable, out of reach as far as the arm goes, held over frames while the Attacker
#     walks; on CR_Mannequin_Body through the hand's IK control once the arm is switched to IK.
# It takes about a minute, then shows the results. Delete /Game/_AnimBenchTest afterwards.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import math
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
MANNY = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
QUINN = "/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple"
CR_BODY = "/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body"
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/Pair")
SEQ = FOLDER + "/AB_Pair"
ABL = unreal.AnimBenchEditorLibrary
R = abtest.Results("AnimBench #34: Paired animations")
lib = unreal.EditorAssetLibrary
editors = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
S = {"poses": {}}


def seq():
    return unreal.load_asset(SEQ)


def characters():
    """The preview characters by mesh name (Manny, Quinn): the skeletal meshes the Control Rig layer drives."""
    out = {}
    for c in unreal.ObjectIterator(unreal.SkeletalMeshComponent):
        ai = c.get_anim_instance()
        if c.get_owner() and c.get_world() is not None and ai and "ControlRigLayerInstance" in ai.get_class().get_name():
            out[c.get_skeletal_mesh_asset().get_name().replace("SKM_", "").replace("_Simple", "")] = c
    return out


def rigs():
    """Each role's Control Rig by role name (the binding's name)."""
    out = {}
    for binding in unreal.MovieSceneSequenceExtensions.get_bindings(seq()):
        for track in unreal.MovieSceneBindingExtensions.get_tracks(binding):
            if track.get_class().get_name() == "MovieSceneControlRigParameterTrack":
                for rig in unreal.ObjectIterator(unreal.ControlRig):
                    if rig.get_outer() == track:
                        out[str(binding.get_display_name())] = rig
    return out


def bone(name, mesh="Quinn"):
    c = characters().get(mesh)
    return c.get_socket_transform(name, unreal.RelativeTransformSpace.RTS_COMPONENT) if c else None


def near(t, x, y, yaw=None, tolerance=1.0):
    if t is None:
        return False
    ok = abs(t.translation.x - x) < tolerance and abs(t.translation.y - y) < tolerance
    if yaw is not None:
        ok = ok and abs(((t.rotation.rotator().yaw - yaw) + 180.0) % 360.0 - 180.0) < 1.0
    return ok


def show(t):
    return "None" if t is None else "(%.1f, %.1f, %.1f) yaw %.1f" % (t.translation.x, t.translation.y, t.translation.z, t.rotation.rotator().yaw)


def frame(n):
    """Steps: go to frame n, then remember both characters' root and right hand there (read a tick later, once evaluated)."""
    def go():
        ABL.set_current_frame(seq(), n)

    def read():
        S["poses"][n] = {m: (bone("root", m), bone("hand_r", m)) for m in ("Manny", "Quinn")}
    return [go, wait, read]


def root(n, mesh="Quinn"):
    return S["poses"].get(n, {}).get(mesh, (None, None))[0]


def controls_on_mesh(role, mesh, pairs):
    rig = rigs().get(role)
    worst = 0.0
    for control, bone_name in pairs:
        c = rig.get_hierarchy().get_global_transform(unreal.RigElementKey(unreal.RigElementType.CONTROL, control), False) if rig else None
        b = bone(bone_name, mesh)
        worst = max(worst, (c.translation - b.translation).length() if c and b else 999.0)
    return worst


def setup():
    abtest.close_animbench_tabs()
    lib.duplicate_asset("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd", FOLDER + "/MF_Walk")
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_Pair", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset(MANNY))
    ABL.set_control_rig(a, None)
    editors.open_editor_for_assets([a])


def add():
    R.check("One character to start with", [str(n) for n in ABL.get_role_names(seq())] == ["Attacker"], str(ABL.get_role_names(seq())))
    R.check("Add Second Character (Quinn)", ABL.add_second_character(seq(), unreal.load_asset(QUINN)))
    R.check("...two roles: Attacker and Victim", [str(n) for n in ABL.get_role_names(seq())] == ["Attacker", "Victim"], str(ABL.get_role_names(seq())))


def added_check():
    R.check("The Victim stands at its default Start Placement: 100 cm in front, facing the Attacker", near(root(0), 0, 100, 180), show(root(0)))
    R.check("...the Attacker stays at the origin", near(root(0, "Manny"), 0, 0, 0), show(root(0, "Manny")))
    worst = controls_on_mesh("Victim", "Quinn", (("hand_r_CONTROL", "hand_r"), ("foot_l_CONTROL", "foot_l"), ("head_CONTROL", "head")))
    R.check("...the Victim's controls are drawn on its mesh", worst < 0.05, "%.4f cm off" % worst)
    abtest.undo()


def undo_check():
    R.check("Undo removes the Victim", [str(n) for n in ABL.get_role_names(seq())] == ["Attacker"] and "Quinn" not in characters())
    unreal.SystemLibrary.execute_console_command(None, "TRANSACTION REDO")


def redo_check():
    R.check("Redo brings it back, placed", near(root(0), 0, 100, 180), show(root(0)))
    R.check("Move it to (50, 150), turned 90 degrees", ABL.set_role_placement(seq(), "Victim", unreal.Vector(50.0, 150.0, 0.0), 90.0))


def moved_check():
    R.check("...the Victim stands there", near(root(0), 50, 150, 90), show(root(0)))
    walk = unreal.load_asset(FOLDER + "/MF_Walk")
    R.check("Walk under the Victim (role argument)", ABL.set_base_animation(seq(), walk, role="Victim"))
    R.check("Walk under the Attacker", ABL.set_base_animation(seq(), walk))


def walks_check():
    R.check("The Victim's walk starts at its placement", near(root(0), 50, 150, 90), show(root(0)))
    R.check("...and travels its own forward, turned 90 degrees: 200 cm to -X by frame 20", near(root(20), -150, 150, 90), show(root(20)))
    R.check("The Attacker's walk travels too (both characters play their clips the same way)", near(root(20, "Manny"), 0, 200, 0), show(root(20, "Manny")))
    R.check("Remove the Victim's clips", ABL.remove_animation_clips(seq(), role="Victim"))


def removed_check():
    R.check("...the Victim keeps its placement without clips", near(root(0), 50, 150, 90) and near(root(20), 50, 150, 90), "%s / %s" % (show(root(0)), show(root(20))))
    R.check("CR_Mannequin_Body for the Victim", ABL.set_control_rig(seq(), unreal.load_asset(CR_BODY), role="Victim"))


def cr_check():
    R.check("...the Victim stays placed on its new rig", near(root(0), 50, 150, 90), show(root(0)))
    worst = controls_on_mesh("Victim", "Quinn", (("root_ctrl", "root"), ("hand_r_ik_ctrl", "hand_r"), ("foot_l_ik_ctrl", "foot_l")))
    R.check("...its root and IK controls are on its mesh (global_ctrl places them all)", worst < 0.05, "%.4f cm off" % worst)
    R.check("Walk under the CR_Mannequin_Body Victim", ABL.set_base_animation(seq(), unreal.load_asset(FOLDER + "/MF_Walk"), role="Victim"))


def cr_walk_check():
    R.check("...placed once, not twice: starts at its placement and walks 200 cm to -X", near(root(0), 50, 150, 90) and near(root(20), -150, 150, 90),
            "%s / %s" % (show(root(0)), show(root(20))))
    S["walk_roots"] = {n: root(n) for n in (0, 10, 20)}
    R.check("Bake the Victim's clips to rig keys", ABL.bake_clips_to_rig_keys(seq(), role="Victim"))


def baked_check():
    worst = max(((root(n).translation - S["walk_roots"][n].translation).length() if root(n) and S["walk_roots"][n] else 999.0) for n in (0, 10, 20))
    R.check("...the baked keys give the same walk, frame by frame", worst < 0.1, "%.3f cm off" % worst)
    s = seq()
    settings = s.get_editor_property("export_settings")
    settings.set_editor_property("export_montage", True)
    s.set_editor_property("export_settings", settings)
    R.check("Root motion on for the Victim only", ABL.set_role_root_motion(s, "Victim", True))
    exported = ABL.export_animations(s, FOLDER + "/AS_Pair")
    R.check("Export writes one animation per character", sorted(a.get_name() for a in exported) == ["AS_Pair_Attacker", "AS_Pair_Victim"], str([a.get_name() for a in exported]))
    attacker = unreal.load_asset(FOLDER + "/AS_Pair_Attacker")
    victim = unreal.load_asset(FOLDER + "/AS_Pair_Victim")
    pose = lambda anim, n: unreal.AnimationLibrary.get_bone_pose_for_frame(anim, "root", n, False)  # noqa: E731
    R.check("...in one shared space: the Attacker's root from the origin", attacker and near(pose(attacker, 0), 0, 0, 0) and near(pose(attacker, 20), 0, 200, 0),
            "%s / %s" % (show(pose(attacker, 0)), show(pose(attacker, 20))) if attacker else "missing")
    R.check("...the Victim's root from its placement", victim and near(pose(victim, 0), 50, 150, 90) and near(pose(victim, 20), -150, 150, 90),
            "%s / %s" % (show(pose(victim, 0)), show(pose(victim, 20))) if victim else "missing")
    R.check("...root motion per character", attacker and victim and not attacker.get_editor_property("enable_root_motion") and victim.get_editor_property("enable_root_motion"))
    R.check("...and a Montage each (AM_Pair_Attacker, AM_Pair_Victim)", lib.does_asset_exist(FOLDER + "/AM_Pair_Attacker") and lib.does_asset_exist(FOLDER + "/AM_Pair_Victim"))
    checks = ABL.check_export(s)
    R.check("The export checks name the character of each problem", all("[Attacker]" in c.asset or "[Victim]" in c.asset for c in checks), str([c.asset for c in checks]))
    ABL.set_onion_skin(True, 2, 2, 5)
    ABL.set_current_frame(s, 10)


def view_check():
    ghosts, _ = ABL.get_view_aid_counts(seq())
    R.check("Onion skin shows both characters (2 before + 2 after, twice)", ghosts == 8, "%d ghosts" % ghosts)
    ABL.set_onion_skin(False)
    rigs()["Attacker"].get_hierarchy().get_controller().set_selection([unreal.RigElementKey(unreal.RigElementType.CONTROL, "hand_r_CONTROL")])
    R.check("Selecting an Attacker control makes the Attacker active", str(ABL.get_active_role(seq())) == "Attacker")
    victim_rig = rigs()["Victim"]
    victim_rig.get_hierarchy().get_controller().set_selection([unreal.RigElementKey(unreal.RigElementType.CONTROL, "hand_r_ik_ctrl")])
    R.check("...and a Victim control the Victim", str(ABL.get_active_role(seq())) == "Victim")
    R.check("An unknown role is refused", not ABL.set_base_animation(seq(), unreal.load_asset(FOLDER + "/MF_Walk"), role="Nobody"))
    lib.save_directory(FOLDER, only_if_is_dirty=False, recursive=True)
    editors.close_all_editors_for_asset(seq())


def reopen():
    editors.open_editor_for_assets([seq()])


def reopened_check():
    R.check("Save and reopen: two characters, the Victim placed", [str(n) for n in ABL.get_role_names(seq())] == ["Attacker", "Victim"] and near(root(0), 50, 150, 90), show(root(0)))
    R.check("Remove Second Character", ABL.remove_second_character(seq()))


def removed_role_check():
    names = [str(b.get_display_name()) for b in unreal.MovieSceneSequenceExtensions.get_bindings(seq())]
    R.check("...one character again, its timeline row called Character", [str(n) for n in ABL.get_role_names(seq())] == ["Attacker"] and names == ["Character"], str(names))
    R.check("...the Attacker's walk stays in place again (Force Root Lock): no clip offset", near(root(20, "Manny"), 0, 0, 0), show(root(20, "Manny")))
    abtest.undo()


def undo_remove_check():
    R.check("Undo brings the Victim back where it stood", [str(n) for n in ABL.get_role_names(seq())] == ["Attacker", "Victim"] and near(root(0), 50, 150, 90), show(root(0)))


def gap(victim_bone, attacker_bone):
    v, a = bone(victim_bone, "Quinn"), bone(attacker_bone, "Manny")
    return (v.translation - a.translation).length() if v and a else 999.0


def arm_lengths():
    hand, lower, upper = bone("hand_r"), bone("lowerarm_r"), bone("upperarm_r")
    return ((hand.translation - lower.translation).length(), (lower.translation - upper.translation).length()) if hand and lower and upper else (0.0, 0.0)


def key_arm_switch():
    for binding in unreal.MovieSceneSequenceExtensions.get_bindings(seq()):
        if str(binding.get_display_name()) == "Victim":
            for track in unreal.MovieSceneBindingExtensions.get_tracks(binding):
                for section in unreal.MovieSceneTrackExtensions.get_sections(track):
                    for channel in unreal.MovieSceneSectionExtensions.get_all_channels(section):
                        if str(channel.channel_name) == "arm_r_fk_ik_switch":
                            with unreal.ScopedEditorTransaction("Arm to IK"):
                                channel.add_key(unreal.FrameNumber(0), True)
                            return True
    return False


def match_setup():
    # Close enough to touch: the Victim 40 cm in front of the Attacker, facing it; the Attacker's chest (spine_05) is within reach.
    R.check("Match: the Victim moved close", ABL.set_role_placement(seq(), "Victim", unreal.Vector(0.0, 40.0, 0.0), 180.0))
    R.check("...back on the Basic FK rig", ABL.set_control_rig(seq(), None, role="Victim"))
    ABL.set_current_frame(seq(), 0)


def match_fk():
    S["arm"] = arm_lengths()
    S["gap_before"] = gap("hand_r", "spine_05")
    R.check("Match the Victim's right hand to the Attacker's chest (Basic FK rig)", ABL.match_to_other_character(seq(), "hand_r_CONTROL", "spine_05_CONTROL", role="Victim"))


def match_fk_check():
    lengths = arm_lengths()
    R.check("...the hand is on the chest", gap("hand_r", "spine_05") < 0.1, "%.3f cm (was %.1f)" % (gap("hand_r", "spine_05"), S["gap_before"]))
    R.check("...the arm bent to reach: its bones keep their length", abs(lengths[0] - S["arm"][0]) < 0.01 and abs(lengths[1] - S["arm"][1]) < 0.01, str(lengths))
    R.check("Match Rotation Too", ABL.match_to_other_character(seq(), "hand_r_CONTROL", "spine_05_CONTROL", True, role="Victim"))


def match_rotation_check():
    v, a = bone("hand_r", "Quinn"), bone("spine_05", "Manny")
    dot = min(1.0, abs(v.rotation.x * a.rotation.x + v.rotation.y * a.rotation.y + v.rotation.z * a.rotation.z + v.rotation.w * a.rotation.w))
    R.check("...the hand is turned like the chest too", 2.0 * math.degrees(math.acos(dot)) < 0.1 and gap("hand_r", "spine_05") < 0.1, "%.3f deg" % (2.0 * math.degrees(math.acos(dot))))
    abtest.undo()
    abtest.undo()


def match_undo_check():
    R.check("Undo takes both matches back", abs(gap("hand_r", "spine_05") - S["gap_before"]) < 0.1, "%.2f cm" % gap("hand_r", "spine_05"))
    R.check("Out of reach (the Attacker's foot) still matches as far as the arm goes", ABL.match_to_other_character(seq(), "hand_r_CONTROL", "foot_l_CONTROL", role="Victim"))


def match_reach_check():
    lengths = arm_lengths()
    R.check("...without stretching the arm", abs(lengths[0] - S["arm"][0]) < 0.01 and abs(lengths[1] - S["arm"][1]) < 0.01, str(lengths))
    abtest.undo()
    R.check("Keep matched on frames 0 to 4 while the Attacker walks", ABL.match_to_other_character(seq(), "hand_r_CONTROL", "spine_05_CONTROL", False, 0, 4, role="Victim"))


def match_range_check():
    held = all(S["poses"].get(n, {}).get("held") is not None and S["poses"][n]["held"] < 0.1 for n in (2, 4))
    R.check("...the hand stays on the moving chest (frames 2 and 4)", held, str({n: S["poses"].get(n, {}).get("held") for n in (2, 4, 8)}))
    R.check("...and lets go after the range (frame 8)", S["poses"].get(8, {}).get("held", 0.0) > 5.0)
    R.check("CR_Mannequin_Body for the Victim again", ABL.set_control_rig(seq(), unreal.load_asset(CR_BODY), role="Victim"))
    ABL.set_current_frame(seq(), 0)


def match_ik_fk():
    S["gap_before"] = gap("hand_r", "spine_05")
    R.check("Match its hand IK control while the arm is in FK", ABL.match_to_other_character(seq(), "hand_r_ik_ctrl", "spine_05_CONTROL", role="Victim"))


def match_ik_fk_check():
    R.check("...the hand does not move (the arm is FK: the log says to switch it to IK)", abs(gap("hand_r", "spine_05") - S["gap_before"]) < 0.1)
    R.check("Key arm_r_fk_ik_switch to IK", key_arm_switch())
    ABL.set_current_frame(seq(), 1)


def match_ik():
    R.check("Match the hand IK control again", ABL.match_to_other_character(seq(), "hand_r_ik_ctrl", "spine_05_CONTROL", role="Victim"))


def match_ik_check():
    R.check("...now the hand is on the chest", gap("hand_r", "spine_05") < 0.1, "%.3f cm" % gap("hand_r", "spine_05"))


def held_at(n):
    def go():
        ABL.set_current_frame(seq(), n)

    def read():
        S["poses"].setdefault(n, {})["held"] = gap("hand_r", "spine_05")
    return [go, wait, read]


def finish():
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_Pair is open with Manny (Attacker) and Quinn (Victim, CR_Mannequin_Body, baked walk).\nDelete /Game/_AnimBenchTest when you are done.")


wait = lambda: None  # noqa: E731
abtest.run_steps([setup, wait, wait, add, wait] + frame(0) + [added_check, wait, undo_check, wait] + frame(0) + [redo_check, wait] + frame(0) + [moved_check, wait]
                 + frame(0) + frame(20) + [walks_check, wait] + frame(0) + frame(20) + [removed_check, wait] + frame(0) + [cr_check, wait]
                 + frame(0) + frame(10) + frame(20) + [cr_walk_check, wait] + frame(0) + frame(10) + frame(20) + [baked_check, wait, wait, wait, view_check, wait, reopen, wait, wait]
                 + frame(0) + [reopened_check, wait] + frame(20) + [removed_role_check, wait] + frame(0) + [undo_remove_check, wait]
                 + [match_setup, wait, wait, match_fk, wait, wait, match_fk_check, wait, wait, match_rotation_check, wait, wait, match_undo_check, wait, wait,
                    match_reach_check, wait] + held_at(2) + held_at(4) + held_at(8) + [match_range_check, wait, wait, match_ik_fk, wait, wait, match_ik_fk_check,
                    wait, wait, match_ik, wait, wait, match_ik_check, finish])
