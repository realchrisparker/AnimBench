# Phase 1: layered rig and export

Engine 5.8, Windows. Test character: `SKM_Manny_Simple` with `CR_Mannequin_Body`, base animation `MM_Idle`.

## Status

The owner tested Export, keyframing and an animation layer by hand in the editor and considers the spike proven (Phase 0 and Phase 1).

## What was added

- **The Control Rig is always a layer.** `FAnimBenchToolkit::AddControlRigTrack` makes the rig additive (`SetIsAdditive(true)`, or `EControlRigFKRigExecuteMode::Additive` for the FK rig), names the track "<rig> (Layered)" and uses the engine's layered track colour. With a layered rig an existing animation can sit under it: add an Animation track on the Character binding (Add menu) and put an AnimSequence on it. An absolute rig replaces the pose completely, so the animation had no visible effect before.
- A rig class without a Backwards Solve event cannot be layered. It falls back to the basic FK rig and logs a warning.
- Assets from Phase 0 have an absolute rig track. On open, a track with no keys is rebuilt as a layer; a track with keys is left alone and a toast says to delete it and reopen (keys cannot be carried over: the engine's own convert function clears them too).
- **Export.** Toolbar "Export" asks where to save (default: next to the AnimBench Sequence, named `<name>_Anim`) and creates the AnimSequence, or overwrites an existing one after the dialog's warning. There is no remembered export target and no Re-export button: they were removed because Export already covers it. It uses `MovieSceneToolHelpers::ExportToAnimSequence`, which plays the Sequencer through the playback range and records the skeletal mesh pose, so the result includes the animation layer and the rig. Retarget source is set. The playhead is put back afterwards. The result must be saved by the user (the asset is marked dirty and a toast links to it).
- `UAnimBenchEditorLibrary::ExportToAnimSequence(Sequence, Target)` does the same from Python or Blueprint utilities (the AnimBench tab for the sequence must be open).

## Checked in the running editor

- New asset: rig track is "CR_Mannequin_Body (Layered)"; `CR_Mannequin_Body` has a Backwards Solve event, so there was no FK fallback.
- Animation track with `MM_Idle` plays under the rig. Export gives 60 frames over 2.0 s (the playback range), retarget source `SKM_Manny`.
- Animation only (no rig track): the export matches `MM_Idle` on 88 of 89 bones. The exception is `weapon_r` (a prop bone), identical with and without the rig; probably the Mannequin mesh's own post-process, not checked.
- Rotation keys on six rig channels change the export a lot compared with animation only, so the rig really layers on top of the animation.
- Old asset with no tracks gets a layered rig track on open.

## Not checked, or known

- **A layered rig with no keys is not exactly neutral.** Against the source animation, `calf_l`, `calf_r`, `foot_l` and `foot_r` differ by about 7 degrees (the other bones match). Likely the Mannequin rig's leg IK not round-tripping the pose (backward then forward solve). Not compared against a Level Sequence in the level editor, so unknown whether Epic's own layered mode does the same.
- The rebuild path for an old asset with an absolute rig track and no keys was not exercised (no such asset was available); the keyed path (toast) neither.
- Export dialog (Save Asset dialog and overwrite warning) and the toast with the Content Browser link were not clicked by me; only the shared export function (through the Python entry point) was run.
- Undo/redo of export, very long animations (the baker steps every frame on the game thread), other skeletons.
- No export range control yet: the playback range of the sequence is used (60 frames at start). The Sequencer's playback range markers change it.

The owner added an animation layer (an Animation track under the layered rig) by hand, saved, closed the editor and reopened: the layer was still there.

## Epic's Anim Layers panel does not work with this asset

The "Anim Layers" feature of Sequencer (the layer list with Add Layer) is built on `ULevelSequence`: `UAnimLayers::GetAnimLayers` casts the focused sequence to `ULevelSequence`, stores its data as asset user data on it, and finds its Sequencer through the Level Sequence editor (`GetSequencerFromAsset`). `UAnimBenchSequence` is a plain `UMovieSceneSequence`, so that panel cannot work for it however the rig is added. The layering in AnimBench is the simpler one: a layered rig over an optional animation track. If the Anim Layers panel is wanted later, the asset would have to become a `ULevelSequence` subclass and the toolkit would have to look like the Level Sequence editor to `GetSequencerFromAsset`; that is a larger change.
