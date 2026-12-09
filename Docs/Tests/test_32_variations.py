# AnimBench test for issue #32 item 3 (variations): rig layers, Make Variations and Export Layers. Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/Variations (nothing is saved). It checks:
#   - layers: Base alone at first; Add Layer makes a layer new keys go to, and keying on it leaves Base's keys alone; turning it
#     off takes its change away (and new keys go back to Base), on brings it back; rename, solo, errors; deleting one undoes;
#   - Make Variations with no change keys layers that give exactly Base (keying on top of Base is right);
#   - Make Variations: one layer per variation, named Variation 1, 2..., the first shown alone; they differ from Base and from each
#     other, keep the feet and the first and last frames; the same seed makes the same variation; one undo step;
#   - Set Base Animation keeps its keys on Base while new keys go to a layer;
#   - Export Layers writes one animation per layer and puts the layers back as they were;
#   - a looping animation's variations loop (first frame = last frame);
#   - the Basic FK rig (the legs are left alone);
#   - when Epic's Toolset Registry plugin is on (run_all.ps1 turns it on): AnimBenchLayerTools.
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
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/Variations")
SEQ = FOLDER + "/AB_Var"
ABL = unreal.AnimBenchEditorLibrary
R = abtest.Results("AnimBench #32: variations")
CR_BODY = "/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body"
MANNY = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
IDLE = "/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle"
EDITORS = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
TOOLSET = "animbench_toolset.toolsets.AnimBenchLayerTools"
FRAMES = (0, 6, 12, 20, 28, 34, 40)
BONES = ("pelvis", "spine_03", "head", "hand_l", "hand_r", "foot_l", "foot_r", "ball_l", "ball_r")
FEET = ("foot_l", "foot_r", "ball_l", "ball_r")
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
    """The largest difference between two samples, over the frames and bones asked for (all by default), in cm: how far a bone
    moved, or how far a point 20 cm along it moved when it turned."""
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


def settings(**values):
    s = unreal.AnimBenchVariationSettings()
    for name, value in values.items():
        s.set_editor_property(name, value)
    return s


def control_value(name, frame):
    values = ABL.get_control_values(seq(), [name], frame)
    return values[0] if values else None


def set_loop(on):
    export = seq().get_editor_property("export_settings")
    export.set_editor_property("loop", on)
    seq().set_editor_property("export_settings", export)


def setup():
    abtest.close_animbench_tabs()
    S["restore_folder"] = abtest.keep_control_groups_in(FOLDER + "/ControlGroups")
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_Var", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset(MANNY))
    ABL.set_control_rig(a, unreal.load_asset(CR_BODY))
    EDITORS.open_editor_for_assets([a])


def prepare():
    R.check("Base animation set (MM_Idle)", ABL.set_base_animation(seq(), unreal.load_asset(IDLE)))
    ABL.set_playback_range(seq(), 0, 40)
    # Base keys of its own: the body dips at frame 20.
    body = control_value("body_ctrl", 0)
    if body is None:
        R.check("body_ctrl found", False)
        return
    down = unreal.AnimBenchControlValue(control="body_ctrl", transform=unreal.Transform(body.transform.translation - unreal.Vector(0, 0, 8),
                                                                                       body.transform.rotation.rotator(), body.transform.scale3d))
    ABL.set_control_values(seq(), [body], 0)
    ABL.set_control_values(seq(), [down], 20)
    ABL.set_control_values(seq(), [body], 40)
    ABL.set_current_frame(seq(), 0)


# ---- Layers -------------------------------------------------------------------------------------------------------------------

