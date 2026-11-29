// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchTimingTrackEditors.h"

#include "AnimBenchSequence.h"
#include "AnimBenchTimingTracks.h"

#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Animation/Skeleton.h"
#include "ClassViewerFilter.h"
#include "ClassViewerModule.h"
#include "Engine/SkeletalMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "ISequencer.h"
#include "ISequencerSection.h"
#include "Modules/ModuleManager.h"
#include "MovieScene.h"
#include "ScopedTransaction.h"
#include "SequencerSectionPainter.h"
#include "SequencerUtilities.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"

#define LOCTEXT_NAMESPACE "AnimBenchTimingTrackEditors"

namespace AnimBenchTimingPrivate
{
	/**
	 * Shows the notify or marker name. A notify state is a bar with its name inside, like any section. An instant notify, sync marker or
	 * montage section is one frame wide, too narrow for its name, so the name is drawn just to the right of it.
	 */
	class FTimingSection : public FSequencerSection
	{
	public:
		explicit FTimingSection(UMovieSceneSection& InSection) : FSequencerSection(InSection) {}

		FText GetLabel() const
		{
			const UMovieSceneSection* Section = WeakSection.Get();
			if (const UAnimBenchNotifySection* Notify = Cast<UAnimBenchNotifySection>(Section))
			{
				return FText::FromString(Notify->GetLabel());
			}
			if (const UAnimBenchMarkerSection* Marker = Cast<UAnimBenchMarkerSection>(Section))
			{
				return FText::FromName(Marker->MarkerName);
			}
			return FText::GetEmpty();
		}

		bool IsInstant() const
		{
			const UAnimBenchNotifySection* Notify = Cast<UAnimBenchNotifySection>(WeakSection.Get());
			return !Notify || !Notify->IsState();
		}

		virtual FText GetSectionTitle() const override
		{
			return IsInstant() ? FText::GetEmpty() : GetLabel();
		}

		virtual int32 OnPaintSection(FSequencerSectionPainter& Painter) const override
		{
			// Each kind of track gets its own tint, so notifies, sync markers and sections are easy to tell apart.
			const UMovieSceneSection* Section = WeakSection.Get();
			const UMovieSceneTrack* Track = Section ? Section->GetTypedOuter<UMovieSceneTrack>() : nullptr;
			const FLinearColor Tint = Cast<UAnimBenchSyncMarkerTrack>(Track) ? FLinearColor(0.25f, 0.65f, 0.35f)
				: Cast<UAnimBenchMontageSectionTrack>(Track) ? FLinearColor(0.85f, 0.5f, 0.15f)
				: FLinearColor(0.18f, 0.32f, 0.62f); // dark enough for a notify state's name drawn inside it
			int32 LayerId = Painter.PaintSectionBackground(Tint);

			if (IsInstant())
			{
				const FVector2D Size = Painter.SectionGeometry.GetLocalSize();
				const FSlateFontInfo Font = FAppStyle::GetFontStyle("SmallFont");
				FSlateDrawElement::MakeText(
					Painter.DrawElements,
					++LayerId,
					Painter.SectionGeometry.ToPaintGeometry(FVector2f(300.0f, Size.Y), FSlateLayoutTransform(FVector2f(Size.X + 4.0f, (Size.Y - 14.0f) * 0.5f))),
					GetLabel(),
					Font,
					Painter.bParentEnabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect,
					FLinearColor(0.9f, 0.9f, 0.9f));
			}
			return LayerId;
		}

		virtual FText GetSectionToolTip() const override
		{
			const UAnimBenchNotifySection* Notify = Cast<UAnimBenchNotifySection>(WeakSection.Get());
			const FText Kind = !Notify ? LOCTEXT("MarkerKind", "Marker")
				: Notify->IsState() ? LOCTEXT("StateKind", "Notify state (uses the section's length)")
				: LOCTEXT("InstantKind", "Notify (fires at the start of the section)");
			return FText::Format(LOCTEXT("TimingTooltip", "{0}\n{1}\nRight-click > Properties to rename or edit it."), GetLabel(), Kind);
		}
	};

	/** Non-abstract children of one class, including Blueprints that are not loaded yet. */
	class FChildClassFilter : public IClassViewerFilter
	{
	public:
		explicit FChildClassFilter(const UClass* InBase) : Base(InBase) {}

		virtual bool IsClassAllowed(const FClassViewerInitializationOptions&, const UClass* InClass, TSharedRef<FClassViewerFilterFuncs>) override
		{
			return InClass && InClass->IsChildOf(Base) && !InClass->HasAnyClassFlags(HiddenFlags);
		}

