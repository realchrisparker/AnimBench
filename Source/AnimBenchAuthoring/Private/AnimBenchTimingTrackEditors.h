// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "MovieSceneTrackEditor.h"

class UAnimBenchMarkerTrack;
class UAnimBenchNotifyTrack;
class UAnimNotify;
class UAnimNotifyState;
class UMovieSceneSection;

/**
 * Sequencer editors for the AnimBench timing tracks (AnimBenchTimingTracks.h), only in AnimBench Sequences. Each adds its track from the
 * character's "+" menu, and new items at the playhead from the "+" button on the track. A notify, sync marker or montage section is a
 * section on the track; right-click it > Properties to rename it or edit the notify's settings.
 */
class FAnimBenchTimingTrackEditor : public FMovieSceneTrackEditor
{
public:
	explicit FAnimBenchTimingTrackEditor(TSharedRef<ISequencer> InSequencer) : FMovieSceneTrackEditor(InSequencer) {}

	//~ ISequencerTrackEditor interface
	virtual bool SupportsSequence(UMovieSceneSequence* InSequence) const override;
	virtual TSharedRef<ISequencerSection> MakeSectionInterface(UMovieSceneSection& SectionObject, UMovieSceneTrack& Track, FGuid ObjectBinding) override;
	virtual void BuildObjectBindingTrackMenu(FMenuBuilder& MenuBuilder, const TArray<FGuid>& ObjectBindings, const UClass* ObjectClass) override;

protected:
	virtual TSubclassOf<UMovieSceneTrack> GetTrackClass() const = 0;
	virtual FText GetAddTrackLabel() const = 0;
	virtual FText GetAddTrackTooltip() const = 0;

	/** Adds a section for a new item at the playhead, in the first row where it does not overlap anything. */
	UMovieSceneSection* AddSectionAtPlayhead(UMovieSceneTrack& Track, int32 LengthInDisplayFrames, const FText& TransactionText);

private:
	void AddTimingTrack(FGuid ObjectBinding);
};

/** The Notifies track: skeleton notifies, notify classes and notify state classes. */
class FAnimBenchNotifyTrackEditor : public FAnimBenchTimingTrackEditor
{
public:
	static TSharedRef<ISequencerTrackEditor> Create(TSharedRef<ISequencer> InSequencer);
	explicit FAnimBenchNotifyTrackEditor(TSharedRef<ISequencer> InSequencer) : FAnimBenchTimingTrackEditor(InSequencer) {}

	virtual FText GetDisplayName() const override;
	virtual bool SupportsType(TSubclassOf<UMovieSceneTrack> Type) const override;
	virtual TSharedPtr<SWidget> BuildOutlinerEditWidget(const FGuid& ObjectBinding, UMovieSceneTrack* Track, const FBuildEditWidgetParams& Params) override;

protected:
	virtual TSubclassOf<UMovieSceneTrack> GetTrackClass() const override;
	virtual FText GetAddTrackLabel() const override;
	virtual FText GetAddTrackTooltip() const override;

private:
	TSharedRef<SWidget> MakeAddNotifyMenu(TWeakObjectPtr<UMovieSceneTrack> WeakTrack, FGuid ObjectBinding);
	void AddNamedNotify(TWeakObjectPtr<UMovieSceneTrack> WeakTrack, FName Name);
	void AddNotifyOfClass(TWeakObjectPtr<UMovieSceneTrack> WeakTrack, UClass* NotifyClass);
};

/** The Sync Markers and Montage Sections tracks: named points in time. */
class FAnimBenchMarkerTrackEditor : public FAnimBenchTimingTrackEditor
{
public:
	static TSharedRef<ISequencerTrackEditor> CreateSyncMarkers(TSharedRef<ISequencer> InSequencer);
	static TSharedRef<ISequencerTrackEditor> CreateMontageSections(TSharedRef<ISequencer> InSequencer);
	FAnimBenchMarkerTrackEditor(TSharedRef<ISequencer> InSequencer, bool bInSyncMarkers) : FAnimBenchTimingTrackEditor(InSequencer), bSyncMarkers(bInSyncMarkers) {}

	virtual FText GetDisplayName() const override;
	virtual bool SupportsType(TSubclassOf<UMovieSceneTrack> Type) const override;
	virtual TSharedPtr<SWidget> BuildOutlinerEditWidget(const FGuid& ObjectBinding, UMovieSceneTrack* Track, const FBuildEditWidgetParams& Params) override;

protected:
	virtual TSubclassOf<UMovieSceneTrack> GetTrackClass() const override;
	virtual FText GetAddTrackLabel() const override;
	virtual FText GetAddTrackTooltip() const override;

private:
	TSharedRef<SWidget> MakeAddMarkerMenu(TWeakObjectPtr<UMovieSceneTrack> WeakTrack);
	void AddMarker(TWeakObjectPtr<UMovieSceneTrack> WeakTrack, FName Name);

	bool bSyncMarkers;
};
