// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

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
	/** The rig is always a layer (additive), so an existing animation can sit under it. */
	void AddControlRigTrack();
	/** Makes sure a rig track that was saved before layering existed is replaced (if it has no keys) or reported (if it does). */
	void EnsureRigTrackIsLayered(UMovieSceneControlRigParameterTrack* Track);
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
