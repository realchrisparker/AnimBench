# AnimBench test for issue #32 item 5 (Auto Pose): the body placed around the hands and feet, keyed on the Auto-pose layer.
# Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/AutoPose (nothing is saved). It checks:
#   - on CR_Mannequin_Body, a right hand IK control put low in front: AutoPose bends the body so the hand gets there, the feet stay,
#     the weight stays over them; keyed on an Auto-pose layer (keys still go to Base), held on the key poses before and after;
#   - the layer off and on, one undo step, kept controls, a target for a hand on FK, errors, nothing to do;
#   - Auto Pose After Dragging is a per-user switch (the drag itself needs a mouse: try it by hand);
#   - the Basic FK rig on Manny, and a rig made by Create Control Rig for the engine's UE4 mannequin (another skeleton);
#   - when Epic's Toolset Registry plugin is on (run_all.ps1 turns it on): the auto_pose agent tool, in body terms.
# It takes about a minute, then shows the results. Delete /Game/_AnimBenchTest afterwards.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import json
import os
import sys
import time
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/AutoPose")
ABL = unreal.AnimBenchEditorLibrary
R = abtest.Results("AnimBench #32: Auto Pose")
CR_BODY = "/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body"
MANNY = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
UE4_MANNEQUIN = "/Engine/Tutorial/SubEditors/TutorialAssets/Character/TutorialTPP"
EDITORS = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
PREFIX = "animbench_toolset.toolsets."
KEYS = (0, 12, 24)
FRAMES = (0, 6, 12, 18, 24)
BONES = ("pelvis", "spine_03", "head", "hand_l", "hand_r", "foot_l", "foot_r", "ball_l", "ball_r")
FEET = ("foot_l", "foot_r", "ball_l", "ball_r")
# Mesh space: the mannequins face +Y, their left is +X. Low in front of the right foot: a pick-up.
REACH = unreal.Vector(-25.0, 45.0, 15.0)
S = {"current": "AB_Auto"}


def seq(name=None):
    return unreal.load_asset(FOLDER + "/" + (name or S["current"]))


def wait():
    pass


def sample(frames=FRAMES, names=BONES):
    """(frame, bone) -> transform in the mesh's space, with every layer that is on."""
    out = {}
    for frame in frames:
        for b in ABL.get_bone_transforms(seq(), [unreal.Name(n) for n in names], frame, False):
            out[(frame, str(b.name))] = b.transform
    return out


def diff(a, b, frames=None, names=None):
    """The largest difference between two samples in cm: how far a bone moved, or a point 20 cm along it when it turned."""
    worst = 0.0
    for key, t in a.items():
        if key in b and (frames is None or key[0] in frames) and (names is None or key[1] in names):
            worst = max(worst, (t.translation - b[key].translation).length(), 20.0 * t.rotation.angular_distance(b[key].rotation))
    return worst


def layers():
    return list(ABL.get_layers(seq()))


def describe(infos=None):
    return ", ".join("%d %s%s%s (%d)" % (l.index, l.name, "" if l.on else " off", " *keys*" if l.keys_go_here else "", l.keyed_frames)
                     for l in (infos if infos is not None else layers()))


def control_value(name, frame):
    values = ABL.get_control_values(seq(), [name], frame)
    return values[0] if values else None


def set_switch(name, frame, on):
    value = control_value(name, frame)
    return value is not None and ABL.set_control_values(seq(), [unreal.AnimBenchControlValue(control=value.control, number=1.0 if on else 0.0)], frame) > 0


def place(name, frame, location):
    value = control_value(name, frame)
    if value is None:
        return False
    t = value.transform
    return ABL.set_control_values(seq(), [unreal.AnimBenchControlValue(control=value.control, transform=unreal.Transform(location, t.rotation.rotator(), t.scale3d))], frame) > 0


