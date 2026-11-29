// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "AssetDefinitionDefault.h"
#include "AssetDefinition_AnimBenchFKPose.generated.h"

/** Content Browser entry for the Pose Library's Basic FK rig poses. They are made from the AnimBench Pose Library, not the Add menu. */
UCLASS()
class UAssetDefinition_AnimBenchFKPose : public UAssetDefinitionDefault
{
	GENERATED_BODY()

public:
	//~ UAssetDefinition interface
	virtual FText GetAssetDisplayName() const override;
	virtual FText GetAssetDescription(const FAssetData& AssetData) const override;
	virtual FLinearColor GetAssetColor() const override;
	virtual TSoftClassPtr<UObject> GetAssetClass() const override;
	virtual TConstArrayView<FAssetCategoryPath> GetAssetCategories() const override;
};
