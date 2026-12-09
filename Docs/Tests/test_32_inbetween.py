# AnimBench test for issue #32 item 4 (in-betweening): Start In-betweening, the in-betweens layer and the agent tools. Internal,
# not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/Inbetween (nothing is saved). It checks:
#   - StartInbetweening adds an In-betweens layer that new keys go to, lists the key poses (the keyed frames and the ends) and
#     changes nothing anywhere (it is held still on every key pose);
#   - a key on it between two key poses changes that frame and leaves the key poses exactly as they were; off and on;
#   - errors (a range too short), a second layer is In-betweens 2, one undo step, deleting the layer forgets its key poses;
#   - when Epic's Toolset Registry plugin is on (run_all.ps1 turns it on): AnimBenchInbetweenTools (start_inbetweening,
#     review_motion: gaps, a foot through the floor) and key_poses on the layer (between gives the blend of the two poses, a
#     control's own amount, key poses and switches refused).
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
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/Inbetween")
SEQ = FOLDER + "/AB_Inb"
ABL = unreal.AnimBenchEditorLibrary
R = abtest.Results("AnimBench #32: in-betweening")
CR_BODY = "/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body"
MANNY = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
EDITORS = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
PREFIX = "animbench_toolset.toolsets."
KEYS = (0, 12, 24)
FRAMES = tuple(range(0, 25, 2))
BONES = ("pelvis", "spine_03", "head", "hand_l", "hand_r", "foot_l", "foot_r", "ball_l", "ball_r")
S = {}


def seq():
    return unreal.load_asset(SEQ)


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
    return ", ".join("%d %s%s%s (%d) %s" % (l.index, l.name, "" if l.on else " off", " *keys*" if l.keys_go_here else "", l.keyed_frames,
                                             list(l.key_poses) or "")
                     for l in (infos if infos is not None else layers()))


def control_value(name, frame):
    values = ABL.get_control_values(seq(), [name], frame)
    return values[0] if values else None


def moved(value, down=0.0, turn=None):
    t = value.transform
    rotation = t.rotation.rotator()
    if turn:
        rotation = unreal.MathLibrary.compose_rotators(rotation, turn)
    return unreal.AnimBenchControlValue(control=value.control, transform=unreal.Transform(t.translation - unreal.Vector(0, 0, down), rotation, t.scale3d))


def setup():
    abtest.close_animbench_tabs()
    S["restore_folder"] = abtest.keep_control_groups_in(FOLDER + "/ControlGroups")
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_Inb", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset(MANNY))
    ABL.set_control_rig(a, unreal.load_asset(CR_BODY))
    EDITORS.open_editor_for_assets([a])


def prepare():
    ABL.set_playback_range(seq(), 0, 24)
    # Key poses on Base: stand at 0, crouch with the right arm up and the left foot pushed into the floor at 12, stand at 24.
    for frame in KEYS:
        ABL.set_current_frame(seq(), frame)
        R.check("Key Pose at frame %d" % frame, ABL.key_pose(seq(), False) > 10)
    body, arm, foot = control_value("body_ctrl", 12), control_value("upperarm_r_fk_ctrl", 12), control_value("foot_l_ik_ctrl", 12)
    if not (body and arm and foot):
        R.check("body_ctrl, upperarm_r_fk_ctrl and foot_l_ik_ctrl found", False)
        return
    ABL.set_control_values(seq(), [moved(body, down=12.0), moved(arm, turn=unreal.Rotator(0, 0, 60)), moved(foot, down=6.0)], 12)
    ABL.set_current_frame(seq(), 0)
    S["base"] = sample()


# ---- Start In-betweening --------------------------------------------------------------------------------------------------------

