# AnimBench test for issue #32 (agent toolset): the control functions agents use, and the toolsets themselves. Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/Agent (nothing is saved). It checks:
#   - GetRigControls, GetControlValues, SetControlValues (a value read, changed and given back is what the rig then gives; switches
#     with their IK control in one call; the bones follow), the playhead, Undo, SelectControls, GetKeyedFrames, RemoveKeys,
#     Get/SetPlaybackRange and TakeLastWarning, on CR_Mannequin_Body and on the Basic FK rig;
#   - when Epic's Toolset Registry plugin is on (run_all.ps1 turns it on): AnimBench's three toolsets are registered, their schemas
#     list the tools, and tools run through the registry from JSON, the way an agent calls them (a sequence passed by path, errors).
# It takes about half a minute, then shows the results. Delete /Game/_AnimBenchTest afterwards.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import json
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/Agent")
SEQ = FOLDER + "/AB_Agent"
ABL = unreal.AnimBenchEditorLibrary
R = abtest.Results("AnimBench #32: agent toolset")
CR_BODY = "/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body"
MANNY = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
EDITORS = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
S = {}


def seq():
    return unreal.load_asset(SEQ)


def wait():
    pass


def bone(name):
    """Component-space location of a bone of the preview character."""
    for c in unreal.ObjectIterator(unreal.SkeletalMeshComponent):
        ai = c.get_anim_instance()
        if c.get_owner() and c.get_world() is not None and ai and "ControlRigLayerInstance" in ai.get_class().get_name():
            return c.get_socket_transform(name, unreal.RelativeTransformSpace.RTS_COMPONENT).translation
    return None


def values(names, frame=-1):
    return {str(v.control): v for v in ABL.get_control_values(seq(), names, frame)}


def value(name, transform=None, number=0.0):
    v = unreal.AnimBenchControlValue()
    v.control = name
    if transform is not None:
        v.transform = transform
    v.number = number
    return v


def moved(transform, dz=0.0, dx=0.0):
    t = unreal.Transform(transform.translation + unreal.Vector(dx, 0.0, dz), transform.rotation.rotator(), transform.scale3d)
    return t


def close(a, b, tolerance=0.5):
    return (a - b).length() <= tolerance


def setup():
    abtest.close_animbench_tabs()
    S["restore_folder"] = abtest.keep_control_groups_in(FOLDER + "/ControlGroups")
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_Agent", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset(MANNY))
    ABL.set_control_rig(a, unreal.load_asset(CR_BODY))
    EDITORS.open_editor_for_assets([a])


# ---- CR_Mannequin_Body -------------------------------------------------------------------------------------------------------

def controls():
    infos = list(ABL.get_rig_controls(seq()))
    by_name = {str(i.name): i for i in infos}
    R.check("GetRigControls lists the rig's controls", len(infos) > 50 and "global_ctrl" in by_name and "foot_l_ik_ctrl" in by_name, "%d controls" % len(infos))
    foot = by_name.get("foot_l_ik_ctrl")
    R.check("...with type, parent and keyable", foot is not None and foot.type in ("EulerTransform", "Transform") and foot.keyable and str(foot.parent) != "None",
            "%s, parent %s" % (foot.type, foot.parent) if foot else "missing")
    switch = by_name.get("arm_r_fk_ik_switch")
    R.check("...a switch is a Bool", switch is not None and switch.type == "Bool", switch.type if switch else "missing")
    R.check("...the arm's IK hand is hidden while the arm is on FK", "hand_r_ik_ctrl" in by_name and not by_name["hand_r_ik_ctrl"].visible)
    S["n_controls"] = len(infos)

    rng = ABL.get_playback_range(seq())
    R.check("GetPlaybackRange gives start, end and the frame rate", rng is not None and len(rng) == 3 and rng[2] > 0, str(rng))
    R.check("SetPlaybackRange", ABL.set_playback_range(seq(), 0, 48) and tuple(ABL.get_playback_range(seq()))[:2] == (0, 48), str(ABL.get_playback_range(seq())))


