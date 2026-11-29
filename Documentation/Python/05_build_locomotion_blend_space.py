# AnimBench example 5: build a 2D locomotion Blend Space (Direction by Speed) from folders of clips.
#
# Every Animation Sequence in FOLDERS (and their subfolders) that travels at least MIN_SPEED is measured and placed on the blend
# space at its own direction (rounded to the nearest DIRECTION_STEP degrees) and speed (cm/s). IDLE, when set, goes at the centre
# (direction 0, speed 0). Keep other clips (attacks, jumps) out of FOLDERS: anything that travels would be placed.
# With the Mannequin's sample clips, FOLDERS = ["/Game/Characters/Mannequins/Anims/Unarmed/Walk",
# "/Game/Characters/Mannequins/Anims/Unarmed/Jog"] and IDLE = "/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle" give walks at
# 300 cm/s and jogs at 600 cm/s in eight directions.
# Run with Tools > Execute Python Script. Edit the settings below first.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import math
import unreal

FOLDERS = ["/Game/Animations/Locomotion"]
IDLE = ""  # for example "/Game/Animations/Locomotion/Idle"
BLEND_SPACE_FOLDER = "/Game/Animations/Locomotion"
BLEND_SPACE_NAME = "BS_Locomotion"
DIRECTION_STEP = 45.0
MIN_SPEED = 10.0
MESH_FORWARD_YAW = 90.0  # 90 for the UE5 Mannequin (+Y forward), 0 for a mesh facing +X
SAVE = True

seq_lib = unreal.AnimBenchAnimSequenceLibrary
bs_lib = unreal.AnimBenchBlendSpaceLibrary
registry = unreal.AssetRegistryHelpers.get_asset_registry()

# Measure the clips first: the Speed axis has to reach the fastest one before samples can go on it.
placed = []
for data in [d for folder in FOLDERS for d in registry.get_assets_by_path(folder, recursive=True)]:
    clip = data.get_asset()
    if not isinstance(clip, unreal.AnimSequence) or clip.get_path_name().split(".")[0] == IDLE:
        continue
    measured = seq_lib.get_anim_move_speed(clip, "foot_l", "foot_r", MESH_FORWARD_YAW)
    if measured is None or measured[1] < MIN_SPEED:
        continue
    velocity, speed, direction = measured
    direction = round(direction / DIRECTION_STEP) * DIRECTION_STEP
    # A backward clip goes on both ends of the wrapped Direction axis, so the blend is the same from either side.
    for value in ([-180.0, 180.0] if abs(direction) == 180.0 else [direction]):
        placed.append((clip, value, round(speed)))

if not placed:
    raise RuntimeError("No travelling clips in %s" % FOLDERS)

skeleton = placed[0][0].get_editor_property("skeleton")
blend_space = bs_lib.create_blend_space(BLEND_SPACE_FOLDER, BLEND_SPACE_NAME, skeleton, False)
if blend_space is None:
    raise RuntimeError("Could not create %s/%s (does it exist already? see the Output Log)" % (BLEND_SPACE_FOLDER, BLEND_SPACE_NAME))

top_speed = math.ceil(max(speed for _, _, speed in placed) / 100.0) * 100.0
bs_lib.set_blend_space_axis(blend_space, 0, "Direction", -180.0, 180.0, int(360 / DIRECTION_STEP), False, True)
bs_lib.set_blend_space_axis(blend_space, 1, "Speed", 0.0, top_speed, 4, False, False)

if IDLE:
    bs_lib.add_blend_space_sample(blend_space, unreal.load_asset(IDLE), 0.0, 0.0, 1.0)
for clip, direction, speed in placed:
    index = bs_lib.add_blend_space_sample(blend_space, clip, direction, speed, 1.0)
    unreal.log("%-32s direction %7.1f speed %6.1f -> %s" % (clip.get_name(), direction, speed, "sample %d" % index if index >= 0 else "refused (see the Output Log)"))

if SAVE:
    unreal.EditorAssetLibrary.save_loaded_asset(blend_space)
unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([blend_space])
