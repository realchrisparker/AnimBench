// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchViewAids.h"

#include "AnimBenchPreviewScene.h"
#include "AnimBenchSequence.h"
#include "AnimBenchToolkit.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "ControlRig.h"
#include "Engine/SkeletalMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "ISequencer.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MovieScene.h"
#include "Rigs/RigHierarchy.h"
#include "SceneManagement.h"
#include "UObject/StrongObjectPtr.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchViewAids)

namespace AnimBenchViewAidsPrivate
{
	/** Rebuild this long after the last change, so a burst of edits (a drag, typing a value) rebuilds once. */
	constexpr double RebuildDelaySeconds = 0.15;

	/** At most this many selected controls get a trajectory. */
	constexpr int32 MaxTrails = 12;

	const FLinearColor BeforeColor(0.15f, 0.45f, 1.0f);
	const FLinearColor AfterColor(0.2f, 0.9f, 0.35f);
	const FLinearColor ReferencePoseColor(0.85f, 0.85f, 0.85f);
	constexpr float ReferencePoseOpacity = 0.22f;

	const FLinearColor TrailColors[] =
	{
		FLinearColor(1.0f, 0.75f, 0.1f), FLinearColor(0.2f, 0.8f, 1.0f), FLinearColor(1.0f, 0.35f, 0.5f), FLinearColor(0.55f, 1.0f, 0.3f),
		FLinearColor(0.8f, 0.5f, 1.0f), FLinearColor(1.0f, 0.55f, 0.2f)
	};
}

FAnimBenchViewAids::FAnimBenchViewAids(FAnimBenchToolkit& InToolkit)
	: Toolkit(InToolkit)
{
	if (Toolkit.Sequencer.IsValid())
	{
		DataChangedHandle = Toolkit.Sequencer->OnMovieSceneDataChanged().AddRaw(this, &FAnimBenchViewAids::OnMovieSceneDataChanged);
	}
}

FAnimBenchViewAids::~FAnimBenchViewAids()
{
	if (Toolkit.Sequencer.IsValid())
	{
		Toolkit.Sequencer->OnMovieSceneDataChanged().Remove(DataChangedHandle);
	}
	TArray<TWeakObjectPtr<UPoseableMeshComponent>> AllGhosts = Ghosts;
	AllGhosts.Add(ReferencePoseGhost);
	for (const TWeakObjectPtr<UPoseableMeshComponent>& Ghost : AllGhosts)
	{
		if (UPoseableMeshComponent* Component = Ghost.Get())
		{
			if (Toolkit.PreviewScene.IsValid())
			{
				Toolkit.PreviewScene->RemoveComponent(Component);
			}
		}
	}
}

TStatId FAnimBenchViewAids::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(FAnimBenchViewAids, STATGROUP_Tickables);
}

void FAnimBenchViewAids::MarkDirty()
{
	if (!bSampling)
	{
		bDirty = true;
		LastChangeTime = FPlatformTime::Seconds();
	}
}

void FAnimBenchViewAids::OnMovieSceneDataChanged(EMovieSceneDataChangeType ChangeType)
{
	MarkDirty();
}

FString FAnimBenchViewAids::GetSelectionSignature() const
{
	FString Signature;
	for (int32 Role = 0; Toolkit.Sequence && Role < Toolkit.Sequence->GetNumRoles(); ++Role)
	{
		const UControlRig* ControlRig = Toolkit.WithRole(Role, [this]()
		{
			UMovieSceneControlRigParameterSection* Section = nullptr;
			return Toolkit.GetRigAndSection(Section);
		});
		Signature += FString::Printf(TEXT("%d:"), Role);
		for (const FRigElementKey& Key : ControlRig ? ControlRig->GetHierarchy()->GetSelectedKeys(ERigElementType::Control) : TArray<FRigElementKey>())
		{
			Signature += Key.Name.ToString() + TEXT(";");
		}
	}
	return Signature;
}

