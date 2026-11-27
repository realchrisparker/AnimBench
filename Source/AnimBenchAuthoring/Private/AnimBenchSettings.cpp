// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#include "AnimBenchSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchSettings)

UAnimBenchSettings::UAnimBenchSettings()
{
	CategoryName = TEXT("Plugins");

	// Helper bones found on the UE4 and UE5 Mannequins and most game skeletons. Projects add their own (for example "ult_*").
	HelperBonePatterns = {
		TEXT("ik_*"),
		TEXT("*twist*"),
		TEXT("*weapon*"),
		TEXT("*attach*"),
		TEXT("*socket*"),
		TEXT("*_end"),
		TEXT("VB *"),
		TEXT("interaction"),
		TEXT("center_of_mass"),
	};
}

bool UAnimBenchSettings::IsHelperBone(const FName& BoneName) const
{
	const FString Name = BoneName.ToString();
	for (const FString& Pattern : HelperBonePatterns)
	{
		if (!Pattern.IsEmpty() && Name.MatchesWildcard(Pattern, ESearchCase::IgnoreCase))
		{
			return true;
		}
	}
	return false;
}
