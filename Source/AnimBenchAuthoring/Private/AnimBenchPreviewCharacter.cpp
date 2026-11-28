// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#include "AnimBenchPreviewCharacter.h"

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchPreviewCharacter)

const FRotator AAnimBenchPreviewCharacter::MeshRotation(0.0, -90.0, 0.0);

AAnimBenchPreviewCharacter::AAnimBenchPreviewCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;

	USkeletalMeshComponent* Mesh = GetSkeletalMeshComponent();
	Mesh->SetupAttachment(Root);
	Mesh->SetRelativeRotation(MeshRotation);
}
