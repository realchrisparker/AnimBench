// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchTimingTracks.h"

#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchTimingTracks)

#define LOCTEXT_NAMESPACE "AnimBenchTimingTracks"

FString UAnimBenchNotifySection::GetLabel() const
{
	if (NotifyState)
	{
		return NotifyState->GetNotifyName();
	}
	if (Notify)
	{
		return Notify->GetNotifyName();
	}
	return NotifyName.IsNone() ? TEXT("Notify") : NotifyName.ToString();
}

bool UAnimBenchNotifyTrack::SupportsType(TSubclassOf<UMovieSceneSection> SectionClass) const
{
	return SectionClass == UAnimBenchNotifySection::StaticClass();
}

UMovieSceneSection* UAnimBenchNotifyTrack::CreateNewSection()
{
	return NewObject<UAnimBenchNotifySection>(this, NAME_None, RF_Transactional);
}

#if WITH_EDITORONLY_DATA
FText UAnimBenchNotifyTrack::GetDefaultDisplayName() const
{
	return LOCTEXT("NotifiesTrack", "Notifies");
}
#endif

bool UAnimBenchMarkerTrack::SupportsType(TSubclassOf<UMovieSceneSection> SectionClass) const
{
	return SectionClass == UAnimBenchMarkerSection::StaticClass();
}

UMovieSceneSection* UAnimBenchMarkerTrack::CreateNewSection()
{
	return NewObject<UAnimBenchMarkerSection>(this, NAME_None, RF_Transactional);
}

#if WITH_EDITORONLY_DATA
FText UAnimBenchSyncMarkerTrack::GetDefaultDisplayName() const
{
	return LOCTEXT("SyncMarkersTrack", "Sync Markers");
}

FText UAnimBenchMontageSectionTrack::GetDefaultDisplayName() const
{
	return LOCTEXT("MontageSectionsTrack", "Montage Sections");
}
#endif

#undef LOCTEXT_NAMESPACE
