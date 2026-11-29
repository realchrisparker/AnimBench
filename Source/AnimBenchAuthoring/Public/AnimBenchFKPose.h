// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "AnimBenchFKPose.generated.h"

/**
 * A pose of the Pose Library for the Basic FK rig: each bone's local transform as the character looked when the pose was saved (an
 * animation underneath included).
 *
 * The FK rig's controls are offsets in each bone's own axes, which Epic's Control Rig Pose assets do not mirror correctly, so the FK rig
 * keeps bone poses and mirrors them through the reference pose. Rigs like CR_Mannequin_Body use Epic's Control Rig Pose assets instead.
 */
UCLASS(BlueprintType)
class ANIMBENCHAUTHORING_API UAnimBenchFKPose : public UObject
{
	GENERATED_BODY()

public:
	/** Bone name to local transform. Only the bones whose controls were saved (all of them, or the selected ones). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pose")
	TMap<FName, FTransform> BonePoses;

	/** The mesh the pose was saved from (for information; the pose applies to any skeleton with bones of the same names). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pose")
	TSoftObjectPtr<class USkeletalMesh> SourceMesh;
};
