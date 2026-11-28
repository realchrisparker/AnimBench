// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ControlRigAssetReference.h"
#include "EditorUndoClient.h"
#include "Toolkits/AssetEditorToolkit.h"
#include "UObject/GCObject.h"

class AActor;
class FAnimBenchPreviewScene;
class IDetailsView;
class ISequencer;
class SAnimBenchViewport;
class SBox;
class UAnimBenchSequence;
class UAnimMontage;
class UAnimSequence;
class UAnimSequenceBase;
class UControlRig;
class UMovieSceneControlRigParameterSection;
class UMovieSceneControlRigParameterTrack;
struct FRigControlElement;
class UMovieSceneSection;
class USkeletalMesh;
class USkeletalMeshComponent;
class USkeleton;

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
class FAnimBenchToolkit : public FAssetEditorToolkit, public FGCObject, public FSelfRegisteringEditorUndoClient
{
public:
	FAnimBenchToolkit();
	virtual ~FAnimBenchToolkit() override;

	void Initialize(const EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& InitToolkitHost, UAnimBenchSequence* InSequence);

	/**
	 * Bakes the sequence (the layered Control Rig plus any animation layers under it) into an existing AnimSequence, replacing its
	 * motion, then applies the asset's export settings to it and, when they ask for one, creates or updates its Montage. The
	 * AnimSequence has to use the same skeleton as the preview character. OutMontage is the Montage when one was exported;
	 * OutWarning explains a Montage that could not be made (the animation export still counts as done).
	 */
	bool ExportToAnimSequence(UAnimSequence* Target, FText& OutError, UAnimMontage** OutMontage = nullptr, FText* OutWarning = nullptr);

	/** Asks where to save, then exports to a new (or chosen existing, which is overwritten) AnimSequence. */
	void Export();

	/**
	 * Switches the character to another mesh, as one undoable step. A mesh on the same skeleton is swapped in place. A different
	 * skeleton cannot use the current Control Rig, so the Control Rig track is rebuilt for it (its keys are dropped) and animation clips
	 * made for the old skeleton are removed. bInteractive asks before anything is lost and before a rig that does not fit is used.
	 * Returns false when the user said no or there is no mesh.
	 */
	bool ChangePreviewMesh(USkeletalMesh* NewMesh, bool bInteractive);

	/**
	 * Uses another Control Rig (empty means the basic FK rig), as one undoable step: the Control Rig track is rebuilt and its keys are
	 * dropped. A rig that does not fit the mesh, or cannot be a layer, is replaced by the FK rig. bInteractive asks before keys are lost
	 * and offers to use a rig that does not fit anyway; bUseEvenIfItDoesNotFit skips the fit check. Returns false when the user said no.
	 */
	bool ChangeControlRig(const FControlRigAssetSoftReference& NewRig, bool bInteractive, bool bUseEvenIfItDoesNotFit = false);

	/** Shows or hides the basic FK rig's helper-bone controls (see UAnimBenchSettings::HelperBonePatterns), as one undoable step. */
	void SetShowHelperControls(bool bShow);

	/**
	 * Makes Animation the base the Control Rig layers on (see UAnimBenchSequence::SetBaseAnimation), as one undoable step, and shows it:
	 * the timeline frames the new playback range and the playhead goes to frame 0. Returns false with OutError when it cannot be used.
	 */
	bool SetBaseAnimation(UAnimSequenceBase* Animation, FText& OutError);

	/**
	 * Keys the Control Rig's controls at the playhead with the values they have now, as one undoable step: with bOnlySelected the
	 * selected controls, otherwise all of them (controls hidden from the timeline, such as the FK rig's helper controls, are skipped).
	 * Returns how many controls were keyed.
	 */
	int32 KeyPose(bool bOnlySelected);

	/**
	 * Keys the character's pose at the playhead onto the Control Rig, then removes the animation clips, as one undoable step: the
	 * character keeps the pose, now as rig keys that are saved, exported and editable. Keys the rig already has at other frames stay
	 * as they are (they now add to the rest pose instead of the animation). Returns false with OutError when there is nothing to do.
	 */
	bool KeyPoseAndRemoveClips(FText& OutError);

	//~ FEditorUndoClient interface
	virtual bool MatchesContext(const FTransactionContext& InContext, const TArray<TPair<UObject*, FTransactionObjectEvent>>& TransactionObjectContexts) const override;
	virtual void PostUndo(bool bSuccess) override;
	virtual void PostRedo(bool bSuccess) override;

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
	/** The Base Animation toolbar menu: a picker of the animations that fit the character, and a way to remove the clips. */
	TSharedRef<SWidget> MakeBaseAnimationMenu();
	/** Every animation clip on the character, as one undoable step. */
	void RemoveAllAnimationClips();
	/** Every animation clip on the character. */
	TArray<UMovieSceneSection*> GetAllAnimationClips() const;
	/** The character's Control Rig and the rig section keys go into (may be null), or null when there is no rig track. */
	UControlRig* GetRigAndSection(UMovieSceneControlRigParameterSection*& OutSection) const;
	/** Names of the controls that can be keyed: animatable, not masked out of the section, and (with bOnlySelected) selected. */
	TArray<FName> GetKeyableControls(UControlRig& ControlRig, const UMovieSceneControlRigParameterSection* Section, bool bOnlySelected) const;
	/** Evaluates the timeline and runs the character's animation (and so the rig) once, right now, at the playhead. */
	void EvaluateCharacterNow();
	/**
	 * What the rig produces for each keyable control at the playhead, in the space its keys add to: for a layered rig the control's
	 * final value, for the basic FK rig the bone (or curve) it drives. KeyPoseAndRemoveClips compares it before and after the clips go.
	 */
	TMap<FName, FTransform> CaptureRigOutput(UControlRig& ControlRig, const TArray<FName>& Controls) const;
	void CreateSequencer();
	void CreateDetailsView();