void FAnimBenchViewAids::Tick(float DeltaTime)
{
	using namespace AnimBenchViewAidsPrivate;

	const UAnimBenchViewSettings* Settings = GetDefault<UAnimBenchViewSettings>();
	const TSharedPtr<ISequencer>& Sequencer = Toolkit.Sequencer;
	if (bSampling || !Sequencer.IsValid())
	{
		return;
	}

	UpdateReferencePoseGhost();

	if (Settings->bShowOnionSkin != bLastShowOnionSkin || Settings->bShowTrajectories != bLastShowTrajectories)
	{
		bLastShowOnionSkin = Settings->bShowOnionSkin;
		bLastShowTrajectories = Settings->bShowTrajectories;
		MarkDirty();
	}
	if (!Settings->bShowOnionSkin && !Settings->bShowTrajectories)
	{
		HideGhosts();
		Trails.Reset();
		return;
	}

	// Ghosts show frames around the playhead; while the timeline plays they would lag behind, so they wait until it stops.
	if (Sequencer->GetPlaybackStatus() == EMovieScenePlayerStatus::Playing)
	{
		HideGhosts();
		return;
	}

	const FFrameTime Time = Sequencer->GetLocalTime().Time;
	if (Settings->bShowOnionSkin && Time != LastTime)
	{
		LastTime = Time;
		MarkDirty();
	}
	if (Settings->bShowTrajectories)
	{
		const FString Selection = GetSelectionSignature();
		if (Selection != LastSelection)
		{
			LastSelection = Selection;
			MarkDirty();
		}
	}

	// Never move the playhead in the middle of a drag (a gizmo, a key, the scrubber): wait for the mouse to be released.
	if (!bDirty || FSlateApplication::Get().GetPressedMouseButtons().Num() > 0 || FPlatformTime::Seconds() - LastChangeTime < RebuildDelaySeconds)
	{
		return;
	}
	Rebuild();
}

void FAnimBenchViewAids::HideGhosts()
{
	for (const TWeakObjectPtr<UPoseableMeshComponent>& Ghost : Ghosts)
	{
		if (UPoseableMeshComponent* Component = Ghost.Get())
		{
			Component->SetVisibility(false);
		}
	}
}

UMaterialInterface* FAnimBenchViewAids::GetGhostMaterial()
{
	// Built once per editor session instead of shipped as an asset: unlit, see-through, with a Color and an Opacity parameter.
	static TStrongObjectPtr<UMaterial> GhostMaterial;
	if (!GhostMaterial.IsValid())
	{
		UMaterial* Material = NewObject<UMaterial>(GetTransientPackage(), TEXT("AnimBenchGhostMaterial"), RF_Transient);
		Material->BlendMode = BLEND_Translucent;
		Material->SetShadingModel(MSM_Unlit);
		Material->SetUsageByFlag(MATUSAGE_SkeletalMesh, true);

		UMaterialExpressionVectorParameter* Color = NewObject<UMaterialExpressionVectorParameter>(Material);
		Color->ParameterName = TEXT("Color");
		Color->DefaultValue = FLinearColor(0.2f, 0.5f, 1.0f);
		UMaterialExpressionScalarParameter* Opacity = NewObject<UMaterialExpressionScalarParameter>(Material);
		Opacity->ParameterName = TEXT("Opacity");
		Opacity->DefaultValue = 0.3f;
		Material->GetExpressionCollection().AddExpression(Color);
		Material->GetExpressionCollection().AddExpression(Opacity);
		Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Color);
		Material->GetEditorOnlyData()->Opacity.Connect(0, Opacity);
		Material->PostEditChange();
		GhostMaterial.Reset(Material);
	}
	return GhostMaterial.Get();
}

UPoseableMeshComponent* FAnimBenchViewAids::GetOrCreateGhost(int32 Index)
{
	while (Ghosts.Num() <= Index)
	{
		Ghosts.Add(nullptr);
	}
	UPoseableMeshComponent* Ghost = Ghosts[Index].Get();
	if (!Ghost)
	{
		Ghost = CreateGhostComponent();
		Ghosts[Index] = Ghost;
	}
	return Ghost;
}

UPoseableMeshComponent* FAnimBenchViewAids::CreateGhostComponent()
{
	if (!Toolkit.PreviewScene.IsValid())
	{
		return nullptr;
	}
	UPoseableMeshComponent* Ghost = NewObject<UPoseableMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	Ghost->SetCastShadow(false);
	Ghost->bSelectable = false;
	Ghost->SetHiddenInGame(true); // left out of game view, so pose thumbnails show only the character
	Toolkit.PreviewScene->AddComponent(Ghost, FTransform::Identity);
	return Ghost;
}