def layers_basic():
    S["base"] = sample()
    S["base_keys"] = list(ABL.get_keyed_frames(seq(), []))
    infos = layers()
    R.check("At first there is one layer: Base, and new keys go to it", len(infos) == 1 and infos[0].name == "Base" and infos[0].keys_go_here
            and infos[0].keyed_frames == 3, describe(infos))

    index = ABL.add_layer(seq(), "Fix")
    infos = layers()
    R.check("AddLayer makes layer 1, named, on, and new keys go to it", index == 1 and len(infos) == 2 and infos[1].name == "Fix" and infos[1].on
            and infos[1].keys_go_here and not infos[0].keys_go_here, describe(infos))
    R.check("...an empty layer changes nothing", diff(sample(), S["base"]) < 0.1, "%.3f cm" % diff(sample(), S["base"]))

    # Key a change on the layer: the head turns (its only key holds at every frame).
    head = control_value("head_ctrl", 20)
    turned = unreal.Transform(head.transform.translation, unreal.MathLibrary.compose_rotators(head.transform.rotation.rotator(), unreal.Rotator(0, 0, 30)), head.transform.scale3d)
    ABL.set_control_values(seq(), [unreal.AnimBenchControlValue(control="head_ctrl", transform=turned)], 20)
    S["fix"] = sample()
    moved = diff(S["fix"], S["base"], names=("head",))
    R.check("Keying on the layer moves the character", moved > 1.0, "head moved %.2f cm" % moved)
    infos = layers()
    R.check("...the key is on the layer", infos[1].keyed_frames == 1, describe(infos))


def layers_off_on():
    R.check("SetLayerOn off", ABL.set_layer_on(seq(), 1, False))
    infos = layers()
    R.check("...the layer's change is gone", diff(sample(), S["base"]) < 0.1, "%.3f cm" % diff(sample(), S["base"]))
    R.check("...and new keys go back to Base", not infos[1].on and infos[0].keys_go_here, describe(infos))
    R.check("...Base's keys are as they were", list(ABL.get_keyed_frames(seq(), [])) == S["base_keys"] and infos[0].keyed_frames == 3,
            "%s vs %s" % (list(ABL.get_keyed_frames(seq(), [])), S["base_keys"]))
    R.check("SetLayerOn on brings the change back", ABL.set_layer_on(seq(), 1, True) and diff(sample(), S["fix"]) < 0.1,
            "%.3f cm" % diff(sample(), S["fix"]))
    R.check("...new keys still go to Base", layers()[0].keys_go_here, describe())

    R.check("SetKeyLayer 1", ABL.set_key_layer(seq(), 1) and layers()[1].keys_go_here, describe())
    R.check("RenameLayer", ABL.rename_layer(seq(), 1, "Head Turn") and layers()[1].name == "Head Turn", describe())
    R.check("AddLayer again: layer 2", ABL.add_layer(seq(), "") == 2 and layers()[2].name == "Layer 2", describe())
    R.check("SoloLayer 1: the others off, keys go to it", ABL.solo_layer(seq(), 1)
            and [l.on for l in layers()] == [True, True, False] and layers()[1].keys_go_here, describe())
    R.check("SoloLayer 0 (Base alone): every layer off", ABL.solo_layer(seq(), 0)
            and [l.on for l in layers()] == [True, False, False] and layers()[0].keys_go_here and diff(sample(), S["base"]) < 0.1, describe())

    ABL.take_last_warning()
    R.check("Base cannot be deleted", not ABL.remove_layer(seq(), 0))
    R.check("...and that says why", ABL.take_last_warning() != "")
    R.check("A layer that does not exist", not ABL.set_layer_on(seq(), 5, True))
    warning = ABL.take_last_warning()
    R.check("...says which layers there are", "2" in warning, warning)
    R.check("A blank name is refused", not ABL.rename_layer(seq(), 1, "  ") and layers()[1].name == "Head Turn", describe())

    R.check("RemoveLayer 2", ABL.remove_layer(seq(), 2) and len(layers()) == 2, describe())
    ABL.set_layer_on(seq(), 1, True)
    R.check("RemoveLayer 1: its change is gone", ABL.remove_layer(seq(), 1) and len(layers()) == 1 and diff(sample(), S["base"]) < 0.1,
            describe())


def undo():
    abtest.undo()


def layers_undo():
    infos = layers()
    R.check("Undo brings the deleted layer back, with its name and keys", len(infos) == 2 and infos[1].name == "Head Turn"
            and infos[1].keyed_frames == 1, describe(infos))
    R.check("...and its change", diff(sample(), S["fix"]) < 0.1, "%.3f cm" % diff(sample(), S["fix"]))
    ABL.remove_layer(seq(), 1)


