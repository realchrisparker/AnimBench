// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchViewportClient.h"

#include "AnimBenchPreviewScene.h"
#include "AnimBenchViewAids.h"
#include "AssetEditorModeManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "ControlRig.h"
#include "ControlRigGizmoActor.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Rigs/RigHierarchy.h"
#include "Rigs/RigHierarchyController.h"
#include "SceneView.h"
#include "ScopedTransaction.h"
#include "SEditorViewport.h"
#include "Settings/ControlRigSettings.h"
#include "UnrealWidget.h"

#define LOCTEXT_NAMESPACE "AnimBenchViewportClient"

namespace AnimBenchViewportPrivate
{
	/** Movement (in pixels, squared) before a left drag counts as a marquee rather than a click. */
	constexpr int32 MarqueeStartDistanceSquared = 4 * 4;
}

FAnimBenchViewportClient::FAnimBenchViewportClient(FEditorModeTools* InModeTools, FAnimBenchPreviewScene& InPreviewScene, const TSharedRef<SEditorViewport>& InViewport)
	: FEditorViewportClient(InModeTools, &InPreviewScene, InViewport)
	, AnimBenchPreviewScene(InPreviewScene)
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
	MarqueeState = EMarqueeState::None;
	bDraggingGizmo = false;

	if (GetCurrentWidgetAxis() != EAxisList::None)
	{
		// Dragging a gizmo axis: the Control Rig edit mode moves the control.
		bDraggingGizmo = !bNudge;
		ModeTools->StartTracking(this, Viewport);
		return;
	}

	// K + drag turns the sky and L + drag the light (the preview scene's controls, see InputAxis), so those drags are not a marquee.
	if (Viewport->KeyState(EKeys::K) || Viewport->KeyState(EKeys::L))
	{
		return;
	}

	// A drag away from the gizmo is not handed to the edit mode: it would start its own marquee (see the header). A plain left drag
	// is our marquee, as in the Control Rig editor ("Left Mouse Drag Does Marquee" in its settings). Alt keeps the camera controls.
	const bool bLeftOnly = InInputState.IsLeftMouseButtonPressed() && !InInputState.IsRightMouseButtonPressed() && !InInputState.IsMiddleMouseButtonPressed();
	const UControlRigEditorSettings* Settings = UControlRigEditorSettings::Get();
	if (bLeftOnly && !InInputState.IsAltButtonPressed() && !bNudge && Settings && Settings->bLeftMouseDragDoesMarquee)
	{
		MarqueeState = EMarqueeState::Armed;
		MarqueeStart = MarqueeEnd = FIntPoint(Viewport->GetMouseX(), Viewport->GetMouseY());
	}
}

void FAnimBenchViewportClient::TrackingStopped()
{
	if (MarqueeState == EMarqueeState::Dragging)
	{
		SelectControlsInMarquee();
	}
	MarqueeState = EMarqueeState::None;

	ModeTools->EndTracking(this, Viewport);
	Invalidate();

	if (bDraggingGizmo)
	{
		bDraggingGizmo = false;
		if (OnGizmoDragEnded)
		{
			OnGizmoDragEnded();
		}
	}
}

void FAnimBenchViewportClient::UpdateMouseDelta()
{
	if (MarqueeState == EMarqueeState::None)
	{
		FEditorViewportClient::UpdateMouseDelta();
		return;
	}

	// While the marquee is armed or drawn, the mouse only resizes it: the camera stays put.
	const FIntPoint Mouse(Viewport->GetMouseX(), Viewport->GetMouseY());
	if (MarqueeState == EMarqueeState::Armed && (Mouse - MarqueeStart).SizeSquared() > AnimBenchViewportPrivate::MarqueeStartDistanceSquared)
	{
		MarqueeState = EMarqueeState::Dragging;
	}
	if (MarqueeState == EMarqueeState::Dragging)
	{
		MarqueeEnd = Mouse;
		Invalidate();
	}
}

bool FAnimBenchViewportClient::InputKey(const FInputKeyEventArgs& EventArgs)
{
	// The preview scene's own shortcuts first (its profile commands), as in Epic's asset viewers.
	if (AnimBenchPreviewScene.HandleInputKey(EventArgs))
	{
		return true;
	}
	return FEditorViewportClient::InputKey(EventArgs);
}

