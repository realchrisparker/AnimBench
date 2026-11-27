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
	 * Bakes an AnimBench Sequence into an existing AnimSequence, the same as the Re-export button. The AnimBench tab for the
	 * sequence has to be open (the character lives in that tab). Returns false and logs why when it cannot export.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Export")
	static bool ExportToAnimSequence(UAnimBenchSequence* Sequence, UAnimSequence* Target);

	/**
	 * Sets the character's mesh, the same as picking it in the Details panel, but without asking questions. When the tab is open and the
	 * mesh uses a different skeleton, the Control Rig track is rebuilt for it and the keys on the old track are dropped. When the tab is
	 * closed this only sets the property; the rig is built when the asset is opened.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static bool SetPreviewMesh(UAnimBenchSequence* Sequence, USkeletalMesh* Mesh);

	/**
	 * Sets the Control Rig class (empty means the basic FK rig), the same as picking it in the Details panel but without asking
	 * questions. When the tab is open the Control Rig track is rebuilt (its keys are dropped). A rig that does not fit the mesh's
	 * skeleton, or cannot be a layer, is replaced by the FK rig.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static bool SetControlRigClass(UAnimBenchSequence* Sequence, UClass* ControlRigClass);
};
