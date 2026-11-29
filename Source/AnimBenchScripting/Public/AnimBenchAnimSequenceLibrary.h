// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimEnums.h"
#include "Animation/AnimTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Templates/SubclassOf.h"
#include "AnimBenchAnimSequenceLibrary.generated.h"

class UAnimBoneCompressionSettings;
class UAnimCurveCompressionSettings;
class UAnimNotify;
class UAnimNotifyState;
class UAnimSequence;
class UAnimSequenceBase;

/**
 * Settings ApplySequenceSettings writes onto animation sequences. Only the fields whose bOverride_ toggle is set are written; the rest
 * of each sequence is left alone. Root Motion Root Lock, Additive Anim Type and Ref Pose Type are engine enums that Blueprints cannot
 * use; set them from Python with set_editor_property (for example settings.set_editor_property("additive_anim_type",
 * unreal.AdditiveAnimationType.AAT_LOCAL_SPACE_BASE)).
 */
USTRUCT(BlueprintType)
struct FAnimBenchAnimSequenceSettings
{
	GENERATED_BODY()

	FAnimBenchAnimSequenceSettings()
		: bOverride_EnableRootMotion(false)
		, bOverride_RootMotionRootLock(false)
		, bOverride_ForceRootLock(false)
		, bOverride_Loop(false)
		, bOverride_RateScale(false)
		, bOverride_Additive(false)
		, bOverride_Interpolation(false)
		, bOverride_BoneCompression(false)
		, bOverride_CurveCompression(false)
		, bEnableRootMotion(false)
		, bForceRootLock(false)
		, bLoop(true)
	{
	}

	/** Write Enable Root Motion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (InlineEditConditionToggle))
	uint8 bOverride_EnableRootMotion : 1;

	/** Write Root Motion Root Lock. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (InlineEditConditionToggle))
	uint8 bOverride_RootMotionRootLock : 1;

	/** Write Force Root Lock. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (InlineEditConditionToggle))
	uint8 bOverride_ForceRootLock : 1;

	/** Write Loop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (InlineEditConditionToggle))
	uint8 bOverride_Loop : 1;

	/** Write Rate Scale. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (InlineEditConditionToggle))
	uint8 bOverride_RateScale : 1;

	/** Write Additive Anim Type, Ref Pose Type, Ref Pose Seq and Ref Frame Index together. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (InlineEditConditionToggle))
	uint8 bOverride_Additive : 1;

	/** Write Interpolation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (InlineEditConditionToggle))
	uint8 bOverride_Interpolation : 1;

	/** Write Bone Compression Settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (InlineEditConditionToggle))
	uint8 bOverride_BoneCompression : 1;

	/** Write Curve Compression Settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (InlineEditConditionToggle))
	uint8 bOverride_CurveCompression : 1;

	/** Whether the sequence moves the character with root motion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (EditCondition = "bOverride_EnableRootMotion"))
	uint8 bEnableRootMotion : 1;

	/** Lock the root bone even without root motion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (EditCondition = "bOverride_ForceRootLock"))
	uint8 bForceRootLock : 1;

	/** Whether the sequence loops. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (EditCondition = "bOverride_Loop"))
	uint8 bLoop : 1;

	/** Where the root is locked when root motion is extracted. */
	UPROPERTY(EditAnywhere, Category = "Settings", meta = (EditCondition = "bOverride_RootMotionRootLock"))
	TEnumAsByte<ERootMotionRootLock::Type> RootMotionRootLock = ERootMotionRootLock::RefPose;

	/** Playback speed multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (EditCondition = "bOverride_RateScale"))
	float RateScale = 1.f;

	/** Additive type, or AAT_None for a full pose. */
	UPROPERTY(EditAnywhere, Category = "Settings", meta = (EditCondition = "bOverride_Additive"))
	TEnumAsByte<EAdditiveAnimationType> AdditiveAnimType = AAT_None;

	/** What the additive is measured against. */
	UPROPERTY(EditAnywhere, Category = "Settings", meta = (EditCondition = "bOverride_Additive"))
	TEnumAsByte<EAdditiveBasePoseType> RefPoseType = ABPT_RefPose;

