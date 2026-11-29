# AnimBench example 2: key a control's rotation at two frames.
#
# An AnimBench Sequence is a regular movie scene sequence, so its Control Rig keys can be set with Unreal's Sequencer scripting API.
# Run with Tools > Execute Python Script. Edit the settings below first. Works with the tab open or closed; with the tab open the
# character follows right away.
#
# AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

import unreal

SEQUENCE_PATH = "/Game/Animations/AnimBench/AB_MyAnimation"
CONTROL = "upperarm_r_fk_ctrl"           # the control's name, as shown in the timeline under the Control Rig track
KEYS = {                                 # frame number (at the sequence's display rate, 30 fps by default): (X, Y, Z) rotation
    0: (0.0, 0.0, 0.0),
    15: (0.0, -40.0, 20.0),
}

sequence = unreal.load_asset(SEQUENCE_PATH)
if sequence is None:
    raise RuntimeError("AnimBench Sequence not found: " + SEQUENCE_PATH)

# Find the rotation channels of the control on the Control Rig track. Channel names look like "upperarm_r_fk_ctrl.Rotation.X".
channels = {}
for binding in unreal.MovieSceneSequenceExtensions.get_bindings(sequence):
    for track in unreal.MovieSceneBindingExtensions.get_tracks(binding):
        if not isinstance(track, unreal.MovieSceneControlRigParameterTrack):
            continue
        for section in unreal.MovieSceneTrackExtensions.get_sections(track):
            for channel in unreal.MovieSceneSectionExtensions.get_all_channels(section):
                name = str(channel.get_name())
                if name.startswith(CONTROL + ".Rotation."):
                    channels[name[len(CONTROL) + len(".Rotation.")]] = channel   # "X", "Y" or "Z"

if len(channels) < 3:
    raise RuntimeError("No rotation channels for %s. Open the sequence once so its Control Rig track exists, and check the control name." % CONTROL)

# One undo step for all the keys (Ctrl+Z in the editor removes them again).
with unreal.ScopedEditorTransaction("Key %s" % CONTROL):
    for frame, rotation in KEYS.items():
        for axis, value in zip("XYZ", rotation):
            channels[axis].add_key(unreal.FrameNumber(frame), value, time_unit=unreal.MovieSceneTimeUnit.DISPLAY_RATE)

unreal.log("Keyed %s at frames %s" % (CONTROL, sorted(KEYS)))