		virtual bool IsUnloadedClassAllowed(const FClassViewerInitializationOptions&, const TSharedRef<const IUnloadedBlueprintData> InClass, TSharedRef<FClassViewerFilterFuncs>) override
		{
			return InClass->IsChildOf(Base) && !InClass->HasAnyClassFlags(HiddenFlags);
		}

	private:
		static constexpr EClassFlags HiddenFlags = CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists | CLASS_Hidden | CLASS_HideDropDown;
		const UClass* Base;
	};

	TSharedRef<SWidget> MakeClassPicker(const UClass* Base, TFunction<void(UClass*)> OnPicked)
	{
		FClassViewerInitializationOptions Options;
		Options.Mode = EClassViewerMode::ClassPicker;
		Options.DisplayMode = EClassViewerDisplayMode::ListView;
		Options.ClassFilters.Add(MakeShared<FChildClassFilter>(Base));

		FClassViewerModule& ClassViewer = FModuleManager::LoadModuleChecked<FClassViewerModule>("ClassViewer");
		return SNew(SBox)
			.WidthOverride(320.0f)
			.HeightOverride(400.0f)
			[
				ClassViewer.CreateClassViewer(Options, FOnClassPicked::CreateLambda([OnPicked](UClass* Picked)
				{
					FSlateApplication::Get().DismissAllMenus();
					if (Picked)
					{
						OnPicked(Picked);
					}
				}))
			];
	}

	/** A text box for a new name; Enter adds it. */
	TSharedRef<SWidget> MakeNameEntry(const FText& Hint, TFunction<void(FName)> OnEntered)
	{
		return SNew(SBox)
			.WidthOverride(220.0f)
			.Padding(FMargin(8.0f, 2.0f))
			[
				SNew(SEditableTextBox)
				.HintText(Hint)
				.OnTextCommitted_Lambda([OnEntered](const FText& Text, ETextCommit::Type CommitType)
				{
					const FString Name = Text.ToString().TrimStartAndEnd();
					if (CommitType == ETextCommit::OnEnter && !Name.IsEmpty())
					{
						FSlateApplication::Get().DismissAllMenus();
						OnEntered(FName(*Name));
					}
				})
			];
	}
}

//------------------------------------------------------------------------------------------------
// Shared
//------------------------------------------------------------------------------------------------

bool FAnimBenchTimingTrackEditor::SupportsSequence(UMovieSceneSequence* InSequence) const
{
	return InSequence && InSequence->IsA<UAnimBenchSequence>();
}

TSharedRef<ISequencerSection> FAnimBenchTimingTrackEditor::MakeSectionInterface(UMovieSceneSection& SectionObject, UMovieSceneTrack& Track, FGuid ObjectBinding)
{
	return MakeShared<AnimBenchTimingPrivate::FTimingSection>(SectionObject);
}

void FAnimBenchTimingTrackEditor::BuildObjectBindingTrackMenu(FMenuBuilder& MenuBuilder, const TArray<FGuid>& ObjectBindings, const UClass* ObjectClass)
{
	const UMovieScene* MovieScene = GetFocusedMovieScene();
	if (!MovieScene || ObjectBindings.Num() != 1 || MovieScene->FindTrack(GetTrackClass(), ObjectBindings[0]))
	{
		return; // one of each track per character
	}
	MenuBuilder.AddMenuEntry(
		GetAddTrackLabel(),
		GetAddTrackTooltip(),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchTimingTrackEditor::AddTimingTrack, ObjectBindings[0])));
}

void FAnimBenchTimingTrackEditor::AddTimingTrack(FGuid ObjectBinding)
{
	UMovieScene* MovieScene = GetFocusedMovieScene();
	if (!MovieScene || MovieScene->IsReadOnly() || MovieScene->FindTrack(GetTrackClass(), ObjectBinding))
	{
		return;
	}
	const FScopedTransaction Transaction(FText::Format(LOCTEXT("AddTimingTrack", "Add {0} Track"), GetDisplayName()));
	MovieScene->Modify();
	UMovieSceneTrack* Track = MovieScene->AddTrack(GetTrackClass(), ObjectBinding);
	if (Track && GetSequencer().IsValid())
	{
		GetSequencer()->OnAddTrack(Track, ObjectBinding);
	}
}

