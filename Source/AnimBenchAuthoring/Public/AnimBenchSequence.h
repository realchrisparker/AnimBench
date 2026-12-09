// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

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

/** Timeline frames (the key poses an in-betweens layer is held still on). */
USTRUCT()
struct ANIMBENCHAUTHORING_API FAnimBenchFrameList
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<int32> Frames;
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
 * The second character of a paired animation (issue #34: grapples, tackles, takedowns). The first character is the sequence's own
 * Character settings; this one stands at Start Location, turned by Start Yaw, in the first character's space. Both are posed in one
 * viewport and keyed on one timeline, and Export writes one animation per character, in that shared space: put both characters on the
 * same spot in the game and play both animations, and they line up.
 */
USTRUCT(BlueprintType)
struct ANIMBENCHAUTHORING_API FAnimBenchRole
{
	GENERATED_BODY()

	/** What the character is called in the timeline and in the exported names (AS_Takedown_Victim). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Role")
	FName RoleName = TEXT("Victim");

	/** Skeletal mesh the character is previewed with. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Role")
	TSoftObjectPtr<USkeletalMesh> PreviewMesh;

	/** Control Rig used to pose the character. Empty: the basic FK rig. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Role")
	FControlRigAssetSoftReference ControlRig;

	/** Basic FK rig only: show the controls of helper bones (see the first character's setting). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Role")
	bool bShowHelperControls = false;

	/** Where the character stands, in the first character's space (cm). The first character faces +Y, so +Y is in front of it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Role")
	FVector StartLocation = FVector(0.0, 100.0, 0.0);

	/** Which way the character faces, turned from the first character's facing (degrees). 180 faces the first character. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Role")
	float StartYaw = 180.0f;

	/** Export > Enable Root Motion for this character's animation (a thrown victim often needs it when the attacker's does not). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Role")
	bool bEnableRootMotion = false;

	/** The skeleton the Control Rig track was built for (see UAnimBenchSequence::RigSkeleton). */
	UPROPERTY()
	TSoftObjectPtr<USkeleton> RigSkeleton;

	/** The character's binding in the movie scene. Invalid until the character has been set up in the editor. */
	UPROPERTY()
	FGuid BindingId;

	/** Where the character stands and faces, as a transform in the shared space. */
	FTransform GetPlacement() const { return FTransform(FRotator(0.0, StartYaw, 0.0), StartLocation); }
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
	UMovieSceneSection* SetBaseAnimation(UAnimSequenceBase* Animation, FText& OutError) { return SetBaseAnimation(Animation, OutError, 0); }
	/**
	 * The same for one role of a paired animation. The clip is placed where the role stands (ApplyClipPlacement). In a pair the playback
	 * range covers every role's clips.
	 */
	UMovieSceneSection* SetBaseAnimation(UAnimSequenceBase* Animation, FText& OutError, int32 Role);

	/** Whether Animation can be a base animation (an animation clip) for the Preview Mesh: same or compatible skeleton, not a Montage. */
	bool CanUseAsBaseAnimation(const FAssetData& Animation) const { return CanUseAsBaseAnimation(Animation, 0); }
	bool CanUseAsBaseAnimation(const FAssetData& Animation, int32 Role) const;

	/** The playback range (what Export bakes) in timeline frames: OutStart is its first frame, OutEnd its last. */
	void GetPlaybackFrames(int32& OutStart, int32& OutEnd) const;

	/** Sets the playback range in timeline frames, from Start to End (End is at least Start + 1). Call it inside a transaction. */
	void SetPlaybackFrames(int32 Start, int32 End);

	/** Sets the playback range to the start and end of the characters' animation clips (all roles). False (nothing changed) when there is none. */
	bool FitPlaybackRangeToClips();

	/** Sets the playback range from the characters' first key to the last (rig, transform and other keyed tracks; all roles). False when there is none. */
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

	// ---- Paired animations (issue #34) ----

	/** The first character's role name, used once there is a second character (the timeline row, AS_Takedown_Attacker). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character")
	FName FirstRoleName = TEXT("Attacker");

	/**
	 * The other characters of a paired animation: none for a one-character animation, one for a pair. The first character is the
	 * Character settings above (role 0); OtherRoles[0] is role 1.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character")
	TArray<FAnimBenchRole> OtherRoles;

	/**
	 * The names of the rig layers (issue #32): each layer is an additive section on a character's Control Rig track, above the first
	 * section (Base). A layer missing here is shown as "Layer N".
	 */
	UPROPERTY()
	TMap<TObjectPtr<UMovieSceneSection>, FString> LayerNames;

	/**
	 * The in-betweens layers (issue #32, Start In-betweening) and the key poses each is held still on: what is keyed on such a layer
	 * changes only the frames between them.
	 */
	UPROPERTY()
	TMap<TObjectPtr<UMovieSceneSection>, FAnimBenchFrameList> InbetweenKeyPoses;

	/** How many characters there are: 1, or 2 for a paired animation. */
	int32 GetNumRoles() const { return 1 + OtherRoles.Num(); }
	bool IsPaired() const { return !OtherRoles.IsEmpty(); }
	bool IsValidRole(int32 Role) const { return Role >= 0 && Role < GetNumRoles(); }

	// A role's settings; an invalid role gives the first character's. Role 0 is the top-level Character settings.
	FName GetRoleName(int32 Role) const;
	TSoftObjectPtr<USkeletalMesh>& RoleMesh(int32 Role);
	const TSoftObjectPtr<USkeletalMesh>& RoleMesh(int32 Role) const;
	FControlRigAssetSoftReference& RoleControlRig(int32 Role);
	const FControlRigAssetSoftReference& RoleControlRig(int32 Role) const;
	bool& RoleShowHelperControls(int32 Role);
	TSoftObjectPtr<USkeleton>& RoleRigSkeleton(int32 Role);
	FGuid& RoleBindingId(int32 Role);
	const FGuid& RoleBindingId(int32 Role) const;
	/** Where a role stands in the shared space: identity for the first character. */
	FTransform GetRolePlacement(int32 Role) const;
	/** Export > Enable Root Motion for that role's animation. */
	bool GetRoleEnableRootMotion(int32 Role) const;
	/** The role a binding belongs to, or INDEX_NONE. */
	int32 FindRoleByBinding(const FGuid& BindingId) const;
	/** The role with that name (case-insensitive), or INDEX_NONE. NAME_None is the first character. */
	int32 FindRoleByName(FName RoleName) const;

	/**
	 * Puts a role's animation clips where the role stands: their root offset (Start Location / Rotation Offset) is the role's placement.
	 * Any offset makes Sequencer play a clip's root motion, so in a pair the first character's clips get a tiny one too, so that both
	 * characters play their clips the same way (with their root travel). One character: the offsets are cleared. Modifies the clips.
	 * bPlaced false gives the role's clips only that tiny offset (the role in its own space, at the origin).
	 */
	void ApplyClipPlacement(int32 Role, bool bPlaced = true);

	/** Tells the sequence which live object in the preview world a role's binding resolves to. Not saved. */
	void SetPreviewCharacter(AActor* InCharacter) { SetPreviewCharacter(0, InCharacter); }
	void SetPreviewCharacter(int32 Role, AActor* InCharacter);
	AActor* GetPreviewCharacter(int32 Role = 0) const { return PreviewCharacters.IsValidIndex(Role) ? PreviewCharacters[Role].Get() : nullptr; }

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

	/** The live preview actor of each role. Transient: they are rebuilt every time the asset is opened. */
	TArray<TWeakObjectPtr<AActor>> PreviewCharacters;
};
