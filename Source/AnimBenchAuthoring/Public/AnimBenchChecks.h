// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "AnimBenchSettings.h"
#include "AnimBenchChecks.generated.h"

class UAnimSequence;
class USkeleton;

/** One problem found by AnimBench's checks (issue #20). */
USTRUCT(BlueprintType)
struct FAnimBenchCheckResult
{
	GENERATED_BODY()

	/** The asset the problem is in (an object path), or the AnimBench Sequence being exported. */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench|Reports")
	FString Asset;

	/** Which check found it, for example MontageSlot (the setting's name in Project Settings > AnimBench > Export Checks). */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench|Reports")
	FName Check;

	/** Error (Export stops) or Warning (Export asks first). */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench|Reports")
	EAnimBenchCheckSeverity Severity = EAnimBenchCheckSeverity::Warning;

	/** What is wrong and, when there is one, what fixes it. */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench|Reports")
	FString Message;

	/** The frame the problem is on, or -1. For an export, a frame of the AnimBench Sequence's timeline. */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench|Reports")
	int32 Frame = INDEX_NONE;
};

/** What a motion check needs to know about how the animation is used (from the asset, or from an AnimBench Sequence's export settings). */
struct FAnimBenchMotionSettings
{
	bool bLoop = false;
	bool bEnableRootMotion = false;
	bool bForceRootLock = false;
	bool bHasSyncMarkers = false;
	/** Look for bones whose length changes during the animation (an export checks the rig's location keys instead). */
	bool bCheckStretch = true;
	/** Added to a frame of the animation to give the frame reported (an export reports frames of the AnimBench timeline). */
	int32 FrameOffset = 0;
};

/**
 * AnimBench's checks (issue #20). Each check is named after its severity setting in UAnimBenchSettings; a check whose severity is Off
 * reports nothing.
 */
namespace AnimBenchChecks
{
	/** The severity set for Check in Project Settings (Off for an unknown check). */
	ANIMBENCHAUTHORING_API EAnimBenchCheckSeverity GetSeverity(FName Check);

	/** Adds a problem found by Check, unless that check is Off. */
	ANIMBENCHAUTHORING_API void Add(TArray<FAnimBenchCheckResult>& Results, const FString& Asset, FName Check, const FString& Message, int32 Frame = INDEX_NONE);

	/**
	 * Checks an animation sequence, montage or blend space: the wrong skeleton (when ExpectedSkeleton is set), zero length, additive base
	 * pose, missing notify classes, montage slots and sections, blend space samples and sync, and the motion checks below.
	 */
	ANIMBENCHAUTHORING_API void CheckAsset(const UObject* Asset, const USkeleton* ExpectedSkeleton, TArray<FAnimBenchCheckResult>& Results);

	/** Loop seam, root motion, foot sync markers and stretched bones, on the animation's keys. */
	ANIMBENCHAUTHORING_API void CheckMotion(const UAnimSequence& Animation, const FString& AssetLabel, const FAnimBenchMotionSettings& Settings,
		TArray<FAnimBenchCheckResult>& Results);

	/** The additive base pose checks for an additive type, base pose type, base clip and frame. */
	ANIMBENCHAUTHORING_API void CheckAdditiveBase(const FString& AssetLabel, const USkeleton* Skeleton, EAdditiveAnimationType AdditiveType,
		EAdditiveBasePoseType BasePoseType, const UAnimSequence* BaseClip, int32 BaseFrame, TArray<FAnimBenchCheckResult>& Results);

	/** A readable summary of an animation sequence, montage or blend space, one line per fact. */
	ANIMBENCHAUTHORING_API TArray<FString> Describe(const UObject* Asset);

	/** Errors first, then by asset, then by frame. */
	ANIMBENCHAUTHORING_API void Sort(TArray<FAnimBenchCheckResult>& Results);

	ANIMBENCHAUTHORING_API bool HasErrors(const TArray<FAnimBenchCheckResult>& Results);

	/** One line: "Error  AS_Walk  frame 12  The loop pops..." */
	ANIMBENCHAUTHORING_API FString ToLine(const FAnimBenchCheckResult& Result);
}
