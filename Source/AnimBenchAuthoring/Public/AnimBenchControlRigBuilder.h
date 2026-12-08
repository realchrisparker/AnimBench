// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "ControlRigAssetReference.h"

class USkeletalMesh;
class USkeleton;

/** What Create Control Rig made. */
struct FAnimBenchRigBuildReport
{
	/** FK controls: how many bones have a control of their own. */
	int32 NumFKControls = 0;
	/** The arms and legs that got IK, for example "arm_l (upperarm_l > lowerarm_l > hand_l)". */
	TArray<FString> IKLimbs;
	/** True when an existing rig was rebuilt in place. */
	bool bReplaced = false;
	/** How many starter Control Groups (issue #42) were made for the rig; groups it already had by name are kept. */
	int32 NumStarterGroups = 0;

	/** One line for a notification, for example "CR_Mannequin: 62 FK controls, IK on arm_l, arm_r, leg_l, leg_r." */
	ANIMBENCHAUTHORING_API FText Describe(const UObject* Rig) const;
};

/**
 * Create Control Rig (issue #40): builds a Control Rig asset for a skeleton that has none, made to be used as AnimBench's layer.
 *
 * The rig has:
 * - the controls of the Unreal mannequin's own rig (CR_Mannequin_Body), with its names, parents, shapes, colors and places: global_ctrl on
 *   top, root, body, hips, spine, neck and head, and FK and IK arms and legs with a foot roll; sized to the character, and only for the
 *   parts its skeleton has (found by bone name);
 * - an FK control for every other bone the mesh skins (fingers, toes, a tail), except helper bones (Project Settings > AnimBench > Helper
 *   Bone Patterns, and bones the mesh does not skin, when they have only helper bones below them);
 * - a Construction Event, which puts the controls on the bones of the mesh the rig is used with;
 * - a Forward Solve (the controls drive the bones) and a Backwards Solve (the bones drive the controls), so it can sit as a layer over an
 *   animation and reproduce it exactly while it has no keys;
 * - the starter Control Groups (arms, legs, fingers...; issue #42) in its AnimBench Control Groups asset.
 *
 * Only Epic's own Control Rig nodes are used, so the rig works without AnimBench.
 */
namespace AnimBenchRigBuilder
{
	/** The asset class made: Epic's Control Rig asset, or a Control Rig Blueprint when the project has RigVM.BlueprintIndependentAssets off. */
	ANIMBENCHAUTHORING_API UClass* GetRigAssetClass();

	/** Where a new rig goes by default: CR_<skeleton name without SK_> in the skeleton's folder, as an object path. */
	ANIMBENCHAUTHORING_API FString GetDefaultRigObjectPath(const USkeleton& Skeleton);

	/** Asks where to save the rig (the dialog warns before an existing asset is replaced). Empty when cancelled. */
	ANIMBENCHAUTHORING_API FString AskForRigObjectPath(const USkeleton& Skeleton);

	/** A mesh to build a skeleton's rig from: its preview mesh, else the first skeletal mesh using it. Null when there is none. */
	ANIMBENCHAUTHORING_API USkeletalMesh* FindMeshForSkeleton(USkeleton* Skeleton);

	/**
	 * Builds a Control Rig for Mesh at ObjectPath (for example /Game/Characters/CR_Mannequin.CR_Mannequin). An existing Control Rig there is
	 * rebuilt in place (its controls and main graph are replaced; references to it stay valid); any other asset there is an error. The rig
	 * is created, compiled and marked to be saved, not saved. Returns the rig asset (UControlRigRuntimeAsset or UControlRigBlueprint), or
	 * null with OutError. Shows a progress bar.
	 */
	ANIMBENCHAUTHORING_API UObject* CreateControlRig(USkeletalMesh& Mesh, const FString& ObjectPath, FAnimBenchRigBuildReport& OutReport, FText& OutError);

	/** The reference AnimBench stores for a rig asset made by CreateControlRig. */
	ANIMBENCHAUTHORING_API FControlRigAssetSoftReference MakeRigReference(UObject* RigAsset);
}
