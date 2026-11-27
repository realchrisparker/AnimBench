# Phase 0 spike: notes

Engine 5.8, Windows. Test character: UE5 Mannequin (`SKM_Manny_Simple`) with `CR_Mannequin_Body`.

## What works (checked in the running editor)

- `AnimBench Sequence` can be created (factory) and opens in its own tab through the asset definition. No level is involved.
- Layout: viewport top left, Details docked right, the Sequencer timeline across the whole bottom.
- The character is spawned into the toolkit's own preview world and posed with the shipped full-body Control Rig. 998 channels, all controls shown as gizmos.
- Clicking a control in the viewport selects it and shows the gizmo. Dragging the gizmo rotates the control and auto-keys it into the Sequencer track. The tab shows the dirty marker.
- Scrubbing the timeline works.
- Save, close, reopen in a fresh editor session keeps the Control Rig keys (12 keys on 6 channels in the check).

## Not checked

- Whether "AnimBench Sequence" shows in the Content Browser's New menu under Animation (the asset was created through the factory from Python, not the menu).
- Undo/redo of key edits, copy/paste of keys, the curve editor.
- Cooking and packaging a project that has the plugin enabled.
- Anything with a skeleton other than the Mannequin.

## Known limitations

- **No marquee selection.** Dragging in empty viewport space moves the camera instead of box-selecting controls. When a marquee ends in an asset editor, `FControlRigEditMode::FrustumSelect` does `static_cast<FAnimationViewportClient*>` on the viewport client and calls `GetBoneDrawMode()`, which reads `ConfigOption->...`. Our client is a plain `FEditorViewportClient`, so that read hit garbage memory and crashed the editor (found 2026-11-26). `FAnimBenchViewportClient` now returns false from `CanUseDragTool()` and only calls `ModeTools->StartTracking` when a gizmo axis is grabbed, so the Control Rig marquee never starts. Proper fix: build the viewport on Persona's `FAnimationViewportClient` (needs an `IPersonaPreviewScene`), then re-enable marquee.

## Design, and where it differs from the handoff

- **Possessable, not spawnable.** The character is a possessable binding saved in the asset, resolved at runtime to an actor the toolkit spawns from `PreviewMesh`. The effect is the same as a spawnable (the asset carries the character, nothing comes from a level) and avoids writing a spawn register. Revisit if a spawnable is needed for export.
- **Own mode manager.** `FAnimBenchToolkit::CreateEditorModeManager` creates an `FAssetEditorModeManager` that knows the preview scene. The viewport client and the Sequencer's toolkit host both use it. This is what lets Epic's Control Rig track editor and `FControlRigEditMode` work outside the Level Editor: the track editor finds its mode tools through `ISequencer::GetToolkitHost()->GetEditorModeManager()`.
- **Order matters in `Initialize`:** preview scene, then mode manager, then `InitAssetEditor` (tabs are created inside it), then Sequencer (needs the toolkit host), then character setup. The timeline tab holds an `SBox` that is filled once the Sequencer exists.
- **Only three track types** are allowed in the Add menu: Control Rig, skeletal animation and 3D transform (`IsTrackSupportedImpl`).
- **Auto-key is on** by default so moving a control keys it.
- **Defaults for new assets** come from Project Settings > Plugins > AnimBench (`UAnimBenchSettings`). This project sets them in `Config/DefaultAnimBench.ini` to the Mannequin and `CR_Mannequin_Body`.
- The Sequencer outliner is widened to 380 px on first use. At the default 250 px the track names are squeezed out by the lock and mute columns.

## Places that depend on engine internals (put behind one adapter before shipping)

- `FAnimBenchToolkit::AddControlRigTrack` repeats the steps of a private static function in `ControlRigParameterTrackEditor.cpp` (create track, create rig instance, bind to mesh, initialize, create section). The public pieces it uses are `UMovieSceneControlRigParameterTrack::CreateControlRigSection`, `FControlRigAssetStrongReference` and `FControlRigObjectBinding`.
- `FAnimBenchToolkit::ActivateControlRigEditMode` mirrors `FControlRigParameterTrackEditor::GetEditMode(true)`.
- `FControlRigEditMode` header pulls in Persona and RigVM headers, so the module depends on `Persona` and `RigVM`.
- The editor tests rely on the Control Rig track editor reacting to Sequencer events; nothing in this plugin calls it directly.

## Next

- Phase 1: export. `UControlRigSequencerEditorLibrary::ExportAnimSequenceFromSequencer` takes an `FMovieSceneBindingProxy` and may work with this sequence; otherwise `MovieSceneToolHelpers::ExportToAnimSequence`. Set the retarget source on export (see the handoff gotchas).
- A toolbar button to key all controls at the current frame ("key pose").
- Pick a better way to change the character on an existing asset (changing the Control Rig class currently only logs a message).