def settings(targets=None, keep=None, head=None):
    s = unreal.AnimBenchAutoPoseSettings()
    if targets:
        parts = []
        for part, location in targets.items():
            target = unreal.AnimBenchAutoPoseTarget()
            target.part = unreal.Name(part)
            target.location = location
            parts.append(target)
        s.targets = parts
    if keep:
        s.keep_controls = [unreal.Name(n) for n in keep]
    if head is not None:
        s.head = head
    return s


def misses(result):
    return {str(p): round(m, 2) for p, m in zip(result.parts, result.misses)}


def summary(result):
    return "keyed %s, misses %s, off balance %.2f, %s" % ([str(c) for c in result.keyed_controls], misses(result), result.off_balance, result.message)


def new_sequence(name, mesh, rig):
    abtest.close_animbench_tabs()
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset(mesh) if isinstance(mesh, str) else mesh)
    ABL.set_control_rig(a, rig)
    EDITORS.open_editor_for_assets([a])
    S["current"] = name


def setup():
    S["restore_folder"] = abtest.keep_control_groups_in(FOLDER + "/ControlGroups")
    S["after_drag"] = ABL.is_auto_pose_after_dragging_on()
    new_sequence("AB_Auto", MANNY, unreal.load_asset(CR_BODY))


def prepare():
    ABL.set_playback_range(seq(), 0, 24)
    for frame in KEYS:
        ABL.set_current_frame(seq(), frame)
        R.check("Key Pose at frame %d" % frame, ABL.key_pose(seq(), False) > 10)
    R.check("Right arm on IK at frame 12, its hand IK control low in front", set_switch("arm_r_fk_ik_switch", 12, True)
            and place("hand_r_ik_ctrl", 12, REACH))
    S["base"] = sample()


# ---- CR_Mannequin_Body ----------------------------------------------------------------------------------------------------------

def reach():
    start = time.time()
    r = ABL.auto_pose(seq(), settings(), 12)
    seconds = time.time() - start
    S["posed"] = sample()
    base, posed = S["base"], S["posed"]
    R.check("AutoPose at frame 12 runs", r.done and r.frame == 12, summary(r))
    infos = layers()
    R.check("...on a new Auto-pose layer; new keys still go to Base", len(infos) == 2 and infos[1].name == "Auto-pose" and infos[1].on
            and infos[0].keys_go_here, describe(infos))
    R.check("...it moves the hips (body_ctrl), the spine and the clavicle", "body_ctrl" in [str(c) for c in r.keyed_controls]
            and any("spine" in str(c) for c in r.keyed_controls) and "clavicle_r_ctrl" in [str(c) for c in r.keyed_controls], summary(r))
    hand = (posed[(12, "hand_r")].translation - REACH).length()
    R.check("...the right hand gets to its IK control", misses(r).get("hand_r", 99.0) < 1.0 and hand < 1.5, "%s; hand_r bone %.2f cm away" % (misses(r), hand))
    R.check("...the weight stays over the feet", 0.0 <= r.off_balance < 1.5, "%.2f cm outside" % r.off_balance)
    feet = diff(posed, base, frames=(12,), names=FEET)
    R.check("...the feet stay where they were", feet < 0.5, "%.3f cm" % feet)
    drop = base[(12, "pelvis")].translation.z - posed[(12, "pelvis")].translation.z
    R.check("...the pelvis goes down", drop > 4.0, "%.1f cm" % drop)
    look = (posed[(12, "head")].translation - base[(12, "head")].translation).length()
    R.check("...the head comes along", look > 10.0, "%.1f cm" % look)
    held = diff(posed, base, frames=(0, 24))
    R.check("...frames 0 and 24 (the key poses around it) do not change", held < 0.3, "%.3f cm" % held)
    six, twelve = diff(posed, base, frames=(6,), names=("pelvis",)), diff(posed, base, frames=(12,), names=("pelvis",))
    R.check("...frame 6 is on the way there", 0.5 < six < twelve, "pelvis %.2f cm at 6, %.2f at 12" % (six, twelve))
    R.check("...in a few seconds at most", seconds < 5.0, "%.2f s" % seconds)
    R.check("Auto-pose holds at 0 and 24, keyed at 12", list(infos[1].frames) == list(KEYS), str(list(infos[1].frames)))


