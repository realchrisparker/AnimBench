# AnimBench test for issue #32 (an agent animates from a description): GetBoneTransforms and the motion toolset. Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/Motion (nothing is saved). It checks:
#   - GetBoneTransforms: the mesh's reference pose, the bones at a frame (with keys applied) without moving the playhead, errors;
#   - when Epic's Toolset Registry plugin is on (run_all.ps1 turns it on): AnimBenchMotionTools is registered; get_character_frame
#     finds the mannequin's axes, body parts and controls; key_poses keys a run of poses in body terms on CR_Mannequin_Body (move, to,
#     turn with each sign, switches, copy_from) and the bones end up where asked, in one undo step; bad poses key nothing;
#     describe_pose reports lift, facing, torso and the checks; key_poses on the Basic FK rig (keyed relative to parent bones);
#   - the AnimBench agent skill is registered, at the path the agent instructions give;
#   - the agent instructions (AGENTS.md, CLAUDE.md) name real toolsets and tools, and writing them keeps the rest of a file, keeps
#     its line ends and replaces the section instead of adding a second one (in a temporary folder, not the project).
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
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/Motion")
SEQ = FOLDER + "/AB_Motion"
ABL = unreal.AnimBenchEditorLibrary
R = abtest.Results("AnimBench #32: motion tools")
CR_BODY = "/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body"
MANNY = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
EDITORS = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
TOOLSET = "animbench_toolset.toolsets.AnimBenchMotionTools"
FORWARD = unreal.Vector(0.0, 1.0, 0.0)  # Unreal mannequins face +Y, their left is +X.
LEFT = unreal.Vector(1.0, 0.0, 0.0)
S = {}


def seq():
    return unreal.load_asset(SEQ)


def wait():
    pass


def bones(frame, names=(), reference=False):
    return {str(b.name): b.transform for b in ABL.get_bone_transforms(seq(), [unreal.Name(n) for n in names], frame, reference)}


def near(a, b, tolerance):
    return (a - b).length() <= tolerance


def registry_available():
    try:
        import toolset_registry  # noqa: F401
    except ImportError:
        return False
    return hasattr(unreal, "ToolsetRegistry") and unreal.ToolsetRegistry.is_available()


def call(tool, arguments, tag=None):
    result = unreal.ToolsetRegistry.execute_tool(TOOLSET, tool, json.dumps(arguments))
    S.setdefault("pending", []).append((tag or tool, result))


def results():
    """Tag -> (value, error) of the registry calls made since the last time, once they have finished."""
    done = {}
    for tag, result in S.pop("pending", []):
        if not result.is_complete:
            R.check("%s finished" % tag, False)
            continue
        value = result.value
        if value and not result.error:
            # The registry wraps what a tool returns: {"returnValue": ...}.
            try:
                wrapped = json.loads(value)
                if isinstance(wrapped, dict) and "returnValue" in wrapped:
                    value = wrapped["returnValue"]
            except ValueError:
                pass
        done[tag] = (value, result.error)
    return done


def setup():
    abtest.close_animbench_tabs()
    S["restore_folder"] = abtest.keep_control_groups_in(FOLDER + "/ControlGroups")
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_Motion", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset(MANNY))
    ABL.set_control_rig(a, unreal.load_asset(CR_BODY))
    EDITORS.open_editor_for_assets([a])


# ---- GetBoneTransforms -------------------------------------------------------------------------------------------------------

