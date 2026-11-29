# AnimBench test for issues #38 (scripting tools on menus) and #39 (preview attachments). Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/Timing (nothing is saved, originals are not touched):
# an AnimBench Sequence on Manny with a walk under the Basic FK rig gets foot sync markers, footstep notifies, a speed measurement and a
# "sword" (a long thin cube) in the right hand; then a locomotion blend space is built and a notify whose Blueprint was deleted is fixed.
# It takes a few seconds (the tab needs some ticks), then shows the results in a dialog and leaves the AnimBench tab open: scrub it and
# watch the stick follow the hand, with the markers and notifies on the timeline. Delete /Game/_AnimBenchTest afterwards (don't save).
#
# The menus themselves (Timing on the toolbar, Content Browser right-click > AnimBench) run the same code; see the test comment on #38.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
ANIMS = "/Game/Characters/Mannequins/Anims/Unarmed"
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/Timing")
ABL = unreal.AnimBenchEditorLibrary
R = abtest.Results("AnimBench #38 / #39: Timing tools, menus' functions and preview attachments")
lib = unreal.EditorAssetLibrary
editors = unreal.get_editor_subsystem(unreal.AssetEditorSubsystem)
SEQ = FOLDER + "/AB_Timing"


def seq():
    return unreal.load_asset(SEQ)


def timing_sections(track_class):
    out = []
    for binding in unreal.MovieSceneSequenceExtensions.get_bindings(seq()):
        for track in unreal.MovieSceneBindingExtensions.get_tracks(binding):
            if isinstance(track, track_class):
                for section in unreal.MovieSceneTrackExtensions.get_sections(track):
                    if track_class == unreal.AnimBenchNotifyTrack:
                        notify = section.get_editor_property("notify")
                        name = notify.get_class().get_name() if notify else str(section.get_editor_property("notify_name"))
                    else:
                        name = str(section.get_editor_property("marker_name"))
                    out.append((name, section.get_start_frame()))
    return sorted(out, key=lambda x: x[1])


def setup():
    abtest.close_animbench_tabs()
    lib.duplicate_asset(ANIMS + "/Walk/MF_Unarmed_Walk_Fwd", FOLDER + "/MF_Walk")
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_Timing", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"))
    ABL.set_control_rig(a, None)
    editors.open_editor_for_assets([a])


def base_animation():
    R.check("Walk set as the base animation", ABL.set_base_animation(seq(), unreal.load_asset(FOLDER + "/MF_Walk")))


def timing():
    R.check("Add Foot Sync Markers: 4 markers", ABL.add_foot_sync_markers(seq()) == 4)
    markers = timing_sections(unreal.AnimBenchSyncMarkerTrack)
    R.check("...on frames 7, 18, 30, 40 (Right, Left, Right, Left)",
            markers == [("RightFootDown", 7), ("LeftFootDown", 18), ("RightFootDown", 30), ("LeftFootDown", 40)], str(markers))
    ABL.add_foot_sync_markers(seq())
    R.check("Running it again replaces them (still 4)", len(timing_sections(unreal.AnimBenchSyncMarkerTrack)) == 4)
    measured = ABL.measure_move_speed(seq())
    R.check("Measure Move Speed: 300 cm/s forward", measured is not None and abs(measured[1] - 300) < 5 and abs(measured[2]) < 2,
            "%.1f cm/s at %.1f deg" % (measured[1], measured[2]) if measured else "None")
    R.check("Add Footstep Notifies: 4 PlaySound notifies", ABL.add_footstep_notifies(seq(), unreal.AnimNotify_PlaySound) == 4)
    notifies = timing_sections(unreal.AnimBenchNotifyTrack)
    R.check("...at the marker frames", [f for _, f in notifies] == [7, 18, 30, 40], str(notifies))
    ABL.add_footstep_notifies(seq(), unreal.AnimNotify_PlaySound)
    R.check("Running it again replaces them (still 4)", len(timing_sections(unreal.AnimBenchNotifyTrack)) == 4)
    R.check("Missing foot bone refused", ABL.add_foot_sync_markers(seq(), "no_such_bone", "foot_r") == -1)


