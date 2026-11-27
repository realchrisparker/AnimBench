// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

#include "AssetDefinition_AnimBenchSequence.h"

#include "AnimBenchToolkit.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AssetDefinition_AnimBenchSequence)

#define LOCTEXT_NAMESPACE "AnimBench"

FText UAssetDefinition_AnimBenchSequence::GetAssetDisplayName() const
{
	return LOCTEXT("AssetDisplayName", "AnimBench Sequence");
}

FLinearColor UAssetDefinition_AnimBenchSequence::GetAssetColor() const
{
	return FLinearColor(FColor(235, 140, 40));
}

TSoftClassPtr<UObject> UAssetDefinition_AnimBenchSequence::GetAssetClass() const
{
	return UAnimBenchSequence::StaticClass();
}

TConstArrayView<FAssetCategoryPath> UAssetDefinition_AnimBenchSequence::GetAssetCategories() const
{
	static const FAssetCategoryPath Categories[] = { EAssetCategoryPaths::Animation };
	return Categories;
}

EAssetCommandResult UAssetDefinition_AnimBenchSequence::OpenAssets(const FAssetOpenArgs& OpenArgs) const
{
	for (UAnimBenchSequence* Sequence : OpenArgs.LoadObjects<UAnimBenchSequence>())
	{
		const TSharedRef<FAnimBenchToolkit> Toolkit = MakeShared<FAnimBenchToolkit>();
		Toolkit->Initialize(OpenArgs.GetToolkitMode(), OpenArgs.ToolkitHost, Sequence);
	}

	return EAssetCommandResult::Handled;
}

#undef LOCTEXT_NAMESPACE