def bone_library():
    ABL.set_playback_range(seq(), 0, 60)
    ABL.set_current_frame(seq(), 5)
    rest = bones(-1, (), True)
    S["rest"] = rest
    R.check("GetBoneTransforms reference pose gives every bone", len(rest) > 80 and "pelvis" in rest and "foot_l" in rest, "%d bones" % len(rest))
    R.check("...in the mesh's space: the left thigh is at +X, the toes ahead of the ankle at +Y",
            rest["thigh_l"].translation.x > 5.0 and rest["ball_l"].translation.y > rest["foot_l"].translation.y,
            "thigh_l %s, ball_l %s" % (rest["thigh_l"].translation, rest["ball_l"].translation))
    parents = {str(b.name): str(b.parent) for b in ABL.get_bone_transforms(seq(), ["hand_l", "root"], -1, True)}
    R.check("...with each bone's parent", parents == {"hand_l": "lowerarm_l", "root": "None"}, str(parents))
    at = bones(20, ["pelvis", "foot_l"])
    R.check("At a frame: only the bones asked for", set(at) == {"pelvis", "foot_l"}, str(sorted(at)))
    R.check("...the playhead does not move", ABL.get_current_frame(seq()) == 5, str(ABL.get_current_frame(seq())))
    ABL.take_last_warning()
    R.check("An unknown bone gives nothing", len(ABL.get_bone_transforms(seq(), ["no_such_bone"], 0, False)) == 0)
    R.check("...and says why", "no_such_bone" in ABL.take_last_warning())


# ---- The motion toolset on CR_Mannequin_Body ----------------------------------------------------------------------------------

def motion_tools():
    if not registry_available():
        R.note("Epic's Toolset Registry plugin is off: the motion toolset was not tested (run_all.ps1 turns it on).")
        S["no_registry"] = True
        return
    from animbench_toolset import toolsets as animbench_toolsets
    cls = getattr(animbench_toolsets, "AnimBenchMotionTools", None)
    R.check("AnimBenchMotionTools is registered", cls is not None and unreal.ToolsetRegistry.is_toolset_registered(TOOLSET))
    if cls is None:
        S["no_registry"] = True
        return
    schema = json.loads(unreal.ToolsetRegistry.get_toolset_json_schema(cls))
    tools = {t.get("name", "").split(".")[-1]: t for t in schema.get("tools", [])}
    R.check("...its schema lists get_character_frame, key_poses and describe_pose",
            {"get_character_frame", "key_poses", "describe_pose"} <= set(tools), str(sorted(tools)))
    required = {name: (t.get("inputSchema") or t.get("input_schema") or t.get("parameters") or {}).get("required", []) for name, t in tools.items()}
    R.check("...only poses and frames are required", required.get("key_poses") == ["poses"] and required.get("describe_pose") == ["frames"]
            and not required.get("get_character_frame"), str(required))
    S["keys_before"] = list(ABL.get_keyed_frames(seq(), []))

    call("get_character_frame", {})
    poses = [
        {"frame": 0, "copy_from": 0},
        # Crouch on planted IK feet; bow the head; lean the body to its left.
        {"frame": 10, "controls": {"body_ctrl": {"move": [0, 0, -15]}, "head_ctrl": {"turn": {"bend": 20}}}},
        # Lift and step the left foot (forward 10, up 20) from where it is at frame 20.
        {"frame": 20, "controls": {"foot_l_ik_ctrl": {"move": [10, 0, 20]}}},
        {"frame": 30, "copy_from": 0},
        {"frame": 36, "controls": {"head_ctrl": {"turn": {"twist": 30}}, "body_ctrl": {"turn": {"lean": 15}}}},
        # Switch the left arm to IK and put the hand at a spot in front of the chest.
        {"frame": 44, "controls": {"arm_l_fk_ik_switch": {"value": True}, "hand_l_ik_ctrl": {"to": [30, 20, 120]}}},
        {"frame": 50, "copy_from": 0, "controls": {"head_ctrl": {"turn": {"bend": -15}}}},
    ]
    S["poses"] = poses
    call("key_poses", {"poses": json.dumps(poses)})
    call("key_poses", {"poses": json.dumps([{"frame": 55, "controls": {"no_such_ctrl": {"move": [0, 0, 1]}}}])}, "bad_control")
    call("key_poses", {"poses": json.dumps([{"frame": 55, "controls": {"body_ctrl": {"move": [0, 0, 1]}}},
                                            {"frame": 56, "controls": {"head_ctrl": {"move": [0, 0, 1], "to": [0, 0, 150]}}}])}, "move_and_to")
    call("key_poses", {"poses": json.dumps([{"frame": 55, "controls": {"arm_l_fk_ik_switch": {"move": [0, 0, 1]}}}])}, "switch_move")
    call("key_poses", {"poses": "[{\"frame\": 55"}, "bad_json")