def start():
    dip = (S["base"][(12, "pelvis")].translation - S["base"][(0, "pelvis")].translation).length()
    R.check("The key pose at frame 12 crouches", dip > 5.0, "pelvis moved %.2f cm" % dip)
    ABL.take_last_warning()
    R.check("A range with no frame between is refused", ABL.start_inbetweening(seq(), 5, 6, "") == -1)
    R.check("...and that says why", "no frame between" in ABL.take_last_warning())
    index = ABL.start_inbetweening(seq(), -1, -1, "")
    infos = layers()
    R.check("StartInbetweening adds layer 1, In-betweens, and new keys go to it", index == 1 and len(infos) == 2 and infos[1].name == "In-betweens"
            and infos[1].keys_go_here and infos[1].on, describe(infos))
    R.check("...its key poses are the keyed frames and the ends", list(infos[1].key_poses) == list(KEYS), describe(infos))
    R.check("...it is keyed on them only", list(infos[1].frames) == list(KEYS), str(list(infos[1].frames)))
    R.check("...Base has no key poses list", not list(infos[0].key_poses), describe(infos))
    worst = diff(sample(), S["base"])
    R.check("...and it changes nothing anywhere", worst < 0.3, "%.3f cm" % worst)


def key_between():
    arm = control_value("upperarm_r_fk_ctrl", 6)
    R.check("A key on the in-betweens layer at frame 6", ABL.set_control_values(seq(), [moved(arm, turn=unreal.Rotator(0, 0, -40))], 6) > 0)
    S["keyed"] = sample()
    changed = diff(S["keyed"], S["base"], frames=(6,), names=("hand_r",))
    R.check("...changes frame 6", changed > 3.0, "hand_r moved %.2f cm" % changed)
    same = diff(S["keyed"], S["base"], frames=KEYS)
    R.check("...and leaves the key poses exactly as they were", same < 0.3, "%.3f cm" % same)
    R.check("...the key is on the layer, Base keeps its 3 keyed frames", layers()[1].keyed_frames == 4 and layers()[0].keyed_frames == 3, describe())
    R.check("Off: the plain curves again", ABL.set_layer_on(seq(), 1, False) and diff(sample(), S["base"]) < 0.3, "%.3f cm" % diff(sample(), S["base"]))
    R.check("On: the in-between again", ABL.set_layer_on(seq(), 1, True) and diff(sample(), S["keyed"]) < 0.3, "%.3f cm" % diff(sample(), S["keyed"]))
    ABL.set_key_layer(seq(), 1)


def second():
    S["before_second"] = describe()
    index = ABL.start_inbetweening(seq(), 0, 12, "")
    infos = layers()
    R.check("A second one from 0 to 12 is In-betweens 2", index == 2 and infos[2].name == "In-betweens 2", describe(infos))
    R.check("...held on 0, 6 (the first layer's key, which is on) and 12", list(infos[2].key_poses) == [0, 6, 12], describe(infos))


def undo():
    abtest.undo()


def second_undo():
    R.check("Undo takes back the whole Start In-betweening", describe() == S["before_second"], "%s vs %s" % (describe(), S["before_second"]))


def named():
    index = ABL.start_inbetweening(seq(), 0, 24, "Agent Pass")
    R.check("A name of its own", index == 2 and layers()[2].name == "Agent Pass", describe())
    R.check("Deleting it forgets its key poses", ABL.remove_layer(seq(), 2) and len(layers()) == 2, describe())
    ABL.set_key_layer(seq(), 1)


# ---- The toolsets ---------------------------------------------------------------------------------------------------------------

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
        R.note("Epic's Toolset Registry plugin is off: AnimBenchInbetweenTools was not tested (run_all.ps1 turns it on).")
        S["no_registry"] = True
        return
    from animbench_toolset import toolsets as animbench_toolsets
    cls = getattr(animbench_toolsets, "AnimBenchInbetweenTools", None)
    R.check("AnimBenchInbetweenTools is registered", cls is not None and unreal.ToolsetRegistry.is_toolset_registered(PREFIX + "AnimBenchInbetweenTools"))
    if cls is None:
        S["no_registry"] = True
        return
    schema = json.loads(unreal.ToolsetRegistry.get_toolset_json_schema(cls))
    tools = {t.get("name", "").split(".")[-1]: t for t in schema.get("tools", [])}
    R.check("...with its tools", {"start_inbetweening", "review_motion"} <= set(tools), str(sorted(tools)))
    required = {name: (t.get("inputSchema") or t.get("input_schema") or t.get("parameters") or {}).get("required", []) for name, t in tools.items()}
    R.check("...nothing is required", not any(required.values()), str(required))
    call("AnimBenchInbetweenTools", "review_motion", {})
    call("AnimBenchMotionTools", "key_poses", {"poses": json.dumps([{"frame": 12, "controls": {"head_ctrl": {"turn": {"twist": 20}}}}])}, "key_pose_frame")
    call("AnimBenchMotionTools", "key_poses", {"poses": json.dumps([{"frame": 8, "controls": {"arm_r_fk_ik_switch": {"value": True}}}])}, "switch")
    call("AnimBenchMotionTools", "key_poses", {"poses": json.dumps([{"frame": 3, "between": {"from": 0, "to": 12, "amount": 0.5},
                                                                     "controls": {"upperarm_l_fk_ctrl": {"amount": 0.0}}}])}, "between")


