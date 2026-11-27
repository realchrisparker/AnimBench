// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

#pragma once

#include "CoreMinimal.h"
#include "SEditorViewport.h"
#include "SCommonEditorViewportToolbarBase.h"

class FAnimBenchPreviewScene;
class FAnimBenchViewportClient;
class FEditorModeTools;

/** Toolbar across the top of the AnimBench viewport (camera, view mode, show flags and preview scene settings). */
class SAnimBenchViewportToolbar : public SCommonEditorViewportToolbarBase
{
public:
	SLATE_BEGIN_ARGS(SAnimBenchViewportToolbar) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, TSharedPtr<ICommonEditorViewportToolbarInfoProvider> InInfoProvider);
};

/** The 3D viewport of the AnimBench tab. */
class SAnimBenchViewport : public SEditorViewport, public ICommonEditorViewportToolbarInfoProvider
{
public:
	SLATE_BEGIN_ARGS(SAnimBenchViewport) {}
		SLATE_ARGUMENT(FEditorModeTools*, ModeTools)
		SLATE_ARGUMENT(TSharedPtr<FAnimBenchPreviewScene>, PreviewScene)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	TSharedPtr<FAnimBenchViewportClient> GetAnimBenchViewportClient() const { return ViewportClient; }

	//~ ICommonEditorViewportToolbarInfoProvider interface
	virtual TSharedRef<SEditorViewport> GetViewportWidget() override;
	virtual TSharedPtr<FExtender> GetExtenders() const override;
	virtual void OnFloatingButtonClicked() override;

protected:
	//~ SEditorViewport interface
	virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override;
	virtual TSharedPtr<SWidget> BuildViewportToolbar() override;

private:
	FEditorModeTools* ModeTools = nullptr;
	TWeakPtr<FAnimBenchPreviewScene> PreviewScene;
	TSharedPtr<FAnimBenchViewportClient> ViewportClient;
};