def undo():
    abtest.undo()


def after_undo():
    R.check("Undo takes back the whole Auto Pose, layer and all", len(layers()) == 1 and diff(sample(), S["base"]) < 0.3,
            "%s; %.3f cm" % (describe(), diff(sample(), S["base"])))


def redo():
    unreal.SystemLibrary.execute_console_command(None, "TRANSACTION REDO")


def after_redo():
    R.check("Redo brings it back", len(layers()) == 2 and diff(sample(), S["posed"]) < 0.3, "%s; %.3f cm" % (describe(), diff(sample(), S["posed"])))


def layer_off_on():
    R.check("Auto-pose off: the pose before", ABL.set_layer_on(seq(), 1, False) and diff(sample(), S["base"]) < 0.3, "%.3f cm" % diff(sample(), S["base"]))
    R.check("On: the auto pose again", ABL.set_layer_on(seq(), 1, True) and diff(sample(), S["posed"]) < 0.3, "%.3f cm" % diff(sample(), S["posed"]))


def keep():
    # From the pose before Auto Pose: without the hips the spine cannot bring the hand that low, so it falls short.
    R.check("Delete the Auto-pose layer", ABL.remove_layer(seq(), 1) and len(layers()) == 1, describe())
    before = control_value("body_ctrl", 12).transform
    r = ABL.auto_pose(seq(), settings(keep=["body_ctrl"]), 12)
    after = control_value("body_ctrl", 12).transform
    R.check("Keep body_ctrl: it runs without moving it", r.done and "body_ctrl" not in [str(c) for c in r.keyed_controls]
            and (after.translation - before.translation).length() < 0.05 and after.rotation.angular_distance(before.rotation) < 0.001, summary(r))
    R.check("...the spine does the bending", any("spine" in str(c) for c in r.keyed_controls), summary(r))
    R.check("...and it says how far the hand falls short", misses(r).get("hand_r", 0.0) > 1.0 and "hand_r is still" in r.message, r.message)


def again():
    # A second run at the same frame keys the same layer, not a new one.
    r = ABL.auto_pose(seq(), settings(), 12)
    R.check("Run again at frame 12: the same Auto-pose layer", r.done and len(layers()) == 2, describe())
    R.check("...the hand gets there", misses(r).get("hand_r", 99.0) < 1.0, summary(r))


def fk_target():
    # The left arm is on FK: a target for the left hand turns the arm (and the body as needed).
    at = sample(frames=(18,), names=("hand_l", "upperarm_l"))
    target = at[(18, "hand_l")].translation + unreal.Vector(-10.0, 30.0, -25.0)
    before = sample()
    r = ABL.auto_pose(seq(), settings(targets={"hand_l": target}), 18)
    after = sample()
    keyed = [str(c) for c in r.keyed_controls]
    R.check("A target for the left hand on FK, at frame 18", r.done and misses(r).get("hand_l", 99.0) < 1.5, summary(r))
    R.check("...its FK arm controls turn", any(c.startswith(("upperarm_l", "lowerarm_l")) for c in keyed), str(keyed))
    feet = diff(after, before, frames=(18,), names=FEET)
    R.check("...the feet stay", feet < 0.5, "%.3f cm" % feet)
    R.check("...frame 12 (the auto pose there) and 24 do not change", diff(after, before, frames=(12, 24)) < 0.3,
            "%.3f cm" % diff(after, before, frames=(12, 24)))


def errors():
    count = len(layers())
    r = ABL.auto_pose(seq(), settings(targets={"elbow_l": unreal.Vector(0, 0, 0)}), 12)
    R.check("An elbow target is refused", not r.done and "hand_l" in r.message, r.message)
    r = ABL.auto_pose(seq(), settings(keep=["no_such_ctrl"]), 12)
    R.check("...and a control the rig does not have", not r.done and "no_such_ctrl" in r.message, r.message)
    R.check("...neither changes the layers", len(layers()) == count, describe())
    ABL.take_last_warning()


