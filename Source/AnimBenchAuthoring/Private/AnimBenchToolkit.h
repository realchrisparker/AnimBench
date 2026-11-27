// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Toolkits/AssetEditorToolkit.h"
#include "UObject/GCObject.h"

class AActor;
class FAnimBenchPreviewScene;
class IDetailsView;
class ISequencer;
class SAnimBenchViewport;
class SBox;
class UAnimBenchSequence;
class UAnimSequence;
class UControlRig;
class UMovieSceneControlRigParameterTrack;
class USkeletalMesh;
class USkeletalMeshComponent;
struct FPropertyChangedEvent;

/**
 * The AnimBench editor tab.
 *
 *   +-------------------------+----------+
 *   |        Viewport         | Details  |
 *   +-------------------------+----------+
 *   |             Timeline (Sequencer)   |
 *   +------------------------------------+
 *
 * The character lives in the toolkit's own preview world. Nothing is taken from a level.
 */
class FAnimBenchToolkit : public FAssetEditorToolkit, public FGCObject
{
public:
	FAnimBenchToolkit();
	virtual ~FAnimBenchToolkit() override;

	void Initialize(const EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& InitToolkitHost, UAnimBenchSequence* InSequence);

	/**
	 * Bakes the sequence (the layered Control Rig plus any animation layers under it) into an existing AnimSequence, replacing its
	 * contents. The AnimSequence has to use the same skeleton as the preview character.
	 */
	bool ExportToAnimSequence(UAnimSequence* Target, FText& OutError);

	/** Asks where to save, then exports to a new (or chosen existing, which is overwritten) AnimSequence. */
	void Export();

	/**
	 * Switches the character to another mesh. A mesh on the same skeleton is swapped in place. A different skeleton cannot use the
	 * current Control Rig, so the Control Rig track is rebuilt for it and the keys on the old track are dropped; with
	 * bAskBeforeDiscardingKeys the user is asked first. Returns false when the user said no or there is no mesh.
	 */
	bool ChangePreviewMesh(USkeletalMesh* NewMesh, bool bAskBeforeDiscardingKeys);

	/** Rebuilds the Control Rig track from the sequence's Control Rig Class (the keys on the old track are dropped; asks first if asked to). */
	bool ChangeControlRigClass(bool bAskBeforeDiscardingKeys);

	//~ FAssetEditorToolkit interface
	virtual FName GetToolkitFName() const override;
	virtual FText GetBaseToolkitName() const override;
	virtual FString GetWorldCentricTabPrefix() const override;
	virtual FLinearColor GetWorldCentricTabColorScale() const override;
	virtual void RegisterTabSpawners(const TSharedRef<FTabManager>& InTabManager) override;
	virtual void UnregisterTabSpawners(const TSharedRef<FTabManager>& InTabManager) override;

	//~ FGCObject interface
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("FAnimBenchToolkit"); }

protected:
	//~ FAssetEditorToolkit interface
	virtual void CreateEditorModeManager() override;
	virtual void OnClose() override;

private:
	TSharedRef<SDockTab> SpawnTab_Viewport(const FSpawnTabArgs& Args);
	TSharedRef<SDockTab> SpawnTab_Details(const FSpawnTabArgs& Args);
	TSharedRef<SDockTab> SpawnTab_Timeline(const FSpawnTabArgs& Args);

	void ExtendToolbar();
	void CreateSequencer();
	void CreateDetailsView();

	/** Spawns the character into the preview world and gives it a binding and a Control Rig track. Safe to call repeatedly. */
	void SetupCharacter();
	AActor* SpawnPreviewCharacter();
	/**
	 * Adds the Control Rig track from the sequence's Control Rig Class. The rig is always a layer (additive), so an existing animation
	 * can sit under it, and it has to fit the preview mesh's skeleton. A rig that cannot be a layer or does not fit is replaced by
	 * the basic FK rig, which works on any skeleton, and the user is told.
	 */
	void AddControlRigTrack();
	/** Creates one rig track for RigClass. Returns false (and adds nothing) when the rig does not fit the mesh. */
	bool BuildRigTrack(UClass* RigClass, USkeletalMeshComponent& MeshComponent, FText& OutWhyNot);
	void RemoveRigTracks();
	/** Replaces the rig track with a new one built from the current settings. */
	void RebuildRigTrack();
	bool RigTrackHasKeys() const;
	/** The class of the rig on the current track, or null when it is the basic FK rig or there is no track. */
	UClass* GetCurrentRigClass() const;
	/** A rig track that was saved before layering existed, or for another skeleton, is rebuilt (if it has no keys) or reported (if it does). */
	void EnsureRigTrackIsValid(UMovieSceneControlRigParameterTrack* Track);
	void ActivateControlRigEditMode();
	void ReportExportResult(bool bSuccess, const FText& Message, UAnimSequence* Asset);
	void FrameCharacter();

	void OnDetailsPropertyChanged(const FPropertyChangedEvent& PropertyChangedEvent);
	UObject* GetPlaybackContext() const;

private:
	TObjectPtr<UAnimBenchSequence> Sequence;

	TSharedPtr<FAnimBenchPreviewScene> PreviewScene;
	TSharedPtr<SAnimBenchViewport> ViewportWidget;
	TSharedPtr<IDetailsView> DetailsView;
	TSharedPtr<ISequencer> Sequencer;

	/** Holds the Sequencer widget. The tab exists before the Sequencer does, so the content is filled in afterwards. */
	TSharedPtr<SBox> TimelineBox;

	TWeakObjectPtr<AActor> PreviewCharacter;

	static const FName ViewportTabId;
	static const FName DetailsTabId;
	static const FName TimelineTabId;
};
