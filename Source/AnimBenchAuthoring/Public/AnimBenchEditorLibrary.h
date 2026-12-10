// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "AnimBenchChecks.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Templates/SubclassOf.h"
#include "AnimBenchEditorLibrary.generated.h"

class UAnimBenchControlGroups;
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

/** A control of a character's Control Rig (GetRigControls). */
USTRUCT(BlueprintType)
struct FAnimBenchControlInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	FName Name;

	/** The control or other element it hangs under (None at the top). */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	FName Parent;

	/** Transform, EulerTransform, TransformNoScale, Position, Rotator, Scale, Float, Integer, Bool... */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	FString Type;

	/** True when it can be keyed on the timeline (animatable and not masked out of the rig section). */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	bool bKeyable = false;

	/** True when its shape is drawn in the viewport (an IK control is hidden while its limb is on FK, for example). */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	bool bVisible = false;

	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	bool bSelected = false;
};

/**
 * What a control gives at a frame (GetControlValues), or what to key it to (SetControlValues).
 *
 * - On a rig made for animating (CR_Mannequin_Body, Create Control Rig), Transform is where a transform control is in the rig's space:
 *   centimetres from the character's origin, Z up. Number is a channel's value (a float, an integer, a bool as 0 or 1).
 * - On the Basic FK rig, Transform is the bone's transform relative to its parent bone, and Number is a curve's value.
 */
USTRUCT(BlueprintType)
struct FAnimBenchControlValue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AnimBench")
	FName Control;

	/** For transform, position, rotator and scale controls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AnimBench")
	FTransform Transform;

	/** For float, integer and bool controls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AnimBench")
	float Number = 0.f;

	/** The control's type (read only; ignored by SetControlValues). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AnimBench")
	FString Type;
};

/** Where a bone of the character is at a frame (GetBoneTransforms). */
USTRUCT(BlueprintType)
struct FAnimBenchBoneTransform
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	FName Name;

	/** Its parent bone (None for the root). */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	FName Parent;

	/** In the mesh's space: centimetres from the character's origin, Z up (the same space as a rig's transform controls). */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	FTransform Transform;
};

/**
 * A layer of a character's Control Rig keys (GetLayers). Layer 0 is Base, the keys the rig has always had. The others are additive
 * layers on top of it: what a layer keys adds to Base, so turning a layer off takes its change away and leaves Base as it was.
 */
USTRUCT(BlueprintType)
struct FAnimBenchLayerInfo
{
	GENERATED_BODY()

	/** 0 for Base, then the layers from the top of the Layers menu down. */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	int32 Index = 0;

	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	FString Name;

	/** False when the layer is off (its keys are kept but do nothing). Base is always on. */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	bool bOn = true;

	/** True for the layer new keys go to (Key Pose, dragging a control, the tween slider, Python and agent tools). */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	bool bKeysGoHere = false;

	/** How many timeline frames have a key on this layer. */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	int32 KeyedFrames = 0;

	/** The timeline frames that have a key on this layer, in order. */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	TArray<int32> Frames;

	/**
	 * For an in-betweens layer (StartInbetweening): the key poses it is held still on, in order. Keys on it change only the frames
	 * between them. Empty for other layers.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "AnimBench")
	TArray<int32> KeyPoses;
};

/**
 * How Make Variations changes the motion (issue #32). Each variation is the animation as it is (Base alone), changed a little, on its
 * own layer: some body parts move a little earlier or later, a little more or less, and drift slightly. The same Seed gives the
 * same variations.
 */
USTRUCT(BlueprintType)
struct FAnimBenchVariationSettings
{
	GENERATED_BODY()

