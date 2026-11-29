# AnimBench test for issue #20 (export checks, Check / Describe, reports). Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/Checks (nothing is saved, originals are not touched):
#   - a walk on Manny, set up properly (loop, root motion, foot sync markers), passes the export checks;
#   - each problem is then made on purpose and must be reported with the right severity: montage slot, additive base pose,
#     keys outside the range, a loop that pops, a stretched bone, root motion off;
#   - errors stop export_to_anim_sequence, warnings do not; a severity changed in the settings is used;
#   - the asset checks find a deleted notify Blueprint, a blend space without sync markers and the wrong skeleton; Describe and
#     lint_anim_folder report them.
# It takes a minute, then shows the results. Delete /Game/_AnimBenchTest afterwards (don't save).
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import os
import re
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
ANIMS = "/Game/Characters/Mannequins/Anims/Unarmed"
MESH = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/Checks")
ABL = unreal.AnimBenchEditorLibrary
REP = unreal.AnimBenchReportLibrary
R = abtest.Results("AnimBench #20: export checks and reports")
lib = unreal.EditorAssetLibrary
editors = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
SEQ = FOLDER + "/AB_Checks"
SEV = unreal.AnimBenchCheckSeverity
S = {}


def other_skeleton_anim():
    """An animation on another skeleton: a copy of the Mannequin's skeleton (a separate skeleton asset) and an empty animation on it."""
    if "other" not in S:
        skeleton = lib.duplicate_asset("/Game/Characters/Mannequins/Meshes/SK_Mannequin", FOLDER + "/SK_OtherSkeleton")
        factory = unreal.AnimSequenceFactory()
        factory.set_editor_property("target_skeleton", skeleton)
        S["other"] = unreal.AssetToolsHelpers.get_asset_tools().create_asset("A_OtherSkeleton", FOLDER, unreal.AnimSequence, factory)
    return S["other"]


def seq():
    return unreal.load_asset(SEQ)


def checks(results):
    return [(str(r.check), r.severity) for r in results]


def found(results, check, severity):
    return (check, severity) in checks(results)


def describe(results):
    return "; ".join("%s %s: %s" % (r.severity, r.check, r.message[:80]) for r in results) or "nothing"


def set_export(**values):
    settings = seq().get_editor_property("export_settings")
    for key, value in values.items():
        settings.set_editor_property(key, value)
    seq().set_editor_property("export_settings", settings)


def rig_channel(control, channel):
    for binding in unreal.MovieSceneSequenceExtensions.get_bindings(seq()):
        for track in unreal.MovieSceneBindingExtensions.get_tracks(binding):
            if track.get_class().get_name() == "MovieSceneControlRigParameterTrack":
                for section in unreal.MovieSceneTrackExtensions.get_sections(track):
                    for c in unreal.MovieSceneSectionExtensions.get_all_channels(section):
                        name = re.sub(r"_\d+$", "", str(c.get_name()))
                        if name == control + "." + channel:
                            return c
    return None


def new_anim(name):
    mesh = unreal.load_asset(MESH)
    factory = unreal.AnimSequenceFactory()
    factory.set_editor_property("target_skeleton", mesh.get_editor_property("skeleton"))
    factory.set_editor_property("preview_skeletal_mesh", mesh)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.AnimSequence, factory)


def setup():
    abtest.close_animbench_tabs()
    lib.duplicate_asset(ANIMS + "/Walk/MF_Unarmed_Walk_Fwd", FOLDER + "/MF_Walk")
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_Checks", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset(MESH))
    ABL.set_control_rig(a, None)
    editors.open_editor_for_assets([a])


def base():
    R.check("Walk set as the base animation", ABL.set_base_animation(seq(), unreal.load_asset(FOLDER + "/MF_Walk")))
    set_export(loop=True, enable_root_motion=True, force_root_lock=False)


def clean():
    before = ABL.check_export(seq())
    S["end"] = unreal.MovieSceneSequenceExtensions.get_playback_end(seq())
    R.check("Without sync markers, a looping walk gets the FootSyncMarkers warning", found(before, "FootSyncMarkers", SEV.WARNING), describe(before))
    ABL.add_foot_sync_markers(seq())
    results = ABL.check_export(seq())
    R.check("A walk set up properly (loop, root motion, foot sync markers) passes every export check", not results, describe(results))


