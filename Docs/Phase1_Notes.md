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

- **A layered `CR_Mannequin_Body` with no keys is not exactly neutral, and that is the rig, not AnimBench.** Against the source animation, `calf_l`, `calf_r`, `foot_l` and `foot_r` differ by about 7 degrees (the other bones match). Checked three ways on `MM_Idle`: our pipeline with `CR_Mannequin_Body` and Epic's own Level Sequence with a layered `CR_Mannequin_Body` give identical numbers; our pipeline with the plain FK rig has no leg difference. The owner suspected the Mannequin rig (its controls stretch bones). The exact cause inside the rig (probably its leg IK not round-tripping) was not traced.
- **The export length used to follow the keys; fixed.** Sequencer's "Keep Playback Range in Section Bounds" (`USequencerSettings::SetKeepPlayRangeInSectionBounds`, default on) resized the playback range to the extent of the section keys. The Control Rig section has no bounds, so its keys decided: with no animation track, keys on frames 0 to 30 shrank a 60 frame export to 30 frames, and one key at frame 24000 made an 800 second (24000 frame) export. `CreateSequencer` now turns the setting off, so the playback range stays what the user sets. Checked: the range stayed 0 to 60 and every export was 60 frames after keys at frames 0 to 30 and at frame 24000. A user can still turn the setting back on in Sequencer's menu; it is switched off again each time an asset is opened.
- The rebuild path for an old asset with an absolute rig track and no keys was not exercised (no such asset was available); the keyed path (toast) neither.
- Export dialog (Save Asset dialog and overwrite warning) and the toast with the Content Browser link were not clicked by me; only the shared export function (through the Python entry point) was run.
- Undo/redo of export, very long animations (the baker steps every frame on the game thread; the 800 second test took about 18 seconds per export).
- No export range control of our own yet: the sequence's playback range is used (60 frames at start), subject to the setting above.

The owner added an animation layer (an Animation track under the layered rig) by hand, saved, closed the editor and reopened: the layer was still there.

## Any skeleton

The owner requires AnimBench to work on any skeleton and mesh (buyers bring their own; the owner has two enemy skeletons). Checked with Python scripts in the editor, using the basic FK rig (no Control Rig asset supplied), a layered rig track, a base export, then keys on four rotation channels and a second export:

| Character | Skeleton | Result |
| --- | --- | --- |
| UE4 Mannequin (`SK_Mannequin`) | UE4 skeleton, 68 bones | FK layered track with 614 channels; both exports ok; the keys changed bones. |
| Quinn (`SKM_Quinn_Simple`) | UE5 Mannequin skeleton, 89 bones | FK layered track with 927 channels; both exports ok; retarget source `SKM_Quinn`. |
| Two tiny placeholder skeletons from the `AnimatorKit` plugin (1 and 3 bones) | Non-humanoid | Layered FK track, exports ok, keys applied. |
| TwinBlast (Paragon, 204 bones) | `TwinBlast_Skeleton` | FK layered track; both exports ok; the keys changed bones. (Before the fix below it wrongly got the Mannequin rig.) |

**The rig follows the mesh (fixed 2026-11-27).** The gap was: a new asset starts from the project defaults (`UAnimBenchSettings`: Manny and `CR_Mannequin_Body`), and choosing another character's mesh swapped the mesh but kept the Mannequin rig and its track. Nothing checked that a Control Rig fits the mesh. What happens now:
- When the rig track is built, the rig is checked against the mesh: it fits when it has at least 60 percent of the mesh's bones by name. (The direction matters: `CR_Mannequin_Body` has 346 bones against the Mannequin mesh's 89, because the rig adds bones of its own, so the rig's bones missing from the mesh say nothing. A first version of the check used that direction and wrongly rejected the Mannequin rig on the Mannequin.) The recorded skeleton of the track is saved in the asset (`RigSkeleton`).
- A rig that does not fit, or has no Backwards Solve event, is replaced by the basic FK rig. The user gets a message, the log has the reason, and the Control Rig property is cleared (empty means FK). Returning to the first mesh later does not bring the old rig back; pick it again.
- Changing the mesh in Details to one on the same skeleton swaps it in place and keeps the keys. A different skeleton rebuilds the Control Rig track for the new mesh and drops the keys on the old track; if the track has keys the user is asked first and can say no. Changing the Control Rig in Details works the same way.
- An asset opened with a track built for a different skeleton than the mesh now uses is rebuilt if it has no keys, and reported if it has.
- Scripting: `set_preview_mesh` and `set_control_rig` do the same without asking.