def key_foot():
    ABL.set_current_frame(seq(), 0)
    S["bone_before"] = bone("foot_l")
    now = values(["foot_l_ik_ctrl", "arm_r_fk_ik_switch"], 10)
    R.check("GetControlValues reads a transform and a switch", set(now) == {"foot_l_ik_ctrl", "arm_r_fk_ik_switch"} and now["arm_r_fk_ik_switch"].number == 0.0,
            str({k: (v.type, v.number) for k, v in now.items()}))
    R.check("...without moving the playhead", ABL.get_current_frame(seq()) == 0, str(ABL.get_current_frame(seq())))
    S["foot_before"] = now["foot_l_ik_ctrl"].transform
    keyed = ABL.set_control_values(seq(), [value("foot_l_ik_ctrl", moved(now["foot_l_ik_ctrl"].transform, dz=20.0))], 10)
    R.check("SetControlValues keys the foot 20 cm up at frame 10", keyed == 1, str(keyed))
    R.check("...and moves the playhead there", ABL.get_current_frame(seq()) == 10, str(ABL.get_current_frame(seq())))


def key_foot_check():
    after = values(["foot_l_ik_ctrl"], 10)["foot_l_ik_ctrl"].transform
    target = S["foot_before"].translation + unreal.Vector(0.0, 0.0, 20.0)
    R.check("...reading it back gives what was keyed", close(after.translation, target), "%s vs %s" % (after.translation, target))
    b = bone("foot_l")
    R.check("...the foot bone went up 20 cm", b is not None and abs((b.z - S["bone_before"].z) - 20.0) < 1.0,
            "%.2f cm" % (b.z - S["bone_before"].z) if b else "no preview")
    R.check("GetKeyedFrames gives frame 10", list(ABL.get_keyed_frames(seq(), [])) == [10], str(list(ABL.get_keyed_frames(seq(), []))))


def switch_and_hand():
    now = values(["hand_r_ik_ctrl"], 20)["hand_r_ik_ctrl"].transform
    S["hand_target"] = now.translation + unreal.Vector(15.0, 0.0, 30.0)
    keyed = ABL.set_control_values(seq(), [value("hand_r_ik_ctrl", moved(now, dz=30.0, dx=15.0)), value("arm_r_fk_ik_switch", number=1.0)], 20)
    R.check("A switch and its IK hand in one call", keyed == 2, str(keyed))


def switch_and_hand_check():
    v = values(["hand_r_ik_ctrl", "arm_r_fk_ik_switch"], 20)
    R.check("...the arm is on IK at frame 20", v["arm_r_fk_ik_switch"].number == 1.0, str(v["arm_r_fk_ik_switch"].number))
    R.check("...and the hand is where it was put", close(v["hand_r_ik_ctrl"].transform.translation, S["hand_target"]),
            "%s vs %s" % (v["hand_r_ik_ctrl"].transform.translation, S["hand_target"]))
    hand = bone("hand_r")
    R.check("...the hand bone followed", hand is not None and close(hand, S["hand_target"], 3.0), "%s" % hand)
    R.check("GetKeyedFrames gives 10 and 20", list(ABL.get_keyed_frames(seq(), [])) == [10, 20], str(list(ABL.get_keyed_frames(seq(), []))))
    abtest.undo()


def undo_check():
    R.check("Undo takes the frame 20 keys away in one step", list(ABL.get_keyed_frames(seq(), [])) == [10], str(list(ABL.get_keyed_frames(seq(), []))))


def select_and_remove():
    n = ABL.select_controls(seq(), ["hand_l_ik_ctrl", "foot_r_ik_ctrl"])
    sel = [str(s) for s in ABL.get_selected_controls(seq())]
    R.check("SelectControls selects them", n == 2 and "hand_l_ik_ctrl" in sel and "foot_r_ik_ctrl" in sel, str(sel))
    ABL.select_controls(seq(), ["head_ctrl"], True)
    R.check("...add to the selection", "head_ctrl" in [str(s) for s in ABL.get_selected_controls(seq())] and "hand_l_ik_ctrl" in [str(s) for s in ABL.get_selected_controls(seq())])
    ABL.select_controls(seq(), [])
    R.check("...an empty list clears it", len(ABL.get_selected_controls(seq())) == 0, str(list(ABL.get_selected_controls(seq()))))

    R.check("RemoveKeys on a frame without keys removes nothing", ABL.remove_keys(seq(), [5], []) == 0)
    removed = ABL.remove_keys(seq(), [10], [])
    R.check("RemoveKeys clears frame 10", removed > 0 and list(ABL.get_keyed_frames(seq(), [])) == [], "%d keys" % removed)


