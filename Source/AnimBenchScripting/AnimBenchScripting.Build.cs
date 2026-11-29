// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

using UnrealBuildTool;

/** Editor scripting functions (Blueprint and Python) for animation sequences, blend spaces and skeletons: never part of a game build. */
public class AnimBenchScripting : ModuleRules
{
	public AnimBenchScripting(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"AssetRegistry",
			"AssetTools",
			"AnimationBlueprintLibrary",
			"ContentBrowser",
			"ToolMenus",
			"Slate",
			"SlateCore",
			"AnimBenchAuthoring" // LogAnimBench, the plugin's one log category
		});
	}
}
