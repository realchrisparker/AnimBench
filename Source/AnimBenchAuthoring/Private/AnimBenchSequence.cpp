// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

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

bool UAnimBenchSequence::CanUseAsBaseAnimation(const FAssetData& Animation) const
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

	const USkeletalMesh* Mesh = PreviewMesh.LoadSynchronous();
	const USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
	return Skeleton && Skeleton->IsCompatibleForEditor(Animation);
}

UMovieSceneSection* UAnimBenchSequence::SetBaseAnimation(UAnimSequenceBase* Animation, FText& OutError)
{
	if (!Animation)
	{
		OutError = NSLOCTEXT("AnimBenchSequence", "NoAnimation", "No animation was given.");
		return nullptr;
	}
	if (!MovieScene || !CharacterBindingId.IsValid() || !MovieScene->FindBinding(CharacterBindingId))
	{
		OutError = NSLOCTEXT("AnimBenchSequence", "NoCharacter", "The character has not been set up yet: open the asset in its AnimBench tab once.");
		return nullptr;
	}
	if (!CanUseAsBaseAnimation(FAssetData(Animation)))
	{
		OutError = FText::Format(NSLOCTEXT("AnimBenchSequence", "DoesNotFit", "{0} cannot be used: it is not made for the Preview Mesh's skeleton, or it is a Montage or a mesh-space additive animation."), FText::FromString(Animation->GetName()));
		return nullptr;
	}

	Modify();
	MovieScene->Modify();

	UMovieSceneSkeletalAnimationTrack* Track = MovieScene->FindTrack<UMovieSceneSkeletalAnimationTrack>(CharacterBindingId);
	if (!Track)
	{
		Track = MovieScene->AddTrack<UMovieSceneSkeletalAnimationTrack>(CharacterBindingId);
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

	// The playback range (what Export bakes) ends with the clip, on the nearest whole frame of the timeline.
	const FFrameRate TickResolution = MovieScene->GetTickResolution();
	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	const FFrameNumber ClipEnd = Clip->GetExclusiveEndFrame();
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
	UMovieSceneSkeletalAnimationTrack* Track = MovieScene ? MovieScene->FindTrack<UMovieSceneSkeletalAnimationTrack>(CharacterBindingId) : nullptr;
	TOptional<TRange<FFrameNumber>> Union;
	for (const UMovieSceneSection* Clip : Track ? Track->GetAllSections() : TArray<UMovieSceneSection*>())
	{
		if (Clip->HasStartFrame() && Clip->HasEndFrame())
		{
			Union = Union.IsSet() ? TRange<FFrameNumber>::Hull(Union.GetValue(), Clip->GetRange()) : Clip->GetRange();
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
	const FMovieSceneBinding* Binding = MovieScene ? MovieScene->FindBinding(CharacterBindingId) : nullptr;
	if (!Binding)
	{
		return false;
	}
	TOptional<FFrameNumber> First, Last;
	for (const UMovieSceneTrack* Track : Binding->GetTracks())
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

void UAnimBenchSequence::SetPreviewCharacter(AActor* InCharacter)
{
	PreviewCharacter = InCharacter;
}

void UAnimBenchSequence::BindPossessableObject(const FGuid& ObjectId, UObject& PossessedObject, UObject* Context)
{
	// The only binding is the preview character, which the editor creates and tracks itself.
}

bool UAnimBenchSequence::CanPossessObject(UObject& Object, UObject* InPlaybackContext) const
{
	// Nothing from a level can be added to this sequence.
	return false;
}

void UAnimBenchSequence::LocateBoundObjects(const FGuid& ObjectId, UObject* Context, TArray<UObject*, TInlineAllocator<1>>& OutObjects) const
{
	if (ObjectId == CharacterBindingId)
	{
		if (AActor* Character = PreviewCharacter.Get())
		{
			OutObjects.Add(Character);
		}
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
	if (ObjectId == CharacterBindingId)
	{
		PreviewCharacter.Reset();
	}
}

void UAnimBenchSequence::UnbindObjects(const FGuid& ObjectId, const TArray<UObject*>& InObjects, UObject* Context)
{
	UnbindPossessableObjects(ObjectId);
}

void UAnimBenchSequence::UnbindInvalidObjects(const FGuid& ObjectId, UObject* Context)
{
	if (ObjectId == CharacterBindingId && !PreviewCharacter.IsValid())
	{
		PreviewCharacter.Reset();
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
