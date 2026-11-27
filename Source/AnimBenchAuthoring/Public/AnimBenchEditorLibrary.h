// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AnimBenchEditorLibrary.generated.h"

class UAnimBenchSequence;
class UAnimSequence;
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
