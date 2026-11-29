# AnimBench: development notes

Internal. Not shipped (see `Config/FilterPlugin.ini`): buyers get `README.md`, `LICENSE` and `Documentation/`.

## Where things are

- `Source/AnimBenchAuthoring`: the authoring asset and tab. Editor type, so nothing ships in a game build. `AnimBenchChecks` holds the checks (#20) that Export runs and that `AnimBenchScripting`'s `AnimBenchReportLibrary` and Content Browser menus run on existing assets. `AnimBenchControlRigBuilder` is Create Control Rig (#40): it writes the rig's hierarchy and graph through Epic's controllers. Rigs it makes use only Epic's nodes, so they don't depend on AnimBench. Paired animations (#34): see "Two characters" below.
- `Source/AnimBenchScripting`: the scripting libraries for Animation Sequences, Blend Spaces and Skeletons (issues #18, #19, #21, #22) and their Content Browser right-click > AnimBench menu (#38). Editor type; depends on `AnimBenchAuthoring` for `LogAnimBench`, the shared dialogs (`AnimBenchEditorDialogs.h`) and the foot analysis (`AnimBenchFootAnalysis.h`), which the Timing menu uses too.
- `Documentation/`: the user manual and the Python examples. Shipped.
- `Docs/Tests/`: test scripts for the scripting tools (`test_19_...`, `test_20_...`, `test_21_...`, `test_22_...`, `test_34_...`, `test_38_39_...`, `test_40_...`; the ones that use an AnimBench tab run in steps over editor ticks with `abtest.run_steps`). Run one with Tools > Execute Python Script; each copies what it needs into `/Game/_AnimBenchTest`, shows PASS / FAIL in a dialog, and changes nothing outside that folder. `run_all.ps1` (or `run_all.py` in the editor) runs them all and writes one summary (#30); see [Tests/README.md](Tests/README.md). Run it before every zip.
- `Docs/build_manual_pdf.py`: builds the manual's PDF from the Markdown (with its images from `Documentation/Images`) into `Documentation/AnimBench_User_Manual.pdf`, which ships, and a copy in `Distribution\Plugins\AnimBench\Documents`. Rerun it after changing the manual.
- `Docs/`: internal notes. [Features.md](Features.md) is the ranked plan and the record of what was checked; [Phase0_Notes.md](Phase0_Notes.md) and [Phase1_Notes.md](Phase1_Notes.md) are the spike notes.
- Issues and the project board: GitHub `realchrisparker/AnimBench`, project "AnimBench".

## Naming

- Brand and plugin: `AnimBench` (one word everywhere; "Anim Bench" only in listing text and tags, for search).
- Class prefix: `AB`.
- Modules: `AnimBenchAuthoring` (authoring) and `AnimBenchScripting` (scripting tools). Scripting libraries are `UAnimBench<Kind>Library`, Python `unreal.AnimBench<Kind>Library`, Blueprint category `AnimBench|<Kind>`; function names copied from Apex Meridian are kept (rules in issue #18).
- Authoring asset: `UAnimBenchSequence`, shown as "AnimBench Sequence".
- Blueprint and Python category root: `AnimBench|...`.
- Log category: `LogAnimBench`.

## Building a release

Steps are in `E:\Unreal\Games\Distribution\Plugins\AnimBench\Documents\Plugin Build.txt`. In short: `RunUAT BuildPlugin -StrictIncludes -TargetPlatforms=Win64` into `Distribution\Plugins\AnimBench\Zips`, then zip without `Intermediate`. Expect zero AnimBench warnings.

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

UE 5.8, Win64 only for version 1. The code copies two private engine routines (adding the Control Rig track, activating the edit mode); see "Places that depend on engine internals" in [Phase0_Notes.md](Phase0_Notes.md) and rank 30 in [Features.md](Features.md).