def motion_check():
    if S.get("no_registry"):
        return
    done = results()
    value, error = done.get("get_character_frame", (None, "not run"))
    info = json.loads(value) if value and not error else {}
    axes = info.get("axes_in_rig_space", {})
    R.check("get_character_frame: forward is +Y and left is +X on the mannequin",
            axes.get("forward") == [0.0, 1.0, 0.0] and axes.get("left") == [1.0, 0.0, 0.0], error or str(axes))
    standing = info.get("standing_pose", {})
    R.check("...the standing pose has the body parts", all(k in standing for k in ("pelvis", "head", "hand_l", "ankle_r", "toes_l")) and
            not info.get("missing_body_parts"), str(sorted(standing))[:300] + " missing %s" % info.get("missing_body_parts"))
    R.check("...in body terms: the left hand is to the left, the head above the pelvis",
            standing.get("hand_l", [0, 0, 0])[1] > 30 and standing.get("head", [0, 0, 0])[2] > standing.get("pelvis", [0, 0, 0])[2] + 50,
            "hand_l %s, head %s" % (standing.get("hand_l"), standing.get("head")))
    lengths = info.get("lengths_cm", {})
    R.check("...limb lengths", 35 < lengths.get("thigh", 0) < 55 and 20 < lengths.get("forearm", 0) < 35, str(lengths))
    controls = info.get("body_part_controls", {})
    R.check("...the controls for each body part", "hand_l_ik_ctrl" in controls.get("hand_l", []) and "foot_r_ik_ctrl" in controls.get("ankle_r", []),
            str({k: controls.get(k) for k in ("hand_l", "ankle_r")}))
    R.check("...the whole-body controls and the switches", "body_ctrl" in info.get("whole_body_controls", []) and
            info.get("switches_now", {}).get("leg_l_fk_ik_switch") is True and info.get("switches_now", {}).get("arm_l_fk_ik_switch") is False,
            "%s %s" % (info.get("whole_body_controls"), info.get("switches_now")))

    value, error = done.get("key_poses", (None, "not run"))
    keyed = json.loads(value).get("keyed", []) if value and not error else []
    R.check("key_poses keys every pose", [k["frame"] for k in keyed] == [p["frame"] for p in S["poses"]], error or str(keyed))
    R.check("...copy_from keys every control", keyed and keyed[0]["controls_keyed"] > 50, str(keyed[:1]))
    frames = list(ABL.get_keyed_frames(seq(), []))
    R.check("...the frames are keyed", all(f in frames for f in (0, 10, 20, 30, 36, 44, 50)), str(frames))

    for tag, needle in (("bad_control", "no_such_ctrl"), ("move_and_to", "both move and to"), ("switch_move", "value"), ("bad_json", "JSON")):
        value, error = done.get(tag, (None, None))
        R.check("Bad poses are an error (%s)" % tag, bool(error) and needle in error, (error or value or "")[:200])
    R.check("...and key nothing, not even the good poses before them", 55 not in frames, str(frames))

    rest = S["rest"]
    b0, b10, b20, b30 = bones(0), bones(10), bones(20), bones(30)
    S["b10"] = b10
    drop = b0["pelvis"].translation.z - b10["pelvis"].translation.z
    R.check("move: body_ctrl 15 cm down lowers the pelvis 15 cm", abs(drop - 15.0) < 1.0, "%.2f cm" % drop)
    R.check("...while the IK foot stays planted", near(b0["foot_r"].translation, b10["foot_r"].translation, 0.5),
            "%s vs %s" % (b0["foot_r"].translation, b10["foot_r"].translation))
    target = b0["foot_l"].translation + unreal.Vector(0.0, 10.0, 20.0)  # forward is +Y
    R.check("move: the left foot 10 cm forward and 20 cm up", near(b20["foot_l"].translation, target, 1.0),
            "%s vs %s" % (b20["foot_l"].translation, target))
    R.check("copy_from: frame 30 is the frame 0 pose", near(b30["pelvis"].translation, b0["pelvis"].translation, 0.2) and
            near(b30["foot_l"].translation, b0["foot_l"].translation, 0.2))
    b44 = bones(44, ["hand_l"])
    hand = b44["hand_l"].translation
    body = [hand.dot(FORWARD), hand.dot(LEFT), hand.z]
    R.check("to: an IK hand (switched to IK in the same pose) goes to [30, 20, 120] in body terms",
            abs(body[0] - 30) < 2 and abs(body[1] - 20) < 2 and abs(body[2] - 120) < 2, str([round(v, 1) for v in body]))

    call("describe_pose", {"frames": [0, 10, 20, 36, 50]})
    call("describe_pose", {"frames": [0, 2, 4, 6, 8, 10], "summary_only": True}, "describe_range")