	/** How many variations to make, each on its own layer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variations", meta = (ClampMin = "1", ClampMax = "10", UIMin = "1", UIMax = "10"))
	int32 Count = 3;

	/** Up to how many frames a body part moves earlier or later than in the original. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variations", meta = (ClampMin = "0", ClampMax = "10", UIMin = "0", UIMax = "6"))
	float Timing = 1.5f;

	/** Up to how much bigger or smaller a body part's movement is (0.15 is 15 %). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variations", meta = (ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "0.5"))
	float Amplitude = 0.15f;

	/** Up to how many degrees a body part turns away from the original, slowly, over the animation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variations", meta = (ClampMin = "0", ClampMax = "20", UIMin = "0", UIMax = "8"))
	float Drift = 2.0f;

	/**
	 * Leave the feet where they are, so planted feet do not slide: the foot, toe and leg pole controls are left alone (on the Basic FK rig
	 * the legs and the pelvis too), and the hips go no higher than they do in the animation and only turn about the vertical, so the
	 * legs never reach further.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variations")
	bool bKeepFeet = true;

	/**
	 * Start and end on the original pose, so the variations blend in and out of other animations the same way (a hit reaction). A
	 * looping animation (Export > Loop) loops instead: its variations go round smoothly.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variations")
	bool bKeepStartAndEnd = true;

	/** A key on every this many frames of the playback range (and on its last frame). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variations", meta = (ClampMin = "1", ClampMax = "10", UIMin = "1", UIMax = "5"))
	int32 KeyEvery = 2;

	/** The same seed gives the same variations; change it for others. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variations")
	int32 Seed = 1;

	/** Only these controls (empty: every transform control except the ones that move the whole character or offset part of it, and the feet with Keep Feet). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variations", AdvancedDisplay)
	TArray<FName> Controls;
};

/** A hand or foot that Auto Pose must put somewhere (FAnimBenchAutoPoseSettings::Targets). */
USTRUCT(BlueprintType)
struct FAnimBenchAutoPoseTarget
{
	GENERATED_BODY()

	/** hand_l, hand_r, foot_l or foot_r. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Auto Pose")
	FName Part;

	/** Where it goes, in the mesh's space: centimetres from the character's origin, Z up (the same space as GetBoneTransforms). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Auto Pose")
	FVector Location = FVector::ZeroVector;
};

/** What Auto Pose does with the head. */
UENUM(BlueprintType)
enum class EAnimBenchAutoPoseHead : uint8
{
	/** Looks toward a hand that reaches far (more than most of the arm's length); otherwise keeps the face where it was looking. */
	FollowReach,
	/** Keeps the face looking where it was, level, while the body moves under it. */
	KeepLevel,
	/** Looks toward FAnimBenchAutoPoseSettings::LookAt. */
	LookAt,
	/** Leaves the neck and head controls alone. */
	Free
};

/**
 * Auto Pose (issue #32): the hands and feet are where they should be, and the rest of the body is placed to suit them. A hand or foot
 * whose IK control is on (CR_Mannequin_Body's legs, an arm switched to IK) is to be where its control is; Targets add or override
 * places. Feet on FK stay where they are.
 */
USTRUCT(BlueprintType)
struct FAnimBenchAutoPoseSettings
{
	GENERATED_BODY()

	/** Hands and feet to put somewhere else than where their IK control is (or, on FK, somewhere other than where they are). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Auto Pose")
	TArray<FAnimBenchAutoPoseTarget> Targets;

	/** Controls Auto Pose must leave as they are (the toolbar's Auto Pose keeps the selected controls). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Auto Pose")
	TArray<FName> KeepControls;

	/** Keep the body's weight over the feet that are on the ground (the hips move back when the body leans forward). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Auto Pose")
	bool bKeepBalance = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Auto Pose")
	EAnimBenchAutoPoseHead Head = EAnimBenchAutoPoseHead::FollowReach;

	/** With Head = LookAt: the point to look at, in the mesh's space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Auto Pose")
	FVector LookAt = FVector::ZeroVector;
};

/** What Auto Pose did (AutoPose). */
USTRUCT(BlueprintType)
struct FAnimBenchAutoPoseResult
{
	GENERATED_BODY()

	/** False when it could not run (Message says why). */
	UPROPERTY(BlueprintReadOnly, Category = "Auto Pose")
	bool bDone = false;

	/** The timeline frame it posed. */
	UPROPERTY(BlueprintReadOnly, Category = "Auto Pose")
	int32 Frame = 0;

