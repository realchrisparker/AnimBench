// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "AdvancedPreviewScene.h"

/**
 * The editor's own world for the character: floor, sky and lighting from the advanced preview scene, and no level.
 * It ticks its own world so the character's animation and Control Rig evaluate while the tab is open.
 */
class FAnimBenchPreviewScene : public FAdvancedPreviewScene
{
public:
	explicit FAnimBenchPreviewScene(ConstructionValues InConstructionValues);

	//~ FAdvancedPreviewScene interface
	virtual void Tick(float InDeltaTime) override;
};
