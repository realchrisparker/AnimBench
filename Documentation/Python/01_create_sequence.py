# AnimBench example 1: create an AnimBench Sequence for a character, give it the best rig, and open it.
#
# Run in the Unreal Editor with Tools > Execute Python Script (the Python Editor Script Plugin must be enabled).
# Edit the three paths below first.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import unreal

MESH_PATH = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"   # the character to animate
FOLDER = "/Game/Animations/AnimBench"                                # where the new asset goes
NAME = "AB_MyAnimation"                                              # name of the new asset

mesh = unreal.load_asset(MESH_PATH)
if mesh is None:
    raise RuntimeError("Mesh not found: " + MESH_PATH)

# Create the asset, the same as Add > Animation > AnimBench Sequence in the Content Browser.
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
sequence = asset_tools.create_asset(NAME, FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
if sequence is None:
    raise RuntimeError("Could not create %s/%s (does it exist already?)" % (FOLDER, NAME))

unreal.AnimBenchEditorLibrary.set_preview_mesh(sequence, mesh)

# The rigs made for this mesh's skeleton, as listed first by the rig picker. Use the first one, or the basic FK rig if there is none.
rigs = unreal.AnimBenchEditorLibrary.find_control_rigs(mesh, True)
unreal.log("Control Rigs made for %s: %s" % (mesh.get_name(), rigs))
rig = unreal.load_asset(rigs[0]) if rigs else None
unreal.AnimBenchEditorLibrary.set_control_rig(sequence, rig)

unreal.EditorAssetLibrary.save_loaded_asset(sequence)
unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([sequence])

used = unreal.AnimBenchEditorLibrary.get_control_rig(sequence)
unreal.log("Created %s with %s and %s" % (sequence.get_path_name(), mesh.get_name(), used.get_name() if used else "the basic FK rig"))
