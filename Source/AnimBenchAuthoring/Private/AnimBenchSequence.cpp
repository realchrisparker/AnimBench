// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchSequence.h"
#include "AnimBenchTimingTracks.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetData.h"
#include "Channels/MovieSceneChannel.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/Actor.h"
#include "MovieScene.h"
#include "Sections/MovieSceneSkeletalAnimationSection.h"
#include "Sequencer/MovieSceneControlRigParameterTrack.h"
#include "Tracks/MovieScene3DTransformTrack.h"
#include "Tracks/MovieSceneSkeletalAnimationTrack.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchSequence)

UAnimBenchSequence::UAnimBenchSequence(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UAnimBenchSequence::Initialize()
{
	if (MovieScene)
	{
		return;
	}

	MovieScene = NewObject<UMovieScene>(this, NAME_None, RF_Transactional);

	// Animation is authored in whole frames: 30 fps display, frame locked, two seconds to start with.
	const FFrameRate DisplayRate(30, 1);
	const FFrameRate TickResolution(24000, 1);
	MovieScene->SetDisplayRate(DisplayRate);
	MovieScene->SetTickResolutionDirectly(TickResolution);
	MovieScene->SetEvaluationType(EMovieSceneEvaluationType::FrameLocked);

	const int32 DefaultLengthInFrames = 60;
	const FFrameNumber EndFrame = FFrameRate::TransformTime(FFrameTime(DefaultLengthInFrames), DisplayRate, TickResolution).FloorToFrame();
	MovieScene->SetPlaybackRange(TRange<FFrameNumber>(FFrameNumber(0), EndFrame));
	MovieScene->SetWorkingRange(-0.5f, 2.5f);
	MovieScene->SetViewRange(-0.5f, 2.5f);
}

void UAnimBenchSequence::PostLoad()
{
	Super::PostLoad();

	if (!ControlRigClass_DEPRECATED.IsNull())
	{
		if (!ControlRig.IsValid())
		{
			ControlRig = FControlRigAssetSoftReference(ControlRigClass_DEPRECATED);
		}
		ControlRigClass_DEPRECATED.Reset();
	}
}

TArray<FString> UAnimBenchSequence::GetAttachPointOptions() const
{
	TArray<FString> Options;
	USkeletalMesh* Mesh = PreviewMesh.LoadSynchronous();
	if (!Mesh)
	{
		return Options;
	}

	// Sockets first (the mesh's own, then the skeleton's), since props usually go on one; then every bone.
	for (int32 Index = 0; Index < Mesh->NumSockets(); ++Index)
	{
		if (const USkeletalMeshSocket* Socket = Mesh->GetSocketByIndex(Index))
		{
			Options.AddUnique(Socket->SocketName.ToString());
		}
	}

	const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
	for (int32 Index = 0; Index < RefSkeleton.GetNum(); ++Index)
	{
		Options.AddUnique(RefSkeleton.GetBoneName(Index).ToString());
	}
	return Options;
}

TArray<FString> UAnimBenchSequence::GetMontageSlotOptions() const
{
	TArray<FString> Options;
	const USkeletalMesh* Mesh = PreviewMesh.LoadSynchronous();
	if (const USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr)
	{
		for (const FAnimSlotGroup& Group : Skeleton->GetSlotGroups())
		{
			for (const FName& Slot : Group.SlotNames)
			{
				Options.AddUnique(Slot.ToString());
			}
		}
	}
	Options.AddUnique(FAnimSlotGroup::DefaultSlotName.ToString());
	return Options;
}

FName UAnimBenchSequence::GetRoleName(int32 Role) const
{
	if (Role > 0 && OtherRoles.IsValidIndex(Role - 1))
	{
		return OtherRoles[Role - 1].RoleName.IsNone() ? FName(*FString::Printf(TEXT("Role%d"), Role + 1)) : OtherRoles[Role - 1].RoleName;
	}
	return FirstRoleName.IsNone() ? FName(TEXT("Attacker")) : FirstRoleName;
}

TSoftObjectPtr<USkeletalMesh>& UAnimBenchSequence::RoleMesh(int32 Role)
{
	return Role > 0 && OtherRoles.IsValidIndex(Role - 1) ? OtherRoles[Role - 1].PreviewMesh : PreviewMesh;
}

const TSoftObjectPtr<USkeletalMesh>& UAnimBenchSequence::RoleMesh(int32 Role) const
{
	return Role > 0 && OtherRoles.IsValidIndex(Role - 1) ? OtherRoles[Role - 1].PreviewMesh : PreviewMesh;
}

FControlRigAssetSoftReference& UAnimBenchSequence::RoleControlRig(int32 Role)
{
	return Role > 0 && OtherRoles.IsValidIndex(Role - 1) ? OtherRoles[Role - 1].ControlRig : ControlRig;
}

const FControlRigAssetSoftReference& UAnimBenchSequence::RoleControlRig(int32 Role) const
{
	return Role > 0 && OtherRoles.IsValidIndex(Role - 1) ? OtherRoles[Role - 1].ControlRig : ControlRig;
}

bool& UAnimBenchSequence::RoleShowHelperControls(int32 Role)
{
	return Role > 0 && OtherRoles.IsValidIndex(Role - 1) ? OtherRoles[Role - 1].bShowHelperControls : bShowHelperControls;
}

TSoftObjectPtr<USkeleton>& UAnimBenchSequence::RoleRigSkeleton(int32 Role)
{
	return Role > 0 && OtherRoles.IsValidIndex(Role - 1) ? OtherRoles[Role - 1].RigSkeleton : RigSkeleton;
}

FGuid& UAnimBenchSequence::RoleBindingId(int32 Role)
{
	return Role > 0 && OtherRoles.IsValidIndex(Role - 1) ? OtherRoles[Role - 1].BindingId : CharacterBindingId;
}

const FGuid& UAnimBenchSequence::RoleBindingId(int32 Role) const
{
	return Role > 0 && OtherRoles.IsValidIndex(Role - 1) ? OtherRoles[Role - 1].BindingId : CharacterBindingId;
}

FTransform UAnimBenchSequence::GetRolePlacement(int32 Role) const
{
	return Role > 0 && OtherRoles.IsValidIndex(Role - 1) ? OtherRoles[Role - 1].GetPlacement() : FTransform::Identity;
}

bool UAnimBenchSequence::GetRoleEnableRootMotion(int32 Role) const
{
	return Role > 0 && OtherRoles.IsValidIndex(Role - 1) ? OtherRoles[Role - 1].bEnableRootMotion : ExportSettings.bEnableRootMotion;
}

int32 UAnimBenchSequence::FindRoleByBinding(const FGuid& BindingId) const
{
	for (int32 Role = 0; BindingId.IsValid() && Role < GetNumRoles(); ++Role)
	{
		if (RoleBindingId(Role) == BindingId)
		{
			return Role;
		}
	}
	return INDEX_NONE;
}

int32 UAnimBenchSequence::FindRoleByName(FName RoleName) const
{
	if (RoleName.IsNone())
	{
		return 0;
	}
	for (int32 Role = 0; Role < GetNumRoles(); ++Role)
	{
		if (GetRoleName(Role).IsEqual(RoleName, ENameCase::IgnoreCase))
		{
			return Role;
		}
	}
	return INDEX_NONE;
}

void UAnimBenchSequence::ApplyClipPlacement(int32 Role, bool bPlaced)
{
	UMovieSceneSkeletalAnimationTrack* Track = MovieScene && IsValidRole(Role) ? MovieScene->FindTrack<UMovieSceneSkeletalAnimationTrack>(RoleBindingId(Role)) : nullptr;
	if (!Track)
	{
		return;
	}

	// Any offset puts the clips on Sequencer's root motion path, which plays their root travel even when the animation has Force Root
	// Lock on. In a pair both characters must play their clips that way, so the first character gets an offset too small to see.
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	if (IsPaired())
	{
		const FTransform Placement = bPlaced ? GetRolePlacement(Role) : FTransform::Identity;
		Location = Placement.GetLocation();
		Rotation = Placement.Rotator();
		if (Location.IsNearlyZero(UE_KINDA_SMALL_NUMBER) && Rotation.IsNearlyZero(UE_KINDA_SMALL_NUMBER))
		{
			Location = FVector(0.0, 0.0, 0.001);
		}
	}

	bool bChanged = false;
	for (UMovieSceneSection* Section : Track->GetAllSections())
	{
		UMovieSceneSkeletalAnimationSection* Clip = Cast<UMovieSceneSkeletalAnimationSection>(Section);
		if (Clip && (!Clip->StartLocationOffset.Equals(Location, 1e-4) || !Clip->StartRotationOffset.Equals(Rotation, 1e-4)))
		{
			Clip->Modify();
			Clip->StartLocationOffset = Location;
			Clip->StartRotationOffset = Rotation;
			bChanged = true;
		}
	}
	if (bChanged)
	{
		Track->SetRootMotionsDirty();
	}
}

bool UAnimBenchSequence::CanUseAsBaseAnimation(const FAssetData& Animation, int32 Role) const
{
	const UClass* Class = Animation.GetClass();
	if (!Class || !Class->IsChildOf(UAnimSequenceBase::StaticClass()) || Class->IsChildOf(UAnimMontage::StaticClass()))
	{
		return false;
	}

	// Mesh-space additive animations cannot play on their own (Sequencer's Animation track leaves them out too).
	const FString AdditiveType = Animation.GetTagValueRef<FString>(GET_MEMBER_NAME_CHECKED(UAnimSequence, AdditiveAnimType));
	if (!AdditiveType.IsEmpty() && StaticEnum<EAdditiveAnimationType>()->GetValueByName(*AdditiveType) == AAT_RotationOffsetMeshSpace)
	{
		return false;
	}

	const USkeletalMesh* Mesh = RoleMesh(Role).LoadSynchronous();
	const USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
	return Skeleton && Skeleton->IsCompatibleForEditor(Animation);
}

UMovieSceneSection* UAnimBenchSequence::SetBaseAnimation(UAnimSequenceBase* Animation, FText& OutError, int32 Role)
{
	if (!Animation)
	{
		OutError = NSLOCTEXT("AnimBenchSequence", "NoAnimation", "No animation was given.");
		return nullptr;
	}
	if (!IsValidRole(Role))
	{
		OutError = FText::Format(NSLOCTEXT("AnimBenchSequence", "NoRole", "There is no character {0}."), Role);
		return nullptr;
	}
	const FGuid BindingId = RoleBindingId(Role);
	if (!MovieScene || !BindingId.IsValid() || !MovieScene->FindBinding(BindingId))
	{
		OutError = NSLOCTEXT("AnimBenchSequence", "NoCharacter", "The character has not been set up yet: open the asset in its AnimBench tab once.");
		return nullptr;
	}
	if (!CanUseAsBaseAnimation(FAssetData(Animation), Role))
	{
		OutError = FText::Format(NSLOCTEXT("AnimBenchSequence", "DoesNotFit", "{0} cannot be used: it is not made for the Preview Mesh's skeleton, or it is a Montage or a mesh-space additive animation."), FText::FromString(Animation->GetName()));
		return nullptr;
	}

	Modify();
	MovieScene->Modify();

	UMovieSceneSkeletalAnimationTrack* Track = MovieScene->FindTrack<UMovieSceneSkeletalAnimationTrack>(BindingId);
	if (!Track)
	{
		Track = MovieScene->AddTrack<UMovieSceneSkeletalAnimationTrack>(BindingId);
	}
	Track->Modify();
	for (UMovieSceneSection* Old : TArray<UMovieSceneSection*>(Track->GetAllSections()))
	{
		Track->RemoveSection(*Old);
	}

	UMovieSceneSection* Clip = Track->AddNewAnimationOnRow(FFrameNumber(0), Animation, 0);
	if (!Clip || !Clip->HasEndFrame())
	{
		OutError = NSLOCTEXT("AnimBenchSequence", "AddFailed", "The animation clip could not be added.");
		return Clip;
	}

	ApplyClipPlacement(Role);

	// The playback range (what Export bakes) ends with the clip, on the nearest whole frame of the timeline. In a pair it ends with the
	// longest of the characters' clips (one range for both).
	const FFrameRate TickResolution = MovieScene->GetTickResolution();
	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	FFrameNumber ClipEnd = Clip->GetExclusiveEndFrame();
	for (int32 Other = 0; Other < GetNumRoles(); ++Other)
	{
		const UMovieSceneSkeletalAnimationTrack* OtherTrack = Other == Role ? nullptr : MovieScene->FindTrack<UMovieSceneSkeletalAnimationTrack>(RoleBindingId(Other));
		for (const UMovieSceneSection* OtherClip : OtherTrack ? OtherTrack->GetAllSections() : TArray<UMovieSceneSection*>())
		{
			if (OtherClip->HasEndFrame())
			{
				ClipEnd = FMath::Max(ClipEnd, OtherClip->GetExclusiveEndFrame());
			}
		}
	}
	const FFrameNumber EndInFrames = FFrameRate::TransformTime(FFrameTime(ClipEnd), TickResolution, DisplayRate).RoundToFrame();
	const FFrameNumber End = FMath::Max(FFrameRate::TransformTime(FFrameTime(FMath::Max(EndInFrames, FFrameNumber(1))), DisplayRate, TickResolution).RoundToFrame(), FFrameNumber(1));
	MovieScene->SetPlaybackRange(TRange<FFrameNumber>(FFrameNumber(0), End));

	const double Seconds = TickResolution.AsSeconds(FFrameTime(End));
	const double Margin = FMath::Max(0.25, Seconds * 0.25);
	MovieScene->SetWorkingRange(-Margin, Seconds + Margin);
	MovieScene->SetViewRange(-Margin, Seconds + Margin);
	return Clip;
}

void UAnimBenchSequence::GetPlaybackFrames(int32& OutStart, int32& OutEnd) const
{
	OutStart = OutEnd = 0;
	if (!MovieScene)
	{
		return;
	}
	const TRange<FFrameNumber> Range = MovieScene->GetPlaybackRange();
	const FFrameRate TickResolution = MovieScene->GetTickResolution();
	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	OutStart = FFrameRate::TransformTime(FFrameTime(Range.GetLowerBoundValue()), TickResolution, DisplayRate).RoundToFrame().Value;
	OutEnd = FFrameRate::TransformTime(FFrameTime(Range.GetUpperBoundValue()), TickResolution, DisplayRate).RoundToFrame().Value;
}

void UAnimBenchSequence::SetPlaybackFrames(int32 Start, int32 End)
{
	if (!MovieScene)
	{
		return;
	}
	End = FMath::Max(End, Start + 1);
	const FFrameRate TickResolution = MovieScene->GetTickResolution();
	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	const FFrameNumber StartTick = FFrameRate::TransformTime(FFrameTime(Start), DisplayRate, TickResolution).RoundToFrame();
	const FFrameNumber EndTick = FFrameRate::TransformTime(FFrameTime(End), DisplayRate, TickResolution).RoundToFrame();
	MovieScene->Modify();
	MovieScene->SetPlaybackRange(TRange<FFrameNumber>(StartTick, EndTick));
}

bool UAnimBenchSequence::FitPlaybackRangeToClips()
{
	TOptional<TRange<FFrameNumber>> Union;
	for (int32 Role = 0; MovieScene && Role < GetNumRoles(); ++Role)
	{
		UMovieSceneSkeletalAnimationTrack* Track = MovieScene->FindTrack<UMovieSceneSkeletalAnimationTrack>(RoleBindingId(Role));
		for (const UMovieSceneSection* Clip : Track ? Track->GetAllSections() : TArray<UMovieSceneSection*>())
		{
			if (Clip->HasStartFrame() && Clip->HasEndFrame())
			{
				Union = Union.IsSet() ? TRange<FFrameNumber>::Hull(Union.GetValue(), Clip->GetRange()) : Clip->GetRange();
			}
		}
	}
	if (!Union.IsSet())
	{
		return false;
	}
	MovieScene->Modify();
	MovieScene->SetPlaybackRange(TRange<FFrameNumber>(Union->GetLowerBoundValue(), Union->GetUpperBoundValue()));
	// Clips can start or end between timeline frames; put the range on whole frames.
	int32 Start = 0, End = 0;
	GetPlaybackFrames(Start, End);
	SetPlaybackFrames(Start, End);
	return true;
}

bool UAnimBenchSequence::FitPlaybackRangeToKeys()
{
	TArray<UMovieSceneTrack*> Tracks;
	for (int32 Role = 0; MovieScene && Role < GetNumRoles(); ++Role)
	{
		if (const FMovieSceneBinding* Binding = MovieScene->FindBinding(RoleBindingId(Role)))
		{
			Tracks.Append(Binding->GetTracks());
		}
	}
	TOptional<FFrameNumber> First, Last;
	for (const UMovieSceneTrack* Track : Tracks)
	{
		if (Track->IsA<UMovieSceneSkeletalAnimationTrack>())
		{
			continue; // clips are not keys; Fit to Clips covers them
		}
		for (UMovieSceneSection* Section : Track->GetAllSections())
		{
			for (const FMovieSceneChannelEntry& Entry : Section->GetChannelProxy().GetAllEntries())
			{
				for (FMovieSceneChannel* Channel : Entry.GetChannels())
				{
					TArray<FFrameNumber> Times;
					if (Channel)
					{
						Channel->GetKeys(TRange<FFrameNumber>::All(), &Times, nullptr);
					}
					for (const FFrameNumber& Time : Times)
					{
						First = First.IsSet() ? FMath::Min(First.GetValue(), Time) : Time;
						Last = Last.IsSet() ? FMath::Max(Last.GetValue(), Time) : Time;
					}
				}
			}
		}
	}
	if (!First.IsSet())
	{
		return false;
	}
	const FFrameRate TickResolution = MovieScene->GetTickResolution();
	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	const int32 StartFrame = FFrameRate::TransformTime(FFrameTime(First.GetValue()), TickResolution, DisplayRate).FloorToFrame().Value;
	const int32 EndFrame = FFrameRate::TransformTime(FFrameTime(Last.GetValue()), TickResolution, DisplayRate).CeilToFrame().Value;
	SetPlaybackFrames(StartFrame, EndFrame);
	return true;
}

void UAnimBenchSequence::SetPreviewCharacter(int32 Role, AActor* InCharacter)
{
	if (Role < 0)
	{
		return;
	}
	if (!PreviewCharacters.IsValidIndex(Role))
	{
		PreviewCharacters.SetNum(Role + 1);
	}
	PreviewCharacters[Role] = InCharacter;
}

void UAnimBenchSequence::BindPossessableObject(const FGuid& ObjectId, UObject& PossessedObject, UObject* Context)
{
	// The only bindings are the preview characters, which the editor creates and tracks itself.
}

bool UAnimBenchSequence::CanPossessObject(UObject& Object, UObject* InPlaybackContext) const
{
	// Nothing from a level can be added to this sequence.
	return false;
}

void UAnimBenchSequence::LocateBoundObjects(const FGuid& ObjectId, UObject* Context, TArray<UObject*, TInlineAllocator<1>>& OutObjects) const
{
	if (AActor* Character = GetPreviewCharacter(FindRoleByBinding(ObjectId)))
	{
		OutObjects.Add(Character);
	}
}

UMovieScene* UAnimBenchSequence::GetMovieScene() const
{
	return MovieScene;
}

UObject* UAnimBenchSequence::GetParentObject(UObject* Object) const
{
	return nullptr;
}

void UAnimBenchSequence::UnbindPossessableObjects(const FGuid& ObjectId)
{
	const int32 Role = FindRoleByBinding(ObjectId);
	if (PreviewCharacters.IsValidIndex(Role))
	{
		PreviewCharacters[Role].Reset();
	}
}

void UAnimBenchSequence::UnbindObjects(const FGuid& ObjectId, const TArray<UObject*>& InObjects, UObject* Context)
{
	UnbindPossessableObjects(ObjectId);
}

void UAnimBenchSequence::UnbindInvalidObjects(const FGuid& ObjectId, UObject* Context)
{
	const int32 Role = FindRoleByBinding(ObjectId);
	if (PreviewCharacters.IsValidIndex(Role) && !PreviewCharacters[Role].IsValid())
	{
		PreviewCharacters[Role].Reset();
	}
}

ETrackSupport UAnimBenchSequence::IsTrackSupportedImpl(TSubclassOf<UMovieSceneTrack> InTrackClass) const
{
	// Only the tracks that matter for character animation: Control Rig, an existing animation to build on, and root transform.
	if (InTrackClass == UMovieSceneControlRigParameterTrack::StaticClass()
		|| InTrackClass == UMovieSceneSkeletalAnimationTrack::StaticClass()
		|| InTrackClass == UMovieScene3DTransformTrack::StaticClass()
		|| InTrackClass == UAnimBenchNotifyTrack::StaticClass()
		|| InTrackClass == UAnimBenchSyncMarkerTrack::StaticClass()
		|| InTrackClass == UAnimBenchMontageSectionTrack::StaticClass())
	{
		return ETrackSupport::Supported;
	}

	return ETrackSupport::NotSupported;
}
