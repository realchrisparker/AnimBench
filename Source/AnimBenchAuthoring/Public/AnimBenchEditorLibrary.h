// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "AnimBenchChecks.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Templates/SubclassOf.h"
#include "AnimBenchEditorLibrary.generated.h"

class UAnimBenchSequence;
class UAnimNotify;
class UAnimSequence;
class UAnimSequenceBase;
class USkeletalMesh;

/** The tools of the tween slider on the AnimBench toolbar, in its order. */
UENUM(BlueprintType)
enum class EAnimBenchTweenTool : uint8
{
	/** Between the keys before and after the playhead: -1 is the key before, 0 halfway, 1 the key after. */
	Tween,
	/** Moves the pose at the playhead toward the key before (-1) or the key after (1). */
	BlendNeighbor,
	/** Softens the pose toward the halfway pose between the keys around it (-1) or exaggerates it away from it (1). */
	PushPull,
	/** Like Blend Neighbor, with an ease (S-curve) falloff. */
	BlendEase,
	/** Shifts the pose at the playhead toward the key before (-1) or the key after (1), keeping its shape over a range of keys. */
	MoveRelative,
	/** Evens the pose out between the keys around it (-1) or makes the change sharper (1). */
	SmoothRough,
	/** Blends toward the pose copied with Copy Pose: 1 is the copied pose, -1 moves away from it. */
	BlendToCopiedPose
};

/** What the AnimBench viewport camera follows (Camera menu > Follow). */
UENUM(BlueprintType)
enum class EAnimBenchCameraFollow : uint8
{
	/** The camera stays where you put it. */
	Off,
	/** The middle of the character's bounds. */
	Character,
	/** The root bone (at the height of the character's middle). */
	Root,
	/** A bone you pick. */
	Bone
};