# ---- Make Variations ----------------------------------------------------------------------------------------------------------

def zero_variation():
    made = list(ABL.make_variations(seq(), settings(count=1, timing=0.0, amplitude=0.0, drift=0.0, key_every=1)))
    infos = layers()
    R.check("MakeVariations with no change makes one layer", made == [1] and len(infos) == 2 and infos[1].name == "Variation 1"
            and infos[1].keyed_frames > 30, "%s; %s" % (made, describe(infos)))
    worst = diff(sample(), S["base"])
    R.check("...that gives exactly Base (keys on a layer add to Base correctly)", worst < 0.3, "%.3f cm" % worst)
    ABL.remove_layer(seq(), 1)


STRONG = dict(count=3, timing=3.0, amplitude=0.3, drift=5.0, seed=1)


def variations():
    ABL.set_current_frame(seq(), 12)
    made = list(ABL.make_variations(seq(), settings(**STRONG)))
    infos = layers()
    R.check("MakeVariations makes 3 layers: Variation 1 to 3", made == [1, 2, 3] and [l.name for l in infos] == ["Base", "Variation 1", "Variation 2", "Variation 3"],
            "%s; %s" % (made, describe(infos)))
    R.check("...the first one is shown alone and gets new keys", [l.on for l in infos] == [True, True, False, False] and infos[1].keys_go_here,
            describe(infos))
    R.check("...the playhead stays where it was", ABL.get_current_frame(seq()) == 12, str(ABL.get_current_frame(seq())))
    v1 = sample()
    S["v1"] = v1
    middle = FRAMES[1:-1]
    R.check("Variation 1 differs from Base", diff(v1, S["base"], frames=middle) > 1.0, "%.2f cm" % diff(v1, S["base"], frames=middle))
    R.check("...the feet stay where they are", diff(v1, S["base"], names=FEET) < 0.5, "%.3f cm" % diff(v1, S["base"], names=FEET))
    R.check("...the first and last frames are Base's", diff(v1, S["base"], frames=(0, 40)) < 0.5, "%.3f cm" % diff(v1, S["base"], frames=(0, 40)))
    ABL.solo_layer(seq(), 2)
    v2 = sample()
    R.check("Variation 2 differs from Variation 1", diff(v2, v1, frames=middle) > 1.0, "%.2f cm" % diff(v2, v1, frames=middle))
    R.check("...and keeps the feet too", diff(v2, S["base"], names=FEET) < 0.5, "%.3f cm" % diff(v2, S["base"], names=FEET))

    # The same seed again: the same first variation, numbered after the others.
    made = list(ABL.make_variations(seq(), settings(**dict(STRONG, count=1))))
    infos = layers()
    R.check("The same seed again makes Variation 4", made == [4] and infos[4].name == "Variation 4" and [l.on for l in infos] == [True, False, False, False, True],
            describe(infos))
    R.check("...the same motion as Variation 1", diff(sample(), v1) < 0.3, "%.3f cm" % diff(sample(), v1))
    ABL.remove_layer(seq(), 4)
    ABL.solo_layer(seq(), 1)


def base_keys_stay():
    keyed = [l.keyed_frames for l in layers()]
    R.check("Set Base Animation with new keys going to Variation 1", ABL.set_base_animation(seq(), unreal.load_asset(IDLE)))
    ABL.set_playback_range(seq(), 0, 40)
    infos = layers()
    R.check("...keeps the layers' keys", [l.keyed_frames for l in infos][1:] == keyed[1:], "%s vs %s" % (describe(infos), keyed))
    R.check("...and new keys still go to Variation 1", infos[1].keys_go_here, describe(infos))