	/** Base pose clip for ABPT_AnimScaled and ABPT_AnimFrame. Must share each sequence's skeleton and must not be additive itself. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (EditCondition = "bOverride_Additive"))
	TObjectPtr<UAnimSequence> RefPoseSeq = nullptr;

	/** Frame of Ref Pose Seq used as the base for ABPT_AnimFrame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (EditCondition = "bOverride_Additive"))
	int32 RefFrameIndex = 0;

	/** How keys are interpolated. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (EditCondition = "bOverride_Interpolation"))
	EAnimInterpolationType Interpolation = EAnimInterpolationType::Linear;

	/** Bone compression settings asset. Not written when empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (EditCondition = "bOverride_BoneCompression"))
	TObjectPtr<UAnimBoneCompressionSettings> BoneCompressionSettings = nullptr;

	/** Curve compression settings asset. Not written when empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings", meta = (EditCondition = "bOverride_CurveCompression"))
	TObjectPtr<UAnimCurveCompressionSettings> CurveCompressionSettings = nullptr;
};

/** Notifies of one name whose class is missing, as FindMissingNotifies lists them. */
USTRUCT(BlueprintType)
struct FAnimBenchMissingNotify
{
	GENERATED_BODY()

	/** The name the notifies keep (often the missing Blueprint's class name, for example BP_FootLock_C). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AnimBench|Anim Sequence")
	FName NotifyName;

	/** How many notifies have this name. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AnimBench|Anim Sequence")
	int32 Count = 0;

	/** At least one of them has a length, so it was a notify state; replace it with ReplaceNotifyStates. Otherwise use ReplaceNotifies. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AnimBench|Anim Sequence")
	bool bHasLength = false;
};

/**
 * Editor scripting for Animation Sequences: bulk settings, foot sync markers, move speed, notifies at sync markers, rebuilding notify
 * states and curve windows. unreal.AnimationLibrary already edits single notifies, curves, markers and settings; these build on it.
 *
 * - Called from Python as unreal.AnimBenchAnimSequenceLibrary. Editor only: never in a game build.
 * - Every change is one undo step and marks the asset as changed; save it afterwards.
 * - A function that refuses its input logs why (LogAnimBench) and leaves the asset unchanged.
 * - None of them write to the "AnimBench" notify track: AnimBench's Export replaces that track on every export.
 */
UCLASS(meta = (DisplayName = "AnimBench Anim Sequence Library"))
class ANIMBENCHSCRIPTING_API UAnimBenchAnimSequenceLibrary final : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Writes the overridden fields of Settings onto every sequence, then rebuilds each one once (compression, additive data), as an
	 * edit in the Details panel does. A sequence whose skeleton differs from the base pose clip's is skipped and logged.
	 *
	 * @param Sequences Sequences to change.
	 * @param Settings  Values to write; only fields with their bOverride_ toggle set are written.
	 * @return The number of sequences changed.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Anim Sequence")
	static int32 ApplySequenceSettings(const TArray<UAnimSequence*>& Sequences, const FAnimBenchAnimSequenceSettings& Settings);