### Second pass (2026-11-27)

- **Both kinds of Control Rig.** In 5.8 a new Control Rig is not a Blueprint by default (`RigVM.BlueprintIndependentAssets` is on, so the Content Browser makes a `ControlRigRuntimeAsset`). The old property only held Blueprint classes, so a rig made in 5.8 could not be picked at all. The asset now stores an `FControlRigAssetSoftReference` (`ControlRig`), which holds either kind; the project setting is `DefaultControlRig`. Assets saved with the old `ControlRigClass` are moved over on load (checked on the owner's two saved assets; their files were not changed). Rig modules (parts for modular rigs; Epic ships some with the Control Rig Modules plugin) are not listed and are refused with a message.
- **Control Rig picker.** The Details row is a menu: "Basic FK rig", then the rigs made for the mesh's skeleton (Epic's own `FControlRigClassFilter`, the one Sequencer's "Add Control Rig" uses: the rig's preview mesh or imported hierarchy is on a compatible skeleton, and it has a Backwards Solve event), then a submenu with the rigs made for other skeletons. Repeated names get their folder (this project has four `CR_Mannequin_Body`: one per animation pack). Picking a rig that the bone check rejects asks whether to use it anyway; Yes keeps it (controls for bones the mesh lacks do nothing), No uses the FK rig. From Python: `set_control_rig(sequence, rig, True)`.
- **Undo.** Changing the mesh or the rig is one transaction (Preview Mesh row, Control Rig row, Python). The preview character is not part of the asset, so after undo and redo the toolkit puts the mesh back on it, rebinds the rigs on the restored tracks and drops the rigs whose tracks were undone.
- **Animation clips for the old skeleton** are removed when the mesh moves to a skeleton they cannot play on (the question before the switch says so); undo brings them back. Clips on a compatible skeleton stay.
- **No mesh:** the viewport says "No character yet. Pick a Preview Mesh in the Details panel to start", or that the mesh could not be loaded.
- **Loading fix:** rigs are force-loaded. Without it, an asset opened while the editor is still loading in the background (for example right after startup) found no rig and fell back to FK.

Checked with a script in the editor: rig lists for Manny (1 made for it, 4 in all) and TwinBlast (none made for it); migration; factory default; mesh change Manny to Quinn to TwinBlast with keys and an `MM_Idle` clip, then undo (rig track, 6 keys and the clip back, character back on Quinn), redo, undo; rig change to FK and undo (4 keys back); a forced Mannequin rig on TwinBlast (track built, export works); an asset with no mesh, then a mesh, undo (character gone), redo; a 5.8 Control Rig asset as the rig (track built; the two in the project are rig modules, now refused). No ensures. Speed: opening an asset 0.15 s for Manny or TwinBlast; export 1.0 ms per frame (Manny with its rig), 0.7 ms (TwinBlast, FK). The Details rows and the rig menu were looked at in the editor; their dialogs were not clicked.

Checked in the editor: Manny with `CR_Mannequin_Body` keeps its rig; Quinn (same skeleton) keeps the rig and the keys; TwinBlast gets the FK rig, the property is cleared and the keys are dropped; a TwinBlast asset asked to use `CR_Mannequin_Body` (at creation, or later) ends up on FK; Quinn with `CR_Mannequin_Body` keeps it; a UE4 Mannequin (68 bones, all of them also in the Mannequin rig by name) accepts `CR_Mannequin_Body`, which is the name-based rule working as intended (not looked at in the viewport).

Still not tested:
- The owner's two enemy skeletons (they are in the game project, not this one); a rig other than FK or the Mannequin rig made for another skeleton; a real (posable) 5.8 Control Rig asset; skeletons larger than 204 bones; viewport and timeline responsiveness on a big skeleton (only scripted timings); the Details panel dialogs (only the scripting path was run).

## Epic's Anim Layers panel does not work with this asset

The "Anim Layers" feature of Sequencer (the layer list with Add Layer) is built on `ULevelSequence`: `UAnimLayers::GetAnimLayers` casts the focused sequence to `ULevelSequence`, stores its data as asset user data on it, and finds its Sequencer through the Level Sequence editor (`GetSequencerFromAsset`). `UAnimBenchSequence` is a plain `UMovieSceneSequence`, so that panel cannot work for it however the rig is added. The layering in AnimBench is the simpler one: a layered rig over an optional animation track. If the Anim Layers panel is wanted later, the asset would have to become a `ULevelSequence` subclass and the toolkit would have to look like the Level Sequence editor to `GetSequencerFromAsset`; that is a larger change.
