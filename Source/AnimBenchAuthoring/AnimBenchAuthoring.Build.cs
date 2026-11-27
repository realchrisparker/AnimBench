// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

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
			"DeveloperSettings"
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
			"AssetTools",
			"AssetRegistry",
			"Sequencer",
			"SequencerCore",
			"AnimationCore",
			"ControlRig",
			"ControlRigEditor",
			"RigVM",
			"Persona"
		});
	}
}