def nothing():
    # Standing at frame 0 with the arms on FK: the body already suits the feet.
    before = sample(frames=(0,))
    r = ABL.auto_pose(seq(), settings(head=unreal.AnimBenchAutoPoseHead.FREE), 0)
    R.check("At the standing pose there is nothing to change", r.done and not list(r.keyed_controls) and diff(sample(frames=(0,)), before) < 0.3, summary(r))


def after_drag_switch():
    ABL.set_auto_pose_after_dragging(True)
    on = ABL.is_auto_pose_after_dragging_on()
    ABL.set_auto_pose_after_dragging(False)
    R.check("Auto Pose After Dragging switches on and off", on and not ABL.is_auto_pose_after_dragging_on())
    R.note("Auto Pose After Dragging itself needs a mouse drag: switch it on in the Pose menu and drag hand_r_ik_ctrl.")


# ---- The agent tool -------------------------------------------------------------------------------------------------------------

def registry_available():
    try:
        import toolset_registry  # noqa: F401
    except ImportError:
        return False
    return hasattr(unreal, "ToolsetRegistry") and unreal.ToolsetRegistry.is_available()


def call(toolset, tool, arguments, tag=None):
    result = unreal.ToolsetRegistry.execute_tool(PREFIX + toolset, tool, json.dumps(arguments))
    S.setdefault("pending", []).append((tag or tool, result))


def results():
    done = {}
    for tag, result in S.pop("pending", []):
        if not result.is_complete:
            R.check("%s finished" % tag, False)
            continue
        value = result.value
        if value and not result.error:
            try:
                wrapped = json.loads(value)
                value = wrapped["returnValue"] if isinstance(wrapped, dict) and "returnValue" in wrapped else wrapped
                if isinstance(value, str):
                    value = json.loads(value)
            except ValueError:
                pass
        done[tag] = (value, result.error)
    return done


def tools_1():
    if not registry_available():
        R.note("Epic's Toolset Registry plugin is off: the auto_pose tool was not tested (run_all.ps1 turns it on).")
        S["no_registry"] = True
        return
    from animbench_toolset import toolsets as animbench_toolsets
    schema = json.loads(unreal.ToolsetRegistry.get_toolset_json_schema(animbench_toolsets.AnimBenchMotionTools))
    tools = {t.get("name", "").split(".")[-1]: t for t in schema.get("tools", [])}
    R.check("AnimBenchMotionTools has auto_pose", "auto_pose" in tools, str(sorted(tools)))
    spec = tools.get("auto_pose", {})
    required = (spec.get("inputSchema") or spec.get("input_schema") or spec.get("parameters") or {}).get("required", [])
    R.check("...nothing is required", not required, str(required))
    # In body terms: [forward, left, up] cm. Chest high, well in front, to the right.
    S["tool_before"] = sample(frames=(6,))
    call("AnimBenchMotionTools", "auto_pose", {"frame": 6, "targets": json.dumps({"hand_r": [60, -22, 120]})}, "reach")
    call("AnimBenchMotionTools", "auto_pose", {"head": "sideways"}, "bad_head")
    call("AnimBenchMotionTools", "auto_pose", {"targets": json.dumps({"knee_l": [0, 0, 40]})}, "bad_part")


def tools_2():
    if S.get("no_registry"):
        return
    done = results()
    value, error = done.get("reach", (None, "not run"))
    ok = not error and isinstance(value, dict)
    R.check("auto_pose with a target in body terms", ok and value.get("frame") == 6 and value.get("layer") == "Auto-pose"
            and value.get("misses_cm", {}).get("hand_r", 99) < 1.5 and "body_ctrl" in value.get("keyed_controls", []), str(error or value)[:400])
    hand = sample(frames=(6,), names=("hand_r",))[(6, "hand_r")].translation
    R.check("...the hand is at [60, -22, 120] (mesh X -22, Y 60, Z 120)", (hand - unreal.Vector(-22.0, 60.0, 120.0)).length() < 2.0, str(hand))
    value, error = done.get("bad_head", (None, "not run"))
    R.check("...an unknown head goal is refused", bool(error) and "follow_reach" in error, str(error or value)[:300])
    value, error = done.get("bad_part", (None, "not run"))
    R.check("...and a part it cannot place", bool(error) and "hand_l" in error, str(error or value)[:300])


