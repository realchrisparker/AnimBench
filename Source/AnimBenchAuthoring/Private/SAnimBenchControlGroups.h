// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class FAnimBenchToolkit;
class SWrapBox;
class UAnimBenchControlGroups;

/**
 * The Control Groups panel (issue #42): the groups of the active character's rig as colored buttons. Click selects a group's controls,
 * Shift+click adds them, Ctrl+click takes them out of the selection, Alt+click selects the other side's. New Group makes a group of the
 * selected controls, Starter Groups the common ones (arms, legs, fingers...). Right-click a group for the rest.
 */
class SAnimBenchControlGroups : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SAnimBenchControlGroups) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, const TSharedRef<FAnimBenchToolkit>& InToolkit);

	//~ SWidget interface
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	/** Rebuilds the group buttons from the asset. */
	void RebuildButtons();
	/** What the buttons show, to tell when they have to be rebuilt (a group added, renamed, recolored, undone; another rig). */
	uint32 ComputeShownState() const;

	FReply OnNewGroupClicked();
	FReply OnStarterGroupsClicked();
	/** A group button was clicked: select, add, remove or mirror by the modifier keys held. */
	void OnGroupClicked(FString Group);
	void Select(FString Group, int32 Mode, bool bMirrored);
	TSharedRef<SWidget> MakeGroupMenu(FString Group);
	void Rename(FString Group);
	void PickColor(FString Group);

	/** Asks for a name in a small modal window; empty when cancelled. */
	FString AskForName(const FText& Title, const FString& Initial);

	TWeakPtr<FAnimBenchToolkit> Toolkit;
	TSharedPtr<SWrapBox> ButtonBox;
	uint32 ShownState = 0;
};
