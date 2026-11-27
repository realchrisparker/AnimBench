// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

#include "AnimBenchSequenceFactory.h"

#include "AnimBenchSequence.h"
#include "AnimBenchSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchSequenceFactory)

UAnimBenchSequenceFactory::UAnimBenchSequenceFactory()
{
	bCreateNew = true;
	bEditAfterNew = true;
	SupportedClass = UAnimBenchSequence::StaticClass();
}

UObject* UAnimBenchSequenceFactory::FactoryCreateNew(UClass* InClass, UObject* InParent, FName InName, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	UAnimBenchSequence* NewSequence = NewObject<UAnimBenchSequence>(InParent, InClass, InName, Flags | RF_Transactional);
	NewSequence->Initialize();

	// Start from the project's default character so the new asset opens ready to pose.
	const UAnimBenchSettings* Settings = GetDefault<UAnimBenchSettings>();
	NewSequence->PreviewMesh = Settings->DefaultPreviewMesh;
	NewSequence->ControlRigClass = Settings->DefaultControlRigClass;

	return NewSequence;
}
