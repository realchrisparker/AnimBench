// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "AnimBenchSettings.generated.h"

class UControlRig;
class USkeletalMesh;

/** Project-wide AnimBench settings (Project Settings > Plugins > AnimBench). */
UCLASS(Config = AnimBench, DefaultConfig, meta = (DisplayName = "AnimBench"))
class ANIMBENCHAUTHORING_API UAnimBenchSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UAnimBenchSettings();

	/** Preview mesh given to every new AnimBench Sequence. */
	UPROPERTY(Config, EditAnywhere, Category = "New Assets")
	TSoftObjectPtr<USkeletalMesh> DefaultPreviewMesh;

	/** Control Rig given to every new AnimBench Sequence. When empty, a basic FK rig is used. */
	UPROPERTY(Config, EditAnywhere, Category = "New Assets")
	TSoftClassPtr<UControlRig> DefaultControlRigClass;
};