/** Editor scripting access to AnimBench (Python, Blueprint utilities). */
UCLASS()
class ANIMBENCHAUTHORING_API UAnimBenchEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Bakes an AnimBench Sequence into an existing AnimSequence, the same as the Export button. The AnimBench tab for the sequence has
	 * to be open (the character lives in that tab). Returns false and logs why when it cannot export. Unless Project Settings > AnimBench >
	 * Check Before Export is off, the export checks run first: an error stops the export (each problem is logged), warnings are logged and
	 * the export goes ahead.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Export")
	static bool ExportToAnimSequence(UAnimBenchSequence* Sequence, UAnimSequence* Target);

	/**
	 * The checks Export runs first (the same as Export > Check Without Exporting): what is wrong with exporting the sequence as it is,
	 * errors first, with timeline frames. Empty when there is nothing to report. The tab must be open.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Export")
	static TArray<FAnimBenchCheckResult> CheckExport(UAnimBenchSequence* Sequence);

	/**
	 * Sets the character's mesh, the same as picking it in the Details panel, but without asking questions; it can be undone. When the
	 * tab is open and the mesh uses a different skeleton, the Control Rig track is rebuilt for it (its keys are dropped) and animation
	 * clips made for the old skeleton are removed. When the tab is closed this only sets the property; the rig is built when the asset
	 * is opened.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static bool SetPreviewMesh(UAnimBenchSequence* Sequence, USkeletalMesh* Mesh);

	/**
	 * Sets the Control Rig, the same as picking it in the Details panel but without asking questions; it can be undone. Rig is a
	 * Control Rig Blueprint, its generated class, or a Control Rig asset; None means the basic FK rig. When the tab is open the Control
	 * Rig track is rebuilt (its keys are dropped). A rig that cannot be a layer is replaced by the FK rig, and so is a rig that does
	 * not fit the mesh's skeleton, unless bUseEvenIfItDoesNotFit.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character", meta = (AdvancedDisplay = "bUseEvenIfItDoesNotFit"))
	static bool SetControlRig(UAnimBenchSequence* Sequence, UObject* Rig, bool bUseEvenIfItDoesNotFit = false);

	/**
	 * Basic FK rig only: shows or hides the controls of helper bones (Project Settings > AnimBench > Helper Bone Patterns), the same as
	 * the Show Helper Controls checkbox; it can be undone. Hidden controls are switched off, so those bones follow the animation
	 * underneath. When the tab is closed this only sets the property; it takes effect when the asset is opened.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static bool SetShowHelperControls(UAnimBenchSequence* Sequence, bool bShow);

	/**
	 * Makes Animation the base the Control Rig layers on, the same as the Base Animation toolbar button; it can be undone. It becomes
	 * the only clip on the character's Animation track, at frame 0, and the playback range is set to its length. With the tab open,
	 * keys the rig already has keep the pose they show (keyed again over the new animation) and the playhead stays where it is. The
	 * animation has to be made for the Preview Mesh's skeleton (or a compatible one), and the asset must have been opened in its
	 * AnimBench tab at least once. Returns false and logs why when it cannot be used.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static bool SetBaseAnimation(UAnimBenchSequence* Sequence, UAnimSequenceBase* Animation);

	/**
	 * Keys the Control Rig at the playhead with the pose it has now, the same as the Key Pose toolbar button: with bOnlySelected the
	 * selected controls, otherwise all of them. The sequence's AnimBench tab must be open. Returns how many controls were keyed.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Keys")
	static int32 KeyPose(UAnimBenchSequence* Sequence, bool bOnlySelected = false);

	/**
	 * Keys the character's pose at the playhead onto the Control Rig, then removes the animation clips, the same as Base Animation >
	 * Key Pose and Remove Clips: the character keeps the pose as rig keys. The sequence's AnimBench tab must be open. Returns false
	 * and logs why when there is nothing to do.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Keys")
	static bool KeyPoseAndRemoveClips(UAnimBenchSequence* Sequence);

	/**
	 * Bakes the animation clips into rig keys on every frame of the playback range, then removes the clips, the same as Base Animation
	 * > Bake Clips to Rig Keys. The sequence's AnimBench tab must be open. Returns false and logs why when there is nothing to do.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Keys")
	static bool BakeClipsToRigKeys(UAnimBenchSequence* Sequence);

	/**
	 * Creates an AnimBench Sequence next to Animation (AB_<name>), on a mesh made for its skeleton, opens it and puts Animation under
	 * the rig as its base animation, the same as Edit in AnimBench in the Content Browser. Returns the new asset (not saved), or None.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static UAnimBenchSequence* EditInAnimBench(UAnimSequenceBase* Animation);

	/**
	 * Copies the pose at the playhead to AnimBench's pose clipboard: the selected controls with bOnlySelected, otherwise all of them.
	 * The tab must be open. Returns how many controls were copied.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose")
	static int32 CopyPose(UAnimBenchSequence* Sequence, bool bOnlySelected = false);

	/** Pastes the copied pose at the playhead and keys it; bMirrored swaps left and right. The tab must be open. Undoable. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose")
	static bool PastePose(UAnimBenchSequence* Sequence, bool bMirrored = false);

	/** Mirrors the whole pose at the playhead (left onto right, right onto left) and keys it. The tab must be open. Undoable. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose")
	static bool MirrorPose(UAnimBenchSequence* Sequence);

	/**
	 * Saves the pose at the playhead to the Pose Library (Project Settings > AnimBench > Pose Library Folder; Category is a sub-folder,
	 * may be empty), with a thumbnail from the viewport, the same as the panel's Save Pose: the selected controls with bOnlySelected,
	 * otherwise all of them. A pose of the same name is replaced with bReplace, otherwise the new one gets a numbered name. The asset is
	 * created but not saved to disk. Returns the pose asset (an AnimBench FK Pose for the Basic FK rig, a Control Rig Pose otherwise).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library", meta = (AdvancedDisplay = "bReplace"))
	static UObject* SavePoseToLibrary(UAnimBenchSequence* Sequence, const FString& Name, const FString& Category, bool bOnlySelected = false, bool bReplace = false);

	/** Pastes a library pose at the playhead and keys it (mirrored when asked), the same as the panel's Paste. Undoable. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library")
	static bool ApplyLibraryPose(UAnimBenchSequence* Sequence, UObject* Pose, bool bMirrored = false);

	/** Puts a library pose on the pose clipboard, so BlendPose with BlendToCopiedPose (or Paste Pose) uses it. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library")
	static bool CopyLibraryPose(UAnimBenchSequence* Sequence, UObject* Pose);

	/** Selects the controls a library pose has values for. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library")
	static bool SelectLibraryPoseControls(UAnimBenchSequence* Sequence, UObject* Pose);

	/** Object paths of the poses in the Pose Library (both kinds), in Category's sub-folder and below, or in the whole library when empty. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library")
	static TArray<FString> ListLibraryPoses(const FString& Category);

	/** The Pose Library folder (Project Settings > AnimBench), for example /Game/AnimBench/Poses. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library")
	static FString GetPoseLibraryFolder();

	/**
	 * Blends the pose at the playhead with a tween tool and keys it, the same as the toolbar's tween slider: the selected controls, or
	 * every control when none is selected. Amount -1 to 1 is the slider's -100 % to +100 % (up to -2 / 2 overshoots). The tab must be
	 * open. Undoable. False when there is nothing to blend (no keys before and after the playhead, or nothing copied).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose")
	static bool BlendPose(UAnimBenchSequence* Sequence, EAnimBenchTweenTool Tool, float Amount);

	/** Moves the playhead of the sequence's open AnimBench tab to a timeline frame (Key Pose, Paste Pose and the onion skin use it). */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Playback")
	static bool SetCurrentFrame(UAnimBenchSequence* Sequence, int32 Frame);

	/** The playhead's timeline frame in the sequence's open AnimBench tab (0 when the tab is closed). */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Playback")
	static int32 GetCurrentFrame(UAnimBenchSequence* Sequence);

	/** Sets the playback range (the export range) to the start and end of the animation clips. Undoable. False when there is none. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Playback")
	static bool FitPlaybackRangeToClips(UAnimBenchSequence* Sequence);

	/** Sets the playback range (the export range) from the first key to the last. Undoable. False when there are no keys. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Playback")
	static bool FitPlaybackRangeToKeys(UAnimBenchSequence* Sequence);

	/**
	 * Onion skin settings of the AnimBench viewport (kept per user, for every AnimBench Sequence), the same as the Onion Skin toolbar
	 * menu: on or off, how many ghosts before and after the playhead, and the frames between them.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static void SetOnionSkin(bool bShow, int32 GhostsBefore = 2, int32 GhostsAfter = 2, int32 FramesBetween = 5);

	/** Shows or hides the trajectories of the selected controls in the AnimBench viewport (kept per user). */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static void SetTrajectories(bool bShow);

	/** How many onion skin ghosts the sequence's open tab shows, and how many trajectory points it draws. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static void GetViewAidCounts(UAnimBenchSequence* Sequence, int32& OutGhosts, int32& OutTrajectoryPoints);

	/**
	 * What the AnimBench viewport camera follows (kept per user), the same as Camera menu > Follow: the camera moves with it, so a
	 * character that travels stays in view. Bone is the bone to follow with EAnimBenchCameraFollow::Bone.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static void SetCameraFollow(EAnimBenchCameraFollow Mode, FName Bone = NAME_None);

	/** Shows or hides the see-through copy of the character in its reference pose (kept per user), the same as Show > Reference Pose. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static void SetShowReferencePose(bool bShow);

	/** True when the sequence's open tab shows the reference pose copy. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static bool IsReferencePoseShown(UAnimBenchSequence* Sequence);

	/**
	 * Moves the viewport floor to Height (cm), the same as Preview Scene > Floor Height. Saved with the asset; it only changes the
	 * view. Works with the tab closed too (used when it opens).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static bool SetPreviewFloorHeight(UAnimBenchSequence* Sequence, float Height);

	/** The height (cm) of the floor in the sequence's open tab, or the saved Floor Height when the tab is closed. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static float GetPreviewFloorHeight(UAnimBenchSequence* Sequence);

	/**
	 * Saves the viewport's camera with the asset, the same as Camera > Save Camera as Default: the tab opens with this view. The tab
	 * must be open and its viewport in Perspective.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static bool SavePreviewCamera(UAnimBenchSequence* Sequence);

	/** Forgets the saved camera (Camera > Clear Default Camera): the tab frames the character when it opens. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static bool ClearPreviewCamera(UAnimBenchSequence* Sequence);

	/** Where the camera of the sequence's open tab is and where it looks. False when the tab is closed. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static bool GetViewportCamera(UAnimBenchSequence* Sequence, FVector& OutLocation, FRotator& OutRotation);

	/** Moves the camera of the sequence's open tab. False when the tab is closed. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|View")
	static bool SetViewportCamera(UAnimBenchSequence* Sequence, FVector Location, FRotator Rotation);

	/** The Control Rig the sequence uses (a class or a Control Rig asset), or None for the basic FK rig. Loads it if needed. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static UObject* GetControlRig(UAnimBenchSequence* Sequence);

	/**
	 * Object paths of the Control Rigs in the project that can be a layer, as listed by the Control Rig picker in the Details panel.
	 * With bOnlyMadeForMesh, only the ones made for the mesh's skeleton (the picker's first list).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static TArray<FString> FindControlRigs(USkeletalMesh* Mesh, bool bOnlyMadeForMesh = true);

	/**
	 * Same as Create Control Rig (Details > Character, or right-click a skeleton or skeletal mesh > AnimBench): builds a Control Rig for a
	 * skeletal mesh or skeleton (a skeleton uses its preview mesh, else a mesh made with it). The rig has an FK control per posable bone,
	 * IK for the arms and legs it finds, and a Backwards Solve, so it works as AnimBench's layer. ObjectPath empty means CR_<skeleton name>
	 * next to the skeleton; an existing Control Rig at the path is rebuilt in place. Not saved. Returns the rig (put it on a sequence with
	 * set_control_rig), or None; the Output Log says why.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static UObject* CreateControlRig(UObject* MeshOrSkeleton, const FString& ObjectPath = TEXT(""));

	/**
	 * Same as Timing > Add Foot Sync Markers: finds where the feet plant in the animation (clips plus keys) and puts LeftFootDown /
	 * RightFootDown markers on the Sync Markers track, replacing the ones added before. LeftFoot / RightFoot empty means the skeleton's
	 * foot bones (Project Settings > AnimBench > Foot Tools, else foot_l / foot_r). The tab must be open. Undoable. Returns the number of
	 * markers added, -1 when it could not run (the Output Log says why).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Timing")
	static int32 AddFootSyncMarkers(UAnimBenchSequence* Sequence, FName LeftFoot = NAME_None, FName RightFoot = NAME_None);

	/**
	 * Same as Timing > Add Footstep Notifies at Markers: a notify of NotifyClass at each foot sync marker on the Notifies track (the markers
	 * are added first when there are none); notifies of that class added before are replaced. The tab must be open. Undoable. Returns the
	 * number added, -1 when it could not run.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Timing")
	static int32 AddFootstepNotifies(UAnimBenchSequence* Sequence, TSubclassOf<UAnimNotify> NotifyClass);

	/**
	 * Same as Timing > Measure Move Speed: how fast (cm/s) and which way (degrees from forward, +90 right) the animation travels, from its
	 * root motion or its planted feet. The tab must be open. Returns false when it does not travel.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Timing")
	static bool MeasureMoveSpeed(UAnimBenchSequence* Sequence, FVector& OutVelocity, float& OutSpeed, float& OutDirection);

	/**
	 * Adds a mesh (static or skeletal) shown on the character's socket or bone AttachTo in the viewport, the same as an entry in Details >
	 * Preview Attachments. Only for the view; works with the tab closed too. Undoable. False when the mesh is not a static or skeletal mesh.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Preview Attachments")
	static bool AddPreviewAttachment(UAnimBenchSequence* Sequence, UObject* Mesh, FName AttachTo, FVector Location = FVector::ZeroVector,
		FRotator Rotation = FRotator::ZeroRotator, FVector Scale = FVector(1.0, 1.0, 1.0));

	/** Removes every entry of Details > Preview Attachments (the Skeleton editor's preview assets stay). Undoable. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Preview Attachments")
	static void ClearPreviewAttachments(UAnimBenchSequence* Sequence);

	/** What the open tab shows on the character now, as "Asset@Socket": its Preview Attachments and the skeleton's preview assets. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Preview Attachments")
	static TArray<FString> GetShownPreviewAttachments(UAnimBenchSequence* Sequence);
};
