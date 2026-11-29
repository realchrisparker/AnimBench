# AnimBench

Pose and animate characters inside the Unreal Editor, and save the result as an ordinary Animation Sequence.

AnimBench gives every animation its own asset and its own tab: the character, its Control Rig and a Sequencer timeline, with no level and no Level Sequence involved. Pose with gizmos, key on the timeline, build on top of an existing animation, then export.

- Works with any skeletal mesh and skeleton. Uses the Control Rig made for your character, or a basic FK rig that works on anything.
- The Control Rig is always a layer, so you can adjust existing animations instead of starting over.
- Box select, undo and redo, auto-key, Sequencer's curve editor.
- Python scripting through `unreal.AnimBenchEditorLibrary`.
- Script tools for the animation assets you already have: foot sync markers, move speed and footstep notifies on Animation Sequences, building Blend Spaces, and montage slots, virtual bones and blend profiles on Skeletons.
- Editor only: nothing is added to your packaged game except the animations you export.

Unreal Engine 5.8, Windows.

## Getting started

1. Enable **AnimBench** in **Edit > Plugins** and restart the editor.
2. In the Content Browser: **Add > Animation > AnimBench Sequence**. Double-click the new asset.
3. Pick a **Preview Mesh** (and optionally a **Control Rig**) in the Details panel.
4. Click a control, drag its gizmo, move the playhead, repeat.
5. Click **Export** to save an Animation Sequence.

The full manual is in [Documentation/AnimBench_User_Manual.md](Documentation/AnimBench_User_Manual.md). Python examples are in [Documentation/Python](Documentation/Python).

## License

© 2026 Job Studios. All rights reserved. See [LICENSE](LICENSE).
