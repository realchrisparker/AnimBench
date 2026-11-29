// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AssetDefinition_AnimBenchFKPose.h"

#include "AnimBenchFKPose.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AssetDefinition_AnimBenchFKPose)

#define LOCTEXT_NAMESPACE "AnimBench"

FText UAssetDefinition_AnimBenchFKPose::GetAssetDisplayName() const
{
	return LOCTEXT("FKPoseDisplayName", "AnimBench FK Pose");
}

FText UAssetDefinition_AnimBenchFKPose::GetAssetDescription(const FAssetData& AssetData) const
{
	return LOCTEXT("FKPoseDescription", "A Pose Library pose for AnimBench's Basic FK rig (bone poses). Apply it from the Pose Library panel of an AnimBench Sequence.");
}

FLinearColor UAssetDefinition_AnimBenchFKPose::GetAssetColor() const
{
	return FLinearColor(FColor(90, 190, 250));
}

TSoftClassPtr<UObject> UAssetDefinition_AnimBenchFKPose::GetAssetClass() const
{
	return UAnimBenchFKPose::StaticClass();
}

TConstArrayView<FAssetCategoryPath> UAssetDefinition_AnimBenchFKPose::GetAssetCategories() const
{
	static const FAssetCategoryPath Categories[] = { EAssetCategoryPaths::Animation };
	return Categories;
}

#undef LOCTEXT_NAMESPACE
