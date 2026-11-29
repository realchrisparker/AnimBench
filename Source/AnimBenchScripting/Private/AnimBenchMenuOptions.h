// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "AnimBenchAnimSequenceLibrary.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Engine/EngineTypes.h"
#include "Templates/SubclassOf.h"
#include "UObject/Object.h"
#include "AnimBenchMenuOptions.generated.h"

class USkeleton;

/** Choices of Content Browser > AnimBench > Add Footstep Notifies at Markers. */
UCLASS(Transient)
class UAnimBenchFootstepOptions : public UObject
{
	GENERATED_BODY()

public:
	/** The notify to put at each foot plant, for example your footstep Blueprint (it plays the sound and effect). */
	UPROPERTY(EditAnywhere, Category = "Footsteps", meta = (AllowAbstract = "false"))
	TSubclassOf<UAnimNotify> NotifyClass;

	/** The notify track they go on. Its notifies are replaced, so running it again does not double them. */
	UPROPERTY(EditAnywhere, Category = "Footsteps")
	FName TrackName = TEXT("Footsteps");

	/** Add the LeftFootDown / RightFootDown sync markers first to clips that have none. */
	UPROPERTY(EditAnywhere, Category = "Footsteps")
	bool bAddMarkersWhereMissing = true;
};

/** Choices of Content Browser > AnimBench > Create Locomotion Blend Space. */
UCLASS(Transient)
class UAnimBenchLocomotionBlendSpaceOptions : public UObject
{
	GENERATED_BODY()

public:
	/** Name of the new Blend Space. */
	UPROPERTY(EditAnywhere, Category = "Blend Space")
	FString Name;

	/** Folder for the new Blend Space. */
	UPROPERTY(EditAnywhere, Category = "Blend Space", meta = (ContentDir))
	FDirectoryPath Folder;

	/** Directions are rounded to steps of this many degrees (45 for eight directions, 90 for four). */
	UPROPERTY(EditAnywhere, Category = "Blend Space", meta = (ClampMin = "5", ClampMax = "180"))
	float DirectionStep = 45.f;

	/** Clips slower than this (cm/s) count as standing still: the first one becomes the idle at the centre, the others are left out. */
	UPROPERTY(EditAnywhere, Category = "Blend Space", meta = (ClampMin = "0"))
	float MinSpeed = 10.f;
};

/** Choices of Content Browser > AnimBench > Sequence Settings. */
UCLASS(Transient)
class UAnimBenchSequenceSettingsOptions : public UObject
{
	GENERATED_BODY()

public:
	/** Tick a setting to write it to every selected animation; settings left unticked are not changed. */
	UPROPERTY(EditAnywhere, Category = "Settings", meta = (ShowOnlyInnerProperties))
	FAnimBenchAnimSequenceSettings Settings;
};

/** One notify name whose class is missing, and what to replace it with. */
USTRUCT()
struct FAnimBenchNotifyFix
{
	GENERATED_BODY()

	/** The name the notifies kept (often the missing Blueprint's class name). */
	UPROPERTY(VisibleAnywhere, Category = "Fix")
	FName NotifyName;

	/** How many notifies have this name, across the selection. */
	UPROPERTY(VisibleAnywhere, Category = "Fix")
	int32 Count = 0;

	/** They have a length, so they were notify states. */
	UPROPERTY(VisibleAnywhere, Category = "Fix")
	bool bHasLength = false;

	/** The notify state class to give them. Leave empty to leave them as they are. */
	UPROPERTY(EditAnywhere, Category = "Fix", meta = (EditCondition = "bHasLength", EditConditionHides))
	TSubclassOf<UAnimNotifyState> NotifyStateClass;

	/** The notify class to give them. Leave empty to leave them as they are. */
	UPROPERTY(EditAnywhere, Category = "Fix", meta = (EditCondition = "!bHasLength", EditConditionHides))
	TSubclassOf<UAnimNotify> NotifyClass;
};

/** Choices of Content Browser > AnimBench > Fix Missing Notifies. */
UCLASS(Transient)
class UAnimBenchFixNotifiesOptions : public UObject
{
	GENERATED_BODY()

public:
	/** Each notify name whose class is missing. Pick a class for the ones to fix. */
	UPROPERTY(EditAnywhere, EditFixedSize, Category = "Missing Notifies")
	TArray<FAnimBenchNotifyFix> Fixes;
};

/** A blend space axis, for Rescale Axis. */
UENUM()
enum class EAnimBenchBlendSpaceAxis : uint8
{
	/** Axis 0. */
	Horizontal,
	/** Axis 1 (not on a Blend Space 1D). */
	Vertical
};

/** Choices of Content Browser > AnimBench > Rescale Axis. */
UCLASS(Transient)
class UAnimBenchRescaleAxisOptions : public UObject
{
	GENERATED_BODY()

public:
	/** The axis to rescale. */
	UPROPERTY(EditAnywhere, Category = "Axis")
	EAnimBenchBlendSpaceAxis Axis = EAnimBenchBlendSpaceAxis::Vertical;

	/** The new lowest value. */
	UPROPERTY(EditAnywhere, Category = "Axis")
	float Min = 0.f;

	/** The new highest value. */
	UPROPERTY(EditAnywhere, Category = "Axis")
	float Max = 100.f;
};

/** Choices of Content Browser > AnimBench > Copy Blend Profiles From. */
UCLASS(Transient)
class UAnimBenchCopyBlendProfilesOptions : public UObject
{
	GENERATED_BODY()

public:
	/** The skeleton whose blend profiles (and blend masks) are copied onto the selected ones. */
	UPROPERTY(EditAnywhere, Category = "Copy")
	TObjectPtr<USkeleton> Source;
};

/** Choices of Content Browser > folder > AnimBench > Check Animations. */
UCLASS(Transient)
class UAnimBenchCheckFolderOptions : public UObject
{
	GENERATED_BODY()

public:
	/** The skeleton every animation in the folder should use. Leave it empty to skip that check. */
	UPROPERTY(EditAnywhere, Category = "Check")
	TObjectPtr<USkeleton> ExpectedSkeleton;

	/** Check the sub-folders too. */
	UPROPERTY(EditAnywhere, Category = "Check")
	bool bIncludeSubfolders = true;
};
