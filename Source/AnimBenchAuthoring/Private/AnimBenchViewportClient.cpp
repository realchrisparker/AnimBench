// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

#include "AnimBenchViewportClient.h"

#include "AnimBenchPreviewScene.h"
#include "AssetEditorModeManager.h"
#include "SEditorViewport.h"
#include "UnrealWidget.h"

FAnimBenchViewportClient::FAnimBenchViewportClient(FEditorModeTools* InModeTools, FAnimBenchPreviewScene& InPreviewScene, const TSharedRef<SEditorViewport>& InViewport)
	: FEditorViewportClient(InModeTools, &InPreviewScene, InViewport)
{
	Widget->SetUsesEditorModeTools(ModeTools.Get());

	ViewportType = LVT_Perspective;
	bSetListenerPosition = false;
	SetRealtime(true);

	SetWidgetCoordSystemSpace(COORD_Local);
	ModeTools->SetWidgetMode(UE::Widget::WM_Rotate);
}

void FAnimBenchViewportClient::TrackingStarted(const FInputEventState& InInputState, bool bIsDraggingWidget, bool bNudge)
{
	// The Control Rig edit mode starts its own marquee drag tool when a drag begins away from the gizmo (see CanUseDragTool in
	// the header for why that crashes here). Only tell the modes about drags that grab a gizmo axis.
	if (GetCurrentWidgetAxis() != EAxisList::None)
	{
		ModeTools->StartTracking(this, Viewport);
	}
}

void FAnimBenchViewportClient::TrackingStopped()
{
	ModeTools->EndTracking(this, Viewport);
	Invalidate();
}

void FAnimBenchViewportClient::FrameBounds(const FBoxSphereBounds& Bounds)
{
	// Skeletal meshes are authored facing +Y (the mannequin, MetaHumans and most marketplace characters), so look at the front
	// from a little above and to the side.
	const float Distance = FMath::Max(Bounds.SphereRadius * 2.6f, 150.0f);
	const FVector Target = Bounds.Origin;
	const FVector Location = Target + FVector(Distance * 0.35f, Distance, Distance * 0.12f);

	SetViewLocation(Location);
	SetViewRotation((Target - Location).Rotation());
	Invalidate();
}
