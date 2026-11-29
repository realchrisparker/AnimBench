// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimEnums.h"
#include "Animation/AnimTypes.h"
#include "ControlRigAssetReference.h"
#include "MovieSceneSequence.h"
#include "AnimBenchSequence.generated.h"

class AActor;
class UAnimSequence;
class UAnimSequenceBase;
class UMovieSceneSection;
struct FAssetData;
class UControlRig;
class USkeletalMesh;
class USkeleton;

/**
 * What Export writes besides the motion itself. Saved on the AnimBench Sequence, so exporting again gives the same result. These
 * settings are applied to the exported Animation Sequence (and Montage) on every export: change them here, not in the exported assets.
 */
USTRUCT(BlueprintType)
struct ANIMBENCHAUTHORING_API FAnimBenchExportSettings
{
	GENERATED_BODY()

	/** Lets the game extract root motion from the animation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Root Motion")
	bool bEnableRootMotion = false;

	/** Where the root bone is locked when root motion is extracted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Root Motion")
	TEnumAsByte<ERootMotionRootLock::Type> RootMotionRootLock = ERootMotionRootLock::RefPose;

	/** Locks the root bone even when root motion is off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Root Motion")
	bool bForceRootLock = false;

	/**
	 * Some animations have Force Root Lock on in their own settings (many locomotion animations do), which pins their root bone while
	 * they play, so they show in place under the rig. With this on, Export still writes the root bone's travel from those animation
	 * clips, so the exported animation moves and the game can use the travel as root motion. Off: the export stays in place, as shown.
	 * The animations themselves are not changed.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Root Motion", meta = (DisplayName = "Keep Root Travel From Clips"))
	bool bKeepRootTravelFromClips = true;

	/** Marks the animation as looping (asset players such as sequence players use it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Animation")
	bool bLoop = false;

	/** Exports an additive animation instead of a full pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Additive", meta = (DisplayName = "Additive Type"))
	TEnumAsByte<EAdditiveAnimationType> AdditiveAnimType = AAT_None;

	/** What an additive animation is relative to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Additive", meta = (DisplayName = "Base Pose Type", EditCondition = "AdditiveAnimType != EAdditiveAnimationType::AAT_None"))
	TEnumAsByte<EAdditiveBasePoseType> BasePoseType = ABPT_RefPose;

	/** The animation the base pose comes from ("Selected animation" base pose types). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Additive", meta = (DisplayName = "Base Pose Animation", EditCondition = "AdditiveAnimType != EAdditiveAnimationType::AAT_None"))
	TSoftObjectPtr<UAnimSequence> BasePoseAnimation;

	/** The frame used as base pose ("frame" base pose types). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Additive", meta = (DisplayName = "Base Pose Frame", ClampMin = "0", EditCondition = "AdditiveAnimType != EAdditiveAnimationType::AAT_None"))
	int32 BasePoseFrame = 0;

	/** Bakes animation curves (attribute and material curves) into the export. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Animation")
	bool bExportCurves = true;

	/** Bakes morph target weights into the export. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Animation")
	bool bExportMorphTargets = true;

	/**
	 * Also creates (or updates) a Montage that plays the exported animation, named after it with Epic's prefix (AS_Punch plays in AM_Punch) in the same
	 * folder. On later exports the Montage is updated in place: AnimBench sets its slot animation, length and blend times, and leaves
	 * everything else (notifies, other slots) as you made it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Montage", meta = (DisplayName = "Also Export a Montage"))
	bool bExportMontage = false;

	/** The slot the Montage plays in (from the character's skeleton). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Montage", meta = (GetOptions = "GetMontageSlotOptions", EditCondition = "bExportMontage"))
	FName MontageSlot = TEXT("DefaultSlot");

	/** Seconds to blend in when the Montage starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Montage", meta = (DisplayName = "Blend In Time", ClampMin = "0", Units = "s", EditCondition = "bExportMontage"))
	float BlendInTime = 0.25f;

	/** Seconds to blend out when the Montage ends. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Montage", meta = (ClampMin = "0", Units = "s", EditCondition = "bExportMontage"))
	float BlendOutTime = 0.25f;

	/** Blends out on its own at the end. Off: the last pose is held until the Montage is stopped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export|Montage", meta = (EditCondition = "bExportMontage"))
	bool bEnableAutoBlendOut = true;
};

/** A viewport camera saved with an AnimBench Sequence (Camera menu > Save Camera as Default). Only changes the view. */
USTRUCT()
struct ANIMBENCHAUTHORING_API FAnimBenchPreviewCamera
{
	GENERATED_BODY()