def tools_2():
    if S.get("no_registry"):
        return
    done = results()
    value, error = done.get("review_motion", (None, "not run"))
    ok = not error and isinstance(value, dict)
    R.check("review_motion reviews the in-betweens layer's key poses", ok and value.get("key_poses") == list(KEYS) and value.get("range") == [0, 24],
            str(error or value)[:300])
    gaps = value.get("gaps", []) if ok else []
    R.check("...gap by gap, with the body parts that move", [[g["from"], g["to"]] for g in gaps] == [[0, 12], [12, 24]]
            and "pelvis" in gaps[-1]["moving"] and "arc_cm" in gaps[-1]["moving"]["pelvis"], str(gaps)[:400])
    floor = [p for p in (value.get("problems", []) if ok else []) if p.get("foot_through_floor") == "l"]
    R.check("...and finds the left foot through the floor around frame 12", floor and floor[0]["frames"][0] <= 12 <= floor[0]["frames"][1],
            str(value.get("problems") if ok else error)[:400])
    value, error = done.get("key_pose_frame", (None, "not run"))
    R.check("key_poses refuses a key pose's frame on the in-betweens layer", bool(error) and "key poses" in error, str(error or value)[:300])
    value, error = done.get("switch", (None, "not run"))
    R.check("...and a switch", bool(error) and "Base" in error, str(error or value)[:300])
    value, error = done.get("between", (None, "not run"))
    R.check("key_poses with between keys a breakdown", not error, str(error or value)[:300])
    body = {f: control_value("body_ctrl", f).transform.translation for f in (0, 3, 12)}
    middle = unreal.Vector((body[0].x + body[12].x) / 2, (body[0].y + body[12].y) / 2, (body[0].z + body[12].z) / 2)
    R.check("...between amount 0.5: body_ctrl halfway between frames 0 and 12", (body[3] - middle).length() < 0.2,
            "%s vs %s" % (body[3], middle))
    arm = {f: control_value("upperarm_l_fk_ctrl", f).transform.rotation for f in (0, 3)}
    R.check("...a control's own amount 0: upperarm_l at frame 0's pose", arm[0].angular_distance(arm[3]) < 0.01, "%.4f rad" % arm[0].angular_distance(arm[3]))
    same = diff(sample(frames=KEYS), S["base"], frames=KEYS)
    R.check("...the key poses are still exactly as they were", same < 0.3, "%.3f cm" % same)
    call("AnimBenchLayerTools", "list_layers", {})
    call("AnimBenchInbetweenTools", "start_inbetweening", {"start": 12, "end": 24, "name": "Agent Pass"})


def tools_3():
    if S.get("no_registry"):
        return
    done = results()
    value, error = done.get("list_layers", (None, "not run"))
    R.check("list_layers shows the in-betweens layer's key poses", not error and isinstance(value, list) and value[1].get("key_poses") == list(KEYS),
            str(error or value)[:300])
    value, error = done.get("start_inbetweening", (None, "not run"))
    R.check("start_inbetweening", not error and isinstance(value, dict) and value.get("name") == "Agent Pass" and value.get("key_poses") == [12, 24]
            and value.get("gaps") == [[12, 24]] and "summary" in value.get("review", {}), str(error or value)[:400])


def finish():
    S["restore_folder"]()
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_Inb is open.\nDelete /Game/_AnimBenchTest when you are done.")


abtest.run_steps([setup, wait, wait, wait, prepare, wait, start, wait, key_between, wait, second, wait, undo, wait, wait, second_undo, wait,
                  named, wait, tools_1, wait, wait, tools_2, wait, wait, tools_3, wait, finish])