def describe_check():
    if S.get("no_registry"):
        return
    done = results()
    value, error = done.get("describe_pose", (None, "not run"))
    info = json.loads(value) if value and not error else {}
    frames = info.get("frames", {})
    R.check("describe_pose describes each frame", set(frames) == {"0", "10", "20", "36", "50"}, error or str(sorted(frames)))
    if not frames:
        return
    f0, f10, f20, f36, f50 = (frames[k] for k in ("0", "10", "20", "36", "50"))
    R.check("...feet: both planted at rest, the left lifted 20 cm at frame 20",
            f0["feet"]["l"]["planted"] and f0["feet"]["r"]["planted"] and abs(f0["feet"]["l"]["lift"]) < 1.0 and
            not f20["feet"]["l"]["planted"] and abs(f20["feet"]["l"]["heel_lift"] - 20.0) < 1.5 and f20["feet"]["r"]["planted"],
            "%s / %s" % (f0["feet"], f20["feet"]))
    tip = f10["facing"]["head"]["tipped_down"] - f0["facing"]["head"]["tipped_down"]
    R.check("turn bend +20: the head tips down 20 degrees", abs(tip - 20.0) < 3.0, "%.1f" % tip)
    tip = f50["facing"]["head"]["tipped_down"] - f0["facing"]["head"]["tipped_down"]
    R.check("turn bend -15: the head tips up 15 degrees", abs(tip + 15.0) < 3.0, "%.1f" % tip)
    turned = f36["facing"]["head"]["turned_left"] - f0["facing"]["head"]["turned_left"]
    R.check("turn twist +30: the head turns 30 degrees to the character's left", abs(turned - 30.0) < 4.0, "%.1f" % turned)
    lean = f36["torso"]["leaning_left"] - f0["torso"]["leaning_left"]
    R.check("turn lean +15 on body_ctrl: the torso leans to the character's left", lean > 5.0, "%.1f degrees" % lean)
    R.check("...the positions are in body terms (the left hand is to the left)", f0["positions"]["hand_l"][1] > 10, str(f0["positions"].get("hand_l")))
    R.check("...balance: the pelvis over the feet at rest", all(abs(v) < 10 for v in f0["balance"]["pelvis_over_feet"]), str(f0.get("balance")))
    R.check("...elbow and knee bends", "knee_l_bend" in f0["limbs"] and "elbow_r_bend" in f0["limbs"] and f10["limbs"]["knee_l_bend"] > f0["limbs"]["knee_l_bend"] + 10,
            "%s -> %s" % (f0["limbs"].get("knee_l_bend"), f10["limbs"].get("knee_l_bend")))
    checks = info.get("checks", {})
    R.check("...checks: no planted foot slides in the crouch-and-step", checks.get("planted_feet_sliding") == [] and checks.get("feet_through_floor") == [],
            str(checks)[:300])
    value, error = done.get("describe_range", (None, "not run"))
    info = json.loads(value) if value and not error else {}
    R.check("describe_pose summary_only leaves out positions", info and all("positions" not in f for f in info["frames"].values()) and "fastest" in info.get("checks", {}),
            (error or value or "")[:200])