bool FAnimBenchViewportClient::InputAxis(const FInputKeyEventArgs& Args)
{
	// While the marquee is armed or drawn, mouse movement is ours. Handing it on would feed the drag tracker, which hides the cursor
	// and switches to raw mouse input (the cursor position then stops updating), and would reach the edit mode and the camera.
	if (MarqueeState != EMarqueeState::None && (Args.Key == EKeys::MouseX || Args.Key == EKeys::MouseY))
	{
		return true;
	}

	// K + drag turns the sky, L + drag the light (saved into the preview scene profile), as in Epic's asset viewers.
	if (AnimBenchPreviewScene.HandleViewportInput(Args.Viewport, Args.InputDevice, Args.Key, Args.AmountDepressed, Args.DeltaTime, Args.NumSamples, Args.IsGamepad()))
	{
		Invalidate();
		return true;
	}
	return FEditorViewportClient::InputAxis(Args);
}

void FAnimBenchViewportClient::Tick(float DeltaSeconds)
{
	FEditorViewportClient::Tick(DeltaSeconds);
	UpdateCameraFollow();
}

void FAnimBenchViewportClient::UpdateCameraFollow()
{
	const UAnimBenchViewSettings* Settings = GetDefault<UAnimBenchViewSettings>();
	USkeletalMeshComponent* Mesh = GetPreviewMesh ? GetPreviewMesh() : nullptr;

	TOptional<FVector> Target;
	if (Mesh && Mesh->GetSkeletalMeshAsset() && Settings->CameraFollow != EAnimBenchCameraFollow::Off)
	{
		const FBoxSphereBounds Bounds = Mesh->CalcBounds(Mesh->GetComponentTransform());
		switch (Settings->CameraFollow)
		{
		case EAnimBenchCameraFollow::Character:
			Target = Bounds.Origin;
			break;
		case EAnimBenchCameraFollow::Root:
			// The root bone usually sits on the floor; keep the height of the character's middle, so the view does not bob.
			Target = FVector(Mesh->GetBoneTransform(0).GetLocation().X, Mesh->GetBoneTransform(0).GetLocation().Y, Bounds.Origin.Z);
			break;
		case EAnimBenchCameraFollow::Bone:
		{
			const int32 BoneIndex = Mesh->GetBoneIndex(Settings->CameraFollowBone);
			if (BoneIndex != INDEX_NONE)
			{
				Target = Mesh->GetBoneTransform(BoneIndex).GetLocation();
			}
			break;
		}
		default:
			break;
		}
	}

	// Starting to follow, or following something else: start from where it is now, without moving the camera.
	const bool bSameTarget = LastFollowMode == Settings->CameraFollow && LastFollowBone == Settings->CameraFollowBone && LastFollowMesh.Get() == Mesh;
	if (Target.IsSet() && LastFollowTarget.IsSet() && bSameTarget)
	{
		const FVector Offset = Target.GetValue() - LastFollowTarget.GetValue();
		if (!Offset.IsNearlyZero(0.01))
		{
			SetViewLocation(GetViewLocation() + Offset);
			SetLookAtLocation(GetLookAtLocation() + Offset);
			Invalidate();
		}
	}
	LastFollowTarget = Target;
	LastFollowMode = Settings->CameraFollow;
	LastFollowBone = Settings->CameraFollowBone;
	LastFollowMesh = Mesh;
}

void FAnimBenchViewportClient::ProcessClick(FSceneView& View, HHitProxy* HitProxy, FKey Key, EInputEvent Event, uint32 HitX, uint32 HitY)
{
	// The button release that ends a marquee is not a click (it would select or deselect whatever is under the cursor).
	if (MarqueeState == EMarqueeState::Dragging)
	{
		return;
	}
	FEditorViewportClient::ProcessClick(View, HitProxy, Key, Event, HitX, HitY);
}

void FAnimBenchViewportClient::DrawCanvas(FViewport& InViewport, FSceneView& View, FCanvas& Canvas)
{
	FEditorViewportClient::DrawCanvas(InViewport, View, Canvas);

	if (MarqueeState != EMarqueeState::Dragging)
	{
		return;
	}

	// Mouse positions are in pixels; the canvas is in DPI-scaled units.
	const float DPIScale = Canvas.GetDPIScale();
	const FVector2D Min(FMath::Min(MarqueeStart.X, MarqueeEnd.X) / DPIScale, FMath::Min(MarqueeStart.Y, MarqueeEnd.Y) / DPIScale);
	const FVector2D Size(FMath::Abs(MarqueeEnd.X - MarqueeStart.X) / DPIScale, FMath::Abs(MarqueeEnd.Y - MarqueeStart.Y) / DPIScale);

	FCanvasTileItem Fill(Min, Size, FLinearColor(1.0f, 1.0f, 1.0f, 0.06f));
	Fill.BlendMode = SE_BLEND_Translucent;
	Canvas.DrawItem(Fill);

	FCanvasBoxItem Outline(Min, Size);
	Outline.SetColor(FLinearColor::White);
	Canvas.DrawItem(Outline);
}