# ---- Other rigs -----------------------------------------------------------------------------------------------------------------

def fk_setup():
    new_sequence("AB_AutoFK", MANNY, None)


def fk_rig():
    ABL.set_playback_range(seq(), 0, 24)
    before = sample(frames=(12,))
    rest = before[(12, "hand_r")].translation
    target = unreal.Vector(rest.x * 0.6, 40.0, 60.0)
    r = ABL.auto_pose(seq(), settings(targets={"hand_r": target}), 12)
    after = sample(frames=(12,))
    R.check("Basic FK rig on Manny: a right hand target low in front", r.done and misses(r).get("hand_r", 99.0) < 2.0, summary(r))
    feet = diff(after, before, names=FEET)
    R.check("...the FK legs keep the feet where they were", feet < 1.0, "%.3f cm" % feet)
    drop = before[(12, "pelvis")].translation.z - after[(12, "pelvis")].translation.z
    R.check("...the hips go down", drop > 2.0, "%.1f cm" % drop)


def ue4_setup():
    mesh = unreal.load_asset(UE4_MANNEQUIN)
    if mesh is None:
        S["no_ue4"] = True
        return
    S["ue4_rig"] = ABL.create_control_rig(mesh, FOLDER + "/CR_UE4Mannequin")
    R.check("Create Control Rig for the engine's UE4 mannequin", S["ue4_rig"] is not None)
    if S["ue4_rig"] is None:
        S["no_ue4"] = True
        return
    new_sequence("AB_AutoUE4", mesh, S["ue4_rig"])


def ue4_rig():
    if S.get("no_ue4"):
        R.note("The UE4 mannequin (%s) was not found: the second skeleton was not tested." % UE4_MANNEQUIN)
        return
    ABL.set_playback_range(seq(), 0, 24)
    # Its feet are closer together than Manny's: a reach as low as Manny's cannot stay balanced (it says so, 2 cm off), so knee high.
    target = unreal.Vector(-25.0, 45.0, 45.0)
    ok = set_switch("arm_r_fk_ik_switch", 12, True) and place("hand_r_ik_ctrl", 12, target)
    R.check("UE4 mannequin: right arm on IK, its hand IK control low in front", ok)
    before = sample(frames=(12,))
    r = ABL.auto_pose(seq(), settings(), 12)
    after = sample(frames=(12,))
    R.check("...AutoPose gets the hand there", r.done and misses(r).get("hand_r", 99.0) < 1.5, summary(r))
    feet = diff(after, before, names=FEET)
    R.check("...the feet stay", feet < 0.5, "%.3f cm" % feet)
    R.check("...balanced", 0.0 <= r.off_balance < 1.5, "%.2f cm" % r.off_balance)


def finish():
    ABL.set_auto_pose_after_dragging(S.get("after_drag", False))
    S["restore_folder"]()
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_AutoUE4 is open; AB_Auto and AB_AutoFK are in the test folder.\nDelete /Game/_AnimBenchTest when you are done.")


abtest.run_steps([setup, wait, wait, wait, prepare, wait, reach, wait, undo, wait, wait, after_undo, redo, wait, wait, after_redo, wait,
                  layer_off_on, wait, keep, wait,
                  again, wait, fk_target, wait, errors, wait, nothing, wait, after_drag_switch, tools_1, wait, wait, tools_2, wait,
                  fk_setup, wait, wait, wait, fk_rig, wait, ue4_setup, wait, wait, wait, ue4_rig, wait, finish])
