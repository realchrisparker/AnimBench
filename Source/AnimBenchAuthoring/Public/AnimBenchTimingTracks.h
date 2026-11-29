// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "MovieSceneSection.h"
#include "MovieSceneNameableTrack.h"
#include "AnimBenchTimingTracks.generated.h"

class UAnimNotify;
class UAnimNotifyState;

/**
 * Timeline tracks for the timing data of an animation: notifies, sync markers and montage sections. They live on the character in an
 * AnimBench Sequence and are written into the exported Animation Sequence (notifies, sync markers) and Montage (sections). They are
 * editor data: nothing here is evaluated or shipped.
 */

/** One notify on the Notifies track. A notify state uses the section's length; an instant notify uses its start. */
UCLASS(MinimalAPI)
class UAnimBenchNotifySection : public UMovieSceneSection
{
	GENERATED_BODY()

public:
	/** A named notify without a class, like the skeleton's "Footstep". Used when neither Notify nor Notify State is set. */
	UPROPERTY(EditAnywhere, Category = "Notify", meta = (EditCondition = "Notify == nullptr && NotifyState == nullptr", EditConditionHides))
	FName NotifyName;

	/** An instant notify object (any Anim Notify class, including the game's own). Expand it to edit its settings. */
	UPROPERTY(EditAnywhere, Instanced, Category = "Notify", meta = (EditCondition = "NotifyState == nullptr", EditConditionHides))
	TObjectPtr<UAnimNotify> Notify;

	/** A notify state object, active for the length of the section. Expand it to edit its settings. */
	UPROPERTY(EditAnywhere, Instanced, Category = "Notify", meta = (EditCondition = "Notify == nullptr", EditConditionHides))
	TObjectPtr<UAnimNotifyState> NotifyState;

	bool IsState() const { return NotifyState != nullptr; }

	/** The name shown on the timeline and in the exported animation. */
	ANIMBENCHAUTHORING_API FString GetLabel() const;
};

/** Notifies for the character. Several can overlap: each overlapping notify gets its own row. */
UCLASS(MinimalAPI)
class UAnimBenchNotifyTrack : public UMovieSceneNameableTrack
{
	GENERATED_BODY()

public:
	//~ UMovieSceneTrack interface
	virtual bool IsEmpty() const override { return Sections.IsEmpty(); }
	virtual void AddSection(UMovieSceneSection& Section) override { Sections.Add(&Section); }
	virtual void RemoveSection(UMovieSceneSection& Section) override { Sections.Remove(&Section); }
	virtual void RemoveSectionAt(int32 SectionIndex) override { Sections.RemoveAt(SectionIndex); }
	virtual bool SupportsType(TSubclassOf<UMovieSceneSection> SectionClass) const override;
	virtual UMovieSceneSection* CreateNewSection() override;
	virtual const TArray<UMovieSceneSection*>& GetAllSections() const override { return Sections; }
	virtual bool HasSection(const UMovieSceneSection& Section) const override { return Sections.Contains(&Section); }
	virtual bool SupportsMultipleRows() const override { return true; }
#if WITH_EDITORONLY_DATA
	virtual FText GetDefaultDisplayName() const override;
#endif

private:
	UPROPERTY()
	TArray<TObjectPtr<UMovieSceneSection>> Sections;
};

/** A named point in time: a sync marker or a montage section start. Only the section's start matters. */
UCLASS(MinimalAPI)
class UAnimBenchMarkerSection : public UMovieSceneSection
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Marker")
	FName MarkerName;
};

/** Base for the tracks made of named points. */
UCLASS(Abstract, MinimalAPI)
class UAnimBenchMarkerTrack : public UMovieSceneNameableTrack
{
	GENERATED_BODY()

public:
	//~ UMovieSceneTrack interface
	virtual bool IsEmpty() const override { return Sections.IsEmpty(); }
	virtual void AddSection(UMovieSceneSection& Section) override { Sections.Add(&Section); }
	virtual void RemoveSection(UMovieSceneSection& Section) override { Sections.Remove(&Section); }
	virtual void RemoveSectionAt(int32 SectionIndex) override { Sections.RemoveAt(SectionIndex); }
	virtual bool SupportsType(TSubclassOf<UMovieSceneSection> SectionClass) const override;
	virtual UMovieSceneSection* CreateNewSection() override;
	virtual const TArray<UMovieSceneSection*>& GetAllSections() const override { return Sections; }
	virtual bool HasSection(const UMovieSceneSection& Section) const override { return Sections.Contains(&Section); }
	virtual bool SupportsMultipleRows() const override { return true; }

private:
	UPROPERTY()
	TArray<TObjectPtr<UMovieSceneSection>> Sections;
};

/** Sync markers (for example L and R foot plants), written into the exported Animation Sequence. */
UCLASS(MinimalAPI)
class UAnimBenchSyncMarkerTrack : public UAnimBenchMarkerTrack
{
	GENERATED_BODY()

public:
#if WITH_EDITORONLY_DATA
	virtual FText GetDefaultDisplayName() const override;
#endif
};

/** Montage sections (for example Windup, Hit, Recover), written into the exported Montage. */
UCLASS(MinimalAPI)
class UAnimBenchMontageSectionTrack : public UAnimBenchMarkerTrack
{
	GENERATED_BODY()

public:
#if WITH_EDITORONLY_DATA
	virtual FText GetDefaultDisplayName() const override;
#endif
};
