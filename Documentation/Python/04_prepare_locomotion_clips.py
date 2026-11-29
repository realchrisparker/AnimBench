# AnimBench example 4: prepare a folder of looping locomotion clips (walks, jogs, runs, strafes).
#
# For every Animation Sequence in FOLDER (and its subfolders) this:
#   - measures how fast and which way the clip travels,
#   - turns Loop on,
#   - adds LeftFootDown / RightFootDown sync markers where the feet plant (on a "Sync" notify track),
#   - adds a footstep notify at each of those markers (on a "Footsteps" notify track),
# then saves the clips. It changes the clips in place, so try it on copies first.
# Run with Tools > Execute Python Script. Edit the settings below first.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import unreal

FOLDER = "/Game/Animations/Locomotion"
LEFT_FOOT, RIGHT_FOOT = "foot_l", "foot_r"
MESH_FORWARD_YAW = 90.0  # which way the character faces in mesh space: 90 for the UE5 Mannequin (+Y), 0 for a mesh facing +X
FOOTSTEP_NOTIFY = unreal.AnimNotify_PlaySound  # or your own: unreal.load_asset("/Game/Notifies/BP_Footstep").generated_class()
SAVE = True

seq_lib = unreal.AnimBenchAnimSequenceLibrary
registry = unreal.AssetRegistryHelpers.get_asset_registry()
clips = [d.get_asset() for d in registry.get_assets_by_path(FOLDER, recursive=True)]
clips = [c for c in clips if isinstance(c, unreal.AnimSequence)]

# Loop on for all of them in one go (one undo step). Only fields whose override is on are written.
settings = unreal.AnimBenchAnimSequenceSettings()
settings.set_editor_property("override_loop", True)
settings.set_editor_property("loop", True)
seq_lib.apply_sequence_settings(clips, settings)

for clip in clips:
    # Returns None when the clip does not travel and its feet do not step (an idle, for example).
    measured = seq_lib.get_anim_move_speed(clip, LEFT_FOOT, RIGHT_FOOT, MESH_FORWARD_YAW)
    if measured is None:
        unreal.log("%-32s does not travel; skipped" % clip.get_name())
        continue
    velocity, speed, direction = measured

    markers = seq_lib.add_foot_sync_markers(clip, LEFT_FOOT, RIGHT_FOOT, "LeftFootDown", "RightFootDown", "Sync")
    notifies = 0
    if markers:
        notifies = seq_lib.add_notifies_at_sync_markers(clip, ["LeftFootDown", "RightFootDown"], FOOTSTEP_NOTIFY, "Footsteps", True)

    unreal.log("%-32s %6.1f cm/s at %6.1f deg, %d sync markers, %d footstep notifies" % (clip.get_name(), speed, direction, markers, notifies))
    if SAVE:
        unreal.EditorAssetLibrary.save_loaded_asset(clip)
