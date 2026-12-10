// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "AnimBenchEditorLibrary.h"
#include "EditorViewportClient.h"

class FAnimBenchPreviewScene;
class SEditorViewport;
class USkeletalMeshComponent;

/**
 * Viewport client for the AnimBench tab. It runs on the toolkit's own editor mode manager, which is where the Control Rig
 * edit mode lives, so selecting and moving controls in the viewport works without the level editor.
 *
 * Marquee (box) selection is done here, not by the Control Rig edit mode. The edit mode's own marquee ends in
 * FControlRigEditMode::FrustumSelect, which in any asset editor casts the viewport client to Persona's FAnimationViewportClient
 * and reads its bone draw settings; this client is not one, so that crashes. Our marquee selects the controls whose shapes
 * have their pivot inside the box, through the rig's public selection API, and never reaches that code.
 */
class FAnimBenchViewportClient : public FEditorViewportClient
{
public:
	FAnimBenchViewportClient(FEditorModeTools* InModeTools, FAnimBenchPreviewScene& InPreviewScene, const TSharedRef<SEditorViewport>& InViewport);

	//~ FEditorViewportClient interface
	virtual void TrackingStarted(const FInputEventState& InInputState, bool bIsDraggingWidget, bool bNudge) override;
	virtual void TrackingStopped() override;
	virtual void UpdateMouseDelta() override;
	virtual bool InputKey(const FInputKeyEventArgs& EventArgs) override;
	virtual bool InputAxis(const FInputKeyEventArgs& Args) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void ProcessClick(FSceneView& View, HHitProxy* HitProxy, FKey Key, EInputEvent Event, uint32 HitX, uint32 HitY) override;
	virtual void DrawCanvas(FViewport& InViewport, FSceneView& View, FCanvas& Canvas) override;

	/** The engine's drag tools (Ctrl+Alt drag, ortho box) would only reach the same crashing edit mode code; the marquee above replaces them. */
	virtual bool CanUseDragTool() const override { return false; }

	/** Points the camera at the front of a character with the given bounds. */
	void FrameBounds(const FBoxSphereBounds& Bounds);

	virtual void Draw(const FSceneView* View, FPrimitiveDrawInterface* PDI) override;

	/** Extra lines and points drawn in the viewport (the trajectories). */
	TFunction<void(const FSceneView*, FPrimitiveDrawInterface*)> ExtraDraw;

	/** The character's mesh, for Camera > Follow. */
	TFunction<USkeletalMeshComponent*()> GetPreviewMesh;

	/** Called when a drag of the gizmo (a control being moved or turned) has ended and the edit mode has keyed it. */
	TFunction<void()> OnGizmoDragEnded;

private:
	/**
	 * Camera > Follow (UAnimBenchViewSettings): moves the camera and the point it orbits around by as much as the followed point moved
	 * since the last frame, so the view keeps its angle and distance while the character travels.
	 */
	void UpdateCameraFollow();

	/** Where the followed point was last frame, and what was followed (a change starts again from the new point). */
	TOptional<FVector> LastFollowTarget;
	EAnimBenchCameraFollow LastFollowMode = EAnimBenchCameraFollow::Off;
	FName LastFollowBone;
	TWeakObjectPtr<USkeletalMeshComponent> LastFollowMesh;

	FAnimBenchPreviewScene& AnimBenchPreviewScene;

	enum class EMarqueeState : uint8
	{
		None,
		/** Left button down away from the gizmo; becomes a marquee once the mouse moves a few pixels, otherwise it is a click. */
		Armed,
		Dragging
	};

	/** Selects the controls whose shape pivots are inside the marquee (Shift: adds them to the selection). */
	void SelectControlsInMarquee();

	EMarqueeState MarqueeState = EMarqueeState::None;
	/** The drag in progress moves the gizmo (see OnGizmoDragEnded). */
	bool bDraggingGizmo = false;
	FIntPoint MarqueeStart = FIntPoint::ZeroValue;
	FIntPoint MarqueeEnd = FIntPoint::ZeroValue;
};