def errors():
    ABL.take_last_warning()
    keyed = ABL.set_control_values(seq(), [value("no_such_ctrl", unreal.Transform())], 0)
    warning = ABL.take_last_warning()
    R.check("An unknown control keys nothing and says why", keyed == 0 and "no_such_ctrl" in warning, warning)
    R.check("TakeLastWarning forgets it", ABL.take_last_warning() == "")
    R.check("GetControlValues of an unknown control is empty", len(ABL.get_control_values(seq(), ["no_such_ctrl"], -1)) == 0)


# ---- Basic FK rig ------------------------------------------------------------------------------------------------------------

def fk_rig():
    R.check("Basic FK rig set", ABL.set_control_rig(seq(), None))


def fk_key():
    names = [str(i.name) for i in ABL.get_rig_controls(seq())]
    arm = next((n for n in names if n.startswith("upperarm_l")), None)
    R.check("Basic FK rig: GetRigControls", arm is not None, "%d controls" % len(names))
    if not arm:
        return
    S["fk_arm"] = arm
    now = values([arm], 0)[arm].transform
    rot = now.rotation.rotator()
    S["fk_target"] = unreal.Rotator(roll=rot.roll + 30.0, pitch=rot.pitch, yaw=rot.yaw)
    keyed = ABL.set_control_values(seq(), [value(arm, unreal.Transform(now.translation, S["fk_target"], now.scale3d))], 0)
    R.check("Basic FK rig: SetControlValues keys a bone's rotation", keyed == 1, str(keyed))


def fk_check():
    arm = S.get("fk_arm")
    if not arm:
        return
    got = values([arm], 0)[arm].transform.rotation
    target = S["fk_target"].quaternion()
    angle = got.angular_distance(target) * 57.2958 if hasattr(got, "angular_distance") else abs(got.get_angle() - target.get_angle()) * 57.2958
    R.check("...reading it back gives the rotation keyed", angle < 0.5, "%.3f degrees off" % angle)


# ---- The toolsets, through Epic's Toolset Registry -------------------------------------------------------------------------

def registry_available():
    try:
        import toolset_registry  # noqa: F401
    except ImportError:
        return False
    return hasattr(unreal, "ToolsetRegistry") and unreal.ToolsetRegistry.is_available()


def toolsets_rig():
    # Back to CR_Mannequin_Body, a few ticks before the tools run: the tab rebuilds the rig track after the switch.
    ABL.set_control_rig(seq(), unreal.load_asset(CR_BODY))