void FAnimBenchViewportClient::SelectControlsInMarquee()
{
	const FIntRect Box(
		FIntPoint(FMath::Min(MarqueeStart.X, MarqueeEnd.X), FMath::Min(MarqueeStart.Y, MarqueeEnd.Y)),
		FIntPoint(FMath::Max(MarqueeStart.X, MarqueeEnd.X), FMath::Max(MarqueeStart.Y, MarqueeEnd.Y)));

	FSceneViewFamilyContext ViewFamily(FSceneViewFamily::ConstructionValues(Viewport, GetScene(), EngineShowFlags).SetRealtimeUpdate(IsRealtime()));
	const FSceneView* View = CalcSceneView(&ViewFamily);
	if (!View)
	{
		return;
	}

	// Shift adds to the selection, as in Epic's Control Rig marquee. (Ctrl cannot remove: Ctrl+drag already means "move the selection
	// along an axis" in the editor viewports. Ctrl+click toggles single controls.) The OS modifier state is read, not the viewport's.
	const bool bAdd = FSlateApplication::Get().GetModifierKeys().IsShiftDown();

	// The edit mode spawns one shape actor per visible control into this viewport's world, at the control's pivot.
	TSet<UControlRig*> Rigs;
	TMap<UControlRig*, TArray<FRigElementKey>> Hits;
	for (TActorIterator<AControlRigShapeActor> It(GetWorld()); It; ++It)
	{
		const AControlRigShapeActor* Shape = *It;
		UControlRig* ControlRig = Shape->ControlRig.Get();
		if (!ControlRig || !ControlRig->GetControlsVisible())
		{
			continue;
		}
		Rigs.Add(ControlRig);

		// Not IsTemporarilyHiddenInEditor: outside the level editor the edit mode leaves that set on every shape, drawn or not. What is
		// drawn here is a selectable shape (IK/FK switched-off controls are not) whose control has its shape turned on.
		const FRigControlElement* Control = ControlRig->FindControl(Shape->ControlName);
		if (!Shape->IsSelectable() || !Control || !Control->Settings.IsVisible())
		{
			continue;
		}
		FVector2D Pixel;
		if (View->WorldToPixel(Shape->GetActorLocation(), Pixel) && Box.Contains(FIntPoint(FMath::RoundToInt(Pixel.X), FMath::RoundToInt(Pixel.Y))))
		{
			Hits.FindOrAdd(ControlRig).Add(Shape->GetElementKey());
		}
	}

	if (Rigs.IsEmpty() || (bAdd && Hits.IsEmpty()))
	{
		return;
	}

	// One selection change per rig (a 200 bone FK rig would otherwise send hundreds of selection notifications), recorded like a click.
	const FScopedTransaction Transaction(LOCTEXT("MarqueeSelect", "Select Controls"));
	for (UControlRig* ControlRig : Rigs)
	{
		URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
		URigHierarchyController* Controller = Hierarchy ? Hierarchy->GetController() : nullptr;
		const TArray<FRigElementKey>* RigHits = Hits.Find(ControlRig);
		if (!Controller || (bAdd && !RigHits))
		{
			continue;
		}

		TArray<FRigElementKey> Selection = bAdd ? Hierarchy->GetSelectedKeys() : TArray<FRigElementKey>();
		if (RigHits)
		{
			for (const FRigElementKey& Key : *RigHits)
			{
				Selection.AddUnique(Key);
			}
		}
		Controller->SetSelection(Selection, /*bPrintPythonCommand*/ false, /*bSetupUndo*/ true);
	}
	Invalidate();
}

void FAnimBenchViewportClient::Draw(const FSceneView* View, FPrimitiveDrawInterface* PDI)
{
	FEditorViewportClient::Draw(View, PDI);
	if (ExtraDraw && !IsInGameView())
	{
		ExtraDraw(View, PDI);
	}
}

void FAnimBenchViewportClient::FrameBounds(const FBoxSphereBounds& Bounds)
{
	// The character faces +Y, the way skeletal meshes are modelled (see AAnimBenchPreviewCharacter), so look at its front from a
	// little above and to the side.
	const float Distance = FMath::Max(Bounds.SphereRadius * 2.6f, 150.0f);
	const FVector Target = Bounds.Origin;
	const FVector Location = Target + FVector(Distance * 0.35f, Distance, Distance * 0.12f);

	SetViewLocation(Location);
	SetViewRotation((Target - Location).Rotation());
	Invalidate();
}

#undef LOCTEXT_NAMESPACE
