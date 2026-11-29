// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "AnimBenchChecks.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AnimBenchReportLibrary.generated.h"

class USkeleton;

/**
 * Reports and checks for the animations you already have (issue #20): a readable summary of one asset, and AnimBench's checks over
 * assets or whole folders. The same checks run before every AnimBench Export.
 *
 * - Called from Python as unreal.AnimBenchReportLibrary. Editor only: never in a game build.
 * - Nothing here changes an asset.
 * - Each check's severity (Error, Warning or Off) and thresholds are in Project Settings > AnimBench > Export Checks.
 */
UCLASS(meta = (DisplayName = "AnimBench Report Library"))
class ANIMBENCHSCRIPTING_API UAnimBenchReportLibrary final : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * A readable summary of a sequence, montage or blend space: skeleton, length and frames, loop, root motion, additive, compression,
	 * sync markers, notifies and curves; a montage's slots and sections; a blend space's axes and samples.
	 *
	 * @param Asset The animation asset to describe.
	 * @return One line per fact.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Reports")
	static TArray<FString> DescribeAnimAsset(UObject* Asset);

	/**
	 * Checks every sequence, montage and blend space in a folder (see CheckAnimAssets for the checks).
	 *
	 * @param Path             The folder, for example /Game/Characters/Hero/Animations.
	 * @param ExpectedSkeleton The skeleton every asset should use; not checked when empty.
	 * @param bRecursive       Include sub-folders.
	 * @return One line per problem ("Error  AS_Walk (frame 12): ..."), errors first; empty when clean.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Reports")
	static TArray<FString> LintAnimFolder(const FString& Path, USkeleton* ExpectedSkeleton = nullptr, bool bRecursive = true);

	/**
	 * The same as LintAnimFolder, with each problem as a structure (asset, check, severity, message, frame).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Reports")
	static TArray<FAnimBenchCheckResult> CheckAnimFolder(const FString& Path, USkeleton* ExpectedSkeleton = nullptr, bool bRecursive = true);

	/**
	 * Checks animation assets:
	 * - any: the wrong skeleton (when ExpectedSkeleton is set);
	 * - sequences: zero length, additive base pose, notifies with a missing class, loop seam, root motion, foot sync markers, stretched bones;
	 * - montages: zero length, slots the skeleton lacks, sections (names, frames, links), notifies with a missing class;
	 * - blend spaces: samples, sync markers and lengths, additive and root motion mixes.
	 *
	 * @param Assets           Animation assets; anything else is skipped.
	 * @param ExpectedSkeleton The skeleton every asset should use; not checked when empty.
	 * @return The problems, errors first; empty when clean.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Reports")
	static TArray<FAnimBenchCheckResult> CheckAnimAssets(const TArray<UObject*>& Assets, USkeleton* ExpectedSkeleton = nullptr);
};