UMovieSceneSection* FAnimBenchTimingTrackEditor::AddSectionAtPlayhead(UMovieSceneTrack& Track, int32 LengthInDisplayFrames, const FText& TransactionText)
{
	UMovieScene* MovieScene = GetFocusedMovieScene();
	const TSharedPtr<ISequencer> Sequencer = GetSequencer();
	if (!MovieScene || MovieScene->IsReadOnly() || !Sequencer.IsValid())
	{
		return nullptr;
	}

	const FFrameNumber Start = Sequencer->GetLocalTime().Time.FrameNumber;
	const FFrameNumber Length = FMath::Max(FFrameNumber(1),
		FFrameRate::TransformTime(FFrameTime(LengthInDisplayFrames), MovieScene->GetDisplayRate(), MovieScene->GetTickResolution()).FloorToFrame());
	const TRange<FFrameNumber> Range(Start, Start + Length);

	// The first row where the new item does not overlap another one.
	int32 Row = 0;
	while (Track.GetAllSections().ContainsByPredicate([Row, &Range](const UMovieSceneSection* Existing)
	{
		return Existing->GetRowIndex() == Row && Existing->GetRange().Overlaps(Range);
	}))
	{
		++Row;
	}

	FScopedTransaction Transaction(TransactionText);
	Track.Modify();
	UMovieSceneSection* Section = Track.CreateNewSection();
	Section->SetRange(Range);
	Section->SetRowIndex(Row);
	Track.AddSection(*Section);
	return Section;
}

//------------------------------------------------------------------------------------------------
// Notifies
//------------------------------------------------------------------------------------------------

TSharedRef<ISequencerTrackEditor> FAnimBenchNotifyTrackEditor::Create(TSharedRef<ISequencer> InSequencer)
{
	return MakeShared<FAnimBenchNotifyTrackEditor>(InSequencer);
}

FText FAnimBenchNotifyTrackEditor::GetDisplayName() const
{
	return LOCTEXT("NotifiesDisplayName", "Notifies");
}

bool FAnimBenchNotifyTrackEditor::SupportsType(TSubclassOf<UMovieSceneTrack> Type) const
{
	return Type == UAnimBenchNotifyTrack::StaticClass();
}

TSubclassOf<UMovieSceneTrack> FAnimBenchNotifyTrackEditor::GetTrackClass() const
{
	return UAnimBenchNotifyTrack::StaticClass();
}

FText FAnimBenchNotifyTrackEditor::GetAddTrackLabel() const
{
	return LOCTEXT("AddNotifiesTrack", "Notifies");
}

FText FAnimBenchNotifyTrackEditor::GetAddTrackTooltip() const
{
	return LOCTEXT("AddNotifiesTrackTooltip", "Anim notifies and notify states, written into the exported animation.");
}

TSharedPtr<SWidget> FAnimBenchNotifyTrackEditor::BuildOutlinerEditWidget(const FGuid& ObjectBinding, UMovieSceneTrack* Track, const FBuildEditWidgetParams& Params)
{
	const TWeakObjectPtr<UMovieSceneTrack> WeakTrack = Track;
	return FSequencerUtilities::MakeAddButton(
		LOCTEXT("AddNotify", "Notify"),
		FOnGetContent::CreateSP(this, &FAnimBenchNotifyTrackEditor::MakeAddNotifyMenu, WeakTrack, ObjectBinding),
		Params.NodeIsHovered,
		GetSequencer());
}

