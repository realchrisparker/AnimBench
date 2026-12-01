// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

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

	PoseLibraryFolder.Path = TEXT("/Game/AnimBench/Poses");
	ControlGroupsFolder.Path = TEXT("/Game/AnimBench/ControlGroups");
}

namespace AnimBenchSettingsPrivate
{
	/** A content folder setting as a long package path: the folder picker stores those; a path typed by hand may lack the /Game root. */
	FString ToPackagePath(const FDirectoryPath& Setting, const TCHAR* Default)
	{
		FString Folder = Setting.Path;
		Folder.TrimStartAndEndInline();
		while (Folder.EndsWith(TEXT("/")))
		{
			Folder.LeftChopInline(1);
		}
		if (Folder.IsEmpty())
		{
			return Default;
		}
		if (!Folder.StartsWith(TEXT("/")))
		{
			Folder = TEXT("/Game/") + Folder;
		}
		return Folder;
	}
}

FString UAnimBenchSettings::GetPoseLibraryFolder() const
{
	return AnimBenchSettingsPrivate::ToPackagePath(PoseLibraryFolder, TEXT("/Game/AnimBench/Poses"));
}

FString UAnimBenchSettings::GetControlGroupsFolder() const
{
	return AnimBenchSettingsPrivate::ToPackagePath(ControlGroupsFolder, TEXT("/Game/AnimBench/ControlGroups"));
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
