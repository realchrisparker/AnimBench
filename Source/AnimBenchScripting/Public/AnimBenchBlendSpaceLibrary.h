// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AnimBenchBlendSpaceLibrary.generated.h"

class UAnimSequence;
class UBlendSpace;
class USkeleton;

/**
 * Editor scripting for Blend Spaces: create one, set and rescale its axes, add and clear samples. Unreal has no script call that sets
 * an axis or adds a sample and rebuilds the blend space's data, and creating a blend space through AssetTools.create_asset from editor
 * Python can crash the editor.
 *
 * - Called from Python as unreal.AnimBenchBlendSpaceLibrary. Editor only: never in a game build.
 * - Every change is one undo step and marks the asset as changed; save it afterwards.
 * - A function that refuses its input logs why (LogAnimBench) and leaves the blend space unchanged.
 * - Axis 0 is the horizontal axis (X), axis 1 the vertical one (Y). A Blend Space 1D only has axis 0.
 */
UCLASS(meta = (DisplayName = "AnimBench Blend Space Library"))
class ANIMBENCHSCRIPTING_API UAnimBenchBlendSpaceLibrary final : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Creates an empty Blend Space (or Blend Space 1D) for a skeleton, previewing on the skeleton's preview mesh. Builds the asset
	 * directly, the way the Content Browser's factory does, so it is safe from editor Python.
	 *
	 * @param PackagePath Folder for the new asset, for example /Game/Characters/Hero/Locomotion.
	 * @param AssetName   Name of the new asset, for example BS_Hero_Jog.
	 * @param Skeleton    Skeleton the blend space animates.
	 * @param bOneDimensional True for a Blend Space 1D.
	 * @return The new blend space, or None when the path is invalid or an asset already exists there.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Blend Space")
	static UBlendSpace* CreateBlendSpace(const FString& PackagePath, const FString& AssetName, USkeleton* Skeleton, bool bOneDimensional = false);

	/**
	 * Sets one axis: its label, range, grid divisions, snapping and wrapping. Samples are not moved: a sample outside the new range
	 * becomes invalid (red in the blend space editor). Use RescaleBlendSpaceAxis to change a range and carry the samples with it. With
	 * Snap to Grid on both axes, the engine snaps the samples to the nearest grid points, as in the blend space editor.
	 *
	 * @param BlendSpace  Blend space to change.
	 * @param Axis        0 = X, 1 = Y.
	 * @param DisplayName Axis label shown in the editor, for example Speed or Direction.
	 * @param Min         Lowest axis value.
	 * @param Max         Highest axis value; must be above Min.
	 * @param GridNum     Number of grid divisions, 1 or more.
	 * @param bSnapToGrid Snap samples to grid points.
	 * @param bWrapInput  Wrap input past the ends (for angles such as Direction, -180 to 180).
	 * @return True if the axis was set.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Blend Space")
	static bool SetBlendSpaceAxis(UBlendSpace* BlendSpace, int32 Axis, const FString& DisplayName, float Min, float Max, int32 GridNum = 4,
		bool bSnapToGrid = false, bool bWrapInput = false);

	/**
	 * Changes an axis range and moves every sample with it, so the samples keep their relative places (a sample halfway along stays
	 * halfway along). Samples within 5% of an end are put on the end: hand-placed samples often stop just short of it.
	 *
	 * @param BlendSpace Blend space to change.
	 * @param Axis       0 = X, 1 = Y.
	 * @param Min        New lowest axis value.
	 * @param Max        New highest axis value; must be above Min.
	 * @return True if the axis was rescaled; false, with no change, when two samples would land on the same point.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Blend Space")
	static bool RescaleBlendSpaceAxis(UBlendSpace* BlendSpace, int32 Axis, float Min, float Max);

	/**
	 * Adds an animation at a point and rebuilds the blend space's blending data.
	 *
	 * @param BlendSpace Blend space to add to.
	 * @param Animation  Animation sequence to place.
	 * @param X          Value on axis 0.
	 * @param Y          Value on axis 1; ignored on a Blend Space 1D.
	 * @param RateScale  Playback speed of this sample.
	 * @return The sample index, or -1 when it was refused: a sample is already at that point, the point is outside the axis ranges,
	 *         the animation is on another skeleton, or its additive type does not suit the blend space or its other samples.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Blend Space")
	static int32 AddBlendSpaceSample(UBlendSpace* BlendSpace, UAnimSequence* Animation, float X, float Y = 0.f, float RateScale = 1.f);

	/**
	 * Removes every sample, to rebuild a blend space from scratch. The axes are kept.
	 *
	 * @param BlendSpace Blend space to clear.
	 * @return True if the blend space was valid.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Blend Space")
	static bool ClearBlendSpaceSamples(UBlendSpace* BlendSpace);

	/**
	 * Builds a 2D locomotion Blend Space (Direction by Speed) from a set of clips, the same as Content Browser > AnimBench > Create
	 * Locomotion Blend Space. Each clip that travels is measured (root motion, or the planted feet for in-place clips) and placed at its
	 * own direction (rounded to DirectionStep; a backward clip goes on both -180 and 180) and speed. The first clip slower than MinSpeed
	 * becomes the idle at the centre; other slow clips are left out. Direction runs -180 to 180 (wrapped), Speed from 0 to the fastest
	 * clip rounded up to 100. Clips on another skeleton than the first one are left out. Logs each clip's place.
	 *
	 * @return The new blend space (not saved), or None when no clip travels or the path is taken.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Blend Space")
	static UBlendSpace* CreateLocomotionBlendSpace(const TArray<UAnimSequence*>& Clips, const FString& PackagePath, const FString& AssetName,
		float DirectionStep = 45.f, float MinSpeed = 10.f, FName LeftFootBone = TEXT("foot_l"), FName RightFootBone = TEXT("foot_r"),
		float MeshForwardYaw = 90.f);
};
