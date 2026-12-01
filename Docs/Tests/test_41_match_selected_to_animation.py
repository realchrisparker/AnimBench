# AnimBench test for issue #41 (Match Selected to Animation). Internal, not shipped.
#
# Run with Tools > Execute Python Script. It works in /Game/_AnimBenchTest/MatchAnim (nothing is saved): Manny stands on the pistol idle
# (MF_Pistol_Idle_ADS) as base animation, and the leg controls are matched to the unarmed idle (MM_Idle), the owner's case of making
# two idles blend without foot slide. It checks, on CR_Mannequin_Body (feet IK and knees; the pelvis stays) and on the Basic FK rig
# (pelvis and legs, since FK legs hang from the pelvis):
#   - over the playback range, the feet match the unarmed idle on the first, a middle and the last frame, and the arms keep the pistol
#     pose; the pistol idle stays under the rig;
#   - Undo puts the legs back; This Frame keys one frame only;
#   - nothing selected, or an animation on another skeleton, keys nothing.
# It takes about a minute, then shows the results. Delete /Game/_AnimBenchTest afterwards.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import math
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import abtest  # noqa: E402

SHOW_DIALOG = True
FOLDER = abtest.fresh_folder("/Game/_AnimBenchTest/MatchAnim")
SEQ = FOLDER + "/AB_MatchAnim"
ABL = unreal.AnimBenchEditorLibrary
R = abtest.Results("AnimBench #41: Match Selected to Animation")
CR_BODY = "/Game/Characters/Mannequins/Rigs/CR_Mannequin_Body"
IDLE = "/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle"
PISTOL = "/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS"
OTHER_SKELETON = "/Engine/Tutorial/SubEditors/TutorialAssets/Character/Tutorial_Walk_Fwd"  # UE4 Mannequin, in engine content
FEET = ["foot_l", "foot_r", "ball_l", "ball_r"]
ARMS = ["upperarm_r", "lowerarm_r", "hand_r", "hand_l"]
LEG_WORDS = ("thigh", "calf", "foot", "ball", "leg")
S = {}


def seq():
    return unreal.load_asset(SEQ)


def character():
    for c in unreal.ObjectIterator(unreal.SkeletalMeshComponent):
        ai = c.get_anim_instance()
        if c.get_owner() and c.get_world() is not None and ai and "ControlRigLayerInstance" in ai.get_class().get_name():
            return c
    return None


def rig():
    for binding in unreal.MovieSceneSequenceExtensions.get_bindings(seq()):
        for track in unreal.MovieSceneBindingExtensions.get_tracks(binding):
            if track.get_class().get_name() == "MovieSceneControlRigParameterTrack":
                for r in unreal.ObjectIterator(unreal.ControlRig):
                    if r.get_outer() == track:
                        return r
    return None


def bones(names, space=unreal.RelativeTransformSpace.RTS_COMPONENT):
    c = character()
    return {n: c.get_socket_transform(n, space) for n in names} if c else {}


def gap(a, b):
    return max([(a[n].translation - b[n].translation).length() for n in a if n in b] or [999.0])


def turn(a, b):
    """The largest rotation between the same bone in two poses, in degrees."""
    worst = 0.0
    for n in a:
        if n in b:
            p, q = a[n].rotation, b[n].rotation
            dot = min(1.0, abs(p.x * q.x + p.y * q.y + p.z * q.z + p.w * q.w))
            worst = max(worst, 2.0 * math.degrees(math.acos(dot)))
    return worst if a else 999.0


def key_frames():
    """The frames (display rate) the rig has keys on."""
    times = set()
    for binding in unreal.MovieSceneSequenceExtensions.get_bindings(seq()):
        for track in unreal.MovieSceneBindingExtensions.get_tracks(binding):
            if track.get_class().get_name() == "MovieSceneControlRigParameterTrack":
                for section in track.get_sections():
                    for ch in section.get_all_channels():
                        if hasattr(ch, "get_keys"):
                            times.update(k.get_time().frame_number.value for k in ch.get_keys())
    return sorted(times)


def select_legs(with_pelvis):
    r = rig()
    r.clear_control_selection()
    names = [str(k.name) for k in r.get_hierarchy().get_controls()]
    picked = [n for n in names if any(w in n.lower() for w in LEG_WORDS) or (with_pelvis and n.lower().startswith("pelvis"))]
    for n in picked:
        r.select_control(n, True)
    return picked


def wait():
    pass


