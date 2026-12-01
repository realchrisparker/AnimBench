// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "ControlRigAssetReference.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/EngineTypes.h"
#include "AnimBenchSettings.generated.h"

class UControlRig;
class USkeletalMesh;
class USkeleton;

/** A skeleton's foot bones and facing, for the foot tools (foot sync markers, footstep notifies, move speed). */
USTRUCT()
struct FAnimBenchFootBones
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Foot Tools")
	FName LeftFoot = TEXT("foot_l");

	UPROPERTY(Config, EditAnywhere, Category = "Foot Tools")
	FName RightFoot = TEXT("foot_r");

	/** Which way the character faces in mesh space, in degrees from +X: 90 for the UE5 Mannequin (+Y), 0 for a mesh facing +X. */
	UPROPERTY(Config, EditAnywhere, Category = "Foot Tools")
	float ForwardYaw = 90.f;
};

/** How a check's problems are reported (issue #20): not at all, as a warning (Export asks first), or as an error (Export stops). */
UENUM(BlueprintType)
enum class EAnimBenchCheckSeverity : uint8
{
	Off,
	Warning,
	Error
};

/** Project-wide AnimBench settings (Project Settings > Plugins > AnimBench). */
UCLASS(Config = AnimBench, DefaultConfig, BlueprintType, meta = (DisplayName = "AnimBench"))
class ANIMBENCHAUTHORING_API UAnimBenchSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UAnimBenchSettings();

	/** Preview mesh given to every new AnimBench Sequence. */
	UPROPERTY(Config, EditAnywhere, Category = "New Assets")
	TSoftObjectPtr<USkeletalMesh> DefaultPreviewMesh;

	/**
	 * Control Rig given to every new AnimBench Sequence. When empty, a basic FK rig is used. A rig that does not fit the mesh of a new
	 * asset is replaced by the FK rig when the asset is opened.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "New Assets")
	FControlRigAssetSoftReference DefaultControlRig;

	/**
	 * Bones whose controls the basic FK rig hides, unless an asset's "Show Helper Controls" is on: IK targets, twist bones, weapon and
	 * attach bones and similar helpers that clutter the viewport and are rarely posed by hand. Wildcards, not case sensitive: * matches
	 * anything. A hidden control is also switched off, so that bone follows the animation underneath. Applies to FK rig tracks built from
	 * now on and to assets whose Show Helper Controls is changed.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Basic FK Rig")
	TArray<FString> HelperBonePatterns;

	/**
	 * Also hide the controls of bones the Preview Mesh does not skin (no vertex is weighted to them), such as weapon, prop and attach
	 * bones, whatever their names. As with the patterns, a bone is only hidden when every bone below it is hidden too, so an unskinned
	 * root or spine bone with posable children stays. Show Helper Controls in the Details panel shows them again.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Basic FK Rig")
	bool bHideUnskinnedBones = true;

	/**
	 * Where the Pose Library keeps its poses. Its sub-folders are the library's categories (Stances, Hits, Hands...). Rigs like
	 * CR_Mannequin_Body save Epic's Control Rig Pose assets, the Basic FK rig saves AnimBench FK Pose assets.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Pose Library", meta = (ContentDir))
	FDirectoryPath PoseLibraryFolder;

	/**
	 * Where the Control Groups panel makes each rig's AnimBench Control Groups asset (CG_<rig>, or CG_<skeleton>_FK for the Basic FK
	 * rig). An asset moved elsewhere is still found by the rig it is for.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Control Groups", meta = (ContentDir))
	FDirectoryPath ControlGroupsFolder;

	/**
	 * The foot bones of skeletons whose feet are not foot_l and foot_r, and which way their characters face. The foot tools (Timing menu,
	 * Content Browser > AnimBench) ask for them the first time they meet such a skeleton and remember the answer here.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Foot Tools")
	TMap<TSoftObjectPtr<USkeleton>, FAnimBenchFootBones> FootBones;

	// ---- Export checks (issue #20) ----
	// Each check's severity: Error stops an export, Warning asks first (Export Anyway / Cancel), Off skips the check. The same checks run
	// on existing animations (Content Browser > AnimBench > Check). A property's name is its check's name in the results.

	/** Check the animation before every Export. Python's export_to_anim_sequence stops on errors too. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks")
	bool bCheckBeforeExport = true;

	/** No character, or a playback range of zero frames. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity NothingToExport = EAnimBenchCheckSeverity::Error;

	/** An animation for another skeleton: the export target, an animation clip on the timeline, or (when an expected skeleton is given) a checked asset. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity WrongSkeleton = EAnimBenchCheckSeverity::Error;

	/** Additive with a base pose type that needs a clip but has none, a base clip on another skeleton, or a base frame past the clip's end. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity AdditiveBasePose = EAnimBenchCheckSeverity::Error;

	/** A montage slot the skeleton does not have: the montage would not play. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity MontageSlot = EAnimBenchCheckSeverity::Error;

	/** Montage sections without a name, with a repeated name, on one frame, or linking to a section that does not exist. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity MontageSections = EAnimBenchCheckSeverity::Error;

	/** A notify whose class is missing (often a deleted Blueprint): it does nothing. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity MissingNotifyClass = EAnimBenchCheckSeverity::Error;

	/** An animation of zero length. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity ZeroLength = EAnimBenchCheckSeverity::Error;

	/** A blend space with no samples, a sample without an animation, or an invalid sample. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity BlendSpaceSamples = EAnimBenchCheckSeverity::Error;

	/** A blend space that mixes additive and full-pose samples. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity BlendSpaceAdditiveMix = EAnimBenchCheckSeverity::Error;

	/** Rig keys before the start or after the end of the playback range: they are not exported. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity KeysOutsideRange = EAnimBenchCheckSeverity::Warning;

	/** Loop is on, but the last frame differs from the first (Loop Seam Distance / Angle): the animation pops each time it loops. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity LoopSeam = EAnimBenchCheckSeverity::Warning;

	/** Root motion is on but the root does not move; or the root travels with root motion off and Force Root Lock off. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity RootMotion = EAnimBenchCheckSeverity::Warning;

	/** A looping animation that travels has no sync markers: blend spaces will let the feet drift. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity FootSyncMarkers = EAnimBenchCheckSeverity::Warning;

	/** A bone (not the root, the root's children or a helper bone) away from its reference length by more than Stretched Bone Percent. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity StretchedBones = EAnimBenchCheckSeverity::Warning;

	/** Notifies, sync markers or montage sections outside the playback range: they are not exported. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity PastTheEnd = EAnimBenchCheckSeverity::Warning;

	/** Blend space samples whose lengths differ (Blend Space Length Percent) with no sync marker shared by all, or with markers on only some. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity BlendSpaceSync = EAnimBenchCheckSeverity::Warning;

	/** A blend space that mixes root motion and in-place samples. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Severity")
	EAnimBenchCheckSeverity BlendSpaceRootMotionMix = EAnimBenchCheckSeverity::Warning;

	/** Loop Seam: how far (cm) a bone may be between the first and last frame. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Thresholds", meta = (ClampMin = "0", Units = "cm"))
	float LoopSeamDistance = 1.0f;

	/** Loop Seam: how much (degrees) a bone may turn between the first and last frame. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Thresholds", meta = (ClampMin = "0", Units = "deg"))
	float LoopSeamAngle = 2.0f;

	/** Stretched Bones: how far (percent) a bone's length may differ from the reference pose. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Thresholds", meta = (ClampMin = "0"))
	float StretchedBonePercent = 1.0f;

	/** Blend Space Sync: how much (percent of the longest) sample lengths may differ before they need shared sync markers. */
	UPROPERTY(Config, EditAnywhere, Category = "Export Checks|Thresholds", meta = (ClampMin = "0"))
	float BlendSpaceLengthPercent = 10.0f;

	/** True when the bone's name matches one of HelperBonePatterns. */
	bool IsHelperBone(const FName& BoneName) const;

	/** The Pose Library folder as a long package path (for example /Game/AnimBench/Poses). */
	FString GetPoseLibraryFolder() const;

	/** The Control Groups folder as a long package path (for example /Game/AnimBench/ControlGroups). */
	FString GetControlGroupsFolder() const;
};
