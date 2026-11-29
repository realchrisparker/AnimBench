// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"

class UAnimSequence;

/** What AnimBenchAnalyzeFeet finds in a locomotion clip. */
struct FAnimBenchFootAnalysis
{
	/** When each foot comes down (the first frame of each plant), in seconds from the clip's start. */
	TArray<float> LeftPlants;
	TArray<float> RightPlants;

	/** Horizontal travel velocity in mesh space, cm/s. Valid when bTravels. */
	FVector2D Velocity = FVector2D::ZeroVector;

	/** The clip has root motion: Velocity is the root's travel over the clip (exact). Otherwise it is from the planted feet. */
	bool bFromRoot = false;

	/** Velocity could be measured: the root travels, or the feet step. */
	bool bTravels = false;

	/** Horizontal speed, cm/s. */
	float GetSpeed() const { return static_cast<float>(Velocity.Size()); }

	/** Degrees from the character's forward, +90 to the right. MeshForwardYaw is the way the character faces in mesh space (90 for +Y). */
	ANIMBENCHAUTHORING_API float GetDirection(float MeshForwardYaw) const;
};

/**
 * Finds a looping locomotion clip's foot plants and how fast it travels. A foot is planted when it is near its lowest point and slides
 * back under the root at the same speed as the other planted frames (the end of a swing is low too, but still moves forward). Returns
 * false, with the reason in OutError, when a foot bone is missing or the clip cannot be sampled; a clip that neither travels nor steps
 * returns true with no plants and bTravels false.
 */
ANIMBENCHAUTHORING_API bool AnimBenchAnalyzeFeet(const UAnimSequence& Sequence, FName LeftFootBone, FName RightFootBone, FAnimBenchFootAnalysis& OutAnalysis,
	FString& OutError);

/** "forward", "back-right"... for a direction in degrees (0 forward, 90 right). */
ANIMBENCHAUTHORING_API FString AnimBenchDescribeDirection(float Degrees);