def export_layers():
    exported = [a.get_name() for a in ABL.export_layers(seq(), FOLDER + "/AS_Var", [])]
    R.check("ExportLayers writes one animation per layer", exported == ["AS_Var_Variation1", "AS_Var_Variation2", "AS_Var_Variation3"], str(exported))
    infos = layers()
    R.check("...then the layers are as they were", [l.on for l in infos] == [True, True, False, False] and infos[1].keys_go_here, describe(infos))
    exported = [a.get_name() for a in ABL.export_layers(seq(), FOLDER + "/AS_One", [3])]
    R.check("ExportLayers of one layer", exported == ["AS_One_Variation3"], str(exported))
    anim = unreal.load_asset(FOLDER + "/AS_Var_Variation2")
    frames = unreal.AnimationLibrary.get_num_frames(anim) if anim else 0
    R.check("...each the length of the playback range (40 frames)", frames in (40, 41), str(frames))
    R.check("ExportLayers of a layer that does not exist", len(ABL.export_layers(seq(), FOLDER + "/AS_Bad", [9])) == 0)


def undo_variations():
    S["before_undo"] = (describe(), sample())
    made = list(ABL.make_variations(seq(), settings(count=2, seed=3)))
    R.check("MakeVariations again makes Variation 4 and 5", made == [4, 5] and layers()[5].name == "Variation 5", describe())


def undo_variations_check():
    text, before = S["before_undo"]
    R.check("Undo takes back the whole Make Variations", describe() == text, "%s vs %s" % (describe(), text))
    R.check("...and the character is as it was", diff(sample(), before) < 0.1, "%.3f cm" % diff(sample(), before))


def loop():
    for index in range(len(layers()) - 1, 0, -1):
        ABL.remove_layer(seq(), index)
    set_loop(True)
    made = list(ABL.make_variations(seq(), settings(**dict(STRONG, count=1, seed=5))))
    set_loop(False)
    R.check("A looping animation's variation", made == [1], describe())
    names = [n for n in ("head_ctrl", "spine_03_ctrl", "neck_01_ctrl", "upperarm_l_fk_ctrl") if control_value(n, 0) is not None]
    first = {n: control_value(n, 0).transform for n in names}
    last = {n: control_value(n, 40).transform for n in names}
    worst = max([(first[n].translation - last[n].translation).length() for n in names] or [99.0])
    turned = max([first[n].rotation.angular_distance(last[n].rotation) for n in names] or [99.0])
    R.check("...loops: its controls are the same at the first and last frames", worst < 0.2 and turned < 0.01,
            "%s: %.3f cm, %.4f rad" % (names, worst, turned))
    middle = sample(frames=(12, 28))
    R.check("...and it varies the animation", diff(middle, S["base"], frames=(12, 28)) > 1.0, "%.2f cm" % diff(middle, S["base"], frames=(12, 28)))


# ---- The toolset ----------------------------------------------------------------------------------------------------------------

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
        R.note("Epic's Toolset Registry plugin is off: AnimBenchLayerTools was not tested (run_all.ps1 turns it on).")
        S["no_registry"] = True
        return
    from animbench_toolset import toolsets as animbench_toolsets
    cls = getattr(animbench_toolsets, "AnimBenchLayerTools", None)
    R.check("AnimBenchLayerTools is registered", cls is not None and unreal.ToolsetRegistry.is_toolset_registered(TOOLSET))
    if cls is None:
        S["no_registry"] = True
        return
    schema = json.loads(unreal.ToolsetRegistry.get_toolset_json_schema(cls))
    tools = {t.get("name", "").split(".")[-1]: t for t in schema.get("tools", [])}
    expected = {"list_layers", "add_layer", "set_layer", "solo_layer", "remove_layer", "make_variations", "export_layers"}
    R.check("...with its tools", expected <= set(tools), str(sorted(tools)))
    required = {name: (t.get("inputSchema") or t.get("input_schema") or t.get("parameters") or {}).get("required", []) for name, t in tools.items()}
    R.check("...only what each needs is required", not required.get("make_variations") and not required.get("list_layers")
            and required.get("export_layers") == ["package_name"], str(required))
    call("list_layers", {})
    call("add_layer", {"name": "Agent Fix"})