TSharedRef<SWidget> FAnimBenchNotifyTrackEditor::MakeAddNotifyMenu(TWeakObjectPtr<UMovieSceneTrack> WeakTrack, FGuid ObjectBinding)
{
	using namespace AnimBenchTimingPrivate;
	FMenuBuilder Menu(/*bShouldCloseWindowAfterMenuSelection*/ true, nullptr);

	// Named notifies the skeleton already knows (Footstep and the like), and a box for a new one.
	const UAnimBenchSequence* Sequence = GetFocusedMovieScene() ? GetFocusedMovieScene()->GetTypedOuter<UAnimBenchSequence>() : nullptr;
	// The track's own character (in a pair, the Notifies track of the Victim lists the Victim's skeleton).
	const int32 Role = Sequence ? FMath::Max(Sequence->FindRoleByBinding(ObjectBinding), 0) : 0;
	const USkeletalMesh* Mesh = Sequence ? Sequence->RoleMesh(Role).LoadSynchronous() : nullptr;
	const USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;

	Menu.BeginSection("Named", LOCTEXT("NamedSection", "Named notify (at the playhead)"));
	if (Skeleton)
	{
		TArray<FName> Names = Skeleton->AnimationNotifies;
		Names.Sort(FNameLexicalLess());
		for (const FName& Name : Names)
		{
			Menu.AddMenuEntry(FText::FromName(Name), FText::GetEmpty(), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchNotifyTrackEditor::AddNamedNotify, WeakTrack, Name)));
		}
	}
	Menu.AddWidget(MakeNameEntry(LOCTEXT("NewNotifyHint", "New notify name, then Enter"),
		[this, WeakTrack](FName Name) { AddNamedNotify(WeakTrack, Name); }), FText::GetEmpty(), /*bNoIndent*/ true);
	Menu.EndSection();

	Menu.BeginSection("Classes", LOCTEXT("ClassesSection", "Notify class (at the playhead)"));
	Menu.AddSubMenu(
		LOCTEXT("NotifyClassMenu", "Notify"),
		LOCTEXT("NotifyClassMenuTooltip", "An Anim Notify class: fires once."),
		FNewMenuDelegate::CreateLambda([this, WeakTrack](FMenuBuilder& SubMenu)
		{
			SubMenu.AddWidget(MakeClassPicker(UAnimNotify::StaticClass(), [this, WeakTrack](UClass* Class) { AddNotifyOfClass(WeakTrack, Class); }), FText::GetEmpty(), true);
		}));
	Menu.AddSubMenu(
		LOCTEXT("NotifyStateClassMenu", "Notify State"),
		LOCTEXT("NotifyStateClassMenuTooltip", "An Anim Notify State class: active for the length of the section."),
		FNewMenuDelegate::CreateLambda([this, WeakTrack](FMenuBuilder& SubMenu)
		{
			SubMenu.AddWidget(MakeClassPicker(UAnimNotifyState::StaticClass(), [this, WeakTrack](UClass* Class) { AddNotifyOfClass(WeakTrack, Class); }), FText::GetEmpty(), true);
		}));
	Menu.EndSection();

	return Menu.MakeWidget();
}

void FAnimBenchNotifyTrackEditor::AddNamedNotify(TWeakObjectPtr<UMovieSceneTrack> WeakTrack, FName Name)
{
	UMovieSceneTrack* Track = WeakTrack.Get();
	if (!Track)
	{
		return;
	}
	const FScopedTransaction Transaction(LOCTEXT("AddNamedNotifyTransaction", "Add Notify"));
	if (UAnimBenchNotifySection* Section = Cast<UAnimBenchNotifySection>(AddSectionAtPlayhead(*Track, 1, LOCTEXT("AddNamedNotifyTransaction", "Add Notify"))))
	{
		Section->NotifyName = Name;
		GetSequencer()->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
	}
}

void FAnimBenchNotifyTrackEditor::AddNotifyOfClass(TWeakObjectPtr<UMovieSceneTrack> WeakTrack, UClass* NotifyClass)
{
	UMovieSceneTrack* Track = WeakTrack.Get();
	if (!Track || !NotifyClass)
	{
		return;
	}
	const bool bState = NotifyClass->IsChildOf(UAnimNotifyState::StaticClass());
	const FScopedTransaction Transaction(LOCTEXT("AddNotifyTransaction", "Add Notify"));
	// A notify state starts as ten frames long; resize the section to change it.
	UAnimBenchNotifySection* Section = Cast<UAnimBenchNotifySection>(AddSectionAtPlayhead(*Track, bState ? 10 : 1, LOCTEXT("AddNotifyTransaction", "Add Notify")));
	if (!Section)
	{
		return;
	}
	if (bState)
	{
		Section->NotifyState = NewObject<UAnimNotifyState>(Section, NotifyClass, NAME_None, RF_Transactional);
	}
	else
	{
		Section->Notify = NewObject<UAnimNotify>(Section, NotifyClass, NAME_None, RF_Transactional);
	}
	GetSequencer()->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
}

//------------------------------------------------------------------------------------------------
// Sync markers and montage sections
//------------------------------------------------------------------------------------------------

TSharedRef<ISequencerTrackEditor> FAnimBenchMarkerTrackEditor::CreateSyncMarkers(TSharedRef<ISequencer> InSequencer)
{
	return MakeShared<FAnimBenchMarkerTrackEditor>(InSequencer, true);
}

TSharedRef<ISequencerTrackEditor> FAnimBenchMarkerTrackEditor::CreateMontageSections(TSharedRef<ISequencer> InSequencer)
{
	return MakeShared<FAnimBenchMarkerTrackEditor>(InSequencer, false);
}