	/**
	 * Finds each foot's plants and adds a sync marker where each one starts: the first frame the foot is low and has stopped moving
	 * over the ground (it slides back under the root at the same speed as the other planted frames). Markers already named LeftMarker
	 * or RightMarker are replaced. Made for looping locomotion clips (walks, jogs, runs, strafes).
	 *
	 * @param Sequence      Clip to mark.
	 * @param LeftFootBone  Left foot bone.
	 * @param RightFootBone Right foot bone.
	 * @param LeftMarker    Marker name for a left foot plant.
	 * @param RightMarker   Marker name for a right foot plant.
	 * @param TrackName     Notify track for the markers; created if missing.
	 * @return The number of markers added; 0 when the feet barely move or a bone is missing.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Anim Sequence")
	static int32 AddFootSyncMarkers(UAnimSequence* Sequence, FName LeftFootBone = TEXT("foot_l"), FName RightFootBone = TEXT("foot_r"),
		FName LeftMarker = TEXT("LeftFootDown"), FName RightMarker = TEXT("RightFootDown"), FName TrackName = TEXT("Sync"));

	/**
	 * Measures how fast and which way a locomotion clip travels. A clip with root motion (its root bone moves) is measured from the
	 * root's travel over the clip, which is exact. An in-place clip is measured from its planted feet: relative to the root, a planted
	 * foot slides back at the speed the body would move. Use it to place clips on a blend space's Speed and Direction axes.
	 *
	 * @param Sequence       Clip to measure.
	 * @param OutVelocity    Horizontal travel velocity in mesh space, cm/s (Z is 0).
	 * @param OutSpeed       Horizontal speed, cm/s.
	 * @param OutDirection   Degrees from the character's forward, +90 to the right, -90 to the left, 180 backward.
	 * @param LeftFootBone   Left foot bone.
	 * @param RightFootBone  Right foot bone.
	 * @param MeshForwardYaw Which way the character faces in mesh space, in degrees from +X: 90 for the UE5 Mannequin (+Y forward),
	 *                       0 for a mesh that faces +X.
	 * @return False when no foot stays planted long enough to measure, or a bone is missing.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Anim Sequence")
	static bool GetAnimMoveSpeed(UAnimSequence* Sequence, FVector& OutVelocity, float& OutSpeed, float& OutDirection,
		FName LeftFootBone = TEXT("foot_l"), FName RightFootBone = TEXT("foot_r"), float MeshForwardYaw = 90.f);

	/**
	 * Adds a notify at every sync marker with one of the given names, for example footstep notifies at LeftFootDown and
	 * RightFootDown.
	 *
	 * @param Sequence        Clip to change.
	 * @param MarkerNames     Sync marker names to place notifies on.
	 * @param NotifyClass     Notify to add.
	 * @param NotifyTrackName Track for the notifies; created if missing.
	 * @param bClearTrack     Remove the track's existing notifies first, so running it again does not double them.
	 * @return The number of notifies added; 0 (and no change) when no marker has one of the names.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Anim Sequence")
	static int32 AddNotifiesAtSyncMarkers(UAnimSequence* Sequence, const TArray<FName>& MarkerNames, TSubclassOf<UAnimNotify> NotifyClass,
		FName NotifyTrackName = TEXT("Footsteps"), bool bClearTrack = true);

	/**
	 * Puts a new notify state of the given class on every notify with this name, keeping its time, length and track, and renames the
	 * notify after the new class as the editor does. Made for notifies whose Blueprint class is missing (common after migrating
	 * content from a sample project): the notify keeps its name but has no class, so it does nothing. Set the returned instances'
	 * properties afterwards.
	 *
	 * @param Asset            Animation sequence or montage to change.
	 * @param NotifyName       Name shown on the notify, for example BP_NotifyState_FootLock_C.
	 * @param NotifyStateClass Notify state to create on each match.
	 * @return The new notify states, one per notify replaced, in notify order; empty (and no change) when no notify has the name.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Anim Sequence")
	static TArray<UAnimNotifyState*> ReplaceNotifyStates(UAnimSequenceBase* Asset, FName NotifyName, TSubclassOf<UAnimNotifyState> NotifyStateClass);

	/**
	 * Like ReplaceNotifyStates, for instant notifies: puts a new notify of the given class on every notify with this name, keeping its
	 * time and track (a length it had is dropped).
	 *
	 * @param Asset       Animation sequence or montage to change.
	 * @param NotifyName  Name shown on the notify.
	 * @param NotifyClass Notify to create on each match.
	 * @return The new notifies, one per notify replaced; empty (and no change) when no notify has the name.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Anim Sequence")
	static TArray<UAnimNotify*> ReplaceNotifies(UAnimSequenceBase* Asset, FName NotifyName, TSubclassOf<UAnimNotify> NotifyClass);

	/**
	 * The notifies whose class is missing (they keep their name but have no notify or notify state object, so they do nothing), one entry
	 * per name. Common after migrating content from a sample project. The skeleton's named notifies (such as Footstep, handled in the Anim
	 * Blueprint) have no object either but work, so they are not listed.
	 *
	 * @param Asset Animation sequence or montage to look at.
	 * @return One entry per name: how many notifies have it, and whether they have a length (a notify state).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Anim Sequence")
	static TArray<FAnimBenchMissingNotify> FindMissingNotifies(UAnimSequenceBase* Asset);

	/**
	 * Rewrites a float curve as InsideValue during each window and OutsideValue elsewhere, ramping over BlendTime at each edge. For
	 * gating curves, such as turning hand IK off during a reload. Windows are clamped to the clip; windows closer than two ramps merge.
	 *
	 * @param Sequence     Animation sequence or montage to change.
	 * @param CurveName    Curve to rewrite; created if missing.
	 * @param Windows      Time windows in seconds: X = start, Y = end. Empty gives a flat OutsideValue curve.
	 * @param BlendTime    Ramp length at each window edge, in seconds.
	 * @param InsideValue  Curve value inside a window.
	 * @param OutsideValue Curve value outside the windows.
	 * @return True if the curve was written.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Anim Sequence")
	static bool SetCurveWindows(UAnimSequenceBase* Sequence, FName CurveName, const TArray<FVector2D>& Windows, float BlendTime = 0.1f,
		float InsideValue = 1.f, float OutsideValue = 0.f);
};