	/** False: the tab frames the character when it opens. */
	UPROPERTY()
	bool bSaved = false;

	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	UPROPERTY()
	FRotator Rotation = FRotator::ZeroRotator;

	/** The point the camera orbits around (Alt + drag). */
	UPROPERTY()
	FVector LookAt = FVector::ZeroVector;

	UPROPERTY()
	float FieldOfView = 90.0f;
};

/**
 * A mesh shown attached to the character in the AnimBench viewport, such as a weapon in the hand or a shield on the arm. Only for the
 * view: it is not keyed, not exported, and the skeleton and mesh are not changed.
 */
USTRUCT(BlueprintType)
struct ANIMBENCHAUTHORING_API FAnimBenchPreviewAttachment
{
	GENERATED_BODY()

	/** The static or skeletal mesh to show. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment", meta = (AllowedClasses = "/Script/Engine.StaticMesh,/Script/Engine.SkeletalMesh"))
	TSoftObjectPtr<UObject> Mesh;

	/** The socket or bone it is attached to. Sockets are made and placed in the Skeleton editor (Edit Sockets...). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment", meta = (GetOptions = "GetAttachPointOptions"))
	FName AttachTo;

	/** Offset from the socket or bone, in its space (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment")
	FVector Location = FVector::ZeroVector;

	/** Rotation from the socket or bone, in its space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment")
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment")
	FVector Scale = FVector::OneVector;

	/** Untick to hide it without removing it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attachment")
	bool bVisible = true;
};

/**
 * The AnimBench authoring asset.
 *
 * A movie scene sequence that is not tied to any level. It owns its UMovieScene, so keys, layers and Control Rig channels are
 * saved by the engine's own serialization. The preview character is built from PreviewMesh and ControlRig and lives in the
 * editor's own preview world, never in a level.
 */
UCLASS(BlueprintType, HideCategories = (Object), meta = (DisplayName = "AnimBench Sequence"))
class ANIMBENCHAUTHORING_API UAnimBenchSequence : public UMovieSceneSequence
{
	GENERATED_BODY()

public:
	UAnimBenchSequence(const FObjectInitializer& ObjectInitializer);

	/** Creates the movie scene and gives it animation-friendly defaults. Called by the factory on a new asset. */
	void Initialize();

	/** Skeletal mesh the character is previewed with. */
	UPROPERTY(EditAnywhere, Category = "Character")
	TSoftObjectPtr<USkeletalMesh> PreviewMesh;

	/**
	 * Control Rig used to pose the character: a Control Rig Blueprint or a Control Rig asset (the kind 5.8 creates). When empty, a
	 * basic FK rig is used.
	 */
	UPROPERTY(EditAnywhere, Category = "Character")
	FControlRigAssetSoftReference ControlRig;

	/**
	 * Basic FK rig only: show the controls of helper bones (IK targets, twist, weapon and similar, and bones the mesh does not skin; see
	 * Project Settings > AnimBench). When off they are hidden and switched off, so those bones follow the animation underneath.
	 */
	UPROPERTY(EditAnywhere, Category = "Character")
	bool bShowHelperControls = false;

	/**
	 * Meshes shown attached to the character in the viewport: a weapon in the hand, a shield on the arm. Only for the view: they are not
	 * exported, and the skeleton and mesh are not changed.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Preview Attachments", meta = (TitleProperty = "AttachTo"))
	TArray<FAnimBenchPreviewAttachment> PreviewAttachments;

	/**
	 * Also show the preview assets attached in Epic's Skeleton editor (right-click a bone or socket > Add Preview Asset), on the skeleton
	 * or on the mesh.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Preview Attachments")
	bool bShowSkeletonPreviewAssets = true;

	/** The Preview Mesh's sockets, then its bones, for the Attach To picker. */
	UFUNCTION()
	TArray<FString> GetAttachPointOptions() const;

