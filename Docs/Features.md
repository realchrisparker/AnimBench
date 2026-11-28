# AnimBench: features and remaining work

Ranked in order of importance. Rank 1 is the most important. Sizes are rough guesses for planning, not promises: **S** under a day, **M** 1 to 3 days, **L** about a week, **XL** several weeks.

Status words: **done**, **partial** (works, not finished), **not started**.

## Ground rules (from the owner)

- **Works on any skeleton and any mesh.** Buyers bring their own characters, and the owner has two enemy skeletons and more coming. If it only works on the UE5 Mannequin it is unusable. This is a must for version 1.
- **The Control Rig is always a layer**, so an existing animation can sit under it.
- **Engine: 5.8 only.** 5.9 after it is released.
- **License:** proprietary, all rights reserved (see `LICENSE`). Code is not public.

## What is done

| Feature | Notes |
| --- | --- |
| AnimBench Sequence asset, factory, Content Browser entry | Shown under Add > Animation. Owner checked. |
| Editor tab: viewport top left, Details right, timeline across the bottom | No level involved. |
| Character spawned in the tab's own preview world | A possessable binding, resolved to a preview actor. |
| Pose with gizmos, key, scrub, save, close, reopen | Control Rig edit mode hosted in our own tab. |
| Layered (additive) Control Rig track | Falls back to the basic FK rig when the chosen rig has no Backwards Solve. |
| Animation track under the rig (existing animation as the base layer) | Added with Sequencer's Add menu. Owner tested, including save and reopen. |
| Export to Animation Sequence | One Export button; pick an existing asset to overwrite it. Retarget source is set. |
| Python entry points | `unreal.AnimBenchEditorLibrary`: `export_to_anim_sequence(sequence, target)`, `set_preview_mesh(sequence, mesh)`, `set_control_rig(sequence, rig, use_even_if_it_does_not_fit=False)`, `get_control_rig(sequence)`, `find_control_rigs(mesh, only_made_for_mesh=True)`. |
| The rig follows the mesh | Rig fit check, FK fallback, rebuild on a skeleton change, asking before dropping keys. |
| Both kinds of Control Rig | Control Rig Blueprints and the Control Rig assets 5.8 creates by default. Rig modules (parts for modular rigs) are refused. |
| Control Rig picker | Details row: "Basic FK rig", the rigs made for the mesh's skeleton, and a submenu with rigs made for other skeletons. A rig that does not fit asks "use it anyway?". |
| Undo of a character change | Changing the mesh or the rig is one undoable step; the preview character follows undo and redo. |
| No-mesh message | The viewport says to pick a Preview Mesh (or that it could not be loaded). |
| Marquee (box) select | Left drag in empty space selects controls, Shift adds. Done without Persona (see rank 3). |
| Export range is the playback range | Sequencer no longer resizes it to the keys. |
| Helper controls hidden on the basic FK rig (issue #33) | Controls of helper bones are masked out of the section (not drawn, not keyable) and made inactive on the FK rig (the bone follows the animation underneath); a helper bone with posable children stays. A helper is a bone matching Project Settings > AnimBench > Helper Bone Patterns (option 1) or a bone the Preview Mesh does not skin (option 2, "Hide Unskinned Bones", on by default). "Show Helper Controls" checkbox (undoable) and `set_show_helper_controls`. Manny: 25 hidden (unchanged by option 2); TwinBlast: 90 hidden with no extra patterns (33 by name, 57 unskinned: `ult_*` weapon bones, collar flaps, dog tag). Limit: Epic's FK display still draws a line from a visible bone to its first hidden child. |
| Root travel of root-locked clips (issue #37) | Export > Root Motion > "Keep Root Travel From Clips" (on by default): animation clips whose own Force Root Lock is on play in place, but Export lifts the lock for the bake (in memory, put back right after, asset not marked changed), so the export keeps their root travel. Checked: MF_Pistol_Walk_Fwd exports with its full 454 cm travel; off exports in place. |
| Plugin metadata | License file and headers, placeholder icon, 5.8 engine version. |

## Ranked work

### Must have for version 1

| Rank | Feature | Why | Status | Size | Notes |
| --- | --- | --- | --- | --- | --- |
| 1 | **Any skeleton and mesh** | Without it the plugin is unusable for anyone, including the owner. | **done** | M | Owner tested and closed it (2026-11-27). Done and checked (see `Phase1_Notes.md`): the rig follows the mesh; both kinds of Control Rig work (Blueprint rigs and 5.8's Control Rig assets); a Control Rig picker that lists the rigs made for the mesh's skeleton first; a rig the fit check rejects can be used anyway; the viewport says when there is no mesh; a mesh or rig change can be undone; animation clips made for the old skeleton are removed on a skeleton change (asked first, undoable). Still to do: test the owner's two enemy skeletons (they are in the game project, not this one); check by hand that a 200+ bone character stays responsive in the viewport and timeline (scripted numbers are fine: opening TwinBlast takes 0.15 s, export 0.7 ms per frame); click through the picker's dialogs. |
| 2 | **Export range follows the keys, not the user** | An export could come out the wrong length, silently. | **done** | S | Sequencer's "Keep Playback Range in Section Bounds" was on, so the playback range snapped to the keys (keys on frames 0 to 30 turned 60 frames into 30; a stray key far out made an 800 second export). Now off in our Sequencer: the range stays what the user sets. Checked: range stays 0 to 60 and exports stay 60 frames after keys at 0 to 30 and at frame 24000. Still to do under rank 10: make the range easy to see and set. |
| 3 | **Marquee (box) select** | A standard animator action; selecting controls one at a time is slow. | **done** | M | Owner tested and closed it (2026-11-27). Control Rig's own box select ends in `FControlRigEditMode::FrustumSelect`, which in any asset editor casts the viewport client to Persona's `FAnimationViewportClient` and crashes on ours. Instead of rebuilding the viewport on Persona, `FAnimBenchViewportClient` draws its own marquee: a plain left drag that starts in empty space (Control Rig's "Left Mouse Drag Does Marquee" setting, on by default) selects the controls whose shape pivots are inside the box; Shift adds. There is no remove: Ctrl+drag already means "move along an axis" in editor viewports, and Ctrl+click toggles single controls (as in Epic's Control Rig marquee). A drag that starts on a control is a click on it. Alt+drag orbits, right drag flies, middle drag pans. The selection reaches Sequencer. Checked in the editor with scripted mouse input: box drawn, camera still during the drag, 31 controls selected over the right arm and spine, Shift added 28 more over the left hand, click in empty space clears, Alt drag orbits, no ensures. The owner then tried it by hand. |
| 4 | **Undo, redo, dirty state, save robustness** | Animators undo constantly; lost work loses trust. | **done** | M | Checked with scripted tests (pose read back from the character after every step): undo and redo of key edits, adding an animation clip, a mesh on the same skeleton, a mesh on another skeleton (rig rebuilt, keys and clips back on undo), and a rig change all restore the asset and the pose exactly. The asset is marked modified after edits and clean after save; undo back to the saved state clears the marker. Undo with the tab closed, then reopening, works. Save, quit and reopen in a fresh editor keeps mesh, rig, keys and clips, with the same pose, including after a change to Quinn and to TwinBlast. Fixed: undoing an added animation clip (or anything that removes a section) left its pose on the character; the toolkit now restores the pose underneath, as Sequencer does when it deletes a track. Export is not an undo step (Epic turns transactions off in the baker because they break undo); it does not dirty the AnimBench asset. Closing a tab never prompts in UE5 asset editors; unsaved assets are listed when the editor exits. Gizmo drags: the owner checked by hand that a real gizmo drag keys and undoes (2026-11-27). Scripted mouse drags do not (no key, nothing to undo), so gizmo work cannot be tested with the scripted harness. |
| 5 | **Clean install and packaging check** | Fab buyers start from an empty project. | **done** | M | The owner installed the package in a fresh project and tested it by hand (2026-11-27); Win64 only for now (owner decision). Builds go to `E:\Unreal\Games\Distribution\Plugins\AnimBench\Zips`. Built on its own with `RunUAT BuildPlugin -StrictIncludes` (what Fab does): zero warnings after fixing a missing `SWidget` declaration that the shared precompiled headers had hidden. Only the editor target is built (no runtime code). Plugin dependencies declared: ControlRig and RigVM (ControlRigEditor is part of ControlRig; the rest are engine modules); the module lists Win64 in `PlatformAllowList`. `Config/FilterPlugin.ini` puts `README.md` and `LICENSE` in the package (`Docs/` is internal and left out). Brand new Blueprint-only project with only the packaged plugin and the Mannequin from the engine templates, no `DefaultAnimBench.ini`: a new asset has no mesh and no rig, the tab says to pick a mesh (logged as information, not a warning), picking Manny gives the FK rig, the rig picker lists `CR_Mannequin_Body`, keys move the pose, export gives 60 frames with the retarget source set, save works; no warnings from AnimBench, Control Rig or Sequencer. Cook and package of that project with `-cookall` succeeded with no warnings: the exported animation is in the package, the AnimBench Sequence is left out by the cooker (editor-only module), and the packaged game runs. Not checked: installing into the engine's Fab plugin folder instead of the project. |
| 6 | **Documentation, examples, listing, final icon** | Required to ship on Fab; users need to learn it. | partial (owner items left) | M | Done: user manual `Documentation/AnimBench_User_Manual.md` and three Python examples in `Documentation/Python` (all three run and checked in the editor), shipped through `Config/FilterPlugin.ini`; README rewritten for buyers (developer notes moved to `Docs/Development.md`); web copy of the manual (private artifact page, for the Fab Documentation link); Fab listing text and raw screenshots in `E:\Unreal\Games\Distribution\Plugins\AnimBench` (`Documents\Fab Listing.md`, `FAB Images\Raw_*.png`). Left for the owner: the final icon, composing the listing images, making the manual page public, a lawyer's look at `LICENSE` and the Fab license choice. Noticed while taking screenshots: on characters with many helper bones (TwinBlast) the basic FK rig draws lines to far-away bones, which looks cluttered. |

| 6a | **Paired animations: two characters (issue #34)** | Grapples, tackles, throws and takedowns need two characters on one timeline. Owner decision 2026-11-27: version 1, always two characters. | not started | XL | A: second character in the scene (reference first). B: two editable roles, each with mesh, rig and placement, posed in one viewport. C: export one animation per role in a shared space (same transform lines them up; how a game plays them is out of scope). D (stretch): contact constraints between the characters. |
| 6b | **Export settings and montage export (issue #8)** | An exported animation should come out ready to use, and as a montage when the game plays it as one. Owner decision 2026-11-27: version 1. | done | M | Built and checked with scripted tests (2026-11-27): settings on the asset ("Export" in Details: Root Motion, Animation, Additive, Montage groups; montage slot picked from the skeleton) applied on every export; montage created next to the animation, updated in place on re-export (same asset; hand-added notify and play rate kept; blend settings updated; length follows a shorter export); name clash warns and still exports the animation; additive export sets type and base pose. Montage sections from #15 built (see 6c); a section added in the montage editor survives re-export (owner checked). Still to do: a packaged-build check that the montage plays. Plan: export options saved on the asset (root motion, root lock, loop, additive, curves; "Also export a Montage", slot, blend in/out, name `AM_<Name>` next to `AS_<Name>` (Epic's prefixes)). Montage made with Unreal's montage factory; re-export updates it in place, replacing only what AnimBench owns (slot segment, its sections). One montage per role for #34. |
| 6c | **Notifies, sync markers and montage sections in the timeline (issue #15)** | Footsteps, hit windows, sync markers and sections belong to the animation; authored here, they are in the export. Owner decision 2026-11-27: version 1. | done | L | Built and checked (2026-11-27), closed; owner checked by hand, including a montage-editor section surviving re-export and notifies firing in a packaged build: the three tracks (added from the character's + menu; + menus for named notifies, notify and notify state classes, marker names; right-click Properties to edit), saved and reopened; export writes notifies and sync markers to the "AnimBench" notify track (hand-made notifies on other tracks kept, removed tracks clear it), and sections into the montage chained in time order, replacing only AnimBench's own (recorded in the montage's package metadata) and the automatic "Default" when one starts at 0. Not done: copying notifies from the clips underneath (optional). Plan: three tracks under the character: Notifies (keys and state bars, any notify class, edited in Details), Sync Markers, Montage Sections. Notifies and markers go to the Animation Sequence on an "AnimBench" notify track; sections go to the montage (6b). Re-export replaces only what AnimBench owns; hand-added notifies survive (the engine keeps them on re-export by default). Optional: copy notifies from the clips underneath. |

### Daily animator workflow (version 1 candidates)

| Rank | Feature | Why | Status | Size | Notes |
| --- | --- | --- | --- | --- | --- |
| 7 | **Add existing animation as a base layer, in one click** | The owner's main reason for layering. Today it takes the Add menu. | done | S | Built and checked (2026-11-27), owner checked by hand, closed: "Base Animation" toolbar menu with an asset picker (only animations that fit the Preview Mesh's skeleton; no montages or mesh-space additives); the pick replaces the clips under the rig with one at frame 0, sets the playback range to its length (nearest whole frame) and frames the timeline; one undo step; "Remove Animation Clips" in the same menu; Python `set_base_animation`. |
| 8 | **Key pose button (issue #7)** | Quick blocking: key every control (or the selected ones) at this frame. | done | S | Built and checked (2026-11-27), owner checked by hand, closed: "Key Pose" toolbar button keys the selected controls, or all of them when none is selected (helper controls hidden from the timeline are skipped), at the playhead, as one undo step. Python `key_pose`. Companion: "Key Pose and Remove Clips" in the Base Animation menu (issue #36) keeps an animation's pose as rig keys. |
| 9 | **Export settings** | Moved to the must-haves as 6b (with montage export). | | | |
| 10 | **Playback range and loop controls** | Defines the export length (see rank 2); needed for looping preview. | partial | S | Sequencer already has range markers; make them obvious and add a loop toggle. |
| 11 | **Import an existing Animation Sequence for editing** | Edit shipped clips instead of starting over. | not started | L | Bake the clip into rig keys. The engine has a bake-to-Control-Rig path. Watch the retarget-offset gotcha: measure the offset first and check bone lengths at several frames afterwards. |
| 12 | **Pose copy, paste, mirror** | Symmetric poses are most of character animation. | not started | M | |
| 13 | **Onion skin and trajectories** | Spacing and arcs are hard to judge without them. | not started | L | |
| 14 | **Tween and blend tools** | Fast in-betweens between neighbouring keys or poses. | not started | M to L | |
| 15 | **Pose library** | Reuse poses (stances, hit poses) across animations. | not started | M | |
| 16 | **Notifies and sync markers in the tab** | Moved to the must-haves as 6c. | | | |
| 17 | **Preview settings** | Camera, lighting, floor, background, reference pose. | not started | S to M | |
| 18 | **Epic's Anim Layers panel** | The layer list with Add Layer. | not started | XL | Not needed for the layering we have. The panel only works with Level Sequence assets, so supporting it means rebuilding the asset on `ULevelSequence` and making the tab look like the Level Sequence editor. Only do this if the owner wants that panel. |

### Scripting tools (from the original plan; the owner will decide what goes in version 1)

These are the Blueprint and Python tools from the Apex Meridian code, described in `AnimationEditorTools_Plugin_Handoff.md`. They are ranked below the authoring work. Nothing here exists in AnimBench yet. A second Editor module, `AnimBenchScripting`, is reserved for them.

| Rank | Feature | Why | Status | Size | Notes |
| --- | --- | --- | --- | --- | --- |
| 19 | **Clean up and rename the existing code** | Prerequisite for everything below. | not started | M | Remove `Apex` names and game-specific comments, one log category, Python names change with class names, license header on every file. Copy the code, do not move it. |
| 20 | **Animation sequence tools** | Bulk settings, foot sync markers, move speed, notifies at markers, rebuild missing notify states, curve windows. | not started | M to L | |
| 21 | **Reports and lint** | `DescribeAnimAsset` and `LintAnimFolder` find wrong skeletons, mixed additive blend spaces and similar mistakes. | not started | M | Could also run as part of export (a later phase of the original plan). |
| 22 | **Blend space tools** | Create and edit blend spaces from script. | not started | M | |
| 23 | **Skeleton tools** | Slots, virtual bones, copy blend profiles. | not started | S to M | |
| 24 | **Anim Blueprint graph, state machine and anim layer tools** | Editor Python cannot create graph nodes; these fill the gap. | not started | L | |
| 25 | **Property text and simple asset creation** | Read or write any property as text; create assets without factories (factories from Python can crash the editor). | not started | S | |
| 26 | **Chooser compile** | Recompile chooser tables after edits. | not started | S | Needs the `Chooser` plugin declared as a dependency, or its own optional module. |
| 27 | **Physics asset pair collision** | Turn collision between body pairs on or off (the engine has no script call). | not started | S | |
| 28 | **Cascadeur-style checks** | Start and end pose match, speed match between clips, attack phase markers, import presets, lint for upper-body clips. | not started | M each | Proposals from the original plan; the owner decides which matter. |
| 29 | **Physics asset builder** | Fits capsules from skin weights, sets joint limits, tests ragdolls. The method is documented in the original plan. | not started | XL | |

### Engineering and later

| Rank | Feature | Why | Status | Size | Notes |
| --- | --- | --- | --- | --- | --- |
| 30 | **Adapter around engine internals** | Adding the Control Rig track and activating its edit mode copy private engine code; engine upgrades can break them. | not started | M | Do before 5.9 support. |
| 31 | **Automated tests** | The checks run so far are throwaway scripts. | not started | M | Turn them into a repeatable Python test set. |
| 32 | **5.9 support** | After 5.9 releases. | not started | M | |
| 33 | **AI-assisted features** | Later phase, not version 1. | not started | XL | Read the 5.9 notes first. Design so every operation is just "read and write Control Rig keys". |

## Evidence behind the plan

- **The 7 degree leg difference is the Mannequin rig, not AnimBench.** With no keys, a layered `CR_Mannequin_Body` moves `calf_l`, `calf_r`, `foot_l` and `foot_r` slightly away from the source animation. The identical numbers come out of Epic's own Level Sequence with a layered `CR_Mannequin_Body`, and our pipeline with the plain FK rig has no leg difference. (The owner's guess that it is the Mannequin rig was right.) The `weapon_r` prop bone also differs, with or without a rig, so it comes from the Mannequin mesh, not from us.
- **Any skeleton:** the rig now follows the mesh and the FK fallback works on the UE4 Mannequin (68 bones), Quinn, TwinBlast (204 bones) and two non-humanoid placeholder skeletons. See the "Any skeleton" section in `Phase1_Notes.md`.
- **Export length:** was following the keys because of a Sequencer default; fixed, see rank 2.

## Decisions waiting for the owner

1. Which of the scripting tools (ranks 19 to 29) belong in version 1?
2. Rank 18: is Epic's Anim Layers panel wanted, or is "a layered rig over an animation track" enough? (Recommended: enough.)