	/** The controls it keyed (on the Auto-pose layer). Empty when nothing needed to change. */
	UPROPERTY(BlueprintReadOnly, Category = "Auto Pose")
	TArray<FName> KeyedControls;

	/** The hands and feet that had somewhere to be (hand_l, foot_r...), and how far each still is from it afterwards (cm), in the same order. */
	UPROPERTY(BlueprintReadOnly, Category = "Auto Pose")
	TArray<FName> Parts;

	UPROPERTY(BlueprintReadOnly, Category = "Auto Pose")
	TArray<float> Misses;

	/** How far the body's centre of mass is outside the feet on the ground afterwards (cm, seen from above); 0 when it is over them. -1 when no foot is on the ground. */
	UPROPERTY(BlueprintReadOnly, Category = "Auto Pose")
	float OffBalance = -1.f;

	/** What happened, in a sentence or two. */
	UPROPERTY(BlueprintReadOnly, Category = "Auto Pose")
	FString Message;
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
	static bool ExportToAnimSequence(UAnimBenchSequence* Sequence, UAnimSequence* Target, FName Role = NAME_None);

	/**
	 * Exports the sequence the way the Export button does, without the Save dialog: to PackageName (for example /Game/Anims/AS_Takedown),
	 * creating the Animation Sequence (and Montage, when the export settings ask for one) or replacing it. A paired animation exports one
	 * animation per character, named PackageName_<Role> (AS_Takedown_Attacker, AS_Takedown_Victim), in their shared space. The tab must be
	 * open. The export checks run first as in ExportToAnimSequence. Returns the exported animations (empty when it failed; the Output Log
	 * says why).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Export")
	static TArray<UAnimSequence*> ExportAnimations(UAnimBenchSequence* Sequence, const FString& PackageName);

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
	static bool SetPreviewMesh(UAnimBenchSequence* Sequence, USkeletalMesh* Mesh, FName Role = NAME_None);

	/**
	 * Sets the Control Rig, the same as picking it in the Details panel but without asking questions; it can be undone. Rig is a
	 * Control Rig Blueprint, its generated class, or a Control Rig asset; None means the basic FK rig. When the tab is open the Control
	 * Rig track is rebuilt (its keys are dropped). A rig that cannot be a layer is replaced by the FK rig, and so is a rig that does
	 * not fit the mesh's skeleton, unless bUseEvenIfItDoesNotFit.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character", meta = (AdvancedDisplay = "bUseEvenIfItDoesNotFit"))
	static bool SetControlRig(UAnimBenchSequence* Sequence, UObject* Rig, bool bUseEvenIfItDoesNotFit = false, FName Role = NAME_None);

	/**
	 * Basic FK rig only: shows or hides the controls of helper bones (Project Settings > AnimBench > Helper Bone Patterns), the same as
	 * the Show Helper Controls checkbox; it can be undone. Hidden controls are switched off, so those bones follow the animation
	 * underneath. When the tab is closed this only sets the property; it takes effect when the asset is opened.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static bool SetShowHelperControls(UAnimBenchSequence* Sequence, bool bShow, FName Role = NAME_None);

	/**
	 * Makes Animation the base the Control Rig layers on, the same as the Base Animation toolbar button; it can be undone. It becomes
	 * the only clip on the character's Animation track, at frame 0, and the playback range is set to its length. With the tab open,
	 * keys the rig already has keep the pose they show (keyed again over the new animation) and the playhead stays where it is. The
	 * animation has to be made for the Preview Mesh's skeleton (or a compatible one), and the asset must have been opened in its
	 * AnimBench tab at least once. Returns false and logs why when it cannot be used.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character", meta = (AdvancedDisplay = "Role"))
	static bool SetBaseAnimation(UAnimBenchSequence* Sequence, UAnimSequenceBase* Animation, FName Role = NAME_None);

	/**
	 * Removes every animation clip under the character's Control Rig, the same as Base Animation > Remove Animation Clips; keyed poses keep
	 * the pose they show. The tab must be open. Undoable. False when there is no clip.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Character")
	static bool RemoveAnimationClips(UAnimBenchSequence* Sequence, FName Role = NAME_None);

	// ---- Paired animations (issue #34). Role is a character's Role Name; None is the first character. ----

	/**
	 * Adds the second character of a paired animation, the same as Details > Add Second Character: Mesh (None: the first character's mesh)
	 * with the basic FK rig, standing in front of the first character and facing it. RoleName None: "Victim". With the tab closed it is set
	 * up when the asset opens. Undoable. False when there already is a second character.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Paired Animations")
	static bool AddSecondCharacter(UAnimBenchSequence* Sequence, USkeletalMesh* Mesh = nullptr, FName RoleName = NAME_None);

	/** Removes the second character with its tracks and keys, the same as Details > Remove Second Character. Undoable. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Paired Animations")
	static bool RemoveSecondCharacter(UAnimBenchSequence* Sequence);

	/**
	 * Where a character (not the first) stands: Location in cm from the first character (which faces +Y), Yaw in degrees from its facing
	 * (180 faces it). Its keys and clips move with it. Undoable.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Paired Animations")
	static bool SetRolePlacement(UAnimBenchSequence* Sequence, FName Role, FVector Location, float Yaw);

	/**
	 * Export > Enable Root Motion for one character's animation (the first character's is Export's own Enable Root Motion; the other export
	 * settings are shared). Undoable.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Paired Animations")
	static bool SetRoleRootMotion(UAnimBenchSequence* Sequence, FName Role, bool bEnable);

	/** Renames a character (its timeline row and exported names). Undoable. False when the name is taken. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Paired Animations")
	static bool SetRoleName(UAnimBenchSequence* Sequence, FName Role, FName NewName);

	/** The characters' role names, the first character first (one name for a one-character sequence). */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Paired Animations")
	static TArray<FName> GetRoleNames(UAnimBenchSequence* Sequence);