def toolsets():
    if not registry_available():
        R.note("Epic's Toolset Registry plugin is off: the toolsets were not tested (run_all.ps1 turns it on).")
        return
    from animbench_toolset import toolsets as animbench_toolsets  # the classes are made in Python, so they are not on the unreal module
    names = ["AnimBenchSequenceTools", "AnimBenchPoseTools", "AnimBenchGroupAndLibraryTools"]
    classes = [getattr(animbench_toolsets, n, None) for n in names]
    R.check("The three toolsets are registered", all(c is not None and unreal.ToolsetRegistry.is_toolset_class_registered(c) for c in classes),
            str([n for n, c in zip(names, classes) if c is None or not unreal.ToolsetRegistry.is_toolset_class_registered(c)]))
    tools = {}
    for name, cls in zip(names, classes):
        if cls is None:
            continue
        schema = json.loads(unreal.ToolsetRegistry.get_toolset_json_schema(cls))
        tools[name] = schema
    S["schemas"] = tools
    pose = tools.get("AnimBenchPoseTools", {})
    listed = [t.get("name", "") for t in pose.get("tools", [])]
    R.note("AnimBenchPoseTools schema: name %s, %d tools" % (pose.get("name"), len(listed)))
    R.check("...the pose toolset's schema lists its tools", any(n.endswith("set_control_values") for n in listed) and any(n.endswith("list_controls") for n in listed), str(listed)[:300])
    R.check("...with descriptions for the agent", all(t.get("description") for t in pose.get("tools", [])) and pose.get("description"))
    # These have defaults everywhere except where a tool needs them (open_sequence's sequence, set_character_placement's role).
    optional = ("sequence", "role", "role_name", "category", "object_path", "only_selected", "mirrored", "add")
    needed = ("open_sequence.sequence", "set_character_placement.role")
    forced = ["%s.%s" % (t.get("name"), p) for s in tools.values() for t in s.get("tools", [])
              for p in (t.get("inputSchema") or t.get("input_schema") or t.get("parameters") or {}).get("required", [])
              if p in optional and not ("%s.%s" % (t.get("name"), p)).endswith(needed)]
    R.check("...optional parameters are not required", not forced, str(forced)[:300])
    # The registry names a Python toolset by its module and class: animbench_toolset.toolsets.AnimBenchPoseTools.
    S["toolset_name"] = {n: "animbench_toolset.toolsets." + n for n in tools}
    R.check("...registered under their module path", all(unreal.ToolsetRegistry.is_toolset_registered(v) for v in S["toolset_name"].values()),
            str(S["toolset_name"].values()))
    S["pending"] = []

    # Run tools the way an agent does: JSON in, through the registry. The sequence is passed by path.
    path = seq().get_path_name()
    run("AnimBenchPoseTools", "list_controls", {})
    run("AnimBenchPoseTools", "set_control_values",
        {"values": json.dumps({"foot_r_ik_ctrl": {"location": [10, 0, 25]}, "leg_r_fk_ik_switch": {"value": True}}), "frame": 30, "sequence": path})
    run("AnimBenchPoseTools", "get_control_values", {"controls": ["foot_r_ik_ctrl"], "frame": 30})
    run("AnimBenchSequenceTools", "get_sequence_info", {})
    run("AnimBenchPoseTools", "set_control_values", {"values": json.dumps({"no_such_ctrl": {"value": 1}})})


def run(toolset, tool, arguments):
    name = S["toolset_name"].get(toolset, toolset)
    result = unreal.ToolsetRegistry.execute_tool(name, tool, json.dumps(arguments))
    S["pending"].append((tool, arguments, result))


def toolsets_check():
    if not S.get("pending"):
        return
    done = {}
    for tool, arguments, result in S["pending"]:
        if not result.is_complete:
            R.check("%s finished" % tool, False)
            continue
        done.setdefault(tool, []).append((arguments, result.value, result.error))
    for args, out, error in done.get("list_controls", []):
        R.check("Tool list_controls from JSON", not error and "foot_r_ik_ctrl" in out, (error or out)[:200])
    calls = done.get("set_control_values", [])
    if calls:
        args, out, error = calls[0]
        R.check("Tool set_control_values (sequence by path) keys two controls", not error and "2" in out, (error or out)[:200])
    if len(calls) > 1:
        args, out, error = calls[1]
        R.check("...an unknown control comes back as an error naming it", bool(error) and "no_such_ctrl" in error, (error or out)[:300])
    for args, out, error in done.get("get_control_values", []):
        R.check("Tool get_control_values reads back the foot", not error and "[10" in out.replace(" ", "") and "25" in out, (error or out)[:300])
    for args, out, error in done.get("get_sequence_info", []):
        R.check("Tool get_sequence_info", not error and "keyed_frames" in out and "30" in out, (error or out)[:300])
    R.check("...the tool calls are undoable keys: frame 30 is keyed", 30 in list(ABL.get_keyed_frames(seq(), [])), str(list(ABL.get_keyed_frames(seq(), []))))


def finish():
    S["restore_folder"]()
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_Agent is open.\nDelete /Game/_AnimBenchTest when you are done.")


abtest.run_steps([setup, wait, wait, wait, controls, wait, key_foot, wait, key_foot_check, wait, switch_and_hand, wait, switch_and_hand_check,
                  wait, undo_check, select_and_remove, wait, errors, wait, fk_rig, wait, wait, fk_key, wait, fk_check, wait,
                  toolsets_rig, wait, wait, wait, toolsets, wait, wait, wait, toolsets_check, finish])