def montage_slot():
    set_export(export_montage=True, montage_slot="NoSuchSlot")
    results = ABL.check_export(seq())
    R.check("MontageSlot: a slot the skeleton lacks is an error", found(results, "MontageSlot", SEV.ERROR), describe(results))
    target = new_anim("AS_Stopped")
    R.check("...and export_to_anim_sequence stops (returns False)", not ABL.export_to_anim_sequence(seq(), target))
    R.check("...writing nothing into the target", unreal.AnimationLibrary.get_num_frames(target) <= 1, "%d frames" % unreal.AnimationLibrary.get_num_frames(target))
    set_export(export_montage=False, montage_slot="DefaultSlot")


def additive():
    set_export(additive_anim_type=unreal.AdditiveAnimationType.AAT_LOCAL_SPACE_BASE, base_pose_type=unreal.AdditiveBasePoseType.ABPT_ANIM_FRAME,
               base_pose_animation=other_skeleton_anim(), base_pose_frame=0)
    results = ABL.check_export(seq())
    R.check("AdditiveBasePose: a base clip on another skeleton is an error", found(results, "AdditiveBasePose", SEV.ERROR), describe(results))
    set_export(base_pose_animation=unreal.load_asset(FOLDER + "/MF_Walk"), base_pose_frame=9999)
    results = ABL.check_export(seq())
    R.check("...and so is a base frame past the clip's end", found(results, "AdditiveBasePose", SEV.ERROR), describe(results))
    set_export(additive_anim_type=unreal.AdditiveAnimationType.AAT_NONE, base_pose_animation=None, base_pose_frame=0)
    results = ABL.check_export(seq())
    R.check("...settings put back: clean again", not results, describe(results))


def keys_outside():
    channel = rig_channel("spine_01_CONTROL", "Rotation.Z")
    R.check("The FK rig's spine_01 Rotation.Z channel is there", channel is not None)
    if channel:
        S["outside_key"] = channel.add_key(unreal.FrameNumber(S["end"] + 10), 5.0)
    results = ABL.check_export(seq())
    R.check("KeysOutsideRange: a key past the end is a warning", found(results, "KeysOutsideRange", SEV.WARNING), describe(results))
    target = new_anim("AS_WithWarnings")
    R.check("...warnings do not stop export_to_anim_sequence", ABL.export_to_anim_sequence(seq(), target))
    if channel and S.get("outside_key"):
        channel.remove_key(S["outside_key"])


def loop_seam():
    channel = rig_channel("spine_01_CONTROL", "Rotation.Z")
    if channel:
        S["seam_keys"] = [channel.add_key(unreal.FrameNumber(0), 0.0), channel.add_key(unreal.FrameNumber(S["end"]), 30.0)]
    results = ABL.check_export(seq())
    R.check("LoopSeam: a last frame that does not match the first is a warning", found(results, "LoopSeam", SEV.WARNING), describe(results))

    settings = unreal.get_default_object(unreal.AnimBenchSettings)
    settings.set_editor_property("loop_seam", SEV.ERROR)
    results = ABL.check_export(seq())
    R.check("...set to Error in the settings, it is an error", found(results, "LoopSeam", SEV.ERROR), describe(results))
    settings.set_editor_property("loop_seam", SEV.OFF)
    results = ABL.check_export(seq())
    R.check("...set to Off, it is not reported", not found(results, "LoopSeam", SEV.ERROR) and not found(results, "LoopSeam", SEV.WARNING), describe(results))
    settings.set_editor_property("loop_seam", SEV.WARNING)
    if channel:
        for key in S["seam_keys"]:
            channel.remove_key(key)