	/**
	 * Match to Other Character (the toolbar's Match button): keys Role's Control so it lands on the other character's Target (a control
	 * or a bone): its location, and its rotation too with bMatchRotation. On the Basic FK rig the two bones above it bend to reach (the
	 * root and the pelvis move instead); on other rigs the control is put there, so use an IK control for a hand or a foot. At the
	 * playhead, or on every frame from StartFrame to EndFrame (timeline frames) so the contact holds. The tab must be open. Undoable.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Paired Animations", meta = (AdvancedDisplay = "bMatchRotation,StartFrame,EndFrame,Role"))
	static bool MatchToOtherCharacter(UAnimBenchSequence* Sequence, FName Control, FName Target, bool bMatchRotation = false, int32 StartFrame = -1, int32 EndFrame = -1, FName Role = NAME_None);

	/** Makes a character the active one in the open tab (the toolbar's character picker). */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Paired Animations")
	static bool SetActiveRole(UAnimBenchSequence* Sequence, FName Role);

	/** The active character of the open tab (the one the toolbar tools act on). */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Paired Animations")
	static FName GetActiveRole(UAnimBenchSequence* Sequence);

	/**
	 * Keys the Control Rig at the playhead with the pose it has now, the same as the Key Pose toolbar button: with bOnlySelected the
	 * selected controls, otherwise all of them. The sequence's AnimBench tab must be open. Returns how many controls were keyed.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Keys")
	static int32 KeyPose(UAnimBenchSequence* Sequence, bool bOnlySelected = false, FName Role = NAME_None);

	/**
	 * Keys the pose the animation clips give at the playhead onto the Control Rig, then removes the clips, the same as Base Animation >
	 * Key Pose and Remove Clips: the character keeps the pose as rig keys. Rig keys on the playhead's frame are kept on top of the pose;
	 * keys on other frames are not part of it. The sequence's AnimBench tab must be open. Returns false and logs why when there is
	 * nothing to do.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Keys")
	static bool KeyPoseAndRemoveClips(UAnimBenchSequence* Sequence, FName Role = NAME_None);

	/**
	 * Keys the selected controls so they land where Animation puts them, the same as Base Animation > Match Selected to Animation:
	 * on every frame of the playback range (bWholeRange; frame N takes Animation's frame N, looping) or on the playhead's frame. The
	 * animation under the rig and the other controls stay as they are. Controls names the controls to match (for example
	 * ["foot_l_ik_ctrl", "foot_r_ik_ctrl"]); left empty, the controls selected in the tab are used. The sequence's AnimBench tab must
	 * be open. Undoable. Returns the number of controls keyed: 0 (and logs why) when there are none to match or the animation does not
	 * fit the character.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Keys", meta = (AutoCreateRefTerm = "Controls"))
	static int32 MatchSelectedToAnimation(UAnimBenchSequence* Sequence, UAnimSequenceBase* Animation, bool bWholeRange, const TArray<FName>& Controls, FName Role = NAME_None);

	/**
	 * Bakes the animation clips into rig keys on every frame of the playback range, then removes the clips, the same as Base Animation
	 * > Bake Clips to Rig Keys. The sequence's AnimBench tab must be open. Returns false and logs why when there is nothing to do.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Keys")
	static bool BakeClipsToRigKeys(UAnimBenchSequence* Sequence, FName Role = NAME_None);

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
	static int32 CopyPose(UAnimBenchSequence* Sequence, bool bOnlySelected = false, FName Role = NAME_None);

	/** Pastes the copied pose at the playhead and keys it; bMirrored swaps left and right. The tab must be open. Undoable. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose")
	static bool PastePose(UAnimBenchSequence* Sequence, bool bMirrored = false, FName Role = NAME_None);

	/** Mirrors the whole pose at the playhead (left onto right, right onto left) and keys it. The tab must be open. Undoable. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose")
	static bool MirrorPose(UAnimBenchSequence* Sequence, FName Role = NAME_None);

	/**
	 * Saves the pose at the playhead to the Pose Library (Project Settings > AnimBench > Pose Library Folder; Category is a sub-folder,
	 * may be empty), with a thumbnail from the viewport, the same as the panel's Save Pose: the selected controls with bOnlySelected,
	 * otherwise all of them. A pose of the same name is replaced with bReplace, otherwise the new one gets a numbered name. The asset is
	 * created but not saved to disk. Returns the pose asset (an AnimBench FK Pose for the Basic FK rig, a Control Rig Pose otherwise).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library", meta = (AdvancedDisplay = "bReplace"))
	static UObject* SavePoseToLibrary(UAnimBenchSequence* Sequence, const FString& Name, const FString& Category, bool bOnlySelected = false, bool bReplace = false, FName Role = NAME_None);

	/** Pastes a library pose at the playhead and keys it (mirrored when asked), the same as the panel's Paste. Undoable. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library")
	static bool ApplyLibraryPose(UAnimBenchSequence* Sequence, UObject* Pose, bool bMirrored = false, FName Role = NAME_None);

	/** Puts a library pose on the pose clipboard, so BlendPose with BlendToCopiedPose (or Paste Pose) uses it. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library")
	static bool CopyLibraryPose(UAnimBenchSequence* Sequence, UObject* Pose, FName Role = NAME_None);

	/** Selects the controls a library pose has values for. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library")
	static bool SelectLibraryPoseControls(UAnimBenchSequence* Sequence, UObject* Pose, FName Role = NAME_None);

	/** Object paths of the poses in the Pose Library (both kinds), in Category's sub-folder and below, or in the whole library when empty. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library")
	static TArray<FString> ListLibraryPoses(const FString& Category);

	/** The Pose Library folder (Project Settings > AnimBench), for example /Game/AnimBench/Poses. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose Library")
	static FString GetPoseLibraryFolder();

	// ---- Control Groups (issue #42): named groups of the rig's controls, kept in one asset per rig. The tab must be open. ----

	/** The names of the groups of the character's rig (for the Basic FK rig: of its skeleton). Empty when there are none. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Control Groups")
	static TArray<FString> GetControlGroups(UAnimBenchSequence* Sequence, FName Role = NAME_None);

	/** The control names of a group (empty when there is no such group). */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Control Groups")
	static TArray<FName> GetControlGroupControls(UAnimBenchSequence* Sequence, const FString& Group, FName Role = NAME_None);

