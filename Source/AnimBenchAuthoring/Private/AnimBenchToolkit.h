// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "ControlRigAssetReference.h"
#include "EditorUndoClient.h"
#include "Toolkits/AssetEditorToolkit.h"
#include "UObject/GCObject.h"

class AActor;
class FAnimBenchPreviewScene;
class FAnimBenchTween;
class FAnimBenchViewAids;
enum class EAnimBenchTweenTool : uint8;
class IDetailsView;
class ISequencer;
class SAnimBenchViewport;
class SBox;
class UAnimBenchSequence;
class UAnimMontage;
class UAnimSequence;
class UAnimSequenceBase;
class UControlRig;
class UControlRigPoseAsset;
class UMovieSceneControlRigParameterSection;
class UMovieSceneControlRigParameterTrack;
struct FAnimBenchBoneTransform;
struct FAnimBenchControlInfo;
struct FAnimBenchControlValue;
struct FAnimBenchLayerInfo;
struct FAnimBenchVariationSettings;
struct FRigControlElement;
class UMovieSceneSection;
class UMovieSceneTrack;
class USkeletalMesh;
class USkeletalMeshComponent;
class USkeleton;

/**
 * The AnimBench editor tab.
 *
 *   +-------------------------+-----------------------------------+
 *   |        Viewport         | Details (Preview Scene Settings)  |
 *   +-------------------------+-----------------------------------+
 *   |   Timeline (Sequencer)  | Pose Library                      |
 *   +-------------------------+-----------------------------------+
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

	/**
	 * Asks where to save, then exports to a new (or chosen existing, which is overwritten) AnimSequence. First, unless Project Settings >
	 * AnimBench > Check Before Export is off, the export checks run (issue #20): errors stop the export and list the problems; warnings ask.
	 */
	void Export();

	/**
	 * The export checks (issue #20): what is wrong with exporting this sequence as it is, errors first. Bakes the animation in memory for
	 * the motion checks. Frames are timeline frames. Empty when there is nothing to report.
	 */
	TArray<struct FAnimBenchCheckResult> CheckExport();

	/** The animation asset of that package (PackageName/AssetName), created for the active character's skeleton when it does not exist. */
	UAnimSequence* FindOrCreateExportTarget(const FString& PackageName);
	/** BaseName for one character; in a pair BaseName_Role (AS_Takedown -> AS_Takedown_Victim). Works on package names too. */
	FString GetRoleExportName(const FString& BaseName) const;
	/** The export checks of the active character only. */
	TArray<struct FAnimBenchCheckResult> CheckExportForRole();
	/** The sections of the active character's Control Rig tracks. */
	TArray<UMovieSceneSection*> GetRoleRigSections() const;

	/**
	 * Exports every character without asking (the Export button after its Save dialog): to PackageName (/Game/Anims/AS_Takedown), and
	 * in a pair one animation per role, PackageName_Role (AS_Takedown_Attacker, AS_Takedown_Victim), in the shared space. Assets are
	 * created when missing and replaced otherwise. The export checks do not run here. bReport shows the result notifications. Stops at
	 * the first failure (OutError says why). Returns the exported animations.
	 */
	TArray<UAnimSequence*> ExportAll(const FString& PackageName, bool bReport = false, FText* OutError = nullptr);

	/** Export > Check Without Exporting: runs the export checks and shows the problems (or says there are none). */
	void CheckWithoutExporting();

	// ---- Timing menu (foot tools on the animation being made) ----

	/**
	 * Bakes the current animation in memory, finds where the feet plant, and puts LeftFootDown / RightFootDown markers on the character's
	 * Sync Markers track (created when missing), replacing the ones with those names, as one undoable step. LeftFoot / RightFoot empty means
	 * the skeleton's foot bones (Project Settings > AnimBench > Foot Tools, else foot_l / foot_r, else bAsk asks). Returns the number of
	 * markers added, -1 when it could not run; OutMessage says what happened.
	 */
	int32 AddFootSyncMarkers(FText& OutMessage, bool bAsk = true, FName LeftFoot = NAME_None, FName RightFoot = NAME_None);
	/**
	 * A notify of NotifyClass on the Notifies track (created when missing) at every LeftFootDown / RightFootDown marker, adding the markers
	 * first when there are none. Notifies of that class added before are replaced. One undoable step. Returns the number added, -1 on error.
	 */
	int32 AddFootstepNotifies(TSubclassOf<class UAnimNotify> NotifyClass, FText& OutMessage, bool bAsk = true);
	/** How fast and which way the current animation travels (baked in memory). False when it cannot be measured; OutMessage says why. */
	bool MeasureMoveSpeed(FVector2D& OutVelocity, float& OutSpeed, float& OutDirection, FText& OutMessage, bool bAsk = true);

	// ---- Preview attachments ----

	/** The attachments shown in the viewport now, as "Asset@Socket". */
	TArray<FString> GetShownPreviewAttachments() const;
	/** Opens Epic's Skeleton editor for the character's skeleton (to make or place sockets, or add preview assets there). */
	void OpenSkeletonEditor() const;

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

	/**
	 * Create Control Rig (issue #40): asks where to save, builds a Control Rig for the character's skeleton (FK, IK for arms and legs, a
	 * Backwards Solve; see AnimBenchRigBuilder) and switches the sequence to it, asking first when the rig track has keys. A notification
	 * says what was made. Returns the rig, or null when cancelled or it failed.
	 */
	UObject* CreateControlRigForCharacter();

	/** Shows or hides the basic FK rig's helper-bone controls (see UAnimBenchSettings::HelperBonePatterns), as one undoable step. */
	void SetShowHelperControls(bool bShow);

	/**
	 * Makes Animation the base the Control Rig layers on (see UAnimBenchSequence::SetBaseAnimation), as one undoable step, and shows it:
	 * the timeline frames the new playback range; the playhead stays on its frame (moved into the range when outside it). Keys the rig
	 * already has keep the pose they show: each keyed control is keyed again on its key frames so it looks the same over the new
	 * animation, which plays in between. Returns false with OutError when it cannot be used.
	 */
	bool SetBaseAnimation(UAnimSequenceBase* Animation, FText& OutError);

	/**
	 * Keys the Control Rig's controls at the playhead with the values they have now, as one undoable step: with bOnlySelected the
	 * selected controls, otherwise all of them (controls hidden from the timeline, such as the FK rig's helper controls, are skipped).
	 * Returns how many controls were keyed.
	 */
	int32 KeyPose(bool bOnlySelected);

	/**
	 * Keys the pose the animation clips give at the playhead onto the Control Rig, then removes the clips, as one undoable step: the
	 * pose becomes rig keys that are saved, exported and editable. When the rig has keys on the playhead's frame, they are part of the
	 * pose (the character keeps what it shows); keys on other frames are not, so a key held from an earlier pose does not hide the
	 * clip's pose. Keys the rig already has at other frames keep the pose they show (they are keyed again for the missing animation).
	 * Returns false with OutError when there is nothing to do.
	 */
	bool KeyPoseAndRemoveClips(FText& OutError);

	/**
	 * The same as KeyPoseAndRemoveClips on every frame of the playback range: the animation clips become rig keys (one per frame and
	 * control), so a shipped animation can be edited key by key. One undoable step, with a progress bar on long ranges.
	 */
	bool BakeClipsToRigKeys(FText& OutError);

	/**
	 * Match Selected to Animation (#41): keys the selected controls so they land where Animation puts them, on every frame of the
	 * playback range (bWholeRange) or on the playhead's frame. The animation under the rig and the other controls stay as they are;
	 * frame N takes Animation's frame N, looping when it is shorter. One undoable step. Returns the number of controls keyed, or 0
	 * with OutError (nothing selected, an animation that does not fit the character). OnlyControls, when not empty, is used in place
	 * of the selection (Python).
	 */
	int32 MatchSelectedToAnimation(UAnimSequenceBase* Animation, bool bWholeRange, FText& OutError, const TArray<FName>& OnlyControls = TArray<FName>());

	/**
	 * Copies the pose of the selected controls (bOnlySelected) or of all controls to AnimBench's pose clipboard: the values they have at
	 * the playhead. Returns how many controls were copied.
	 */
	int32 CopyPose(bool bOnlySelected);
	/**
	 * Pastes the copied pose at the playhead, keyed, as one undoable step. bMirrored pastes each left control's pose onto its right
	 * counterpart and the other way round (names and axis from Unreal's Control Rig pose mirror settings). False when nothing was copied.
	 */
	bool PastePose(bool bMirrored);
	/** Mirrors the whole pose at the playhead, left onto right and right onto left, keyed, as one undoable step. */
	bool MirrorPose();
	bool HasCopiedPose() const;

	/** True when the character uses the Basic FK rig. */
	bool UsesFKRig() const;
	/** True when any of the Control Rig's controls are selected. */
	bool HasSelectedControls() const;
	/** The kind of pose asset the Pose Library saves and applies for the current rig: AnimBench FK Pose or Epic's Control Rig Pose. */
	UClass* GetLibraryPoseClass() const;
	/**
	 * Saves the pose at the playhead to the Pose Library (Project Settings > AnimBench > Pose Library Folder, in Category's sub-folder) as
	 * Name, with a thumbnail taken from the viewport: the selected controls (bOnlySelected) or all of them. An existing pose of that name
	 * is replaced with bReplace, otherwise the new pose gets a unique name. Returns the pose asset (marked to be saved), or null with
	 * OutError.
	 */
	UObject* SavePoseToLibrary(const FString& Name, const FString& Category, bool bOnlySelected, bool bReplace, FText& OutError);
	/** The package a library pose of that name and category would have, or empty with OutError when the name or category is not valid. */
	static FString GetLibraryPosePackage(const FString& Name, const FString& Category, FText& OutError);
	/**
	 * Pastes a library pose at the playhead and keys it (mirrored when asked), as one undoable step. Controls the pose has that this
	 * character lacks are skipped and counted in OutMessage. False with OutMessage when the pose cannot be used with this rig.
	 */
	bool ApplyLibraryPose(UObject* Pose, bool bMirrored, FText& OutMessage);
	/** Puts a library pose on the pose clipboard and picks Blend to Copied Pose on the tween slider, ready to drag. */
	bool CopyLibraryPose(UObject* Pose, FText& OutError);
	/** Selects the controls a library pose has values for. */
	bool SelectLibraryPoseControls(UObject* Pose);

	// ---- Control Groups (issue #42) ----

	/**
	 * The Control Groups asset of the active character's rig (for the Basic FK rig: of its skeleton), or null when there is none yet.
	 * With bCreate a missing one is made (Project Settings > AnimBench > Control Groups Folder); OutError says why it could not be.
	 */
	class UAnimBenchControlGroups* GetControlGroups(bool bCreate, FText* OutError = nullptr) const;
	/** What the active character's groups are for, as the panel shows it: the rig's name, or "Basic FK rig on SK_Mannequin". */
	FText GetControlGroupsOwnerName() const;
	/** The controls selected on the active character. */
	TArray<FName> GetSelectedControls() const;
	enum class EGroupSelect : uint8
	{
		Replace,
		Add,
		Remove
	};
	/**
	 * Selects a group's controls on the active character (bMirrored: the other side's, foot_l -> foot_r), replacing the selection, adding
	 * to it or taking them out of it. Returns how many of the group's controls the rig has (OutMissing: how many it lacks), or -1 when
	 * there is no such group.
	 */
	int32 SelectControlGroup(const FString& Group, EGroupSelect Mode, bool bMirrored, int32* OutMissing = nullptr);
	/** Makes a group of Controls (empty: the selected controls), as one undoable step. False with OutError (no name, name taken, nothing). */
	bool CreateControlGroup(const FString& Name, const TArray<FName>& Controls, FText& OutError);
	/** Adds the selected controls to a group (bAdd) or takes them out of it, as one undoable step. How many changed; -1 for no such group. */
	int32 ChangeControlGroupMembers(const FString& Group, bool bAdd);
	bool RenameControlGroup(const FString& Group, const FString& NewName, FText& OutError);
	bool SetControlGroupColor(const FString& Group, const FLinearColor& Color);
	bool DeleteControlGroup(const FString& Group);
	/** Makes the group for the other side (Left Arm -> Right Arm, with the mirrored controls), as one undoable step. */
	bool CreateMirroredControlGroup(const FString& Group, FText& OutMessage);
	/** Keys the group's controls at the playhead with the values they have now, as one undoable step; the selection stays. How many keyed. */
	int32 KeyControlGroup(const FString& Group);
	/**
	 * Starter Groups: makes the common groups (Root, Torso, Legs, Head, arms, fingers, Hands, legs, Feet) for the active character's rig from its control
	 * names, as one undoable step. Groups that already exist by name are left alone. Returns how many were made, -1 when it could not run;
	 * OutMessage says what happened.
	 */
	int32 CreateStarterControlGroups(FText& OutMessage);

	/**
	 * Blends the pose at the playhead with a tween tool, the same as the toolbar's tween slider, as one undoable step: the selected
	 * controls, or every control when none is selected. Amount -1 to 1 is the slider's -100 % to +100 % (up to -2 / 2 overshoots).
	 */
	bool BlendPose(EAnimBenchTweenTool Tool, float Amount);

	/** Moves the playhead to a timeline frame (display rate). */
	void SetCurrentFrame(int32 Frame);
	/** The playhead's timeline frame (display rate). */
	int32 GetCurrentFrame() const;

	// ---- Reading and keying single controls (scripts and agent tools, issue #32) ----

	/** Every control of the active character's rig, in the rig's order. Empty when it has no rig. */
	TArray<FAnimBenchControlInfo> GetControlInfos() const;
	/**
	 * What the rig gives each control at a timeline frame (Controls empty: every keyable control), the values Key Pose would key. The
	 * playhead is put back afterwards. False with OutError when a control is unknown or there is no rig.
	 */
	bool GetControlValues(const TArray<FName>& Controls, int32 Frame, TArray<FAnimBenchControlValue>& OutValues, FText& OutError);
	/**
	 * Keys Values at a timeline frame so the rig gives them (the same spaces GetControlValues reads), as one undoable step. The playhead
	 * stays on Frame. Returns how many controls were keyed; 0 with OutError when a control is unknown or cannot be keyed.
	 */
	int32 SetControlValues(const TArray<FAnimBenchControlValue>& Values, int32 Frame, FText& OutError);
	/** Selects Controls on the active character (bAdd: added to the selection). Returns how many it has; unknown names are skipped. */
	int32 SelectControls(const TArray<FName>& Controls, bool bAdd);
	/** The timeline frames that have a key on any of Controls (empty: on any control), in order. */
	TArray<int32> GetKeyedFrames(const TArray<FName>& Controls) const;
	/** Removes the keys of Controls (empty: every control) on Frames, as one undoable step. Returns how many keys were removed. */
	int32 RemoveKeys(const TArray<int32>& Frames, const TArray<FName>& Controls);
	/**
	 * Where the active character's bones are at a timeline frame (Bones empty: every bone), in the mesh's space, in skeleton order. The
	 * playhead is put back afterwards. False with OutError when a bone is unknown or there is no character.
	 */
	bool GetBoneTransforms(const TArray<FName>& Bones, int32 Frame, bool bReferencePose, TArray<FAnimBenchBoneTransform>& OutBones, FText& OutError);

	/** How many onion skin ghosts are shown, and how many trajectory points are drawn (for scripts and tests). */
	void GetViewAidCounts(int32& OutGhosts, int32& OutTrajectoryPoints) const;
	/** True when the reference pose copy (Show > Reference Pose) is shown. */
	bool IsReferencePoseShown() const;

	/** The floor's height in the viewport (cm). */
	float GetFloorHeight() const;
	/** Moves the viewport floor and saves the height with the asset (Preview Scene > Floor Height). Only changes the view. */
	void SetFloorHeight(float Height);
	/** Saves the viewport camera with the asset; the tab opens with it (Camera > Save Camera as Default). Perspective only. */
	bool SavePreviewCamera();
	bool CanSavePreviewCamera() const;
	/** Forgets the saved camera: the tab frames the character when it opens. */
	void ClearPreviewCamera();
	bool HasPreviewCamera() const;
	/** Where the viewport camera is and where it looks. False when there is no viewport. */
	bool GetViewportCamera(FVector& OutLocation, FRotator& OutRotation) const;
	void SetViewportCamera(const FVector& Location, const FRotator& Rotation);

	/** The active character's skeletal mesh component, or null when there is no character. */
	USkeletalMeshComponent* GetPreviewMeshComponent() const;
	/** A role's skeletal mesh component, or null. */
	USkeletalMeshComponent* GetRoleMeshComponent(int32 Role) const;

	// ---- Paired animations (issue #34) ----

	/**
	 * The active character (role): the one the toolbar tools, Key Pose, Base Animation, the Pose Library and the Python functions without a
	 * role act on. Selecting a control makes its character active; the toolbar's character picker sets it too.
	 */
	int32 GetActiveRole() const { return ActiveRole; }
	void SetActiveRole(int32 Role);
	/** Makes Role the active character while it exists (the Python functions' Role argument), then puts the active character back. */
	class FScopedRole
	{
	public:
		FScopedRole(FAnimBenchToolkit& InToolkit, int32 Role) : Toolkit(InToolkit), Saved(InToolkit.ActiveRole) { Toolkit.ActiveRole = Role; }
		~FScopedRole() { Toolkit.ActiveRole = Saved; }
	private:
		FAnimBenchToolkit& Toolkit;
		int32 Saved;
	};
	/** Runs Function with Role as the active character, then puts the active character back. */
	template <typename FunctionType>
	auto WithRole(int32 Role, FunctionType&& Function)
	{
		TGuardValue<int32> Guard(ActiveRole, Role);
		return Function();
	}
	/**
	 * Adds the second character (as one undoable step): Mesh (empty: the first character's) with the basic FK rig, at its default Start
	 * Location in front of the first character, facing it. The first character's role becomes Attacker unless it has a name. Returns the
	 * new role, or INDEX_NONE when there already is a second character.
	 */
	int32 AddSecondRole(USkeletalMesh* Mesh, FName RoleName = NAME_None);
	/** Removes the second character, its tracks and keys (as one undoable step). False when there is none. */
	bool RemoveSecondRole();
	/** Moves a role (not the first character) to a new Start Location and Yaw, as one undoable step; its keys and clips move with it. */
	bool SetRolePlacement(int32 Role, const FVector& Location, float Yaw);
	/** Renames a role (its timeline row and exported names), as one undoable step. False when the name is empty or taken. */
	bool SetRoleName(int32 Role, FName Name);
	/**
	 * Match to Other Character (#34): keys the active character's Control so it lands where the other character's Target (a control, or
	 * a bone) is: a hand on a shoulder, a neck in a hand. Its location, and with bMatchRotation its rotation too. On the Basic FK rig a
	 * bone is reached by bending the two bones above it (the arm for a hand, the leg for a foot); the root and the pelvis move instead.
	 * On other rigs the control is put there, so pick an IK control (hand_r_ik_ctrl) for hands and feet. Keyed at the playhead, or on
	 * every frame from StartFrame to EndFrame (timeline frames; -1 for the playhead), so the contact holds while both move. One
	 * undoable step. False with OutMessage when it cannot; OutMessage says what was matched otherwise.
	 */
	bool MatchToOtherCharacter(FName Control, FName Target, bool bMatchRotation, int32 StartFrame, int32 EndFrame, FText& OutMessage);
	/**
	 * The toolbar's Match button: the active character's selected control onto the other character's selected control (select the
	 * target first, then Ctrl+click the control to move, which makes its character the active one). bOverSelectionRange matches on
	 * every frame of Sequencer's selection range. Shows the result.
	 */
	void MatchSelectedToOtherCharacter(bool bOverSelectionRange);
	/** Base Animation > Remove Animation Clips on the active character, as one undoable step. False when it has none. */
	bool RemoveAllAnimationClipsOfRole()
	{
		const bool bHasClips = !GetAllAnimationClips().IsEmpty();
		RemoveAllAnimationClips();
		return bHasClips;
	}
	/** Export > Enable Root Motion of a role (the first character's is Export's own setting), as one undoable step. */
	void SetRoleEnableRootMotion(int32 Role, bool bEnable);

	/** Sets the playback range (the export range) in timeline frames, as one undoable step. */
	void SetPlaybackFrames(int32 Start, int32 End);
	/** Fits the playback range to the animation clips (bToClips) or to the keys, as one undoable step. False when there is none. */
	bool FitPlaybackRange(bool bToClips);
	/** Whether playing the timeline loops the playback range (Sequencer's loop setting, kept per user). */
	bool IsLoopingPlayback() const;
	void SetLoopingPlayback(bool bLoop);

	// ---- Layers and variations (issue #32; AnimBenchLayers.cpp). The active character's; layer 0 is Base. ----

	/** Base first, then the additive layers in their timeline rows. */
	TArray<FAnimBenchLayerInfo> GetLayers() const;
	/** Adds an empty additive layer on top, named Name ("Layer N" when empty); new keys go to it. One undoable step. Returns its index or -1. */
	int32 AddLayer(const FString& Name);
	/** Deletes a layer (not Base) and its keys. One undoable step. */
	bool RemoveLayer(int32 Layer);
	bool RenameLayer(int32 Layer, const FString& Name);
	/** Turns a layer (not Base) on or off. Keys that went to a layer turned off go to Base. One undoable step. */
	bool SetLayerOn(int32 Layer, bool bOn);
	/** Turns Layer on and every other layer off (0: Base alone); new keys go to Layer. One undoable step. */
	bool SoloLayer(int32 Layer);
	/** New keys go to Layer (turned on). */
	bool SetKeyLayer(int32 Layer);
	/** Layers > Make Variations (see FAnimBenchVariationSettings). One undoable step. Returns the new layers, empty with OutError when it cannot. */
	TArray<int32> MakeVariations(const FAnimBenchVariationSettings& Settings, FText& OutError);
	/**
	 * Exports Base with each of Layers alone (empty: every layer) to PackageName_<layer name>, then puts the layers back as they were.
	 * The export checks do not run here. Stops at the first failure (OutError). Returns the exported animations.
	 */
	TArray<UAnimSequence*> ExportLayers(const FString& PackageName, const TArray<int32>& Layers, bool bReport, FText& OutError);
	/**
	 * Layers > Start In-betweening: a new layer, held still on the key poses from StartFrame to EndFrame (INDEX_NONE: the playback
	 * range), for keying the frames between them. One undoable step. Returns its index, or INDEX_NONE with OutError.
	 */
	int32 StartInbetweening(int32 StartFrame, int32 EndFrame, const FString& Name, FText& OutError);

	// ---- Auto Pose (issue #32, item 5; AnimBenchAutoPose.cpp) ----

	/**
	 * Pose > Auto Pose at the playhead: the body (hips, spine, clavicles, neck, head; FK legs to keep their feet) is placed so the hands
	 * and feet are where they should be, balanced over the feet, and keyed on the Auto-pose layer (held at no change on the key poses
	 * around the playhead). One undoable step. OutResult.bDone is false when it could not run. bOnlyForKeptEffector: do nothing (no
	 * message) unless one of Settings.KeepControls is a hand or foot IK control (Auto Pose After Dragging).
	 */
	void AutoPose(const struct FAnimBenchAutoPoseSettings& Settings, struct FAnimBenchAutoPoseResult& OutResult, bool bOnlyForKeptEffector = false);
	/** Pose > Auto Pose After Dragging: after a hand or foot control is dragged, Auto Pose runs (kept per user). */
	bool IsAutoPoseAfterDragOn() const;
	void SetAutoPoseAfterDrag(bool bOn);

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
	TSharedRef<SDockTab> SpawnTab_PoseLibrary(const FSpawnTabArgs& Args);
	TSharedRef<SDockTab> SpawnTab_ControlGroups(const FSpawnTabArgs& Args);
	/** Sets Controls at the playhead to their own values with "always key", so they are keyed (KeyPose, Key Group). Call in a transaction. */
	void KeyControlsNow(UControlRig& ControlRig, UMovieSceneControlRigParameterSection* Section, const TArray<FName>& Controls);
	/** Takes the viewport (without controls, gizmos or onion skin) as the asset's Content Browser thumbnail. */
	void CapturePoseThumbnail(UObject* Asset);

	void ExtendToolbar();
	/** The Base Animation toolbar menu: a picker of the animations that fit the character, and a way to remove the clips. */
	TSharedRef<SWidget> MakeBaseAnimationMenu();
	/** The character picker on the toolbar (paired animations): which character the tools act on. */
	TSharedRef<SWidget> MakeRoleMenu();
	/** The Match button's menu: match the rotation too, keep matched over the selection range. */
	TSharedRef<SWidget> MakeMatchMenu();
	/** Match to Other Character: also match the rotation (kept while the tab is open). */
	bool bMatchRotation = false;
	/** Evaluates the timeline and every character's animation (and rig) right now, at the playhead. */
	void EvaluateAllCharactersNow();
	/** The Pose toolbar menu: Copy Pose, Paste Pose, Paste Pose Mirrored, Mirror Pose. */
	TSharedRef<SWidget> MakePoseMenu();
	/** The Layers toolbar menu: the layers (on, solo, keys go here, rename, delete), Add Layer, Make Variations, Export Layers. */
	TSharedRef<SWidget> MakeLayersMenu();
	void MakeVariationsFromMenu();
	void ExportLayersFromMenu();
	void StartInbetweeningFromMenu();
	/** Pose > Auto Pose: keeps the selected controls, shows what was done. */
	void AutoPoseFromMenu();
	/** A gizmo drag ended in the viewport: with Auto Pose After Dragging on, Auto Pose runs on the next tick, keeping the selection. */
	void OnGizmoDragEnded();
	/** The Auto-pose layer of the active character, made (and turned on) when missing or off. Call in a transaction. */
	UMovieSceneControlRigParameterSection* FindOrCreateAutoPoseLayer(bool bCreate);
	/** A new additive layer section on top of Track, named Name; new keys go to it. Call in a transaction. */
	UMovieSceneControlRigParameterSection* CreateLayerSection(class UMovieSceneControlRigParameterTrack& Track, const FString& Name);
	/** The active character's rig track, or null. */
	class UMovieSceneControlRigParameterTrack* GetRigTrack() const;
	/** The active character's rig sections: [0] is Base, then the layers in their timeline rows. Empty without a rig track. */
	TArray<UMovieSceneControlRigParameterSection*> GetLayerSections() const;
	FString GetLayerName(const UMovieSceneSection* Section, int32 Index) const;
	/**
	 * While it exists, new keys go to Base (operations on the base animation: Base Animation, Remove Clips, Bake, keeping keyed poses),
	 * then they go back to the layer they went to.
	 */
	class FScopedBaseKeyLayer
	{
	public:
		explicit FScopedBaseKeyLayer(FAnimBenchToolkit& Toolkit);
		~FScopedBaseKeyLayer();
	private:
		TWeakObjectPtr<class UMovieSceneControlRigParameterTrack> Track;
		TWeakObjectPtr<UMovieSceneSection> Saved;
	};
	/** The Onion Skin toolbar menu: onion skin on/off with ghost counts and spacing, and trajectories on/off. */
	TSharedRef<SWidget> MakeOnionSkinMenu();
	/** The Export button's menu: Check Without Exporting. */
	TSharedRef<SWidget> MakeExportMenu();
	/** Runs the export checks before an export: true when the export can go ahead (nothing found, or warnings and Export Anyway). */
	bool ConfirmExportChecks();
	/** The Timing toolbar menu: foot sync markers, footstep notifies and move speed for the animation being made. */
	TSharedRef<SWidget> MakeTimingMenu();
	/** Bakes the sequence (rig plus clips, over the playback range) into an animation in memory, the same way Export does. */
	UAnimSequence* BakeToTransientAnimation(FText& OutError);
	/** Bakes the current animation into Target (its motion only), the way Export does. */
	bool BakeInto(UAnimSequence& Target, FText& OutError);
	/** The character's track of TrackClass, created (and shown in Sequencer) when missing. */
	UMovieSceneTrack* FindOrAddCharacterTrack(TSubclassOf<UMovieSceneTrack> TrackClass);
	/** Foot bones for the character's skeleton: given ones when both are set, else the settings, else foot_l / foot_r, else bAsk asks. */
	bool ResolveFootBones(FName LeftFoot, FName RightFoot, bool bAsk, struct FAnimBenchFootBones& OutBones) const;
	/** Every animation clip on the character, as one undoable step. */
	void RemoveAllAnimationClips();
	/** Every animation clip on the character. */
	TArray<UMovieSceneSection*> GetAllAnimationClips() const;
	/** Pastes Pose onto every keyable control that has a value in it (mirrored when asked), keyed at the playhead, as one undoable step. */
	bool PasteFromPose(UControlRigPoseAsset& Pose, bool bMirrored, const FText& TransactionText);
	/** Basic FK rig: the local transforms of the bones the keyable controls drive (all of them, or the selected ones). */
	TMap<FName, FTransform> CaptureFKPose(bool bOnlySelected);
	/**
	 * Basic FK rig: poses each bone that has a value in Pose (with bMirrored, the value of its left/right counterpart, mirrored through
	 * the reference pose) and keys those controls at the playhead, as one undoable step.
	 */
	bool PasteFKPose(const TMap<FName, FTransform>& Pose, bool bMirrored, const FText& TransactionText);
	/**
	 * Keys the pose the clips give on each of Frames (tick resolution) onto the rig, then removes the clips, as one undoable step.
	 * With bClipsOnly the pose is the clips' alone: the rig's keys are left out while it is measured.
	 */
	bool KeyClipsOntoRig(const TArray<FFrameNumber>& Frames, const FText& TransactionText, FText& OutError, bool bClipsOnly = false);
	/** True when any of the rig's float channels has a key on Frame (tick resolution). */
	static bool HasRigKeyAt(const UMovieSceneControlRigParameterSection* Section, FFrameNumber Frame);
	/** The rig's float channels set aside (MuteRigKeys) while a pose is measured without its keys, to be put back (RestoreRigKeys). */
	struct FMutedRigKeys
	{
		TArray<FMovieSceneFloatChannel*> Channels;
		TArray<FMovieSceneFloatChannel> Saved;
	};
	static FMutedRigKeys MuteRigKeys(UMovieSceneControlRigParameterSection* Section);
	static void RestoreRigKeys(UMovieSceneControlRigParameterSection* Section, FMutedRigKeys& Muted);
	/** The timeline frames (tick resolution) of the playback range, its last frame included (Export bakes it too). */
	TArray<FFrameNumber> GetPlaybackRangeFrames() const;
	/** Base Animation > Match Selected to Animation: the frames choice and an animation picker. */
	void FillMatchAnimationMenu(FMenuBuilder& MenuBuilder);
	/** An asset picker of the animations the active character can use; OnPicked runs after the menus close. */
	TSharedRef<SWidget> MakeAnimationPicker(TFunction<void(UAnimSequenceBase*)> OnPicked, const FString& SettingsName);
	bool bMatchAnimationWholeRange = true;
	/**
	 * Keys Controls at the playhead so the rig produces Targets again (values from CaptureRigOutput), whatever is underneath now. The
	 * rig must have been evaluated at the playhead (EvaluateCharacterNow).
	 */
	void KeyRigOutput(UControlRig& ControlRig, const TArray<FName>& Controls, const TMap<FName, FTransform>& Targets);
	/** A frame with rig keys: the controls keyed on it and what the rig produces for them there. */
	struct FKeyedPose
	{
		FFrameNumber Frame;
		TArray<FName> Controls;
		TMap<FName, FTransform> Output;
	};
	/** What the rig produces now on every frame that has rig keys, for the controls keyed there (moves the playhead). */
	TArray<FKeyedPose> CaptureKeyedPoses();
	/** Keys each pose's controls again so they produce what they did when the poses were captured (moves the playhead). */
	void KeepKeyedPoses(const TArray<FKeyedPose>& Poses);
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
	/** SetupCharacter for every role. */
	void SetupAllCharacters();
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
	/** The view the tab opens with: the camera saved with the asset, otherwise the character framed. */
	void ApplyStartCamera();
	/** Puts the viewport floor at the asset's Floor Height. */
	void ApplyFloorHeight();
	TSharedRef<SDockTab> SpawnTab_PreviewSettings(const FSpawnTabArgs& Args);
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

	/** The preview character of each role (see UAnimBenchSequence::OtherRoles). */
	TArray<TWeakObjectPtr<AActor>> PreviewCharacters;
	/** The role the single-character tools act on. */
	int32 ActiveRole = 0;

	// The active role's settings and character.
	TSoftObjectPtr<USkeletalMesh>& RoleMesh() const;
	FControlRigAssetSoftReference& RoleRig() const;
	bool& RoleShowHelpers() const;
	TSoftObjectPtr<USkeleton>& RoleRigSkeleton() const;
	FGuid& RoleBinding() const;
	AActor* RoleCharacter() const;
	TWeakObjectPtr<AActor>& RoleCharacterSlot();

	/**
	 * Puts the active role where it stands (issue #34). Its animation clips get the role's placement as their root offset (see
	 * UAnimBenchSequence::ApplyClipPlacement). A role without clips is placed by keys on its root control: when it has none, one at the start
	 * of the playback range; From is where its root keys stand now (identity: at the origin), and they are moved from there to the role's
	 * placement. The first character is never moved. Call inside a transaction. With bPlaced false the role is taken back to the
	 * origin instead (its own space): clip operations (Base Animation, Remove Clips, Bake) run there and place it again afterwards, so
	 * the placement is never applied twice (a rig such as CR_Mannequin_Body places everything with its top control, global_ctrl).
	 */
	void ApplyRolePlacement(const FTransform& From = FTransform::Identity, bool bPlaced = true);
	/** True for a role that stands somewhere else than the origin (not the first character). */
	bool IsRolePlaced() const;
	/** The rig control that moves the whole character (the root bone's), or NAME_None. */
	FName FindRootControl(UControlRig& ControlRig) const;
	/** A rig's controls were selected: their character becomes the active one. */
	void OnControlSelected(UControlRig* ControlRig, FRigControlElement* Control, bool bSelected);
	/** Names the timeline row of each role's binding after the role (one character: "Character"). */
	void NameRoleBindings();
	/** Rigs whose selection is listened to. */
	TArray<TWeakObjectPtr<UControlRig>> ListenedRigs;
	void ListenToRigSelection();
	void StopListeningToRigSelection();

	/** Onion skin and trajectories (see FAnimBenchViewAids). */
	TUniquePtr<FAnimBenchViewAids> ViewAids;
	friend class FAnimBenchViewAids;

	/** Weapons and props shown on the character's sockets (Preview Attachments, and the skeleton's preview assets). */
	TUniquePtr<class FAnimBenchPreviewAttachments> PreviewAttachments;
	friend class FAnimBenchPreviewAttachments;

	/** The tween slider on the toolbar (see FAnimBenchTween). */
	TUniquePtr<FAnimBenchTween> Tween;
	friend class FAnimBenchTweenModel;

	/** The pose clipboard of Copy Pose / Paste Pose for rigs like CR_Mannequin_Body (Epic's pose asset, not saved anywhere). */
	TObjectPtr<UControlRigPoseAsset> PoseClipboard;

	/**
	 * The pose clipboard for the basic FK rig: each copied bone's local transform as it looks (the animation underneath included).
	 * FK controls sit in each bone's own axes, which Epic's pose mirroring does not handle, so the FK rig pastes and mirrors bone poses.
	 */
	TMap<FName, FTransform> FKPoseClipboard;

	/** The sections that existed just before the current undo or redo. */
	TArray<TWeakObjectPtr<UMovieSceneSection>> SectionsBeforeUndo;
	FDelegateHandle BeforeUndoRedoHandle;

	static const FName ViewportTabId;
	static const FName DetailsTabId;
	static const FName TimelineTabId;
	static const FName PoseLibraryTabId;
	static const FName ControlGroupsTabId;
	/** Sequencer's curve editor tab (the name Sequencer looks for). */
	static const FName SequencerCurvesTabId;

public:
	/** Epic's Preview Scene Settings panel (lighting, background, floor), opened from the viewport's preview scene menu. */
	static const FName PreviewSettingsTabId;
};
