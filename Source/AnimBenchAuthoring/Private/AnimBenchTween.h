// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "Framework/Commands/Commands.h"
#include "Templates/UniquePtr.h"

class FAnimBenchToolkit;
class FToolBarBuilder;
class FUICommandList;
enum class EAnimBenchTweenTool : uint8;

namespace UE::TweeningUtilsEditor
{
	class FTweenModelArray;
	struct FTweenControllers;
}

/** AnimBench's own tween tool command (Epic's FTweeningUtilsCommands has the others). */
class FAnimBenchTweenCommands : public TCommands<FAnimBenchTweenCommands>
{
public:
	FAnimBenchTweenCommands();
	virtual void RegisterCommands() override;

	TSharedPtr<FUICommandInfo> SetBlendToCopiedPose;
};

/**
 * The tween slider on the AnimBench toolbar: Epic's slider widget (TweeningUtilsEditor), driven by AnimBench's own tween models.
 *
 * Epic's tween overlay only finds a Level Sequence open in the level editor, so it never sees AnimBench's Sequencer. Its slider, hotkeys
 * and blend math are public, and only talk to a model, so AnimBench supplies models that work on its own rig section. Each model works
 * like Epic's Control Rig tweening: on the float channels of the selected controls (or of every control when none is selected), at the
 * playhead, between the keys before and after it. A drag is one undoable step; keys are set while dragging, so the pose updates live.
 */
class FAnimBenchTween : public FNoncopyable
{
public:
	FAnimBenchTween(FAnimBenchToolkit& InToolkit, const TSharedRef<FUICommandList>& InCommandList);
	~FAnimBenchTween();

	/** Adds |tool picker|slider|overshoot| to the toolbar. */
	void AddToToolbar(FToolBarBuilder& ToolbarBuilder) const;

	/**
	 * One blend with Tool, as one undoable step (for scripts). Amount -1 to 1 is the slider's -100 % to +100 %; up to -2 / 2 overshoots.
	 * Returns false when nothing could be blended (no keys on both sides of the playhead, nothing copied for Blend to Copied Pose).
	 */
	bool BlendOnce(EAnimBenchTweenTool Tool, float Amount) const;

	/** Picks Tool in the toolbar's tool picker. */
	void SelectTool(EAnimBenchTweenTool Tool) const;

private:
	TSharedRef<UE::TweeningUtilsEditor::FTweenModelArray> Models;
	TUniquePtr<UE::TweeningUtilsEditor::FTweenControllers> Controllers;
};
