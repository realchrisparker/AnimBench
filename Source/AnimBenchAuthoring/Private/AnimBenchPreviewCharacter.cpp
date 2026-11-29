// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchPreviewCharacter.h"

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchPreviewCharacter)

AAnimBenchPreviewCharacter::AAnimBenchPreviewCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;

	USkeletalMeshComponent* Mesh = GetSkeletalMeshComponent();
	Mesh->SetupAttachment(Root); // unturned: see the class comment
}
