// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

using UnrealBuildTool;

/** In-engine animation authoring asset and editor tab: never part of a game build. */
public class AnimBenchAuthoring : ModuleRules
{
	public AnimBenchAuthoring(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"MovieScene",
			"DeveloperSettings",
			"ControlRig" // the public headers hold FControlRigAssetSoftReference
		});

		// Persona and RigVM are needed because the Control Rig edit mode header includes theirs.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore",
			"InputCore",
			"EditorFramework",
			"UnrealEd",
			"AssetDefinition",
			"PropertyEditor",
			"AdvancedPreviewScene",
			"MovieSceneTracks",
			"MovieSceneTools",
			"ContentBrowser",
			"ContentBrowserData",
			"ToolMenus",
			"AssetTools",
			"AssetRegistry",
			"Sequencer",
			"SequencerCore",
			"AnimationCore",
			"AnimationBlueprintLibrary",
			"ClassViewer",
			"MainFrame",
			"ApplicationCore",
			"AppFramework", // the color picker (Control Groups)
			"ControlRigEditor",
			"ControlRigDeveloper", // Create Control Rig: building a rig's hierarchy and graph
			"RigVMDeveloper",
			"CurveEditor",
			"TweeningUtils",
			"TweeningUtilsEditor", // Epic's tween slider and blend functions
			"RigVM",
			"Persona"
		});
	}
}