void FAnimBenchViewAids::UpdateReferencePoseGhost()
{
	using namespace AnimBenchViewAidsPrivate;

	const USkeletalMeshComponent* Mesh = Toolkit.GetPreviewMeshComponent();
	USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	UPoseableMeshComponent* Ghost = ReferencePoseGhost.Get();
	if (!GetDefault<UAnimBenchViewSettings>()->bShowReferencePose || !Asset)
	{
		if (Ghost && Ghost->GetVisibleFlag())
		{
			Ghost->SetVisibility(false);
		}
		return;
	}

	if (!Ghost)
	{
		Ghost = CreateGhostComponent();
		ReferencePoseGhost = Ghost;
		if (!Ghost)
		{
			return;
		}
	}

	// Set up once per mesh: the reference pose never changes, only where the character is.
	if (Ghost->GetSkinnedAsset() != Asset)
	{
		Ghost->SetSkinnedAssetAndUpdate(Asset);
		UMaterialInterface* GhostMaterial = GetGhostMaterial();
		for (int32 Slot = 0; Slot < Ghost->GetNumMaterials(); ++Slot)
		{
			UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(GhostMaterial, Ghost);
			Instance->SetVectorParameterValue(TEXT("Color"), ReferencePoseColor);
			Instance->SetScalarParameterValue(TEXT("Opacity"), ReferencePoseOpacity);
			Ghost->SetMaterial(Slot, Instance);
		}
		const TArray<FTransform>& RefPose = Asset->GetRefSkeleton().GetRefBonePose();
		if (Ghost->BoneSpaceTransforms.Num() == RefPose.Num())
		{
			Ghost->BoneSpaceTransforms = RefPose;
		}
		Ghost->MarkRefreshTransformDirty();
		Ghost->RefreshBoneTransforms();
	}
	// A placed character (the second of a pair) stands somewhere else through its root bone, so its copy is put there.
	const FTransform Where = Toolkit.Sequence->GetRolePlacement(Toolkit.GetActiveRole()) * Mesh->GetComponentTransform();
	if (!Ghost->GetComponentTransform().Equals(Where))
	{
		Ghost->SetWorldTransform(Where);
	}
	if (!Ghost->GetVisibleFlag())
	{
		Ghost->SetVisibility(true);
	}
}

bool FAnimBenchViewAids::IsReferencePoseShown() const
{
	return ReferencePoseGhost.IsValid() && ReferencePoseGhost->GetVisibleFlag();
}

