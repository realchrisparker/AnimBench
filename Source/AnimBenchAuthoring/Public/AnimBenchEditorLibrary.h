// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AnimBenchEditorLibrary.generated.h"

class UAnimBenchSequence;
class UAnimSequence;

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
};
