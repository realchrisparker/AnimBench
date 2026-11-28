// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AnimBenchEditorLibrary.generated.h"

class UAnimBenchSequence;
class UAnimSequence;
class UAnimSequenceBase;
class USkeletalMesh;

/** Editor scripting access to AnimBench (Python, Blueprint utilities). */
UCLASS()
class ANIMBENCHAUTHORING_API UAnimBenchEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Bakes an AnimBench Sequence into an existing AnimSequence, the same as the Export button. The AnimBench tab for the sequence has
	 * to be open (the character lives in that tab). Returns false and logs why when it cannot export.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Export")
	static bool ExportToAnimSequence(UAnimBenchSequence* Sequence, UAnimSequence* Target);

	/**
	 * Sets the character's mesh, the same as picking it in the Details panel, but without asking questions; it can be undone. When the
	 * tab is open and the mesh uses a different skeleton, the Control Rig track is rebuilt for it (its keys are dropped) and animation
	 * clips made for the old skeleton are removed. When the tab is closed this only sets the property; the rig is built when the asset
	 * is opened.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static bool SetPreviewMesh(UAnimBenchSequence* Sequence, USkeletalMesh* Mesh);

	/**
	 * Sets the Control Rig, the same as picking it in the Details panel but without asking questions; it can be undone. Rig is a
	 * Control Rig Blueprint, its generated class, or a Control Rig asset; None means the basic FK rig. When the tab is open the Control
	 * Rig track is rebuilt (its keys are dropped). A rig that cannot be a layer is replaced by the FK rig, and so is a rig that does
	 * not fit the mesh's skeleton, unless bUseEvenIfItDoesNotFit.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character", meta = (AdvancedDisplay = "bUseEvenIfItDoesNotFit"))
	static bool SetControlRig(UAnimBenchSequence* Sequence, UObject* Rig, bool bUseEvenIfItDoesNotFit = false);

	/**
	 * Basic FK rig only: shows or hides the controls of helper bones (Project Settings > AnimBench > Helper Bone Patterns), the same as
	 * the Show Helper Controls checkbox; it can be undone. Hidden controls are switched off, so those bones follow the animation
	 * underneath. When the tab is closed this only sets the property; it takes effect when the asset is opened.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static bool SetShowHelperControls(UAnimBenchSequence* Sequence, bool bShow);

	/**
	 * Makes Animation the base the Control Rig layers on, the same as the Base Animation toolbar button; it can be undone. It becomes
	 * the only clip on the character's Animation track, at frame 0, and the playback range is set to its length. The animation has to
	 * be made for the Preview Mesh's skeleton (or a compatible one), and the asset must have been opened in its AnimBench tab at least
	 * once. Returns false and logs why when it cannot be used.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static bool SetBaseAnimation(UAnimBenchSequence* Sequence, UAnimSequenceBase* Animation);

	/**
	 * Keys the Control Rig at the playhead with the pose it has now, the same as the Key Pose toolbar button: with bOnlySelected the
	 * selected controls, otherwise all of them. The sequence's AnimBench tab must be open. Returns how many controls were keyed.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Keys")
	static int32 KeyPose(UAnimBenchSequence* Sequence, bool bOnlySelected = false);

	/**
	 * Keys the character's pose at the playhead onto the Control Rig, then removes the animation clips, the same as Base Animation >
	 * Key Pose and Remove Clips: the character keeps the pose as rig keys. The sequence's AnimBench tab must be open. Returns false
	 * and logs why when there is nothing to do.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Keys")
	static bool KeyPoseAndRemoveClips(UAnimBenchSequence* Sequence);

	/** The Control Rig the sequence uses (a class or a Control Rig asset), or None for the basic FK rig. Loads it if needed. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static UObject* GetControlRig(UAnimBenchSequence* Sequence);

	/**
	 * Object paths of the Control Rigs in the project that can be a layer, as listed by the Control Rig picker in the Details panel.
	 * With bOnlyMadeForMesh, only the ones made for the mesh's skeleton (the picker's first list).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static TArray<FString> FindControlRigs(USkeletalMesh* Mesh, bool bOnlyMadeForMesh = true);
};