def setup():
    abtest.close_animbench_tabs()
    a = unreal.AssetToolsHelpers.get_asset_tools().create_asset("AB_MatchAnim", FOLDER, unreal.AnimBenchSequence, unreal.AnimBenchSequenceFactory())
    a.set_editor_property("preview_mesh", unreal.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"))
    unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([a])


def run(rig_name, rig_path, with_pelvis):
    def set_rig():
        ABL.remove_animation_clips(seq())
        R.check("%s: rig set" % rig_name, ABL.set_control_rig(seq(), unreal.load_asset(rig_path) if rig_path else None))
        ABL.set_base_animation(seq(), unreal.load_asset(IDLE))

    def idle_frames():
        # The pistol idle sets the playback range; the frames are its first, middle and last.
        ABL.set_base_animation(seq(), unreal.load_asset(PISTOL))
        end = unreal.MovieSceneSequenceExtensions.get_playback_end(seq())  # the last frame (Match keys it too, like Export)
        S["frames"] = [0, end // 2, end]
        R.note("%s: frames %s; MM_Idle %.2f s, pistol idle %.2f s" % (rig_name, S["frames"], unreal.load_asset(IDLE).get_play_length(), unreal.load_asset(PISTOL).get_play_length()))
        ABL.set_base_animation(seq(), unreal.load_asset(IDLE))

    steps = [set_rig, wait, wait, idle_frames, wait]
    # The unarmed idle's feet (component space) and the pistol idle's feet and arms, on each frame, each clip alone.
    for i in range(3):
        def read_idle(i=i):
            S.setdefault("idle", {})[i] = (bones(FEET),)
        steps += [lambda i=i: ABL.set_current_frame(seq(), S["frames"][i]), wait, read_idle]
    steps += [lambda: ABL.set_base_animation(seq(), unreal.load_asset(PISTOL)), wait, wait]
    for i in range(3):
        def read_pistol(i=i):
            S.setdefault("pistol", {})[i] = (bones(FEET), bones(ARMS, unreal.RelativeTransformSpace.RTS_PARENT_BONE_SPACE))
        steps += [lambda i=i: ABL.set_current_frame(seq(), S["frames"][i]), wait, read_pistol]

    def match():
        picked = select_legs(with_pelvis)
        R.note("%s: selected %d controls: %s" % (rig_name, len(picked), ", ".join(picked[:12]) + (" ..." if len(picked) > 12 else "")))
        R.check("%s: the two idles' feet differ (else there is nothing to show)" % rig_name, gap(S["idle"][1][0], S["pistol"][1][0]) > 2.0,
                "%.1f cm" % gap(S["idle"][1][0], S["pistol"][1][0]))
        keyed = ABL.match_selected_to_animation(seq(), unreal.load_asset(IDLE), True, [])
        R.check("%s: Match Selected to Animation over the playback range" % rig_name, keyed > 0, "%d controls keyed" % keyed)
    steps += [match, wait, wait]

    for i, label in enumerate(("first", "middle", "last")):
        def check(i=i, label=label):
            feet, arms = bones(FEET), bones(ARMS, unreal.RelativeTransformSpace.RTS_PARENT_BONE_SPACE)
            R.check("%s: %s frame: the feet match the unarmed idle" % (rig_name, label), gap(feet, S["idle"][i][0]) < 1.5,
                    "%.2f cm (the pistol idle's feet were %.1f cm away)" % (gap(feet, S["idle"][i][0]), gap(S["pistol"][i][0], S["idle"][i][0])))
            R.check("%s: %s frame: the arms keep the pistol pose" % (rig_name, label), turn(arms, S["pistol"][i][1]) < 1.0,
                    "%.2f degrees" % turn(arms, S["pistol"][i][1]))
        steps += [lambda i=i: ABL.set_current_frame(seq(), S["frames"][i]), wait, check]

    def clips_check():
        clips = [s for b in unreal.MovieSceneSequenceExtensions.get_bindings(seq()) for t in unreal.MovieSceneBindingExtensions.get_tracks(b)
                 if t.get_class().get_name() == "MovieSceneSkeletalAnimationTrack" for s in t.get_sections()]
        names = [s.get_editor_property("params").get_editor_property("animation").get_name() for s in clips]
        R.check("%s: the pistol idle is still the only clip under the rig" % rig_name, names == ["MF_Pistol_Idle_ADS"], str(names))
        abtest.undo()
        ABL.set_current_frame(seq(), S["frames"][1])

    def undo_check():
        R.check("%s: Undo puts the pistol idle's feet back" % rig_name, gap(bones(FEET), S["pistol"][1][0]) < 0.5, "%.2f cm" % gap(bones(FEET), S["pistol"][1][0]))
        R.check("%s: ...and no keys are left" % rig_name, key_frames() == [], str(key_frames()[:10]))
    steps += [clips_check, wait, undo_check, wait]

    def this_frame():
        # By name this time (as a script does), with nothing selected.
        names = select_legs(with_pelvis)
        rig().clear_control_selection()
        keyed = ABL.match_selected_to_animation(seq(), unreal.load_asset(IDLE), False, names)
        R.check("%s: This Frame, controls named instead of selected" % rig_name, keyed > 0, "%d controls keyed" % keyed)
        select_legs(with_pelvis)

    def this_frame_check():
        R.check("%s: ...keys the playhead's frame only" % rig_name, key_frames() == [S["frames"][1]], str(key_frames()[:10]))
        R.check("%s: ...where the feet match the unarmed idle" % rig_name, gap(bones(FEET), S["idle"][1][0]) < 1.5, "%.2f cm" % gap(bones(FEET), S["idle"][1][0]))
        abtest.undo()
        rig().clear_control_selection()
        R.check("%s: nothing selected keys nothing" % rig_name, ABL.match_selected_to_animation(seq(), unreal.load_asset(IDLE), True, []) == 0)
        select_legs(with_pelvis)
        other = unreal.load_asset(OTHER_SKELETON)
        R.check("%s: an animation on another skeleton is refused" % rig_name, other is not None and ABL.match_selected_to_animation(seq(), other, True, []) == 0)
        R.check("%s: ...and nothing was keyed" % rig_name, key_frames() == [], str(key_frames()[:10]))
    steps += [this_frame, wait, wait, this_frame_check, wait]
    return steps


def finish():
    R.check("No asset outside the test folder changed", not abtest.dirty_outside("/Game/_AnimBenchTest"), str(abtest.dirty_outside("/Game/_AnimBenchTest")))
    R.finish(SHOW_DIALOG, "AB_MatchAnim is open (Basic FK rig, pistol idle).\nDelete /Game/_AnimBenchTest when you are done.")


abtest.run_steps([setup, wait, wait] + run("CR_Mannequin_Body", CR_BODY, False) + [wait] + run("Basic FK rig", None, True) + [finish])
