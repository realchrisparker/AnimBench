# AnimBench

Pose and animate characters inside the Unreal Editor, and save the result as an ordinary Animation Sequence.

AnimBench gives every animation its own asset and its own tab: the character, its Control Rig and a Sequencer timeline, with no level and no Level Sequence involved. Pose with gizmos, key on the timeline, build on top of an existing animation, then export.

- Works with any skeletal mesh and skeleton. Uses the Control Rig made for your character, or a basic FK rig that works on anything.
- The Control Rig is always a layer, so you can adjust existing animations instead of starting over. Rig keys can be split into layers you turn on and off, and Make Variations makes a few takes of an animation (idles, hit reactions) that differ a little, each exported as its own animation.
- Create Control Rig: makes a rig with the Unreal mannequin's controls (FK and IK arms, legs, spine and neck, foot roll) for a skeleton that has none.
- Box select, undo and redo, auto-key, Sequencer's curve editor, Key Pose, copy, paste and mirror poses, a Pose Library, Control Groups (select an arm or a hand with one click, with starter groups for any rig) and a tween slider.
- Auto Pose: place a hand or a foot, and the hips, spine, clavicles and head follow, with the weight kept over the feet. It works on any rig, with no model involved, and the result is keys on a layer of its own. It can also run each time you drag a hand or foot.
- Onion skin, trajectories and preview attachments (props on sockets).
- Notifies, sync markers and montage sections on the timeline; export to an Animation Sequence and Montage, with checks before export.
- Paired animations: two characters on one timeline, Match to Other Character, one exported animation per character in a shared space.
- Python scripting through `unreal.AnimBenchEditorLibrary`, including reading and keying single controls.
- AI agents (experimental): toolsets for Unreal 5.8's AI Assistant and Unreal MCP server, so an agent can pose, key, mirror, tween, check and export in AnimBench, make variations, animate a motion from a description in body terms, place the body around a reach (Auto Pose), and in-between your key poses on a layer of their own, guided by AnimBench agent skills. Every edit is undoable.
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

## Building from source

Clone this repository into the `Plugins` folder of a C++ Unreal Engine 5.8 project (`YourProject/Plugins/AnimBench`) and build the project's editor target, or package the plugin on its own:

```
RunUAT.bat BuildPlugin -Plugin="<path>/AnimBench/AnimBench.uplugin" -Package="<output folder>" -TargetPlatforms=Win64 -StrictIncludes
```

Notes for working on the code are in [Docs/Development.md](Docs/Development.md); the test scripts and how to run them are in [Docs/Tests](Docs/Tests/README.md).

## License

© 2026 Job Studios. Released under the MIT License; see [LICENSE](LICENSE).