def undo():
    if S.get("no_registry"):
        return
    # One undo step takes back the whole key_poses call (describe_pose and the bad calls made no transaction).
    abtest.undo()


def undo_check():
    if S.get("no_registry"):
        return
    frames = list(ABL.get_keyed_frames(seq(), []))
    R.check("Undo takes back the whole key_poses call", frames == S["keys_before"], str(frames))


# ---- The Basic FK rig ---------------------------------------------------------------------------------------------------------

def fk_rig():
    if S.get("no_registry"):
        return
    R.check("Basic FK rig set", ABL.set_control_rig(seq(), None))


def fk_key():
    if S.get("no_registry"):
        return
    S["fk0"] = bones(0, ["pelvis", "head", "foot_l"])
    # Frame 0 first: a control's only key holds at every frame, so frame 0 would turn too.
    call("key_poses", {"poses": json.dumps([{"frame": 0, "copy_from": 0}, {"frame": 12, "controls": {"pelvis_CONTROL": {"move": [5, 0, -10]}, "head_CONTROL": {"turn": {"bend": 25}}}}])})
    call("describe_pose", {"frames": [0, 12]})


def fk_check():
    if S.get("no_registry"):
        return
    done = results()
    value, error = done.get("key_poses", (None, "not run"))
    R.check("Basic FK rig: key_poses", not error and value and '"controls_keyed":2' in value, (error or value or "")[:200])
    b12 = bones(12, ["pelvis", "head"])
    target = S["fk0"]["pelvis"].translation + unreal.Vector(0.0, 5.0, -10.0)
    R.check("...move goes through the parent bone: the pelvis is 5 cm forward and 10 cm down", near(b12["pelvis"].translation, target, 1.0),
            "%s vs %s" % (b12["pelvis"].translation, target))
    value, error = done.get("describe_pose", (None, "not run"))
    info = json.loads(value) if value and not error else {}
    frames = info.get("frames", {})
    tip = frames["12"]["facing"]["head"]["tipped_down"] - frames["0"]["facing"]["head"]["tipped_down"] if frames else None
    R.check("...turn bend +25 tips the head down 25 degrees", tip is not None and abs(tip - 25.0) < 3.0, error or str(tip))


# ---- The agent skill ----------------------------------------------------------------------------------------------------------

def skill():
    if S.get("no_registry") or not hasattr(unreal, "AgentSkill"):
        R.note("Agent skills were not tested (the Toolset Registry plugin is off).")
        return
    from animbench_toolset import skills as animbench_skills
    cls = animbench_skills.AnimBenchAnimateFromDescriptionSkill
    cdo = cls.get_default_object()
    description = cdo.get_editor_property("description")
    R.check("The AnimBench agent skill is registered with a description", "AnimBench" in description, description[:120])
    # Agents find skills through Epic's skill toolset (a C++ toolset: <module>.<class>, tools named like the C++ functions).
    name = "ToolsetRegistry.AgentSkillToolset"
    if not unreal.ToolsetRegistry.is_toolset_registered(name):
        R.note("%s is not registered: listing the skill was not tested." % name)
        return
    S["skill_calls"] = [("list", unreal.ToolsetRegistry.execute_tool(name, "ListSkills", "{}"))]


def skill_check():
    calls = S.pop("skill_calls", [])
    if not calls:
        return
    _, result = calls[0]
    text = (result.value or "") if result.is_complete and not result.error else ""
    R.check("...and agents can list it through the skill toolset", "AnimBenchAnimateFromDescription" in text,
            (result.error or text)[:300] if result.is_complete else "not finished")
    try:
        listed = json.loads(text)
        listed = listed.get("returnValue", listed)
        path = next(k for k in listed if "AnimBenchAnimateFromDescription" in k)
    except (ValueError, StopIteration, AttributeError):
        return
    from animbench_toolset import agent_setup
    R.check("...at the path the agent instructions give", path == agent_setup.SKILL_PATH, path)
    result = unreal.ToolsetRegistry.execute_tool("ToolsetRegistry.AgentSkillToolset", "GetSkills", json.dumps({"SkillPaths": [path]}))
    S["skill_details"] = result


