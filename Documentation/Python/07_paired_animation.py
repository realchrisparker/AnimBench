# AnimBench example 7: a paired animation. Two characters in one AnimBench Sequence, each with its own animation, exported together.
#
# Creates an AnimBench Sequence with an Attacker and a Victim standing in front of it, puts an animation under each, and exports
# AS_<Name>_Attacker and AS_<Name>_Victim (in one shared space: play both on characters standing on the same spot and they line up).
# Run with Tools > Execute Python Script. Edit the settings below first. The AnimBench tab opens and the steps run over the next
# second or so (the characters live in the tab, which needs a few editor ticks to set them up).
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import unreal

FOLDER = "/Game/Animations/AnimBench"                                    # where the AnimBench Sequence and the exports go
NAME = "Takedown"                                                        # AB_Takedown, exported as AS_Takedown_<Role>
ATTACKER_MESH = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
VICTIM_MESH = "/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple"
ATTACKER_ANIMATION = "/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS"
VICTIM_ANIMATION = "/Game/Characters/Mannequins/Anims/Death/MM_Death_Front_01"
VICTIM_LOCATION = unreal.Vector(0.0, 250.0, 0.0)                         # cm from the Attacker, which faces +Y: 2.5 m in front of it
VICTIM_YAW = 180.0                                                       # turned to face the Attacker

ABL = unreal.AnimBenchEditorLibrary
sequence = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_" + NAME, FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
if sequence is None:
    raise RuntimeError("Could not create %s/AB_%s (does it exist already?)" % (FOLDER, NAME))
ABL.set_preview_mesh(sequence, unreal.load_asset(ATTACKER_MESH))
ABL.set_control_rig(sequence, None)    # the Basic FK rig; pass a Control Rig such as CR_Mannequin_Body to use that instead
unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([sequence])


def add_victim():
    ABL.add_second_character(sequence, unreal.load_asset(VICTIM_MESH), "Victim")
    ABL.set_role_placement(sequence, "Victim", VICTIM_LOCATION, VICTIM_YAW)


def animate():
    # role="Victim" picks the character; left out, a function acts on the first character (the Attacker).
    ABL.set_base_animation(sequence, unreal.load_asset(ATTACKER_ANIMATION))
    ABL.set_base_animation(sequence, unreal.load_asset(VICTIM_ANIMATION), role="Victim")
    ABL.set_role_root_motion(sequence, "Victim", True)   # the Victim falls back: its animation moves the character


def export():
    exported = ABL.export_animations(sequence, "%s/AS_%s" % (FOLDER, NAME))
    for animation in exported:
        unreal.EditorAssetLibrary.save_loaded_asset(animation)
    unreal.EditorAssetLibrary.save_loaded_asset(sequence)
    unreal.log("Paired animation %s: exported %s" % (sequence.get_name(), [a.get_name() for a in exported]))


# Each step on a later editor tick, a moment apart.
steps = [add_victim, animate, export]
state = {"time": 0.0}


def tick(delta):
    state["time"] += delta
    if state["time"] < 0.5:
        return
    state["time"] = 0.0
    if steps:
        steps.pop(0)()
    else:
        unreal.unregister_slate_post_tick_callback(state["handle"])


state["handle"] = unreal.register_slate_post_tick_callback(tick)
