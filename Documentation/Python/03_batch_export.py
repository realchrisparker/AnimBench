# AnimBench example 3: export every AnimBench Sequence in a folder to an Animation Sequence next to it.
#
# Each sequence is exported to "<name>_Anim" in the same folder (created, or overwritten when it exists and uses the same skeleton),
# the same as clicking Export in its tab. Run with Tools > Execute Python Script. Edit FOLDER first.
#
# AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

import unreal

FOLDER = "/Game/Animations/AnimBench"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
editors = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
registry = unreal.AssetRegistryHelpers.get_asset_registry()

exported, failed = [], []
for data in registry.get_assets_by_path(FOLDER, recursive=True):
    sequence = data.get_asset()
    if not isinstance(sequence, unreal.AnimBenchSequence):
        continue

    mesh = sequence.get_editor_property("preview_mesh")
    if mesh is None:
        failed.append("%s (no Preview Mesh)" % sequence.get_name())
        continue
    skeleton = mesh.get_editor_property("skeleton")

    # The character lives in the AnimBench tab, so the tab has to be open to export.
    editors.open_editor_for_assets([sequence])

    folder = str(data.package_path)
    target_path = "%s/%s_Anim" % (folder, sequence.get_name())
    target = unreal.load_asset(target_path)
    if target is None:
        factory = unreal.AnimSequenceFactory()
        factory.set_editor_property("target_skeleton", skeleton)
        factory.set_editor_property("preview_skeletal_mesh", mesh)
        target = asset_tools.create_asset(sequence.get_name() + "_Anim", folder, unreal.AnimSequence, factory)

    if target is not None and unreal.AnimBenchEditorLibrary.export_to_anim_sequence(sequence, target):
        unreal.EditorAssetLibrary.save_loaded_asset(target)
        exported.append(target.get_path_name())
    else:
        failed.append("%s (see the Output Log)" % sequence.get_name())

    editors.close_all_editors_for_asset(sequence)

unreal.log("Exported %d: %s" % (len(exported), exported))
if failed:
    unreal.log_warning("Not exported: %s" % failed)
