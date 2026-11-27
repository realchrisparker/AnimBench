// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "IDetailCustomization.h"

class FAnimBenchToolkit;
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
	static TSharedRef<SWidget> MakeRigMenu(TWeakPtr<FAnimBenchToolkit> WeakToolkit, TWeakObjectPtr<UAnimBenchSequence> WeakSequence);

	TWeakPtr<FAnimBenchToolkit> Toolkit;
};
