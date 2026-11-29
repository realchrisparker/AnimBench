// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "IDetailCustomization.h"

class FAnimBenchToolkit;
class IDetailLayoutBuilder;
class SWidget;
class UAnimBenchSequence;

/**
 * The Details panel of the AnimBench tab. The Preview Mesh and Control Rig rows hand the change to the toolkit, which rebuilds the
 * character and the rig track in one undoable step. The Control Rig row lists the rigs made for the mesh's skeleton first.
 */
class FAnimBenchSequenceDetails : public IDetailCustomization
{
public:
	explicit FAnimBenchSequenceDetails(const TWeakPtr<FAnimBenchToolkit>& InToolkit) : Toolkit(InToolkit) {}

	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;

private:
	static TSharedRef<SWidget> MakeRigMenu(TWeakPtr<FAnimBenchToolkit> WeakToolkit, TWeakObjectPtr<UAnimBenchSequence> WeakSequence, int32 Role);
	/** A character's rows: Preview Mesh, Control Rig (and Create Control Rig), Show Helper Controls. */
	static void AddRoleRows(IDetailLayoutBuilder& DetailBuilder, class IDetailCategoryBuilder& Category, TWeakPtr<FAnimBenchToolkit> WeakToolkit,
		TWeakObjectPtr<UAnimBenchSequence> WeakSequence, int32 Role);
	/** Paired animations: the Role Name row, and for the second character its placement and root motion rows and the Remove button. */
	static void AddRoleNameRow(class IDetailCategoryBuilder& Category, TWeakPtr<FAnimBenchToolkit> WeakToolkit, TWeakObjectPtr<UAnimBenchSequence> WeakSequence, int32 Role);
	static void AddPlacementRows(class IDetailCategoryBuilder& Category, TWeakPtr<FAnimBenchToolkit> WeakToolkit, TWeakObjectPtr<UAnimBenchSequence> WeakSequence, int32 Role);
	/** The Playback rows: the playback range in frames (the export range), Fit to Clips / Fit to Keys, and Loop Playback. */
	static void AddPlaybackCategory(IDetailLayoutBuilder& DetailBuilder, TWeakPtr<FAnimBenchToolkit> WeakToolkit, TWeakObjectPtr<UAnimBenchSequence> WeakSequence);

	TWeakPtr<FAnimBenchToolkit> Toolkit;
};
