# AnimBench test for issue #19 (Animation Sequence tools). Internal, not shipped.
#
# Run with Tools > Execute Python Script. It copies three Mannequin clips into /Game/_AnimBenchTest/Seq (nothing is saved, and the
# originals are not touched), runs every check, shows the results in a dialog, and leaves the walk open so you can look at its
# markers, notifies and curve. Delete /Game/_AnimBenchTest afterwards (don't save it).
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
ANIMS = "/Game/Characters/Mannequins/Anims/Unarmed"
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/Seq")
L = unreal.AnimBenchAnimSequenceLibrary
AL = unreal.AnimationLibrary
R = abtest.Results("AnimBench #19: Animation Sequence tools")

walk = abtest.copy(ANIMS + "/Walk/MF_Unarmed_Walk_Fwd", FOLDER)
jog = abtest.copy(ANIMS + "/Jog/MF_Unarmed_Jog_Left", FOLDER)
idle = abtest.copy(ANIMS + "/MM_Idle", FOLDER)

# Move speed
r = L.get_anim_move_speed(walk)
R.check("Walk speed about 300 cm/s, direction about 0", r is not None and abs(r[1] - 300) < 5 and abs(r[2]) < 2,
        "%.1f cm/s at %.1f deg" % (r[1], r[2]) if r else "None")
r = L.get_anim_move_speed(jog)
R.check("Jog Left speed about 600 cm/s, direction about -90", r is not None and abs(r[1] - 600) < 5 and abs(r[2] + 90) < 2,
        "%.1f cm/s at %.1f deg" % (r[1], r[2]) if r else "None")
R.check("Idle refused (nothing travels)", L.get_anim_move_speed(idle) is None)


def our_markers(clip):
    return sorted((str(m.get_editor_property("marker_name")), round(m.get_editor_property("time"), 3))
                  for m in AL.get_animation_sync_markers(clip) if str(m.get_editor_property("marker_name")).endswith("FootDown"))


# Foot sync markers
n = L.add_foot_sync_markers(walk)
marks = our_markers(walk)
R.check("4 foot markers added", n == 4, str(marks))
expected = {"LeftFootDown": [0.593, 1.359], "RightFootDown": [0.236, 0.981]}  # Epic's hand-placed L / R markers in this clip
near = all(any(abs(t - e) <= 1.0 / 30 + 1e-3 for e in expected[name]) for name, t in marks)
R.check("Markers within a frame of Epic's own L / R markers", near)
R.check("Running again replaces them (still 4)", L.add_foot_sync_markers(walk) == 4 and len(our_markers(walk)) == 4)
abtest.undo()
abtest.undo()
R.check("Undo twice removes them", len(our_markers(walk)) == 0)
L.add_foot_sync_markers(walk)
R.check("'AnimBench' track refused", L.add_foot_sync_markers(walk, track_name="AnimBench") == 0 and len(our_markers(walk)) == 4)

# Footstep notifies
names = ["LeftFootDown", "RightFootDown"]
R.check("4 footstep notifies added", L.add_notifies_at_sync_markers(walk, names, unreal.AnimNotify_PlaySound, "Footsteps", True) == 4)
L.add_notifies_at_sync_markers(walk, names, unreal.AnimNotify_PlaySound, "Footsteps", True)
R.check("Again with clear_track: still 4", len(AL.get_animation_notify_events(walk)) == 4)
R.check("Unknown marker names refused", L.add_notifies_at_sync_markers(walk, ["Nope"], unreal.AnimNotify_PlaySound, "Footsteps", True) == 0)

# Replace notify states
states = L.replace_notify_states(walk, "PlaySound", unreal.AnimNotifyState_TimedParticleEffect)
R.check("4 notifies became TimedParticleEffect states", len(states) == 4 and [str(x) for x in AL.get_animation_notify_event_names(walk)] == ["TimedParticleEffect"])
abtest.undo()
R.check("Undo brings the PlaySound notifies back", [str(x) for x in AL.get_animation_notify_event_names(walk)] == ["PlaySound"])
R.check("Unknown notify name refused", len(L.replace_notify_states(walk, "NoSuchNotify", unreal.AnimNotifyState_TimedParticleEffect)) == 0)

# Curve windows
L.set_curve_windows(walk, "DisableHandIK", [unreal.Vector2D(0.2, 0.5), unreal.Vector2D(0.55, 0.8), unreal.Vector2D(1.4, 2.0)], 0.1, 1.0, 0.0)
times, values = AL.get_float_keys(walk, "DisableHandIK")
keys = list(zip([round(t, 3) for t in times], [round(v, 2) for v in values]))
R.check("Curve windows merged and clipped", keys == [(0.0, 0.0), (0.1, 0.0), (0.2, 1.0), (0.8, 1.0), (0.9, 0.0), (1.3, 0.0), (1.4, 1.0), (1.5, 1.0)], str(keys))

# Bulk settings
s = unreal.AnimBenchAnimSequenceSettings()
R.check("Nothing overridden: refused", L.apply_sequence_settings([walk, jog], s) == 0)
s.set_editor_property("override_rate_scale", True)
s.set_editor_property("rate_scale", 1.5)
s.set_editor_property("override_interpolation", True)
s.set_editor_property("interpolation", unreal.AnimInterpolationType.STEP)
n = L.apply_sequence_settings([walk, jog], s)
R.check("Rate 1.5 and Step written to both clips", n == 2 and all(c.get_editor_property("rate_scale") == 1.5 for c in (walk, jog)))
abtest.undo()
R.check("Undo puts them back", all(c.get_editor_property("rate_scale") == 1.0 for c in (walk, jog)))
s2 = unreal.AnimBenchAnimSequenceSettings()
s2.set_editor_property("override_additive", True)
s2.set_editor_property("additive_anim_type", unreal.AdditiveAnimationType.AAT_LOCAL_SPACE_BASE)
s2.set_editor_property("ref_pose_type", unreal.AdditiveBasePoseType.ABPT_ANIM_FRAME)
R.check("Additive with no base clip refused", L.apply_sequence_settings([walk], s2) == 0)

R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))

unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([walk])
walk = jog = idle = None
R.finish(SHOW_DIALOG, "The walk is open: look at the Sync and Footsteps notify tracks and the DisableHandIK curve.\n"
                      "Delete /Game/_AnimBenchTest when you are done (don't save it).")