	/** What Export writes besides the motion: root motion, loop, additive, curves, and an optional Montage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Export", meta = (ShowOnlyInnerProperties))
	FAnimBenchExportSettings ExportSettings;

	/**
	 * Height of the viewport floor in cm (the viewport's Preview Scene menu > Floor Height), for characters whose feet are not at the
	 * origin. Only changes the view; kept on this asset so the skeletal mesh is not changed.
	 */
	UPROPERTY()
	float PreviewFloorHeight = 0.0f;

	/** The view the tab opens with (the viewport's Camera menu > Save Camera as Default). */
	UPROPERTY()
	FAnimBenchPreviewCamera PreviewCamera;

	/** The montage slots of the Preview Mesh's skeleton, for the Montage Slot picker. */
	UFUNCTION()
	TArray<FString> GetMontageSlotOptions() const;

	/**
	 * Makes Animation the base the Control Rig layers on: it becomes the only clip on the character's Animation track, at frame 0 (the
	 * clips that were there are removed), and the playback range is set to its length. Call it inside a transaction. Returns the new
	 * clip, or null with OutError when the animation does not fit the Preview Mesh's skeleton or the character has not been set up yet
	 * (the asset was never opened).
	 */
	UMovieSceneSection* SetBaseAnimation(UAnimSequenceBase* Animation, FText& OutError);

	/** Whether Animation can be a base animation (an animation clip) for the Preview Mesh: same or compatible skeleton, not a Montage. */
	bool CanUseAsBaseAnimation(const FAssetData& Animation) const;

	/** The playback range (what Export bakes) in timeline frames: OutStart is its first frame, OutEnd its last. */
	void GetPlaybackFrames(int32& OutStart, int32& OutEnd) const;

	/** Sets the playback range in timeline frames, from Start to End (End is at least Start + 1). Call it inside a transaction. */
	void SetPlaybackFrames(int32 Start, int32 End);

	/** Sets the playback range to the start and end of the character's animation clips. False (nothing changed) when there is none. */
	bool FitPlaybackRangeToClips();

	/** Sets the playback range from the character's first key to its last (rig, transform and other keyed tracks). False when there is none. */
	bool FitPlaybackRangeToKeys();

	/** Before ControlRig, only Control Rig Blueprints could be used. Moved to ControlRig on load. */
	UPROPERTY()
	TSoftClassPtr<UControlRig> ControlRigClass_DEPRECATED;

	/**
	 * The skeleton the Control Rig track was built for. Lets the editor notice that the preview mesh now uses a different skeleton
	 * (the rig and its keys no longer fit). Empty on assets that were made before this was recorded.
	 */
	UPROPERTY()
	TSoftObjectPtr<USkeleton> RigSkeleton;

	/** Binding of the character in the movie scene. Invalid until the character has been set up in the editor. */
	UPROPERTY()
	FGuid CharacterBindingId;

	/** Tells the sequence which live object in the preview world the character binding resolves to. Not saved. */
	void SetPreviewCharacter(AActor* InCharacter);
	AActor* GetPreviewCharacter() const { return PreviewCharacter.Get(); }

	//~ UObject interface
	virtual void PostLoad() override;

	//~ UMovieSceneSequence interface
	virtual void BindPossessableObject(const FGuid& ObjectId, UObject& PossessedObject, UObject* Context) override;
	virtual bool CanPossessObject(UObject& Object, UObject* InPlaybackContext) const override;
	virtual void LocateBoundObjects(const FGuid& ObjectId, UObject* Context, TArray<UObject*, TInlineAllocator<1>>& OutObjects) const override;
	virtual UMovieScene* GetMovieScene() const override;
	virtual UObject* GetParentObject(UObject* Object) const override;
	virtual void UnbindPossessableObjects(const FGuid& ObjectId) override;
	virtual void UnbindObjects(const FGuid& ObjectId, const TArray<UObject*>& InObjects, UObject* Context) override;
	virtual void UnbindInvalidObjects(const FGuid& ObjectId, UObject* Context) override;
	virtual ETrackSupport IsTrackSupportedImpl(TSubclassOf<UMovieSceneTrack> InTrackClass) const override;

private:
	UPROPERTY()
	TObjectPtr<UMovieScene> MovieScene;

	/** The live preview actor. Transient: it is rebuilt every time the asset is opened. */
	TWeakObjectPtr<AActor> PreviewCharacter;
};
