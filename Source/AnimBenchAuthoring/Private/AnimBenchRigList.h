// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "ControlRigAssetReference.h"

class USkeleton;

/** A Control Rig in the project that can be used as a layer. */
struct FAnimBenchRigEntry
{
	FControlRigAssetSoftReference Rig;
	FString Name;
	FString Path;
	/** The rig's preview mesh or imported hierarchy is on the skeleton (or a compatible one). */
	bool bMadeForSkeleton = false;
};

namespace AnimBenchRigs
{
	/**
	 * Every Control Rig in the project (Blueprint rigs and the 5.8 Control Rig assets) that can be a layer, sorted by name. Rigs that
	 * cannot be a layer (no Backwards Solve event) are left out. Uses only the Asset Registry, so nothing is loaded.
	 */
	TArray<FAnimBenchRigEntry> FindLayerableRigs(const USkeleton* Skeleton);

	/** The rig's asset name, without the "_C" of a Blueprint class. "Basic FK rig" for an empty reference. */
	FText GetRigDisplayName(const FControlRigAssetSoftReference& Rig);
}
