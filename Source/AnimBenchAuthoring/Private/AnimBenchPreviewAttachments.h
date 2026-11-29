// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "TickableEditorObject.h"
#include "UObject/GCObject.h"

class FAnimBenchToolkit;
class USceneComponent;

/**
 * The meshes shown attached to the character in the AnimBench viewport: the asset's Preview Attachments, plus (unless turned off) the
 * preview assets attached in Epic's Skeleton editor to the skeleton or the mesh. Each tick it compares what should be shown with what is
 * (a cheap signature) and rebuilds the components only when they differ, so edits in the Details panel, undo, a mesh change or a preview
 * asset added in the Skeleton editor all show up by themselves. The components are hidden in game view, so pose thumbnails leave them out,
 * and cannot be clicked, so they never get in the way of selecting controls.
 */
class FAnimBenchPreviewAttachments : public FTickableEditorObject, public FGCObject
{
public:
	explicit FAnimBenchPreviewAttachments(FAnimBenchToolkit& InToolkit);
	virtual ~FAnimBenchPreviewAttachments() override;

	/** The attachments shown right now, as "Asset@Socket". */
	TArray<FString> GetShownNames() const;

	//~ FTickableEditorObject interface
	virtual void Tick(float DeltaTime) override;
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Always; }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(FAnimBenchPreviewAttachments, STATGROUP_Tickables); }

	//~ FGCObject interface
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("FAnimBenchPreviewAttachments"); }

private:
	struct FWanted
	{
		UObject* Asset = nullptr;
		FName AttachTo;
		FTransform Offset;
	};

	TArray<FWanted> GatherWanted() const;
	void Rebuild(const TArray<FWanted>& Wanted);
	void Clear();

	FAnimBenchToolkit& Toolkit;
	TArray<TObjectPtr<USceneComponent>> Components;
	FString Signature;
};
