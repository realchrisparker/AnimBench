// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AnimBenchSkeletonLibrary.generated.h"

class USkeleton;

/** One virtual bone of a skeleton, as GetVirtualBones lists it. */
USTRUCT(BlueprintType)
struct FAnimBenchVirtualBone
{
	GENERATED_BODY()

	/** The virtual bone's full name, with its "VB " prefix. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AnimBench|Skeleton")
	FName Name;

	/** The bone it is parented to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AnimBench|Skeleton")
	FName SourceBone;

	/** The bone it follows. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AnimBench|Skeleton")
	FName TargetBone;
};

/**
 * Editor scripting for Skeleton assets: montage slots, virtual bones and blend profiles. Unreal only makes these changes by hand in the
 * Skeleton editor; it has no script call for them.
 *
 * - Called from Python as unreal.AnimBenchSkeletonLibrary. Editor only: never in a game build.
 * - Every change is one undo step and marks the skeleton as changed; save it afterwards.
 * - A function that refuses its input logs why (LogAnimBench) and leaves the skeleton unchanged.
 */
UCLASS(meta = (DisplayName = "AnimBench Skeleton Library"))
class ANIMBENCHSCRIPTING_API UAnimBenchSkeletonLibrary final : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Adds a montage slot to a slot group on the skeleton, creating the group when it is missing. A montage only plays in a slot its
	 * skeleton has; for example an UpperBody slot lets attacks play over locomotion.
	 *
	 * @param Skeleton  Skeleton to change.
	 * @param SlotName  Slot to add, for example UpperBody.
	 * @param GroupName Slot group; created if missing. DefaultGroup is the skeleton's default group.
	 * @return True if the slot was added, or is already in that group. False, with no change, when the slot is in another group (the
	 *         Skeleton editor's Anim Slot Manager moves slots between groups).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Skeleton")
	static bool AddSkeletonSlot(USkeleton* Skeleton, FName SlotName, FName GroupName = TEXT("DefaultGroup"));

	/**
	 * Adds a virtual bone: a bone defined on the skeleton, parented to SourceBone and following TargetBone, that every mesh on the
	 * skeleton gets. Use it for bones a mesh lacks but animation or IK needs: IK foot and hand bones, an aim or look-at target, a
	 * weapon point that follows a hand.
	 *
	 * @param Skeleton   Skeleton to change.
	 * @param SourceBone Bone the virtual bone is parented to, for example root.
	 * @param TargetBone Bone the virtual bone follows, for example foot_l.
	 * @param BoneName   Name without the "VB " prefix, which is added: ik_foot_l becomes "VB ik_foot_l".
	 * @return False, with no change, when a bone is missing, the two bones are the same, or a virtual bone already has that name or
	 *         that source and target.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Skeleton")
	static bool AddVirtualBone(USkeleton* Skeleton, FName SourceBone, FName TargetBone, FName BoneName);

	/**
	 * Copies every blend profile from one skeleton to another: name, mode and per-bone scales. A profile the target already has with the
	 * same name is overwritten. Bones the target lacks are skipped and listed in the log. Use it to bring a bought animation pack's
	 * blend profiles onto your own skeleton.
	 *
	 * @param Source Skeleton to copy from.
	 * @param Target Skeleton to copy to.
	 * @return The number of profiles copied; 0, with no change, when either skeleton is missing, they are the same skeleton, or the
	 *         source has no blend profiles.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Skeleton")
	static int32 CopyBlendProfiles(USkeleton* Source, USkeleton* Target);

	// ---- Read-only lists, so a script can check a skeleton before changing it ----

	/**
	 * The skeleton's montage slots and the group each is in.
	 *
	 * @param Skeleton Skeleton to read.
	 * @return Slot name to group name. Empty when the skeleton is missing.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Skeleton")
	static TMap<FName, FName> GetSkeletonSlots(const USkeleton* Skeleton);

	/**
	 * The skeleton's virtual bones.
	 *
	 * @param Skeleton Skeleton to read.
	 * @return Each virtual bone's name (with "VB "), source bone and target bone.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Skeleton")
	static TArray<FAnimBenchVirtualBone> GetVirtualBones(const USkeleton* Skeleton);

	/**
	 * The names of the skeleton's blend profiles (and blend masks).
	 *
	 * @param Skeleton Skeleton to read.
	 * @return Profile names, in the skeleton's order.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Skeleton")
	static TArray<FName> GetBlendProfileNames(const USkeleton* Skeleton);

	/**
	 * One blend profile's mode and the scale of every bone it lists.
	 *
	 * @param Skeleton       Skeleton to read.
	 * @param ProfileName    Blend profile to read.
	 * @param OutMode        TimeFactor, WeightFactor or BlendMask.
	 * @param OutBoneScales  Bone name to blend scale, for each bone the profile lists.
	 * @return False when the skeleton has no profile with that name.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Skeleton")
	static bool GetBlendProfileBoneScales(USkeleton* Skeleton, FName ProfileName, FName& OutMode, TMap<FName, float>& OutBoneScales);
};