def attach():
    R.check("A material is refused as an attachment", not ABL.add_preview_attachment(seq(), unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial"), "hand_r"))
    R.check("Add a 'sword' (thin cube) on hand_r", ABL.add_preview_attachment(seq(), unreal.load_asset("/Engine/BasicShapes/Cube"), "hand_r",
                                                                              unreal.Vector(0, 45, 0), unreal.Rotator(0, 0, 0), unreal.Vector(0.03, 0.9, 0.03)))


def attach_check():
    R.check("It is shown on hand_r", ABL.get_shown_preview_attachments(seq()) == ["Cube@hand_r"], str(ABL.get_shown_preview_attachments(seq())))
    options = seq().call_method("GetAttachPointOptions")
    R.check("Attach To lists sockets first, then bones", len(options) > 80 and "hand_r" in options and options[0] != "root", "%d options" % len(options))


def blend_space():
    clips = [unreal.load_asset("%s/%s/MF_Unarmed_%s_%s" % (ANIMS, f, f, d)) for f in ("Walk", "Jog") for d in ("Fwd", "Right", "Bwd", "Left")]
    clips.append(unreal.load_asset(ANIMS + "/MM_Idle"))
    bs = unreal.AnimBenchBlendSpaceLibrary.create_locomotion_blend_space(clips, FOLDER, "BS_Locomotion", 90.0, 10.0)
    points = sorted((round(s.get_editor_property("sample_value").x), round(s.get_editor_property("sample_value").y)) for s in bs.get_editor_property("sample_data")) if bs else []
    R.check("Create Locomotion Blend Space: 11 samples (idle, 8 clips, backward ones at both ends)", len(points) == 11, str(points))
    R.check("...walks at 300, jogs at 600, idle at 0", (0, 0) in points and (0, 300) in points and (0, 600) in points and (-180, 600) in points and (180, 600) in points)


def missing_setup():
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.AnimNotify)
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset("BP_TempNotify", FOLDER, unreal.Blueprint, factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cls = unreal.EditorAssetLibrary.load_blueprint_class(FOLDER + "/BP_TempNotify")
    clip = lib.duplicate_asset(ANIMS + "/Walk/MF_Unarmed_Walk_Fwd", FOLDER + "/MF_Notified")
    unreal.AnimationLibrary.add_animation_notify_track(clip, "Test")
    for t in (0.2, 0.7):
        unreal.AnimationLibrary.add_animation_notify_event(clip, "Test", t, cls)


def missing_delete():
    lib.delete_asset(FOLDER + "/BP_TempNotify")


def missing_check():
    S = unreal.AnimBenchAnimSequenceLibrary
    clip = unreal.load_asset(FOLDER + "/MF_Notified")
    missing = S.find_missing_notifies(clip)
    R.check("Find Missing Notifies: the deleted Blueprint's 2 notifies", [(str(m.notify_name), m.count) for m in missing] == [("BP_TempNotify", 2)],
            str([(str(m.notify_name), m.count) for m in missing]))
    if missing:
        S.replace_notifies(clip, missing[0].notify_name, unreal.AnimNotify_PlaySound)
    R.check("...replaced with PlaySound, none missing now", len(S.find_missing_notifies(clip)) == 0
            and [str(n) for n in unreal.AnimationLibrary.get_animation_notify_event_names(clip)] == ["PlaySound"])


def finish():
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_Timing is open: scrub the timeline and watch the stick follow the right hand; the Sync Markers and Notifies tracks have the "
                          "foot markers and footsteps.\nDelete /Game/_AnimBenchTest when you are done (don't save it).")


abtest.run_steps([setup, lambda: None, lambda: None, base_animation, lambda: None, timing, attach, lambda: None, attach_check, blend_space,
                  missing_setup, missing_delete, lambda: None, missing_check, finish])