def skill_details_check():
    result = S.pop("skill_details", None)
    if result is None:
        return
    text = (result.value or "") if result.is_complete and not result.error else ""
    R.check("...and read its instructions", "key_poses" in text and "describe_pose" in text, (result.error or text)[:200])


# ---- Agent instructions (AGENTS.md, CLAUDE.md) ---------------------------------------------------------------------------------

def agent_instructions():
    import re
    import shutil
    import tempfile
    from animbench_toolset import agent_setup

    text = agent_setup.INSTRUCTIONS
    if not S.get("no_registry"):
        from animbench_toolset import toolsets
        names = toolsets.TOOLSET_NAMES
        R.check("The agent instructions name every AnimBench toolset", all(n in text for n in names), str(names))
        tools = {t for cls in toolsets.TOOLSET_CLASSES for t in dir(cls) if not t.startswith("_")}
        named = set(re.findall(r"`([a-z]+(?:_[a-z]+)+)`", text)) - {"list_toolsets", "describe_toolset", "call_tool", "toolset_name",
                                                                   "tool_name"}
        R.check("...and only tools that exist", named <= tools, str(sorted(named - tools)))
        try:
            agent_setup.register_menu()  # init_unreal.py already did this; again must be harmless
            menu_error = ""
        except Exception as error:
            menu_error = str(error)
        R.check("Tools > Write Agent Instructions (AnimBench) registers", not menu_error, menu_error)

    folder = tempfile.mkdtemp(prefix="abagent")
    try:
        claude = os.path.join(folder, "CLAUDE.md")
        with open(claude, "w", encoding="utf-8", newline="") as f:
            f.write("# My project\r\n\r\nKeep this line.\r\n")
        R.check("has_instructions is false before writing", not agent_setup.has_instructions(folder))
        written = agent_setup.write_agent_instructions(folder)
        R.check("write_agent_instructions writes AGENTS.md and CLAUDE.md", sorted(os.path.basename(p) for p in written) == ["AGENTS.md", "CLAUDE.md"],
                str(written))
        with open(claude, encoding="utf-8", newline="") as f:
            first = f.read()
        R.check("...keeps what CLAUDE.md had, and its CRLF line ends", first.startswith("# My project\r\n\r\nKeep this line.\r\n")
                and "list_open_sequences" in first and "\n" not in first.replace("\r\n", ""), repr(first[:80]))
        agent_setup.write_agent_instructions(folder)
        with open(claude, encoding="utf-8", newline="") as f:
            second = f.read()
        R.check("...and writing again replaces the section (one copy, file unchanged)", second == first and second.count(agent_setup.BEGIN) == 1,
                str(second.count(agent_setup.BEGIN)))
        with open(os.path.join(folder, "AGENTS.md"), encoding="utf-8", newline="") as f:
            agents = f.read()
        R.check("...a new AGENTS.md has only the section", agents == agent_setup.section(), repr(agents[:80]))
        R.check("has_instructions is true after writing", agent_setup.has_instructions(folder))
    finally:
        shutil.rmtree(folder, ignore_errors=True)


def finish():
    S["restore_folder"]()
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_Motion is open.\nDelete /Game/_AnimBenchTest when you are done.")


abtest.run_steps([setup, wait, wait, wait, bone_library, wait, motion_tools, wait, wait, motion_check, wait, wait, describe_check, undo, wait,
                  undo_check, fk_rig, wait, wait, fk_key, wait, wait, fk_check, skill, wait, skill_check, wait, skill_details_check,
                  agent_instructions, finish])
