// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchRigList.h"

#include "Animation/Skeleton.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "ControlRig.h"
#include "ControlRigRuntimeAsset.h"
#include "IControlRigEditorModule.h"
#include "Misc/PackageName.h"

#define LOCTEXT_NAMESPACE "AnimBenchRigList"

TArray<FAnimBenchRigEntry> AnimBenchRigs::FindLayerableRigs(const USkeleton* Skeleton)
{
	IAssetRegistry& AssetRegistry = IAssetRegistry::GetChecked();

	// Control Rig Blueprints (made before 5.8, or with RigVM.BlueprintIndependentAssets off) and Control Rig assets (5.8's default).
	FARFilter Filter;
	Filter.ClassPaths.Add(FTopLevelAssetPath(TEXT("/Script/ControlRigDeveloper"), TEXT("ControlRigBlueprint")));
	Filter.ClassPaths.Add(UControlRigRuntimeAsset::StaticClass()->GetClassPathName());
	Filter.bRecursiveClasses = true;

	TArray<FAssetData> Assets;
	AssetRegistry.GetAssets(Filter, Assets);

	// Epic's own filters, the ones Sequencer's "Add Control Rig" menu uses: one for "has a Backwards Solve event", one that also
	// checks the rig's preview mesh or imported hierarchy against the skeleton.
	FControlRigClassFilter CanBeLayer(/*bInCheckSkeleton*/ false, /*bInCheckAnimatable*/ false, /*bInCheckInversion*/ true, nullptr);
	FControlRigClassFilter MadeForSkeleton(/*bInCheckSkeleton*/ true, /*bInCheckAnimatable*/ false, /*bInCheckInversion*/ true, const_cast<USkeleton*>(Skeleton));

	TArray<FAnimBenchRigEntry> Result;
	TSet<FString> Seen;
	for (const FAssetData& Asset : Assets)
	{
		if (!CanBeLayer.MatchesFilter(Asset))
		{
			continue;
		}

		// Rig modules are parts for building modular rigs (Epic ships some in the Control Rig Modules plugin), not rigs to pose with.
		const FString RigType = Asset.GetTagValueRef<FString>(TEXT("ControlRigType"));
		if (RigType == TEXT("RigModule") || RigType.EndsWith(TEXT("::RigModule")))
		{
			continue;
		}

		FAnimBenchRigEntry Entry;
		FString GeneratedClass;
		if (Asset.GetTagValue(TEXT("GeneratedClass"), GeneratedClass))
		{
			Entry.Rig.Set(TSoftClassPtr<UControlRig>(FSoftObjectPath(FPackageName::ExportTextPathToObjectPath(GeneratedClass))));
		}
		else if (Asset.IsInstanceOf(UControlRigRuntimeAsset::StaticClass()))
		{
			Entry.Rig.Set(TSoftObjectPtr<UControlRigRuntimeAsset>(Asset.ToSoftObjectPath()));
		}
		else
		{
			continue;
		}

		Entry.Path = Asset.GetSoftObjectPath().ToString();
		if (Seen.Contains(Entry.Path))
		{
			continue;
		}
		Seen.Add(Entry.Path);

		Entry.Name = Asset.AssetName.ToString();
		Entry.bMadeForSkeleton = Skeleton && MadeForSkeleton.MatchesFilter(Asset);
		Result.Add(MoveTemp(Entry));
	}

	Result.Sort([](const FAnimBenchRigEntry& A, const FAnimBenchRigEntry& B) { return A.Name < B.Name; });
	return Result;
}

FText AnimBenchRigs::GetRigDisplayName(const FControlRigAssetSoftReference& Rig)
{
	if (!Rig.IsValid())
	{
		return LOCTEXT("FKRig", "Basic FK rig");
	}
	FString Name = Rig.GetName();
	Name.RemoveFromEnd(TEXT("_C"));
	return FText::FromString(Name);
}

#undef LOCTEXT_NAMESPACE