	/**
	 * Makes a group of Controls; left empty, the controls selected in the tab. The rig's Control Groups asset is made when it has none
	 * (Project Settings > AnimBench > Control Groups Folder; not saved). Undoable. False (and logs why) when the name is taken or empty.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Control Groups", meta = (AutoCreateRefTerm = "Controls"))
	static bool CreateControlGroup(UAnimBenchSequence* Sequence, const FString& Group, const TArray<FName>& Controls, FName Role = NAME_None);

	/**
	 * Selects a group's controls, the same as clicking it in the Control Groups panel: bAdd adds them to the selection (Shift+click),
	 * bRemove takes them out of it (Ctrl+click), bMirrored uses the other side's controls (Alt+click). Returns how many of the group's
	 * controls the rig has, -1 when there is no such group.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Control Groups")
	static int32 SelectControlGroup(UAnimBenchSequence* Sequence, const FString& Group, bool bAdd = false, bool bMirrored = false, bool bRemove = false, FName Role = NAME_None);

	/** Deletes a group. Undoable. False when there is no such group. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Control Groups")
	static bool DeleteControlGroup(UAnimBenchSequence* Sequence, const FString& Group, FName Role = NAME_None);

	/**
	 * The panel's Starter Groups: makes the common groups (Root, Torso, Legs, Head, Left/Right Arm, Left/Right Fingers, Hands, Left/Right
	 * Leg, Feet) from
	 * the rig's control names. Groups already there by name are kept. Undoable. Returns how many were made, -1 when it could not run.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Control Groups")
	static int32 CreateStarterControlGroups(UAnimBenchSequence* Sequence, FName Role = NAME_None);

	/** The rig's Control Groups asset, or None when it has none yet. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Control Groups")
	static UAnimBenchControlGroups* GetControlGroupsAsset(UAnimBenchSequence* Sequence, FName Role = NAME_None);

	/** The names of the controls selected in the tab. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Control Groups")
	static TArray<FName> GetSelectedControls(UAnimBenchSequence* Sequence, FName Role = NAME_None);

	/**
	 * Blends the pose at the playhead with a tween tool and keys it, the same as the toolbar's tween slider: the selected controls, or
	 * every control when none is selected. Amount -1 to 1 is the slider's -100 % to +100 % (up to -2 / 2 overshoots). The tab must be
	 * open. Undoable. False when there is nothing to blend (no keys before and after the playhead, or nothing copied).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Pose")
	static bool BlendPose(UAnimBenchSequence* Sequence, EAnimBenchTweenTool Tool, float Amount, FName Role = NAME_None);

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

	/** The playback range (what Export bakes) in timeline frames, and the timeline's frame rate. False when Sequence is None. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Playback")
	static bool GetPlaybackRange(UAnimBenchSequence* Sequence, int32& OutStart, int32& OutEnd, float& OutFrameRate);

	/** Sets the playback range (what Export bakes) in timeline frames, from Start to End (End is at least Start + 1). Undoable. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Playback")
	static bool SetPlaybackRange(UAnimBenchSequence* Sequence, int32 Start, int32 End);

	//--------------------------------------------------------------------------------------------
	// Reading and keying single controls. These work on the character in the sequence's open tab.
	//--------------------------------------------------------------------------------------------

	/** Every control of the character's Control Rig: name, parent, type, whether it can be keyed, is shown and is selected. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Controls")
	static TArray<FAnimBenchControlInfo> GetRigControls(UAnimBenchSequence* Sequence, FName Role = NAME_None);

	/**
	 * What the rig gives Controls (empty: every keyable control) at a timeline frame (-1: the playhead's frame). The values are in the
	 * spaces SetControlValues keys (see FAnimBenchControlValue). The playhead does not move. Empty when a control is unknown (the Output Log
	 * says which).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Controls")
	static TArray<FAnimBenchControlValue> GetControlValues(UAnimBenchSequence* Sequence, const TArray<FName>& Controls, int32 Frame = -1, FName Role = NAME_None);

	/**
	 * Keys controls at a timeline frame (-1: the playhead's frame) so the rig gives the values asked for, whatever is under the rig (an
	 * animation clip, other keys). Values are in the spaces GetControlValues reads, so a value read, changed and given back keys the change.
	 * One undoable step. The playhead moves to Frame. Returns how many controls were keyed.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Controls")
	static int32 SetControlValues(UAnimBenchSequence* Sequence, const TArray<FAnimBenchControlValue>& Values, int32 Frame = -1, FName Role = NAME_None);

	/**
	 * Where the character's bones are at a timeline frame (-1: the playhead's frame), with the base animation and all keys applied: Bones
	 * (empty: every bone), each with its parent, in the mesh's space. bReferencePose: the mesh's own pose instead (no animation, no
	 * keys; Frame is ignored). The playhead does not move. Empty when a bone is unknown.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Controls")
	static TArray<FAnimBenchBoneTransform> GetBoneTransforms(UAnimBenchSequence* Sequence, const TArray<FName>& Bones, int32 Frame = -1, bool bReferencePose = false, FName Role = NAME_None);

	/** Selects controls in the tab (bAdd: adds them to the selection). Returns how many of them the rig has. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Controls")
	static int32 SelectControls(UAnimBenchSequence* Sequence, const TArray<FName>& Controls, bool bAdd = false, FName Role = NAME_None);

	/** The timeline frames with a key on any of Controls (empty: on any control of the rig), in order. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Controls")
	static TArray<int32> GetKeyedFrames(UAnimBenchSequence* Sequence, const TArray<FName>& Controls, FName Role = NAME_None);

	/** Removes the rig keys of Controls (empty: every control) on the timeline Frames. One undoable step. Returns how many keys were removed. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Controls")
	static int32 RemoveKeys(UAnimBenchSequence* Sequence, const TArray<int32>& Frames, const TArray<FName>& Controls, FName Role = NAME_None);

	//--------------------------------------------------------------------------------------------
	// Layers and variations (issue #32). Layer 0 is Base; the others add to it. The tab must be open; each change is undoable.
	//--------------------------------------------------------------------------------------------

	/** The character's layers: Base first, then the others as the Layers menu lists them. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers")
	static TArray<FAnimBenchLayerInfo> GetLayers(UAnimBenchSequence* Sequence, FName Role = NAME_None);

	/** Adds an empty layer on top (Name empty: "Layer N"); new keys go to it. Returns its index, -1 when it could not. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers")
	static int32 AddLayer(UAnimBenchSequence* Sequence, const FString& Name, FName Role = NAME_None);

	/** Deletes a layer and its keys (not Base). New keys go to Base if they went to it. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers")
	static bool RemoveLayer(UAnimBenchSequence* Sequence, int32 Layer, FName Role = NAME_None);

	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers")
	static bool RenameLayer(UAnimBenchSequence* Sequence, int32 Layer, const FString& Name, FName Role = NAME_None);

	/** Turns a layer on or off (not Base). A layer that is off keeps its keys; new keys go to Base if they went to it. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers")
	static bool SetLayerOn(UAnimBenchSequence* Sequence, int32 Layer, bool bOn, FName Role = NAME_None);

	/** Shows one layer alone on Base: it is turned on and every other layer off (0: Base alone). New keys go to it. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers")
	static bool SoloLayer(UAnimBenchSequence* Sequence, int32 Layer, FName Role = NAME_None);

	/** Makes new keys go to a layer (it is turned on). */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers")
	static bool SetKeyLayer(UAnimBenchSequence* Sequence, int32 Layer, FName Role = NAME_None);

