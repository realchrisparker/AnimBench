// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "AnimBenchEditorLibrary.h"
#include "UObject/Object.h"
#include "AnimBenchLayerOptions.generated.h"

/** The choices of Layers > Make Variations, shown in a property panel (AnimBenchDialogs::ShowOptions). */
UCLASS(Transient)
class UAnimBenchVariationOptions : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Variations", meta = (ShowOnlyInnerProperties))
	FAnimBenchVariationSettings Settings;
};