FText FAnimBenchMarkerTrackEditor::GetDisplayName() const
{
	return bSyncMarkers ? LOCTEXT("SyncMarkersDisplayName", "Sync Markers") : LOCTEXT("MontageSectionsDisplayName", "Montage Sections");
}

bool FAnimBenchMarkerTrackEditor::SupportsType(TSubclassOf<UMovieSceneTrack> Type) const
{
	return Type == GetTrackClass();
}

TSubclassOf<UMovieSceneTrack> FAnimBenchMarkerTrackEditor::GetTrackClass() const
{
	return bSyncMarkers ? UAnimBenchSyncMarkerTrack::StaticClass() : UAnimBenchMontageSectionTrack::StaticClass();
}

FText FAnimBenchMarkerTrackEditor::GetAddTrackLabel() const
{
	return GetDisplayName();
}

FText FAnimBenchMarkerTrackEditor::GetAddTrackTooltip() const
{
	return bSyncMarkers
		? LOCTEXT("AddSyncTrackTooltip", "Sync markers (for example L and R foot plants), written into the exported animation.")
		: LOCTEXT("AddSectionsTrackTooltip", "Montage sections (for example Windup, Hit, Recover), written into the exported Montage.");
}

TSharedPtr<SWidget> FAnimBenchMarkerTrackEditor::BuildOutlinerEditWidget(const FGuid& ObjectBinding, UMovieSceneTrack* Track, const FBuildEditWidgetParams& Params)
{
	const TWeakObjectPtr<UMovieSceneTrack> WeakTrack = Track;
	return FSequencerUtilities::MakeAddButton(
		bSyncMarkers ? LOCTEXT("AddSyncMarker", "Sync Marker") : LOCTEXT("AddMontageSection", "Section"),
		FOnGetContent::CreateSP(this, &FAnimBenchMarkerTrackEditor::MakeAddMarkerMenu, WeakTrack),
		Params.NodeIsHovered,
		GetSequencer());
}

TSharedRef<SWidget> FAnimBenchMarkerTrackEditor::MakeAddMarkerMenu(TWeakObjectPtr<UMovieSceneTrack> WeakTrack)
{
	using namespace AnimBenchTimingPrivate;
	FMenuBuilder Menu(true, nullptr);

	Menu.BeginSection("Name", LOCTEXT("MarkerNameSection", "Add at the playhead"));
	Menu.AddWidget(MakeNameEntry(bSyncMarkers ? LOCTEXT("NewSyncHint", "Marker name (for example L), then Enter") : LOCTEXT("NewSectionHint", "Section name, then Enter"),
		[this, WeakTrack](FName Name) { AddMarker(WeakTrack, Name); }), FText::GetEmpty(), true);

	// Sync markers are usually a small set of names repeated (L, R); offer the ones already used.
	if (bSyncMarkers)
	{
		TSet<FName> Used;
		if (const UMovieSceneTrack* Track = WeakTrack.Get())
		{
			for (const UMovieSceneSection* Section : Track->GetAllSections())
			{
				if (const UAnimBenchMarkerSection* Marker = Cast<UAnimBenchMarkerSection>(Section))
				{
					Used.Add(Marker->MarkerName);
				}
			}
		}
		TArray<FName> Names = Used.Array();
		Names.Sort(FNameLexicalLess());
		for (const FName& Name : Names)
		{
			Menu.AddMenuEntry(FText::FromName(Name), FText::GetEmpty(), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchMarkerTrackEditor::AddMarker, WeakTrack, Name)));
		}
	}
	Menu.EndSection();
	return Menu.MakeWidget();
}

void FAnimBenchMarkerTrackEditor::AddMarker(TWeakObjectPtr<UMovieSceneTrack> WeakTrack, FName Name)
{
	UMovieSceneTrack* Track = WeakTrack.Get();
	if (!Track)
	{
		return;
	}
	const FText TransactionText = bSyncMarkers ? LOCTEXT("AddSyncMarkerTransaction", "Add Sync Marker") : LOCTEXT("AddSectionTransaction", "Add Montage Section");
	const FScopedTransaction Transaction(TransactionText);
	if (UAnimBenchMarkerSection* Section = Cast<UAnimBenchMarkerSection>(AddSectionAtPlayhead(*Track, 1, TransactionText)))
	{
		Section->MarkerName = Name;
		GetSequencer()->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
	}
}

#undef LOCTEXT_NAMESPACE