def tools_2():
    if S.get("no_registry"):
        return
    done = results()
    value, error = done.get("list_layers", (None, "not run"))
    R.check("list_layers", not error and isinstance(value, list) and [l.get("name") for l in value] == ["Base", "Variation 1", "Variation 2", "Variation 3"],
            str(error or value)[:300])
    value, error = done.get("add_layer", (None, "not run"))
    R.check("add_layer", not error and isinstance(value, dict) and value.get("layer") == 4, str(error or value)[:300])
    call("set_layer", {"layer": "Agent Fix", "on": False, "name": "Agent Try"})
    call("solo_layer", {"layer": "1"}, "solo")
    call("solo_layer", {"layer": "No Such Layer"}, "solo_bad")


def tools_3():
    if S.get("no_registry"):
        return
    done = results()
    value, error = done.get("set_layer", (None, "not run"))
    agent = [l for l in value if l.get("index") == 4] if isinstance(value, list) else []
    R.check("set_layer by name: off and renamed", not error and agent and agent[0]["name"] == "Agent Try" and not agent[0]["on"], str(error or value)[:300])
    value, error = done.get("solo", (None, "not run"))
    R.check("solo_layer by index", not error and isinstance(value, list) and [l["on"] for l in value] == [True, True, False, False, False]
            and value[1]["keys_go_here"], str(error or value)[:300])
    value, error = done.get("solo_bad", (None, "not run"))
    R.check("...an unknown layer is an error that lists the layers", bool(error) and "Agent Try" in error, str(error or value)[:300])
    call("make_variations", {"count": 2, "seed": 9, "timing": 2})


def tools_4():
    if S.get("no_registry"):
        return
    done = results()
    value, error = done.get("make_variations", (None, "not run"))
    R.check("make_variations", not error and isinstance(value, dict) and value.get("new_layers") == [5, 6]
            and [l["name"] for l in value.get("layers", [])][5:] == ["Variation 4", "Variation 5"], str(error or value)[:400])
    call("export_layers", {"package_name": FOLDER + "/AS_Agent", "layers": "Agent Try, 3"})
    call("remove_layer", {"layer": "Agent Try"})


def tools_5():
    if S.get("no_registry"):
        return
    done = results()
    value, error = done.get("export_layers", (None, "not run"))
    names = sorted(p.split(".")[-1] for p in value) if isinstance(value, list) else []
    R.check("export_layers by name and index", not error and names == ["AS_Agent_AgentTry", "AS_Agent_Variation3"], str(error or value)[:300])
    value, error = done.get("remove_layer", (None, "not run"))
    R.check("remove_layer by name", not error and isinstance(value, list) and "Agent Try" not in [l["name"] for l in value], str(error or value)[:300])


# ---- The Basic FK rig -----------------------------------------------------------------------------------------------------------

def fk_rig():
    R.check("Basic FK rig set", ABL.set_control_rig(seq(), None))


def fk_variation():
    infos = layers()
    R.check("The Basic FK rig starts with Base alone", len(infos) == 1, describe(infos))
    base = sample()
    made = list(ABL.make_variations(seq(), settings(**dict(STRONG, count=1))))
    R.check("MakeVariations on the Basic FK rig", made == [1], describe())
    varied = sample()
    middle = FRAMES[1:-1]
    R.check("...varies the upper body", diff(varied, base, frames=middle, names=("head", "hand_l", "hand_r")) > 1.0,
            "%.2f cm" % diff(varied, base, frames=middle, names=("head", "hand_l", "hand_r")))
    R.check("...leaves the legs alone (Keep Feet)", diff(varied, base, names=FEET + ("pelvis",)) < 0.3, "%.3f cm" % diff(varied, base, names=FEET + ("pelvis",)))


def finish():
    S["restore_folder"]()
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_Var is open.\nDelete /Game/_AnimBenchTest when you are done.")


abtest.run_steps([setup, wait, wait, wait, prepare, wait, layers_basic, wait, layers_off_on, wait, undo, wait, wait, layers_undo, wait, zero_variation, wait,
                  variations, wait, base_keys_stay, wait, export_layers, wait, undo_variations, wait, undo, wait, wait, undo_variations_check, wait,
                  tools_1, wait, wait, tools_2, wait, wait, tools_3, wait, wait, tools_4, wait, wait, tools_5, wait, loop, wait,
                  fk_rig, wait, wait, wait, fk_variation, finish])
