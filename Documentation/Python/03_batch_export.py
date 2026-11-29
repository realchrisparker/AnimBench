# AnimBench example 3: export every AnimBench Sequence in a folder to an Animation Sequence next to it.
#
# Each sequence is exported to "AS_<name>" in the same folder (created, or overwritten when it exists and uses the same skeleton),
# the same as clicking Export in its tab, including its export settings (and Montage, "AM_<name>", when they ask for one).
# Run with Tools > Execute Python Script. Edit FOLDER first.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import re
import unreal

FOLDER = "/Game/Animations/AnimBench"


def animation_name(sequence_name):
    """Epic's naming convention, like the Export button: AB_Punch or Punch exports to AS_Punch."""
    return "AS_" + re.sub(r"^[A-Z]{1,4}_(?=.)", "", sequence_name)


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
    name = animation_name(sequence.get_name())
    target = unreal.load_asset("%s/%s" % (folder, name))
    if target is None:
        factory = unreal.AnimSequenceFactory()
        factory.set_editor_property("target_skeleton", skeleton)
        factory.set_editor_property("preview_skeletal_mesh", mesh)
        target = asset_tools.create_asset(name, folder, unreal.AnimSequence, factory)

    if target is not None and unreal.AnimBenchEditorLibrary.export_to_anim_sequence(sequence, target):
        unreal.EditorAssetLibrary.save_loaded_asset(target)
        exported.append(target.get_path_name())
        montage = unreal.load_asset("%s/AM_%s" % (folder, name[len("AS_"):]))  # made when the export settings ask for one
        if montage is not None:
            unreal.EditorAssetLibrary.save_loaded_asset(montage)
            exported.append(montage.get_path_name())
    else:
        failed.append("%s (see the Output Log)" % sequence.get_name())

    editors.close_all_editors_for_asset(sequence)

unreal.log("Exported %d: %s" % (len(exported), exported))
if failed:
    unreal.log_warning("Not exported: %s" % failed)