	/**
	 * Same as Layers > Make Variations: makes Settings.Count variations of the animation (Base alone, over the playback range), each on
	 * its own new layer named Variation N, and shows the first one alone. One undoable step. Returns the new layers' indices (empty
	 * when it could not; the Output Log says why).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers")
	static TArray<int32> MakeVariations(UAnimBenchSequence* Sequence, const FAnimBenchVariationSettings& Settings, FName Role = NAME_None);

	/**
	 * Same as Layers > Export Layers: exports Base with each of Layers on its own (empty: every layer), one Animation Sequence each,
	 * named PackageName_<layer name> (/Game/Anims/AS_Idle gives AS_Idle_Variation1...). The layers are put back as they were. The
	 * export checks run first, as in ExportAnimations. Returns the exported animations (empty when it failed).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers", meta = (AutoCreateRefTerm = "Layers"))
	static TArray<UAnimSequence*> ExportLayers(UAnimBenchSequence* Sequence, const FString& PackageName, const TArray<int32>& Layers, FName Role = NAME_None);

	/**
	 * Same as Layers > Start In-betweening: adds a layer for filling the frames between the key poses from StartFrame to EndFrame (-1
	 * for both: the playback range). The key poses are the frames where a control has a key on a layer that is on, and StartFrame and
	 * EndFrame; the new layer is held still there, control by control, so what is keyed on it changes only the frames between them.
	 * New keys go to it. Name empty: "In-betweens". One undoable step. Returns the new layer's index (GetLayers gives its key poses),
	 * -1 when it could not (the Output Log says why).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers")
	static int32 StartInbetweening(UAnimBenchSequence* Sequence, int32 StartFrame = -1, int32 EndFrame = -1, const FString& Name = TEXT(""), FName Role = NAME_None);

	/**
	 * Same as Pose > Auto Pose, at Frame (-1: the playhead; the playhead moves there): places the hips, spine, clavicles, neck and head so
	 * the hands and feet are where they should be (see FAnimBenchAutoPoseSettings), with the body balanced over the feet. The change is
	 * keyed on the Auto-pose layer (made when missing), held at no change on the key poses before and after, so only this pose changes.
	 * One undoable step. Result.bDone is false when it could not run (Result.Message says why).
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers")
	static FAnimBenchAutoPoseResult AutoPose(UAnimBenchSequence* Sequence, const FAnimBenchAutoPoseSettings& Settings, int32 Frame = -1, FName Role = NAME_None);

	/** Pose > Auto Pose After Dragging (kept per user): after a hand or foot IK control is dragged in the viewport, Auto Pose runs. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Layers")
	static void SetAutoPoseAfterDragging(bool bOn);
	UFUNCTION(BlueprintPure, Category = "AnimBench|Layers")
	static bool IsAutoPoseAfterDraggingOn();

	/** The AnimBench Sequences open in an AnimBench tab. */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Scripting")
	static TArray<UAnimBenchSequence*> GetOpenSequences();

