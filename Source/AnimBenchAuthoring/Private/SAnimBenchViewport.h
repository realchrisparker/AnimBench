// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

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
		/** Shown across the middle of the viewport when not empty (for example: no character yet). */
		SLATE_ATTRIBUTE(FText, Message)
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
	virtual void PopulateViewportOverlays(TSharedRef<SOverlay> Overlay) override;

private:
	TAttribute<FText> Message;
	FEditorModeTools* ModeTools = nullptr;
	TWeakPtr<FAnimBenchPreviewScene> PreviewScene;
	TSharedPtr<FAnimBenchViewportClient> ViewportClient;
};
