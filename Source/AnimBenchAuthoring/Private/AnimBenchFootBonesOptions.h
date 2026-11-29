// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "AnimBenchFootBonesOptions.generated.h"

class USkeleton;

/** The choices of the "Which bones are the feet?" dialog (shown once per skeleton whose feet are not foot_l and foot_r). */
UCLASS(Transient)
class UAnimBenchFootBonesOptions : public UObject
{
	GENERATED_BODY()

public:
	/** The left foot (ankle) bone. */
	UPROPERTY(EditAnywhere, Category = "Feet", meta = (GetOptions = "GetBoneNames"))
	FName LeftFoot;

	/** The right foot (ankle) bone. */
	UPROPERTY(EditAnywhere, Category = "Feet", meta = (GetOptions = "GetBoneNames"))
	FName RightFoot;

	/** Which way the character faces in mesh space, in degrees from +X: 90 when it faces +Y (like the UE5 Mannequin), 0 when it faces +X. */
	UPROPERTY(EditAnywhere, Category = "Feet")
	float ForwardYaw = 90.f;

	TWeakObjectPtr<const USkeleton> Skeleton;

	UFUNCTION()
	TArray<FString> GetBoneNames() const;
};
