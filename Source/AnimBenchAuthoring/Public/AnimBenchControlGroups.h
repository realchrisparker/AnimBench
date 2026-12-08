// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "UObject/SoftObjectPath.h"
#include "AnimBenchControlGroups.generated.h"

class USkeleton;

/** A named group of Control Rig controls (issue #42): clicking it in the Control Groups panel selects them. */
USTRUCT(BlueprintType)
struct ANIMBENCHAUTHORING_API FAnimBenchControlGroup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Control Group")
	FString Name;

	/** The color of the group's button. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Control Group")
	FLinearColor Color = FLinearColor(0.25f, 0.45f, 0.85f);

	/** The controls' names. Names the rig does not have are skipped when the group is selected. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Control Group")
	TArray<FName> Controls;
};

/**
 * The Control Groups of one rig (issue #42), shared by every AnimBench Sequence that uses that rig. Made by the Control Groups panel in
 * Project Settings > AnimBench > Control Groups Folder, and found again by the rig it is for (wherever it is moved to).
 *
 * The Basic FK rig has other controls on every skeleton, so its groups are per skeleton: Rig is empty and Skeleton is set.
 */
UCLASS(BlueprintType)
class ANIMBENCHAUTHORING_API UAnimBenchControlGroups : public UObject
{
	GENERATED_BODY()

public:
	/** The Control Rig the groups are for. Empty for the Basic FK rig. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Control Groups")
	FSoftObjectPath Rig;

	/** Basic FK rig only: the skeleton the groups are for. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Control Groups")
	TSoftObjectPtr<USkeleton> Skeleton;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control Groups", meta = (TitleProperty = "Name"))
	TArray<FAnimBenchControlGroup> Groups;

	/** The group of that name (not case sensitive), or INDEX_NONE. */
	int32 FindGroup(const FString& Name) const;

	/** What the groups are for, as stored in the asset's registry tag: the rig's package, or "FK:" and the skeleton's package. */
	FString GetMadeForKey() const;
	static FString MakeMadeForKey(const FSoftObjectPath& InRig, const FSoftObjectPath& InSkeleton);

	/** The Asset Registry tag holding GetMadeForKey, so the asset is found without loading every one. */
	static const FName MadeForTag;

	//~ UObject interface
	virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;
};

namespace AnimBenchControlGroups
{
	/** A control of the rig, as the starter groups see it. */
	struct FControlInfo
	{
		FName Name;
		/** A curve (Basic FK rig float controls drive curves, not bones): never in a starter group. */
		bool bCurve = false;
	};

	/**
	 * The starter groups for a rig with these controls (issue #42): Root, Torso, Legs, Head, Left/Right Arm, Left/Right Fingers, Hands,
	 * Left/Right Leg and Feet, by the words in the control names (thigh, calf, foot, upperarm, hand, index, spine...) and their side
	 * (_l/_r, Left/Right). Hands (both hands' fingers), Legs (both legs) and Feet (both feet: foot, ankle, ball, toe) overlap the one-side
	 * groups.
	 * Works on the Basic FK rig, CR_Mannequin_Body, MetaHuman and Create Control Rig rigs, and Mixamo-style names. Empty groups are left
	 * out.
	 */
	ANIMBENCHAUTHORING_API TArray<FAnimBenchControlGroup> MakeStarterGroups(const TArray<FControlInfo>& Controls);

	/** The control on the other side (foot_l_ik_ctrl -> foot_r_ik_ctrl), from Unreal's mirror name settings; the name itself when none. */
	ANIMBENCHAUTHORING_API FName GetMirroredControlName(FName Control);

	/** A color for the Nth new group, different from its neighbours. */
	ANIMBENCHAUTHORING_API FLinearColor GetGroupColor(int32 Index);

	/**
	 * The Control Groups asset for a rig (Rig set) or for the Basic FK rig on a skeleton (Rig empty, Skeleton set), found anywhere in
	 * the project by its registry tag. Null when there is none.
	 */
	ANIMBENCHAUTHORING_API UAnimBenchControlGroups* FindGroupsAsset(const FSoftObjectPath& Rig, const FSoftObjectPath& Skeleton);

	/**
	 * FindGroupsAsset, or a new asset in Project Settings > AnimBench > Control Groups Folder (CG_<rig>, CG_<skeleton>_FK), marked to be
	 * saved. Null with OutError when it cannot be made.
	 */
	ANIMBENCHAUTHORING_API UAnimBenchControlGroups* FindOrCreateGroupsAsset(const FSoftObjectPath& Rig, const FSoftObjectPath& Skeleton, FText& OutError);

	/**
	 * Adds the starter groups (MakeStarterGroups) that the asset does not have yet by name; the others are left as they are and listed
	 * in OutSkipped. Call Modify first when it should be undoable. Returns how many were added.
	 */
	ANIMBENCHAUTHORING_API int32 AddStarterGroups(UAnimBenchControlGroups& Asset, const TArray<FControlInfo>& Controls, TArray<FString>* OutSkipped = nullptr);

	/**
	 * After Create Control Rig rebuilt a rig whose controls had other names: takes the controls that are gone out of the groups, fills the
	 * starter groups that lost some with the new ones, and removes groups left empty.
	 */
	ANIMBENCHAUTHORING_API void UpdateForRebuiltRig(UAnimBenchControlGroups& Asset, const TArray<FControlInfo>& Controls);
}
