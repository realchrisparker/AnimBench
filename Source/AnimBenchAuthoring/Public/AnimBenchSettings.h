// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ControlRigAssetReference.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/EngineTypes.h"
#include "AnimBenchSettings.generated.h"

class UControlRig;
class USkeletalMesh;

/** Project-wide AnimBench settings (Project Settings > Plugins > AnimBench). */
UCLASS(Config = AnimBench, DefaultConfig, meta = (DisplayName = "AnimBench"))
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

	/** True when the bone's name matches one of HelperBonePatterns. */
	bool IsHelperBone(const FName& BoneName) const;

	/** The Pose Library folder as a long package path (for example /Game/AnimBench/Poses). */
	FString GetPoseLibraryFolder() const;
};
