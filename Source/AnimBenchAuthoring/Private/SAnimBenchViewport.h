// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "SEditorViewport.h"

class FAnimBenchPreviewScene;
class FAnimBenchToolkit;
class FAnimBenchViewportClient;
class FEditorModeTools;

/**
 * The 3D viewport of the AnimBench tab.
 *
 * Its toolbar is AnimBench's own tool menu ("AnimBench.ViewportToolbar"), built the way Epic's Animation and Static Mesh editors build
 * theirs: transform and snapping on the left; camera, view modes, show flags, performance and the preview scene on the right. The
 * shared "UnrealEd.ViewportToolbar" is used by many editors, so it is not extended. AnimBench adds Follow and Save Camera as Default to
 * the camera menu, Reference Pose to the show menu, and Floor Height plus Epic's Background / Floor / Post Processing toggles and the
 * Preview Scene Settings tab to the preview scene menu.
 */
class SAnimBenchViewport : public SEditorViewport
{
public:
	SLATE_BEGIN_ARGS(SAnimBenchViewport) {}
		SLATE_ARGUMENT(FEditorModeTools*, ModeTools)
		SLATE_ARGUMENT(TSharedPtr<FAnimBenchPreviewScene>, PreviewScene)
		SLATE_ARGUMENT(TWeakPtr<FAnimBenchToolkit>, Toolkit)
		/** The tab the preview scene menu's "Preview Scene Settings..." opens. */
		SLATE_ARGUMENT(FName, PreviewSettingsTabId)
		/** Shown across the middle of the viewport when not empty (for example: no character yet). */
		SLATE_ATTRIBUTE(FText, Message)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	TSharedPtr<FAnimBenchViewportClient> GetAnimBenchViewportClient() const { return ViewportClient; }

protected:
	//~ SEditorViewport interface
	virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override;
	virtual TSharedPtr<SWidget> BuildViewportToolbar() override;
	virtual void PopulateViewportOverlays(TSharedRef<SOverlay> Overlay) override;
	virtual TSharedPtr<IPreviewProfileController> CreatePreviewProfileController() override;

private:
	/** Registers the toolbar menu and AnimBench's sections in its submenus (once per editor session). */
	static void RegisterToolbarMenus();

	TAttribute<FText> Message;
	FEditorModeTools* ModeTools = nullptr;
	TWeakPtr<FAnimBenchPreviewScene> PreviewScene;
	TWeakPtr<FAnimBenchToolkit> Toolkit;
	FName PreviewSettingsTabId;
	TSharedPtr<FAnimBenchViewportClient> ViewportClient;
};