void FAnimBenchViewAids::Rebuild()
{
	using namespace AnimBenchViewAidsPrivate;

	bDirty = false;
	const UAnimBenchViewSettings* Settings = GetDefault<UAnimBenchViewSettings>();
	const TSharedPtr<ISequencer>& Sequencer = Toolkit.Sequencer;
	const UMovieScene* MovieScene = Toolkit.Sequence ? Toolkit.Sequence->GetMovieScene() : nullptr;

	// Every character of a pair has its ghosts, and its selected controls their trajectories.
	struct FRoleView
	{
		USkeletalMeshComponent* Mesh = nullptr;
		URigHierarchy* Hierarchy = nullptr;
	};
	TArray<FRoleView> Roles;
	for (int32 Role = 0; MovieScene && Role < Toolkit.Sequence->GetNumRoles(); ++Role)
	{
		USkeletalMeshComponent* Mesh = Toolkit.GetRoleMeshComponent(Role);
		if (Mesh && Mesh->GetSkeletalMeshAsset())
		{
			UControlRig* ControlRig = Toolkit.WithRole(Role, [this]()
			{
				UMovieSceneControlRigParameterSection* Section = nullptr;
				return Toolkit.GetRigAndSection(Section);
			});
			Roles.Add({ Mesh, ControlRig ? ControlRig->GetHierarchy() : nullptr });
		}
	}
	if (!Sequencer.IsValid() || Roles.IsEmpty() || !MovieScene)
	{
		HideGhosts();
		Trails.Reset();
		return;
	}

	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	const FFrameRate TickResolution = MovieScene->GetTickResolution();
	const FFrameTime SavedTime = Sequencer->GetLocalTime().Time;
	const int32 CurrentFrame = FFrameRate::TransformTime(SavedTime, TickResolution, DisplayRate).RoundToFrame().Value;
	int32 RangeStart = 0, RangeEnd = 0;
	Toolkit.Sequence->GetPlaybackFrames(RangeStart, RangeEnd);

	// The ghost frames: before the playhead (nearest first), then after it. Only frames inside the playback range.
	TArray<int32> GhostFrames;
	TArray<bool> GhostIsBefore;
	if (Settings->bShowOnionSkin)
	{
		for (int32 Index = 1; Index <= Settings->GhostsBefore; ++Index)
		{
			const int32 Frame = CurrentFrame - Index * FMath::Max(1, Settings->GhostStep);
			if (Frame >= RangeStart)
			{
				GhostFrames.Add(Frame);
				GhostIsBefore.Add(true);
			}
		}
		for (int32 Index = 1; Index <= Settings->GhostsAfter; ++Index)
		{
			const int32 Frame = CurrentFrame + Index * FMath::Max(1, Settings->GhostStep);
			if (Frame <= RangeEnd)
			{
				GhostFrames.Add(Frame);
				GhostIsBefore.Add(false);
			}
		}
	}

	// The trajectories: every frame of the playback range, for each selected control (of either character).
	struct FTrailControl
	{
		int32 Role;
		FName Control;
	};
	TArray<FTrailControl> TrailControls;
	for (int32 Role = 0; Settings->bShowTrajectories && Role < Roles.Num(); ++Role)
	{
		for (const FRigElementKey& Key : Roles[Role].Hierarchy ? Roles[Role].Hierarchy->GetSelectedKeys(ERigElementType::Control) : TArray<FRigElementKey>())
		{
			if (TrailControls.Num() < MaxTrails)
			{
				TrailControls.Add({ Role, Key.Name });
			}
		}
	}

	TSet<int32> FramesToSample(GhostFrames);
	if (!TrailControls.IsEmpty())
	{
		for (int32 Frame = RangeStart; Frame <= RangeEnd; ++Frame)
		{
			FramesToSample.Add(Frame);
		}
	}
	TArray<int32> SortedFrames = FramesToSample.Array();
	SortedFrames.Sort();

	struct FGhostPose
	{
		USkeletalMesh* Asset = nullptr;
		TArray<FTransform> BoneSpaceTransforms;
		FTransform ComponentTransform;
	};
	TMap<int32, TArray<FGhostPose>> GhostPoses;
	TArray<FTrail> NewTrails;
	NewTrails.SetNum(TrailControls.Num());
	for (int32 TrailIndex = 0; TrailIndex < NewTrails.Num(); ++TrailIndex)
	{
		NewTrails[TrailIndex].Color = TrailColors[TrailIndex % UE_ARRAY_COUNT(TrailColors)];
	}

	// Play the timeline at each frame for a moment, without anything keyed, then put the characters back.
	const auto EvaluateAll = [&Sequencer, &Roles]()
	{
		Sequencer->ForceEvaluate();
		for (const FRoleView& Role : Roles)
		{
			// Without a tick function the animation (and the Control Rig in it) is evaluated right here, on this thread.
			Role.Mesh->TickAnimation(0.f, false);
			Role.Mesh->RefreshBoneTransforms();
		}
	};
	bSampling = true;
	for (const int32 Frame : SortedFrames)
	{
		Sequencer->SetLocalTimeDirectly(FFrameRate::TransformTime(FFrameTime(Frame), DisplayRate, TickResolution), /*bEvaluate*/ false);
		EvaluateAll();
		if (GhostFrames.Contains(Frame))
		{
			TArray<FGhostPose>& Poses = GhostPoses.Add(Frame);
			for (const FRoleView& Role : Roles)
			{
				Poses.Add({ Role.Mesh->GetSkeletalMeshAsset(), Role.Mesh->GetBoneSpaceTransforms(), Role.Mesh->GetComponentTransform() });
			}
		}
		for (int32 TrailIndex = 0; TrailIndex < TrailControls.Num(); ++TrailIndex)
		{
			const FRoleView& Role = Roles[TrailControls[TrailIndex].Role];
			const int32 ControlIndex = Role.Hierarchy ? Role.Hierarchy->GetIndex(FRigElementKey(TrailControls[TrailIndex].Control, ERigElementType::Control)) : INDEX_NONE;
			if (ControlIndex != INDEX_NONE)
			{
				const FVector RigLocation = Role.Hierarchy->GetGlobalTransform(ControlIndex).GetLocation();
				if (Frame == CurrentFrame)
				{
					NewTrails[TrailIndex].CurrentIndex = NewTrails[TrailIndex].Points.Num();
				}
				NewTrails[TrailIndex].Points.Add(Role.Mesh->GetComponentTransform().TransformPosition(RigLocation));
			}
		}
	}
	Sequencer->SetLocalTimeDirectly(SavedTime, /*bEvaluate*/ false);
	EvaluateAll();
	LastTime = SavedTime;
	bSampling = false;

	Trails = MoveTemp(NewTrails);

	// The ghosts: one see-through copy of each character per frame, fainter further from the playhead.
	UMaterialInterface* GhostMaterial = GetGhostMaterial();
	int32 GhostIndex = 0;
	for (int32 Index = 0; Index < GhostFrames.Num(); ++Index)
	{
		const TArray<FGhostPose>* Poses = GhostPoses.Find(GhostFrames[Index]);
		for (const FGhostPose& Pose : Poses ? *Poses : TArray<FGhostPose>())
		{
			UPoseableMeshComponent* Ghost = GetOrCreateGhost(GhostIndex);
			if (!Ghost)
			{
				continue;
			}
			if (Ghost->GetSkinnedAsset() != Pose.Asset)
			{
				Ghost->SetSkinnedAssetAndUpdate(Pose.Asset);
			}
			const int32 Distance = FMath::Abs(GhostFrames[Index] - CurrentFrame) / FMath::Max(1, Settings->GhostStep);
			const float Opacity = FMath::Clamp(0.4f - 0.08f * (Distance - 1), 0.12f, 0.4f);
			for (int32 Slot = 0; Slot < Ghost->GetNumMaterials(); ++Slot)
			{
				UMaterialInstanceDynamic* Instance = Cast<UMaterialInstanceDynamic>(Ghost->GetMaterial(Slot));
				if (!Instance || Instance->Parent != GhostMaterial)
				{
					Instance = UMaterialInstanceDynamic::Create(GhostMaterial, Ghost);
					Ghost->SetMaterial(Slot, Instance);
				}
				Instance->SetVectorParameterValue(TEXT("Color"), GhostIsBefore[Index] ? BeforeColor : AfterColor);
				Instance->SetScalarParameterValue(TEXT("Opacity"), Opacity);
			}
			if (Ghost->BoneSpaceTransforms.Num() == Pose.BoneSpaceTransforms.Num())
			{
				Ghost->BoneSpaceTransforms = Pose.BoneSpaceTransforms;
			}
			Ghost->SetWorldTransform(Pose.ComponentTransform);
			Ghost->MarkRefreshTransformDirty();
			Ghost->RefreshBoneTransforms();
			Ghost->SetVisibility(true);
			++GhostIndex;
		}
	}
	for (int32 Index = GhostIndex; Index < Ghosts.Num(); ++Index)
	{
		if (UPoseableMeshComponent* Ghost = Ghosts[Index].Get())
		{
			Ghost->SetVisibility(false);
		}
	}
	UE_LOG(LogTemp, Verbose, TEXT("AnimBench view aids: %d ghosts, %d trajectories"), GhostIndex, Trails.Num());
}
void FAnimBenchViewAids::Draw(const FSceneView* View, FPrimitiveDrawInterface* PDI) const
{
	for (const FTrail& Trail : Trails)
	{
		for (int32 Index = 0; Index < Trail.Points.Num(); ++Index)
		{
			if (Index > 0)
			{
				PDI->DrawLine(Trail.Points[Index - 1], Trail.Points[Index], Trail.Color, SDPG_Foreground, 1.5f);
			}
			const bool bCurrent = Index == Trail.CurrentIndex;
			PDI->DrawPoint(Trail.Points[Index], bCurrent ? FLinearColor::White : Trail.Color, bCurrent ? 9.0f : 5.0f, SDPG_Foreground);
		}
	}
}

int32 FAnimBenchViewAids::GetNumVisibleGhosts() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<UPoseableMeshComponent>& Ghost : Ghosts)
	{
		Count += Ghost.IsValid() && Ghost->GetVisibleFlag() ? 1 : 0;
	}
	return Count;
}

int32 FAnimBenchViewAids::GetNumTrajectoryPoints() const
{
	int32 Count = 0;
	for (const FTrail& Trail : Trails)
	{
		Count += Trail.Points.Num();
	}
	return Count;
}
