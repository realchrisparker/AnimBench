// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "AssetDefinitionDefault.h"
#include "AnimBenchSequence.h"
#include "AssetDefinition_AnimBenchSequence.generated.h"

/** Content Browser entry for AnimBench Sequence: name, colour, category and what happens on double-click. */
UCLASS()
class UAssetDefinition_AnimBenchSequence : public UAssetDefinitionDefault
{
	GENERATED_BODY()

public:
	//~ UAssetDefinition interface
	virtual FText GetAssetDisplayName() const override;
	virtual FLinearColor GetAssetColor() const override;
	virtual TSoftClassPtr<UObject> GetAssetClass() const override;
	virtual TConstArrayView<FAssetCategoryPath> GetAssetCategories() const override;
	virtual EAssetCommandResult OpenAssets(const FAssetOpenArgs& OpenArgs) const override;
};