	/**
	 * The last warning AnimBench wrote to the Output Log (why a call returned false or 0), and forgets it, so the next call starts clean.
	 * Empty when there was none since the last time.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Scripting")
	static FString TakeLastWarning();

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
	static UObject* GetControlRig(UAnimBenchSequence* Sequence, FName Role = NAME_None);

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
	static int32 AddFootSyncMarkers(UAnimBenchSequence* Sequence, FName LeftFoot = NAME_None, FName RightFoot = NAME_None, FName Role = NAME_None);

	/**
	 * Same as Timing > Add Footstep Notifies at Markers: a notify of NotifyClass at each foot sync marker on the Notifies track (the markers
	 * are added first when there are none); notifies of that class added before are replaced. The tab must be open. Undoable. Returns the
	 * number added, -1 when it could not run.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Timing")
	static int32 AddFootstepNotifies(UAnimBenchSequence* Sequence, TSubclassOf<UAnimNotify> NotifyClass, FName Role = NAME_None);

	/**
	 * Same as Timing > Measure Move Speed: how fast (cm/s) and which way (degrees from forward, +90 right) the animation travels, from its
	 * root motion or its planted feet. The tab must be open. Returns false when it does not travel.
	 */
	UFUNCTION(BlueprintCallable, Category = "AnimBench|Timing")
	static bool MeasureMoveSpeed(UAnimBenchSequence* Sequence, FVector& OutVelocity, float& OutSpeed, float& OutDirection, FName Role = NAME_None);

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