def stretch():
    channel = rig_channel("lowerarm_l_CONTROL", "Location.X")
    if channel:
        S["stretch_key"] = channel.add_key(unreal.FrameNumber(0), 6.0)
    results = ABL.check_export(seq())
    R.check("StretchedBones: lowerarm_l moved 6 cm along its length is a warning", found(results, "StretchedBones", SEV.WARNING)
            and any("lowerarm_l" in r.message for r in results), describe(results))
    if channel and S.get("stretch_key"):
        channel.remove_key(S["stretch_key"])


def root_motion():
    set_export(enable_root_motion=False, force_root_lock=False)
    results = ABL.check_export(seq())
    R.check("RootMotion: a root that travels with root motion off is a warning", found(results, "RootMotion", SEV.WARNING), describe(results))
    set_export(enable_root_motion=True)
    results = ABL.check_export(seq())
    R.check("Everything put back: clean again", not results, describe(results))


def assets_setup():
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.AnimNotify)
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset("BP_TempNotify", FOLDER, unreal.Blueprint, factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cls = unreal.EditorAssetLibrary.load_blueprint_class(FOLDER + "/BP_TempNotify")
    clip = lib.duplicate_asset(ANIMS + "/Walk/MF_Unarmed_Walk_Fwd", FOLDER + "/MF_Notified")
    unreal.AnimationLibrary.add_animation_notify_track(clip, "Test")
    unreal.AnimationLibrary.add_animation_notify_event(clip, "Test", 0.3, cls)
    # Epic's walk and jog come with sync markers; copies without them make a blend space whose feet drift.
    clips = []
    for f in ("Walk", "Jog"):
        copy = lib.duplicate_asset("%s/%s/MF_Unarmed_%s_Fwd" % (ANIMS, f, f), "%s/MF_%s_NoMarkers" % (FOLDER, f))
        unreal.AnimationLibrary.remove_all_animation_sync_markers(copy)
        clips.append(copy)
    unreal.AnimBenchBlendSpaceLibrary.create_locomotion_blend_space(clips, FOLDER, "BS_NoMarkers", 90.0, 10.0)


def assets_delete():
    lib.delete_asset(FOLDER + "/BP_TempNotify")


def assets_check():
    notified = unreal.load_asset(FOLDER + "/MF_Notified")
    results = REP.check_anim_assets([notified])
    R.check("Asset check: a notify whose Blueprint was deleted is a MissingNotifyClass error", found(results, "MissingNotifyClass", SEV.ERROR), describe(results))
    bs = unreal.load_asset(FOLDER + "/BS_NoMarkers")
    results = REP.check_anim_assets([bs])
    R.check("Asset check: a walk/jog blend space without sync markers gets BlendSpaceSync", found(results, "BlendSpaceSync", SEV.WARNING), describe(results))
    walk = REP.check_anim_assets([unreal.load_asset(FOLDER + "/MF_Walk")])
    R.check("Asset check: Epic's walk has no stretched bones (it is a few percent off the reference pose, but steadily)",
            not found(walk, "StretchedBones", SEV.WARNING), describe(walk))
    other = other_skeleton_anim().get_editor_property("skeleton")
    results = REP.check_anim_assets([notified], other)
    R.check("Asset check: the wrong skeleton is an error when an expected one is given", found(results, "WrongSkeleton", SEV.ERROR), describe(results))
    lines = REP.lint_anim_folder(FOLDER, None, True)
    R.check("lint_anim_folder lists the folder's problems as lines", any("MF_Notified" in l and "has no class" in l for l in lines), "%d lines" % len(lines))
    text = REP.describe_anim_asset(notified)
    R.check("describe_anim_asset: skeleton, length and the notify", text and "SK_Mannequin" in text[0] and any(l.startswith("Length") for l in text)
            and any(l.startswith("Notify") for l in text), " | ".join(text[:3]))


def finish():
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_Checks is open. Export > Check Without Exporting shows the same checks in a window.\n"
                          "Delete /Game/_AnimBenchTest when you are done (don't save it).")


wait = lambda: None  # noqa: E731
abtest.run_steps([setup, wait, wait, base, wait, clean, montage_slot, additive, keys_outside, wait, loop_seam, wait, stretch, wait, root_motion,
                  assets_setup, assets_delete, wait, assets_check, finish])
