// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchReportLibrary.h"

#include "AnimBenchLog.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Misc/ScopedSlowTask.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchReportLibrary)

#define LOCTEXT_NAMESPACE "AnimBenchReportLibrary"

TArray<FString> UAnimBenchReportLibrary::DescribeAnimAsset(UObject* Asset)
{
	return AnimBenchChecks::Describe(Asset);
}

TArray<FString> UAnimBenchReportLibrary::LintAnimFolder(const FString& Path, USkeleton* ExpectedSkeleton, const bool bRecursive)
{
	TArray<FString> Lines;
	for (const FAnimBenchCheckResult& Result : CheckAnimFolder(Path, ExpectedSkeleton, bRecursive))
	{
		Lines.Add(AnimBenchChecks::ToLine(Result));
	}
	return Lines;
}

TArray<FAnimBenchCheckResult> UAnimBenchReportLibrary::CheckAnimFolder(const FString& Path, USkeleton* ExpectedSkeleton, const bool bRecursive)
{
	FString Folder = Path;
	Folder.RemoveFromEnd(TEXT("/"));
	if (!Folder.StartsWith(TEXT("/")))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("CheckAnimFolder: '%s' is not a content folder (it should look like /Game/Characters)."), *Path);
		return {};
	}

	FARFilter Filter;
	Filter.PackagePaths.Add(FName(*Folder));
	Filter.bRecursivePaths = bRecursive;
	Filter.bRecursiveClasses = true;
	Filter.ClassPaths.Add(UAnimSequence::StaticClass()->GetClassPathName());
	Filter.ClassPaths.Add(UAnimMontage::StaticClass()->GetClassPathName());
	Filter.ClassPaths.Add(UBlendSpace::StaticClass()->GetClassPathName());
	TArray<FAssetData> Found;
	IAssetRegistry::GetChecked().GetAssets(Filter, Found);

	FScopedSlowTask Progress(static_cast<float>(Found.Num()), FText::Format(LOCTEXT("Checking", "Checking {0} animations..."), Found.Num()));
	Progress.MakeDialogDelayed(1.0f, /*bShowCancelButton*/ true);
	TArray<FAnimBenchCheckResult> Results;
	for (const FAssetData& Asset : Found)
	{
		Progress.EnterProgressFrame(1.0f, FText::FromName(Asset.AssetName));
		if (Progress.ShouldCancel())
		{
			break;
		}
		AnimBenchChecks::CheckAsset(Asset.GetAsset(), ExpectedSkeleton, Results);
	}
	AnimBenchChecks::Sort(Results);
	return Results;
}

TArray<FAnimBenchCheckResult> UAnimBenchReportLibrary::CheckAnimAssets(const TArray<UObject*>& Assets, USkeleton* ExpectedSkeleton)
{
	TArray<FAnimBenchCheckResult> Results;
	for (const UObject* Asset : Assets)
	{
		AnimBenchChecks::CheckAsset(Asset, ExpectedSkeleton, Results);
	}
	AnimBenchChecks::Sort(Results);
	return Results;
}

#undef LOCTEXT_NAMESPACE
