// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "AnimBenchEditorLibrary.h"
#include "Misc/FrameTime.h"
#include "TickableEditorObject.h"
#include "UObject/Object.h"
#include "AnimBenchViewAids.generated.h"

class FAnimBenchToolkit;
class FPrimitiveDrawInterface;
class FSceneView;
class UMaterialInterface;
class UPoseableMeshComponent;
enum class EMovieSceneDataChangeType;

/** Onion skin and trajectory settings of the AnimBench viewport. Kept per user, for every AnimBench Sequence. */
UCLASS(config = EditorPerProjectUserSettings)
class UAnimBenchViewSettings : public UObject
{
	GENERATED_BODY()

public:
	/** Show see-through copies of the character a few frames before (blue) and after (green) the playhead. */
	UPROPERTY(config, EditAnywhere, Category = "Onion Skin")
	bool bShowOnionSkin = false;

	/** How many ghosts before the playhead. */
	UPROPERTY(config, EditAnywhere, Category = "Onion Skin", meta = (ClampMin = "0", ClampMax = "10"))
	int32 GhostsBefore = 2;

	/** How many ghosts after the playhead. */
	UPROPERTY(config, EditAnywhere, Category = "Onion Skin", meta = (ClampMin = "0", ClampMax = "10"))
	int32 GhostsAfter = 2;

	/** Frames between ghosts. */
	UPROPERTY(config, EditAnywhere, Category = "Onion Skin", meta = (ClampMin = "1", ClampMax = "60"))
	int32 GhostStep = 5;

	/** Draw the path of each selected control across the playback range, with a dot on every frame. */
	UPROPERTY(config, EditAnywhere, Category = "Trajectories")
	bool bShowTrajectories = false;

	/** Show a see-through copy of the character in its reference pose (the pose the mesh was modelled in). */
	UPROPERTY(config, EditAnywhere, Category = "Reference Pose")
	bool bShowReferencePose = false;

	/** What the viewport camera follows (Camera menu > Follow). */
	UPROPERTY(config, EditAnywhere, Category = "Camera")
	EAnimBenchCameraFollow CameraFollow = EAnimBenchCameraFollow::Off;

	/** The bone the camera follows with Follow > Bone. */
	UPROPERTY(config, EditAnywhere, Category = "Camera")
	FName CameraFollowBone;

	/** Pose menu > Auto Pose After Dragging: after a hand or foot IK control is dragged in the viewport, Auto Pose places the rest of the body. */
	UPROPERTY(config, EditAnywhere, Category = "Auto Pose")
	bool bAutoPoseAfterDrag = false;
};

/**
 * The onion skin and trajectories of an AnimBench tab. Both are worked out by playing the timeline at other frames for a moment
 * (the character is put back where it was right after), so they are rebuilt only when something changed: the keys, the playhead
 * (onion skin), or the selected controls (trajectories). Not while a mouse button is held (a gizmo drag), and the ghosts are
 * hidden while the timeline plays.
 */
class FAnimBenchViewAids : public FTickableEditorObject
{
public:
	explicit FAnimBenchViewAids(FAnimBenchToolkit& InToolkit);
	virtual ~FAnimBenchViewAids() override;

	/** Draws the trajectories (the ghosts are meshes in the preview world). */
	void Draw(const FSceneView* View, FPrimitiveDrawInterface* PDI) const;

	/** Something that changes the ghosts or trajectories happened; they are rebuilt shortly. */
	void MarkDirty();

	int32 GetNumVisibleGhosts() const;
	int32 GetNumTrajectoryPoints() const;
	/** True when the reference pose copy is shown. */
	bool IsReferencePoseShown() const;

	//~ FTickableEditorObject interface
	virtual void Tick(float DeltaTime) override;
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Always; }
	virtual TStatId GetStatId() const override;

private:
	void Rebuild();
	void HideGhosts();
	void OnMovieSceneDataChanged(EMovieSceneDataChangeType ChangeType);
	FString GetSelectionSignature() const;
	UPoseableMeshComponent* GetOrCreateGhost(int32 Index);
	/** A see-through, unselectable copy of the mesh in the preview world, left out of game view (so of pose thumbnails). */
	UPoseableMeshComponent* CreateGhostComponent();
	/** Shows, updates or hides the reference pose copy (Show > Reference Pose). */
	void UpdateReferencePoseGhost();
	static UMaterialInterface* GetGhostMaterial();

	FAnimBenchToolkit& Toolkit;

	struct FTrail
	{
		TArray<FVector> Points;
		FLinearColor Color;
		int32 CurrentIndex = INDEX_NONE;
	};
	TArray<FTrail> Trails;
	TArray<TWeakObjectPtr<UPoseableMeshComponent>> Ghosts;
	TWeakObjectPtr<UPoseableMeshComponent> ReferencePoseGhost;

	bool bDirty = true;
	bool bSampling = false;
	double LastChangeTime = 0.0;
	FFrameTime LastTime;
	FString LastSelection;
	bool bLastShowOnionSkin = false;
	bool bLastShowTrajectories = false;
	FDelegateHandle DataChangedHandle;
};
