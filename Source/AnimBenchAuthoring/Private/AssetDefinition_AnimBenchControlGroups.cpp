// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AssetDefinition_AnimBenchControlGroups.h"

#include "AnimBenchControlGroups.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AssetDefinition_AnimBenchControlGroups)

#define LOCTEXT_NAMESPACE "AnimBench"

FText UAssetDefinition_AnimBenchControlGroups::GetAssetDisplayName() const
{
	return LOCTEXT("ControlGroupsDisplayName", "AnimBench Control Groups");
}

FText UAssetDefinition_AnimBenchControlGroups::GetAssetDescription(const FAssetData& AssetData) const
{
	return LOCTEXT("ControlGroupsDescription", "Named groups of a Control Rig's controls, shared by every AnimBench Sequence that uses the rig. Use them from the Control Groups panel of an AnimBench Sequence.");
}

FLinearColor UAssetDefinition_AnimBenchControlGroups::GetAssetColor() const
{
	return FLinearColor(FColor(120, 200, 140));
}

TSoftClassPtr<UObject> UAssetDefinition_AnimBenchControlGroups::GetAssetClass() const
{
	return UAnimBenchControlGroups::StaticClass();
}

TConstArrayView<FAssetCategoryPath> UAssetDefinition_AnimBenchControlGroups::GetAssetCategories() const
{
	static const FAssetCategoryPath Categories[] = { EAssetCategoryPaths::Animation };
	return Categories;
}

#undef LOCTEXT_NAMESPACE