	/** Spawns the character into the preview world and gives it a binding and a Control Rig track. Safe to call repeatedly. */
	void SetupCharacter();
	AActor* SpawnPreviewCharacter();
	enum class ERigBuildResult : uint8
	{
		Built,
		DoesNotFit,
		Failed
	};

	/**
	 * Adds the Control Rig track from the sequence's Control Rig. The rig is always a layer (additive), so an existing animation can sit
	 * under it, and it has to fit the preview mesh's skeleton. A rig that cannot be a layer or does not fit is replaced by the basic FK
	 * rig, which works on any skeleton, and the user is told. bAskIfRigDoesNotFit offers to use a rig that does not fit anyway.
	 */
	void AddControlRigTrack(bool bAskIfRigDoesNotFit = false, bool bSkipFitCheck = false);
	/** Creates one rig track. Adds nothing unless it returns Built. */
	ERigBuildResult BuildRigTrack(const FControlRigAssetStrongReference& Rig, USkeletalMeshComponent& MeshComponent, bool bCheckFit, FText& OutWhyNot);
	void RemoveRigTracks();
	/** Replaces the rig track with a new one built from the current settings. */
	void RebuildRigTrack(bool bAskIfRigDoesNotFit = false, bool bSkipFitCheck = false);
	bool HasRigTrack() const;
	bool RigTrackHasKeys() const;
	/** The rig on the current track, or empty when it is the basic FK rig or there is no track. */
	FControlRigAssetSoftReference GetCurrentRig() const;
	/** A rig track that was saved before layering existed, or for another skeleton, is rebuilt (if it has no keys) or reported (if it does). */
	void EnsureRigTrackIsValid(UMovieSceneControlRigParameterTrack* Track);
	/**
	 * Basic FK rig only: masks the helper-bone controls out of the track's sections (hidden in the viewport, greyed out in the timeline,
	 * not evaluated) or back in, following Sequence->bShowHelperControls. A matching bone is only treated as a helper when every bone
	 * below it matches too, because masking a bone also greys out its children. Touches the sections only when something changes.
	 * Returns true when it changed something.
	 */
	bool ApplyHelperControlMask(UMovieSceneControlRigParameterTrack* Track);
	/**
	 * Basic FK rig only: a control masked out of the section is also made inactive on the rig, so its bone follows the animation
	 * underneath instead of holding the control's last value (what Epic's own "pick bones to animate" dialog does too). The active flags
	 * live on the rig instance, so this runs whenever the mask may have changed: after masking, on open, after undo and redo.
	 */
	void SyncFKControlsActiveWithMask(UMovieSceneControlRigParameterTrack* Track);
	/** Animation clips on the character that cannot play on Skeleton. */
	TArray<UMovieSceneSection*> FindAnimationClipsNotFor(const USkeleton* Skeleton) const;
	void RemoveAnimationClips(const TArray<UMovieSceneSection*>& Clips);
	/** After undo or redo: makes the preview character, the rig bindings and the edit mode match the asset again. */
	void SyncCharacterWithAsset();
	/** Every section in the sequence, on the character and at the root. */
	TArray<UMovieSceneSection*> GetAllSections() const;
	/** Before any undo or redo: remembers the sections, so PostUndo/PostRedo can tell whether one was taken away. */
	void OnBeforeUndoRedo(const FTransactionContext& Context);
	/**
	 * When an undo or redo removed a section (an animation clip, a rig section), its pose would stay on the character: Sequencer only
	 * restores the pose underneath when it deletes a track itself. Restore it here the same way, then let Sequencer evaluate again.
	 */
	void RestorePoseIfSectionsWereRemoved();
	void ActivateControlRigEditMode();
	void ReportExportResult(bool bSuccess, const FText& Message, UAnimSequence* Asset, UAnimMontage* Montage, const FText& Warning);
	/** Root motion, loop and additive settings from ExportSettings, written onto the exported animation. */
	void ApplyExportSettings(UAnimSequence& Target);
	/**
	 * Writes the Notifies and Sync Markers tracks into the exported animation, on its own notify track named "AnimBench". What
	 * AnimBench wrote before is replaced; notifies and markers on other notify tracks (added in the animation editor) stay.
	 */
	void WriteNotifiesAndSyncMarkers(UAnimSequence& Target);
	/** Seconds from the start of the export (the playback range) to a frame of the timeline. */
	double SecondsIntoExport(FFrameNumber Frame) const;
	/**
	 * Writes the Montage Sections track into the Montage. Sections and "next section" links AnimBench wrote before (recorded in the
	 * Montage package's editor-only metadata) are replaced; sections added in the montage editor, and links changed there, stay.
	 */
	void WriteMontageSections(UAnimMontage& Montage, float Length);
	/**
	 * Creates the Montage next to the exported animation (AS_Punch plays in AM_Punch), or updates the one that is there: AnimBench sets
	 * its first slot track (slot name and one segment playing the animation), its length, blend times and preview mesh, and removes
	 * sections that fall past the new end. Notifies, other slot tracks and sections inside the animation are left alone.
	 */
	UAnimMontage* ExportMontage(UAnimSequence& Animation, USkeletalMesh* Mesh, FText& OutWarning);
	void FrameCharacter();
	USkeletalMeshComponent* GetPreviewMeshComponent() const;
	FText GetViewportMessage() const;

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

	/** The sections that existed just before the current undo or redo. */
	TArray<TWeakObjectPtr<UMovieSceneSection>> SectionsBeforeUndo;
	FDelegateHandle BeforeUndoRedoHandle;

	static const FName ViewportTabId;
	static const FName DetailsTabId;
	static const FName TimelineTabId;
};
