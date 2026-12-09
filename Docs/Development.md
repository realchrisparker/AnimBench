# AnimBench: development notes

Notes for working on the code. `Docs/` is not packaged with the plugin (see `Config/FilterPlugin.ini`): the packaged plugin has `README.md`, `LICENSE` and `Documentation/`.

## Where things are

- `Source/AnimBenchAuthoring`: the authoring asset and tab. Editor type, so nothing ships in a game build. `AnimBenchChecks` holds the checks (#20) that Export runs and that `AnimBenchScripting`'s `AnimBenchReportLibrary` and Content Browser menus run on existing assets. `AnimBenchControlRigBuilder` is Create Control Rig (#40): it writes the rig's hierarchy and graph through Epic's controllers. The controls copy `CR_Mannequin_Body` (names, parents, shapes, colors, places), built in code, not from Epic's asset. The graph is AnimBench's own: each IK corrects the FK pose by how far its controls were moved from it, so a layer without keys changes nothing. The Backwards Solve must not read bool switches (a layer still has the last frame's values there); it leaves what the other switch position needs in `*_anchor` nulls. Rigs it makes use only Epic's nodes, so they don't depend on AnimBench. Paired animations (#34): see "Two characters" below.
- `Content/Python/animbench_toolset`: the agent toolsets (#32), five Python `ToolsetDefinition` classes registered with Epic's experimental Toolset Registry by `Content/Python/init_unreal.py`, only when that plugin is on (AnimBench does not depend on it). The AI Assistant and the Unreal MCP server pick them up from the registry, named `animbench_toolset.toolsets.<Class>`. Every tool calls `AnimBenchEditorLibrary`, so an agent's edit is a normal undoable edit. The registry's schema drops empty-string defaults (the parameter becomes required), so optional strings are `str | None = None`. A list parameter is required even with a default (`[]`), and an optional list (`list[str] | None`) cannot be read from the agent's JSON, so optional lists are comma-separated strings (`_names`). `TakeLastWarning` gives a tool the reason a library call failed: the LogAnimBench catcher is an unbuffered output device, otherwise the log redirector hands it lines too late. The motion tools (`AnimBenchMotionTools`, #32 item 2: the connected agent animates from a description) work in body terms through `body.py`: the axes come from the mesh's reference pose (`GetBoneTransforms` with `bReferencePose`), so they stay the same at every frame; body parts are found from bone names. On the Basic FK rig a control's value is relative to its parent bone, so `key_poses` goes through the parent bone's place to work in the character's space. `skills.py` holds the agent skill (Epic's `@agent_skill`), imported by `init_unreal.py`; agents list it through `ToolsetRegistry.AgentSkillToolset`. Discovery: Unreal MCP's default tool-search mode lists only `list_toolsets`, `describe_toolset` and `call_tool`, so an agent does not see AnimBench until it looks. `agent_setup.py` writes a marked AnimBench section into the project's AGENTS.md and CLAUDE.md (Tools > Write Agent Instructions (AnimBench), registered by `init_unreal.py`; never written without the user asking). A native always-listed MCP tool was rejected: it needs a plugin dependency on ModelContextProtocol, and even an optional dependency enables that experimental plugin in every project.
- `Source/AnimBenchScripting`: the scripting libraries for Animation Sequences, Blend Spaces and Skeletons (issues #18, #19, #21, #22) and their Content Browser right-click > AnimBench menu (#38). Editor type; depends on `AnimBenchAuthoring` for `LogAnimBench`, the shared dialogs (`AnimBenchEditorDialogs.h`) and the foot analysis (`AnimBenchFootAnalysis.h`), which the Timing menu uses too.
- `Documentation/`: the user manual and the Python examples. Shipped.
- `Docs/Tests/`: test scripts for the scripting tools (`test_19_...`, `test_20_...`, `test_21_...`, `test_22_...`, `test_32_...`, `test_34_...`, `test_38_39_...`, `test_40_...`; the ones that use an AnimBench tab run in steps over editor ticks with `abtest.run_steps`). Run one with Tools > Execute Python Script; each copies what it needs into `/Game/_AnimBenchTest`, shows PASS / FAIL in a dialog, and changes nothing outside that folder. `run_all.ps1` (or `run_all.py` in the editor) runs them all and writes one summary (#30); see [Tests/README.md](Tests/README.md). Run it before every zip. It starts the editor with `-EnablePlugins=ToolsetRegistry` so test_32 can run the toolsets.
- `Docs/build_manual_pdf.py`: builds the manual's PDF from the Markdown (with its images from `Documentation/Images`) into `Documentation/AnimBench_User_Manual.pdf`, which ships in the packaged plugin. The PDF is not kept in git: build it before packaging. Needs Python with `markdown`, `pypdf` and `reportlab`, and Microsoft Edge or Chrome.
- Plans and decisions are in the GitHub issues and the "AnimBench" project board.

## Naming

- Brand and plugin: `AnimBench` (one word everywhere; "Anim Bench" only in listing text and tags, for search).
- Class prefix: `AB`.
- Modules: `AnimBenchAuthoring` (authoring) and `AnimBenchScripting` (scripting tools). Scripting libraries are `UAnimBench<Kind>Library`, Python `unreal.AnimBench<Kind>Library`, Blueprint category `AnimBench|<Kind>` (naming rules in issue #18).
- Authoring asset: `UAnimBenchSequence`, shown as "AnimBench Sequence".
- Blueprint and Python category root: `AnimBench|...`.
- Log category: `LogAnimBench`.

## Building a release

1. Run the tests (editor closed): `powershell -ExecutionPolicy Bypass -File Docs\Tests\run_all.ps1`. It must end with `RESULT: PASS`.
2. Build the manual PDF: `python Docs/build_manual_pdf.py`.
3. Package: `RunUAT.bat BuildPlugin -Plugin="<path>/AnimBench.uplugin" -Package="<output>/AnimBench" -TargetPlatforms=Win64 -StrictIncludes`. Expect zero AnimBench warnings.
4. Delete `<output>/AnimBench/Intermediate`, then zip the `AnimBench` folder as `AnimBench_<VersionName>_UE5.8_Win64.zip` (VersionName is in `AnimBench.uplugin`).

## Layers and variations (#32 item 3)

- A layer is a section of the character's Control Rig track: Base is the track's absolute section, every other section is additive (the track makes every section after its first additive). Keys go to the track's `SectionToKey`, so every keying path (Key Pose, gizmo drags, the tween slider, `KeyRigOutput`) keys on the chosen layer without changes. Layer names live in `UAnimBenchSequence::LayerNames` (section to name). A layer is turned off with `SetIsActive(false)`; section Weight is ignored on layered rigs. Epic's AnimLayers are private to ControlRigEditor and only work on Level Sequences, so they are not used.
- Commands that change what is under the rig (Set Base Animation, Remove Animation Clips, `KeyClipsOntoRig`) key on Base whatever layer receives keys: `FScopedBaseKeyLayer`.
- Keying an additive section goes through the Control Rig track editor, which keys the difference from everything below (`ModifyOurGeneratedKeysByCurrentAndWeight`). Make Variations creates a section and keys it with no editor tick in between; the first key of each control then gets the whole value instead of the difference. It keys the first frame again at the end, which corrects it (a key on the same frame is replaced). A zero-strength variation must give exactly Base: `test_32_variations.py` checks it.
- Make Variations: Base alone is measured on every frame (`CaptureRigOutput`), then each control is shifted in time, scaled about its mean pose and turned by a slow sine drift, seeded per variation (`FRandomStream`). Keep Feet leaves foot, toe, tip, heel and leg pole controls alone, and keeps hip controls (body, pelvis, hips, cog) no higher than their highest point in Base and their drift about the vertical: an idle's legs are nearly straight, so raising or tilting the hips stretched the IK legs and pulled the feet 2 to 3 cm. Controls named root, global, world, master, motion or offset are never varied (`body_offset_ctrl` carries the legs).

## Two characters (#34)

- **Data.** The first character is the sequence's own Character settings (PreviewMesh, ControlRig, CharacterBindingId...), so one-character assets and scripts are unchanged; the second is `OtherRoles[0]` (`FAnimBenchRole`). `UAnimBenchSequence::Role*()` accessors return either.
- **Toolkit.** `ActiveRole` is the character the single-character code acts on (through `RoleMesh()`, `RoleRig()`, `RoleBinding()`...); whole-scene code (setup, undo sync, the edit mode, export, the view aids) loops over the roles with `TGuardValue` / `WithRole`. Python's `role` argument uses `FScopedRole`.
- **Placement.** Each mesh stays at the world origin (Control Rig's edit mode draws controls as if it were there, outside the level editor), so the second character's placement lives in its root bone:
  - with clips: the clips' `StartLocationOffset` / `StartRotationOffset`. Any offset puts the clips on Sequencer's root-motion path (their travel plays even with Force Root Lock), so in a pair the first character's clips get a 0.001 cm offset too;
  - without clips: keys on the rig's top-level transform controls (`root_CONTROL` on the Basic FK rig, `global_ctrl` on CR_Mannequin_Body), written straight into the section (`RecordControlRigKey`, then `MarkAsChanged`, or Sequencer does not evaluate them on a new track);
  - Base Animation, Remove Clips and Bake unplace the character first, run keep-keyed-poses in its own space, then place it again; otherwise a top control and a clip offset would place it twice.
- **Undo.** `SyncCharacterWithAsset` matches the characters to the asset: it spawns or destroys the second character and rebinds every role's rigs.
- **Match to Other Character** (`MatchToOtherCharacter`): the target is read in rig space (= world, meshes at the origin; a Basic FK rig control stands for its bone). Basic FK rig: `AnimationCore::SolveTwoBoneIK` on the bone's parent and grandparent, pole = the current joint, then the three locals go through `KeyRigOutput`; the root and the pelvis are moved instead. Other rigs: `KeyRigOutput` with the control's wanted global. After keying it evaluates again and reports the worst miss. Selections are filtered to transform controls (CR_Mannequin_Body selects the channels on an IK control along with it).

## Engine

UE 5.8, Win64 only for version 1. Two places repeat the steps of private engine code, using public API only, so an engine upgrade can break them (issue #29):

- `FAnimBenchToolkit::AddControlRigTrack` follows a private static function in `ControlRigParameterTrackEditor.cpp` (create the track, create the rig instance, bind it to the mesh, initialize, create the section).
- `FAnimBenchToolkit::ActivateControlRigEditMode` mirrors `FControlRigParameterTrackEditor::GetEditMode(true)`.
