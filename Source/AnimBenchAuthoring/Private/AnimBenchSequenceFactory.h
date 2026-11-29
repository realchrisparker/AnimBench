// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "Factories/Factory.h"
#include "AnimBenchSequenceFactory.generated.h"

/** Creates new AnimBench Sequence assets from the Content Browser. */
UCLASS(HideCategories = (Object))
class UAnimBenchSequenceFactory : public UFactory
{
	GENERATED_BODY()

public:
	UAnimBenchSequenceFactory();

	//~ UFactory interface
	virtual UObject* FactoryCreateNew(UClass* InClass, UObject* InParent, FName InName, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
	virtual bool ShouldShowInNewMenu() const override { return true; }
};
