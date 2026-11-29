// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"
#include "IContentBrowserSingleton.h"
#include "Widgets/SCompoundWidget.h"

class FAnimBenchToolkit;
class SBox;
template<typename OptionType> class SComboBox;

/**
 * The Pose Library panel: the poses saved in the library folder (Project Settings > AnimBench > Pose Library Folder) for the character's
 * kind of rig, as thumbnails, with a category (sub-folder) filter and search. Save Pose stores the pose at the playhead; Paste, Paste
 * Mirrored, Blend and Select Controls apply the selected pose (double-click pastes).
 */
class SAnimBenchPoseLibrary : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SAnimBenchPoseLibrary) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, const TSharedRef<FAnimBenchToolkit>& InToolkit);

	//~ SWidget interface
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	/** Builds the asset picker again for the current rig, folder and category. */
	void RebuildPicker();
	/** Lists the library folder's sub-folders as categories. */
	void RefreshCategories();
	FString GetCategoryFolder() const;

	UObject* GetSelectedPose() const;
	bool HasSelectedPose() const;

	FReply OnSaveClicked();
	void Paste(bool bMirrored);
	void Blend();
	void SelectControls();
	void ShowResult(const FText& Message, bool bSuccess) const;
	TSharedPtr<SWidget> OnGetContextMenu(const TArray<FAssetData>& Assets);

	TWeakPtr<FAnimBenchToolkit> Toolkit;
	TSharedPtr<SBox> PickerBox;
	FGetCurrentSelectionDelegate GetCurrentSelection;
	FRefreshAssetViewDelegate RefreshAssetView;

	/** What the picker shows now; it is rebuilt when one of these changes. */
	TWeakObjectPtr<UClass> ShownClass;
	FString ShownFolder;

	/** Categories: "All", then each sub-folder of the library folder (relative to it). */
	TArray<TSharedPtr<FString>> Categories;
	TSharedPtr<FString> SelectedCategory;
	TSharedPtr<SComboBox<TSharedPtr<FString>>> CategoryCombo;
};
