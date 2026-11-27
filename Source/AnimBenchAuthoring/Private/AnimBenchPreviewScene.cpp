// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

#include "AnimBenchPreviewScene.h"

#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"

FAnimBenchPreviewScene::FAnimBenchPreviewScene(ConstructionValues InConstructionValues)
	: FAdvancedPreviewScene(InConstructionValues)
{
	// The character may be posed far from the origin; don't let the world kill it.
	if (AWorldSettings* WorldSettings = GetWorld()->GetWorldSettings(true))
	{
		WorldSettings->bEnableWorldBoundsChecks = false;
	}
}

void FAnimBenchPreviewScene::Tick(float InDeltaTime)
{
	FAdvancedPreviewScene::Tick(InDeltaTime);

	GetWorld()->Tick(LEVELTICK_All, InDeltaTime);
}
