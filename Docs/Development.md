# AnimBench: development notes

Internal. Not shipped (see `Config/FilterPlugin.ini`): buyers get `README.md`, `LICENSE` and `Documentation/`.

## Where things are

- `Source/AnimBenchAuthoring`: the authoring asset and tab. Editor type, so nothing ships in a game build. `AnimBenchChecks` holds the checks (#20) that Export runs and that `AnimBenchScripting`'s `AnimBenchReportLibrary` and Content Browser menus run on existing assets. `AnimBenchControlRigBuilder` is Create Control Rig (#40): it writes the rig's hierarchy and graph through Epic's controllers. Rigs it makes use only Epic's nodes, so they don't depend on AnimBench.
- `Source/AnimBenchScripting`: the scripting libraries for Animation Sequences, Blend Spaces and Skeletons (issues #18, #19, #21, #22) and their Content Browser right-click > AnimBench menu (#38). Editor type; depends on `AnimBenchAuthoring` for `LogAnimBench`, the shared dialogs (`AnimBenchEditorDialogs.h`) and the foot analysis (`AnimBenchFootAnalysis.h`), which the Timing menu uses too.
- `Documentation/`: the user manual and the Python examples. Shipped.
- `Docs/Tests/`: test scripts for the scripting tools (`test_19_...`, `test_20_...`, `test_21_...`, `test_22_...`, `test_38_39_...`, `test_40_...`; the ones that use an AnimBench tab run in steps over editor ticks with `abtest.run_steps`). Run with Tools > Execute Python Script; each copies what it needs into `/Game/_AnimBenchTest`, shows PASS / FAIL in a dialog, and changes nothing outside that folder. A start on rank 31 (automated tests).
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

## Engine

UE 5.8, Win64 only for version 1. The code copies two private engine routines (adding the Control Rig track, activating the edit mode); see "Places that depend on engine internals" in [Phase0_Notes.md](Phase0_Notes.md) and rank 30 in [Features.md](Features.md).
