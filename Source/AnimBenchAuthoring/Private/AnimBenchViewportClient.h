// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

#pragma once

#include "CoreMinimal.h"
#include "EditorViewportClient.h"

class FAnimBenchPreviewScene;
class SEditorViewport;

/**
 * Viewport client for the AnimBench tab. It runs on the toolkit's own editor mode manager, which is where the Control Rig
 * edit mode lives, so selecting and moving controls in the viewport works without the level editor.
 */
class FAnimBenchViewportClient : public FEditorViewportClient
{
public:
	FAnimBenchViewportClient(FEditorModeTools* InModeTools, FAnimBenchPreviewScene& InPreviewScene, const TSharedRef<SEditorViewport>& InViewport);

	//~ FEditorViewportClient interface
	virtual void TrackingStarted(const FInputEventState& InInputState, bool bIsDraggingWidget, bool bNudge) override;
	virtual void TrackingStopped() override;

	/**
	 * Marquee selection is switched off. When a marquee ends in an asset editor, the Control Rig edit mode casts the viewport
	 * client to Persona's FAnimationViewportClient and reads its bone draw settings; this client is not one, so that read hits
	 * garbage memory and crashes the editor. Remove this once the viewport is built on the Persona client.
	 */
	virtual bool CanUseDragTool() const override { return false; }

	/** Points the camera at the front of a character with the given bounds. */
	void FrameBounds(const FBoxSphereBounds& Bounds);
};
