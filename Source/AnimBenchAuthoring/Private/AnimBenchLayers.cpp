// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

// Layers and variations (issue #32, item 3). A layer is an additive section on the character's Control Rig track, above the first
// section (Base): what it keys adds to Base, turning it off (the section's Active flag) takes the change away, and new keys go to the
// track's Section To Key. Make Variations measures the animation (Base alone) on every frame, changes it a little and keys the result
// on a new layer through KeyRigOutput, so it works the same on layered rigs and on the Basic FK rig. Start In-betweening (item 4)
// adds a layer keyed to no change on every key pose, so keys on it (by hand or by an agent) change only the frames between them.

#include "AnimBenchToolkit.h"
#include "AnimBenchEditorDialogs.h"
#include "AnimBenchEditorLibrary.h"
#include "AnimBenchLayerOptions.h"
#include "AnimBenchSequence.h"
#include "AnimBenchSettings.h"
#include "Algo/StableSort.h"
#include "Animation/AnimSequence.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "ContentBrowserModule.h"
#include "ControlRig.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IContentBrowserSingleton.h"
#include "ISequencer.h"
#include "Math/RandomStream.h"
#include "Misc/PackageName.h"
#include "Misc/ScopedSlowTask.h"
#include "Modules/ModuleManager.h"
#include "MovieScene.h"
#include "Rigs/FKControlRig.h"
#include "Rigs/RigHierarchy.h"
#include "ScopedTransaction.h"
#include "Sequencer/MovieSceneControlRigParameterSection.h"
#include "Sequencer/MovieSceneControlRigParameterTrack.h"
#include "Styling/AppStyle.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"

#define LOCTEXT_NAMESPACE "AnimBenchLayers"

namespace AnimBenchToolkitPrivate
{
	/** The section's channels that hold a control's keys (AnimBenchToolkit.cpp). */
	TArray<FMovieSceneChannel*> GetControlChannels(UMovieSceneControlRigParameterSection& Section, const FRigControlElement& Control);
}

namespace AnimBenchLayersPrivate
{
	/** The last choices of Make Variations while the editor runs. */
	FAnimBenchVariationSettings LastVariationSettings;

	bool IsPoseControl(const FRigControlElement& Control)
	{
		switch (Control.Settings.ControlType)
		{
			case ERigControlType::Transform:
			case ERigControlType::EulerTransform:
			case ERigControlType::TransformNoScale:
			case ERigControlType::Position:
			case ERigControlType::Rotator:
				return true;
			default:
				return false;
		}
	}

	bool NameHasAny(const FString& Name, std::initializer_list<const TCHAR*> Parts)
	{
		for (const TCHAR* Part : Parts)
		{
			if (Name.Contains(Part, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	/** Controls that move the whole character (global_ctrl, root_CONTROL...) or offset a part of it (body_offset_ctrl, which carries
	 *  the legs too): a variation leaves them alone. */
	bool MovesWholeCharacter(const FString& Name)
	{
		return NameHasAny(Name, { TEXT("root"), TEXT("global"), TEXT("world"), TEXT("master"), TEXT("motion"), TEXT("offset") });
	}

	/** Controls that move a foot (or, on the Basic FK rig, a leg): Keep Feet leaves them alone. */
	bool MovesFeet(const FString& Name, bool bFKRig)
	{
		// tip_l_ctrl: the foot's tip pivot on CR_Mannequin_Body.
		if (NameHasAny(Name, { TEXT("foot"), TEXT("ball"), TEXT("toe"), TEXT("heel"), TEXT("tip") }))
		{
			return true;
		}
		if (Name.Contains(TEXT("leg"), ESearchCase::IgnoreCase) && NameHasAny(Name, { TEXT("pv"), TEXT("pole") }))
		{
			return true;
		}
		return bFKRig && NameHasAny(Name, { TEXT("thigh"), TEXT("calf"), TEXT("pelvis"), TEXT("knee") });
	}

	/** Controls that carry the hips (body_ctrl, pelvis_ctrl...): with Keep Feet they must not stretch the legs. */
	bool MovesHips(const FString& Name)
	{
		return NameHasAny(Name, { TEXT("body"), TEXT("pelvis"), TEXT("hip"), TEXT("cog") });
	}

	/** A layer name without spaces and symbols, for exported asset names. */
	FString ToAssetSuffix(const FString& Name)
	{
		FString Suffix;
		for (const TCHAR Char : Name)
		{
			if (FChar::IsAlnum(Char) || Char == TEXT('_'))
			{
				Suffix.AppendChar(Char);
			}
		}
		return Suffix.IsEmpty() ? TEXT("Layer") : Suffix;
	}

	FTransform Blend(const FTransform& A, const FTransform& B, double Alpha)
	{
		return FTransform(FQuat::Slerp(A.GetRotation(), B.GetRotation(), Alpha).GetNormalized(),
			FMath::Lerp(A.GetLocation(), B.GetLocation(), Alpha), FMath::Lerp(A.GetScale3D(), B.GetScale3D(), Alpha));
	}

	double SmoothStep01(double X)
	{
		X = FMath::Clamp(X, 0.0, 1.0);
		return X * X * (3.0 - 2.0 * X);
	}
}

//------------------------------------------------------------------------------------------------
// The layers
//------------------------------------------------------------------------------------------------

UMovieSceneControlRigParameterTrack* FAnimBenchToolkit::GetRigTrack() const
{
	if (!Sequence || !Sequence->GetMovieScene() || !RoleBinding().IsValid())
	{
		return nullptr;
	}
	for (UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding()))
	{
		UMovieSceneControlRigParameterTrack* RigTrack = Cast<UMovieSceneControlRigParameterTrack>(Track);
		if (RigTrack && RigTrack->GetControlRig())
		{
			return RigTrack;
		}
	}
	return nullptr;
}

TArray<UMovieSceneControlRigParameterSection*> FAnimBenchToolkit::GetLayerSections() const
{
	TArray<UMovieSceneControlRigParameterSection*> Sections;
	const UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	if (!Track)
	{
		return Sections;
	}
	for (UMovieSceneSection* Section : Track->GetAllSections())
	{
		if (UMovieSceneControlRigParameterSection* RigSection = Cast<UMovieSceneControlRigParameterSection>(Section))
		{
			Sections.Add(RigSection);
		}
	}
	if (Sections.IsEmpty())
	{
		return Sections;
	}
	// Base is the section that is not additive (the track's first); the layers follow in their timeline rows.
	const int32 BaseIndex = Sections.IndexOfByPredicate([](const UMovieSceneControlRigParameterSection* Section)
	{
		return Section->GetBlendType().Get() != EMovieSceneBlendType::Additive;
	});
	UMovieSceneControlRigParameterSection* Base = Sections[BaseIndex == INDEX_NONE ? 0 : BaseIndex];
	Sections.Remove(Base);
	Algo::StableSortBy(Sections, [](const UMovieSceneControlRigParameterSection* Section) { return Section->GetRowIndex(); });
	Sections.Insert(Base, 0);
	return Sections;
}

FString FAnimBenchToolkit::GetLayerName(const UMovieSceneSection* Section, int32 Index) const
{
	if (Index == 0)
	{
		return TEXT("Base");
	}
	const FString* Name = Sequence ? Sequence->LayerNames.Find(const_cast<UMovieSceneSection*>(Section)) : nullptr;
	return Name && !Name->IsEmpty() ? *Name : FString::Printf(TEXT("Layer %d"), Index);
}

TArray<FAnimBenchLayerInfo> FAnimBenchToolkit::GetLayers() const
{
	TArray<FAnimBenchLayerInfo> Layers;
	const UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	const TArray<UMovieSceneControlRigParameterSection*> Sections = GetLayerSections();
	if (!Track || Sections.IsEmpty())
	{
		return Layers;
	}
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	const UMovieSceneSection* KeySection = Track->GetSectionToKey();
	for (int32 Index = 0; Index < Sections.Num(); ++Index)
	{
		UMovieSceneControlRigParameterSection* Section = Sections[Index];
		FAnimBenchLayerInfo& Info = Layers.AddDefaulted_GetRef();
		Info.Index = Index;
		Info.Name = GetLayerName(Section, Index);
		Info.bOn = Index == 0 || Section->IsActive();
		Info.bKeysGoHere = Section == KeySection;

		TSet<int32> Frames;
		for (const FMovieSceneChannelEntry& Entry : Section->GetChannelProxy().GetAllEntries())
		{
			for (FMovieSceneChannel* Channel : Entry.GetChannels())
			{
				TArray<FFrameNumber> Times;
				Channel->GetKeys(TRange<FFrameNumber>::All(), &Times, nullptr);
				for (const FFrameNumber& Time : Times)
				{
					Frames.Add(FFrameRate::TransformTime(FFrameTime(Time), MovieScene->GetTickResolution(), MovieScene->GetDisplayRate()).RoundToFrame().Value);
				}
			}
		}
		Info.KeyedFrames = Frames.Num();
		Info.Frames = Frames.Array();
		Info.Frames.Sort();
		if (const FAnimBenchFrameList* KeyPoses = Index > 0 ? Sequence->InbetweenKeyPoses.Find(Section) : nullptr)
		{
			Info.KeyPoses = KeyPoses->Frames;
		}
	}
	return Layers;
}

UMovieSceneControlRigParameterSection* FAnimBenchToolkit::CreateLayerSection(UMovieSceneControlRigParameterTrack& Track, const FString& Name)
{
	Track.Modify();
	Sequence->Modify();
	int32 TopRow = 0;
	for (const UMovieSceneSection* Section : Track.GetAllSections())
	{
		TopRow = FMath::Max(TopRow, Section->GetRowIndex());
	}
	// The track makes every section after its first additive; it fills in the rig's channels.
	UMovieSceneControlRigParameterSection* Layer = Cast<UMovieSceneControlRigParameterSection>(Track.CreateNewSection());
	if (!Layer)
	{
		return nullptr;
	}
	Layer->SetBlendType(EMovieSceneBlendType::Additive);
	Layer->SetRange(TRange<FFrameNumber>::All());
	Layer->SetRowIndex(TopRow + 1);
	Track.AddSection(*Layer);
	Track.SetSectionToKey(Layer);
	ApplyHelperControlMask(&Track);
	Sequence->LayerNames.Add(Layer, Name);
	return Layer;
}

int32 FAnimBenchToolkit::AddLayer(const FString& Name)
{
	UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	if (!Track || !Sequencer.IsValid())
	{
		return INDEX_NONE;
	}
	const FScopedTransaction Transaction(LOCTEXT("AddLayer", "Add Layer"));
	FString LayerName = Name.TrimStartAndEnd();
	if (LayerName.IsEmpty())
	{
		LayerName = FString::Printf(TEXT("Layer %d"), GetLayerSections().Num());
	}
	UMovieSceneControlRigParameterSection* Layer = CreateLayerSection(*Track, LayerName);
	if (!Layer)
	{
		return INDEX_NONE;
	}
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
	EvaluateCharacterNow();
	return GetLayerSections().IndexOfByKey(Layer);
}

bool FAnimBenchToolkit::RemoveLayer(int32 Layer)
{
	UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	const TArray<UMovieSceneControlRigParameterSection*> Sections = GetLayerSections();
	if (!Track || Layer <= 0 || !Sections.IsValidIndex(Layer))
	{
		return false;
	}
	UMovieSceneControlRigParameterSection* Section = Sections[Layer];
	const FScopedTransaction Transaction(LOCTEXT("RemoveLayer", "Delete Layer"));
	Track->Modify();
	Sequence->Modify();
	if (Track->GetSectionToKey() == Section)
	{
		Track->SetSectionToKey(Sections[0]);
	}
	Track->RemoveSection(*Section);
	Sequence->LayerNames.Remove(Section);
	Sequence->InbetweenKeyPoses.Remove(Section);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemRemoved);
	EvaluateCharacterNow();
	return true;
}

bool FAnimBenchToolkit::RenameLayer(int32 Layer, const FString& Name)
{
	const TArray<UMovieSceneControlRigParameterSection*> Sections = GetLayerSections();
	const FString NewName = Name.TrimStartAndEnd();
	if (Layer <= 0 || !Sections.IsValidIndex(Layer) || NewName.IsEmpty())
	{
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("RenameLayer", "Rename Layer"));
	Sequence->Modify();
	Sequence->LayerNames.Add(Sections[Layer], NewName);
	return true;
}

bool FAnimBenchToolkit::SetLayerOn(int32 Layer, bool bOn)
{
	UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	const TArray<UMovieSceneControlRigParameterSection*> Sections = GetLayerSections();
	if (!Track || Layer <= 0 || !Sections.IsValidIndex(Layer))
	{
		return false;
	}
	UMovieSceneControlRigParameterSection* Section = Sections[Layer];
	const FScopedTransaction Transaction(bOn ? LOCTEXT("LayerOn", "Turn Layer On") : LOCTEXT("LayerOff", "Turn Layer Off"));
	Section->Modify();
	Section->SetIsActive(bOn);
	if (!bOn && Track->GetSectionToKey() == Section)
	{
		Track->SetSectionToKey(Sections[0]);
	}
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	EvaluateCharacterNow();
	return true;
}

bool FAnimBenchToolkit::SoloLayer(int32 Layer)
{
	UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	const TArray<UMovieSceneControlRigParameterSection*> Sections = GetLayerSections();
	if (!Track || !Sections.IsValidIndex(Layer))
	{
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("SoloLayer", "Show Layer Alone"));
	for (int32 Index = 1; Index < Sections.Num(); ++Index)
	{
		if (Sections[Index]->IsActive() != (Index == Layer))
		{
			Sections[Index]->Modify();
			Sections[Index]->SetIsActive(Index == Layer);
		}
	}
	Track->SetSectionToKey(Sections[Layer]);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	EvaluateCharacterNow();
	return true;
}

bool FAnimBenchToolkit::SetKeyLayer(int32 Layer)
{
	UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	const TArray<UMovieSceneControlRigParameterSection*> Sections = GetLayerSections();
	if (!Track || !Sections.IsValidIndex(Layer))
	{
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("SetKeyLayer", "Key on Layer"));
	if (Layer > 0 && !Sections[Layer]->IsActive())
	{
		Sections[Layer]->Modify();
		Sections[Layer]->SetIsActive(true);
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	}
	Track->SetSectionToKey(Sections[Layer]);
	EvaluateCharacterNow();
	return true;
}

FAnimBenchToolkit::FScopedBaseKeyLayer::FScopedBaseKeyLayer(FAnimBenchToolkit& Toolkit)
{
	UMovieSceneControlRigParameterTrack* RigTrack = Toolkit.GetRigTrack();
	const TArray<UMovieSceneControlRigParameterSection*> Sections = Toolkit.GetLayerSections();
	if (RigTrack && Sections.Num() > 1 && RigTrack->GetSectionToKey() != Sections[0])
	{
		Track = RigTrack;
		Saved = RigTrack->GetSectionToKey();
		RigTrack->SetSectionToKey(Sections[0]);
	}
}

FAnimBenchToolkit::FScopedBaseKeyLayer::~FScopedBaseKeyLayer()
{
	if (Track.IsValid() && Saved.IsValid() && Track->GetAllSections().Contains(Saved.Get()))
	{
		Track->SetSectionToKey(Saved.Get());
	}
}

//------------------------------------------------------------------------------------------------
// Make Variations
//------------------------------------------------------------------------------------------------

TArray<int32> FAnimBenchToolkit::MakeVariations(const FAnimBenchVariationSettings& InSettings, FText& OutError)
{
	using namespace AnimBenchLayersPrivate;

	UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	UMovieSceneControlRigParameterSection* KeySection = nullptr;
	UControlRig* ControlRig = GetRigAndSection(KeySection);
	if (!Track || !ControlRig || !Sequencer.IsValid())
	{
		OutError = LOCTEXT("VariationsNoRig", "The character has no Control Rig.");
		return {};
	}

	FAnimBenchVariationSettings Settings = InSettings;
	Settings.Count = FMath::Clamp(Settings.Count, 1, 10);
	Settings.KeyEvery = FMath::Clamp(Settings.KeyEvery, 1, 10);
	Settings.Timing = FMath::Max(0.f, Settings.Timing);
	Settings.Amplitude = FMath::Max(0.f, Settings.Amplitude);
	Settings.Drift = FMath::Max(0.f, Settings.Drift);

	const TArray<FFrameNumber> Frames = GetPlaybackRangeFrames();
	if (Frames.Num() < 3)
	{
		OutError = LOCTEXT("VariationsShortRange", "The playback range is too short to make variations of (it needs at least 3 frames).");
		return {};
	}

	// The controls to vary: the ones asked for, or every pose control but those that move the whole character (and the feet).
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	const bool bFKRig = ControlRig->IsA<UFKControlRig>();
	const TArray<FName> Keyable = GetKeyableControls(*ControlRig, KeySection, /*bOnlySelected*/ false);
	TArray<FName> Controls;
	for (const FName& Name : Settings.Controls.IsEmpty() ? Keyable : Settings.Controls)
	{
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		if (!Control)
		{
			OutError = FText::Format(LOCTEXT("VariationsUnknownControl", "{0} is not a control of {1}."), FText::FromName(Name), FText::FromString(ControlRig->GetName()));
			return {};
		}
		if (!Keyable.Contains(Name) || !IsPoseControl(*Control))
		{
			if (!Settings.Controls.IsEmpty())
			{
				OutError = FText::Format(LOCTEXT("VariationsNotPoseControl", "{0} cannot be varied: it is not a keyable transform control."), FText::FromName(Name));
				return {};
			}
			continue;
		}
		if (Settings.Controls.IsEmpty() && (MovesWholeCharacter(Name.ToString()) || (Settings.bKeepFeet && MovesFeet(Name.ToString(), bFKRig))))
		{
			continue;
		}
		Controls.Add(Name);
	}
	if (Controls.IsEmpty())
	{
		OutError = LOCTEXT("VariationsNoControls", "There is no control to vary.");
		return {};
	}

	const int32 NumFrames = Frames.Num();
	const bool bLoop = Sequence->ExportSettings.bLoop;
	const double Period = NumFrames - 1; // a loop's last frame is its first again
	const FFrameTime SavedTime = Sequencer->GetLocalTime().Time;

	const FScopedTransaction Transaction(LOCTEXT("MakeVariations", "Make Variations"));
	FScopedSlowTask Progress(static_cast<float>(NumFrames * (Settings.Count + 1)), LOCTEXT("MakingVariations", "Making variations..."));
	Progress.MakeDialog(/*bShowCancelButton*/ false);

	// Measure the animation with Base alone: every layer off while it is measured.
	TArray<UMovieSceneControlRigParameterSection*> Sections = GetLayerSections();
	TArray<bool> WasOn;
	for (int32 Index = 1; Index < Sections.Num(); ++Index)
	{
		WasOn.Add(Sections[Index]->IsActive());
		if (Sections[Index]->IsActive())
		{
			Sections[Index]->Modify();
			Sections[Index]->SetIsActive(false);
		}
	}
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);

	TArray<TMap<FName, FTransform>> Original;
	Original.Reserve(NumFrames);
	for (const FFrameNumber& Frame : Frames)
	{
		Progress.EnterProgressFrame();
		Sequencer->SetLocalTimeDirectly(FFrameTime(Frame), /*bEvaluate*/ false);
		EvaluateCharacterNow();
		Original.Add(CaptureRigOutput(*ControlRig, Controls));
	}

	// Each control's middle pose over the animation: a movement is made bigger or smaller around it.
	const int32 MeanFrames = bLoop ? NumFrames - 1 : NumFrames;
	TMap<FName, FTransform> Mean;
	for (const FName& Name : Controls)
	{
		FVector Location = FVector::ZeroVector;
		FQuat Sum(0.0, 0.0, 0.0, 0.0);
		const FTransform* First = Original[0].Find(Name);
		for (int32 Index = 0; Index < MeanFrames; ++Index)
		{
			const FTransform* Pose = Original[Index].Find(Name);
			if (!Pose || !First)
			{
				continue;
			}
			Location += Pose->GetLocation();
			FQuat Rotation = Pose->GetRotation();
			if ((Rotation | First->GetRotation()) < 0.0)
			{
				Rotation = Rotation * -1.0;
			}
			Sum = Sum + Rotation;
		}
		Mean.Add(Name, FTransform(Sum.SizeSquared() > UE_SMALL_NUMBER ? Sum.GetNormalized() : FQuat::Identity, Location / FMath::Max(1, MeanFrames)));
	}

	// Keep Feet: the hips go no higher than they do in the animation and only turn about the vertical, so the legs never have to
	// reach further than they already do (planted IK feet would be pulled off their spot).
	TMap<FName, double> HighestHips;
	if (Settings.bKeepFeet && !bFKRig)
	{
		for (const FName& Name : Controls)
		{
			if (!MovesHips(Name.ToString()))
			{
				continue;
			}
			double Highest = -UE_BIG_NUMBER;
			for (const TMap<FName, FTransform>& Poses : Original)
			{
				if (const FTransform* Pose = Poses.Find(Name))
				{
					Highest = FMath::Max(Highest, Pose->GetLocation().Z);
				}
			}
			HighestHips.Add(Name, Highest);
		}
	}

	// Where a control is at a time between frames (frames from the start; wraps round in a loop, else held at the ends).
	const auto Sample = [&](const FName& Name, double Time) -> FTransform
	{
		if (bLoop)
		{
			Time = FMath::Fmod(Time, Period);
			if (Time < 0.0)
			{
				Time += Period;
			}
		}
		else
		{
			Time = FMath::Clamp(Time, 0.0, Period);
		}
		const int32 Index = FMath::Clamp(FMath::FloorToInt32(Time), 0, NumFrames - 1);
		const int32 Next = FMath::Min(Index + 1, NumFrames - 1);
		const FTransform* A = Original[Index].Find(Name);
		const FTransform* B = Original[Next].Find(Name);
		return A && B ? Blend(*A, *B, Time - Index) : FTransform::Identity;
	};

	// The frames that get keys: every KeyEvery frames and the last.
	TArray<int32> KeyIndices;
	for (int32 Index = 0; Index < NumFrames; Index += Settings.KeyEvery)
	{
		KeyIndices.Add(Index);
	}
	KeyIndices.AddUnique(NumFrames - 1);
	const double EaseFrames = FMath::Clamp(Period / 4.0, 1.0, 4.0);

	// Variation N: the next numbers not used by a layer yet.
	TSet<FString> UsedNames;
	for (int32 Index = 1; Index < Sections.Num(); ++Index)
	{
		UsedNames.Add(GetLayerName(Sections[Index], Index));
	}
	int32 NextNumber = 1;

	TArray<int32> NewLayers;
	TArray<UMovieSceneControlRigParameterSection*> NewSections;
	for (int32 Variation = 0; Variation < Settings.Count; ++Variation)
	{
		FRandomStream Random(Settings.Seed * 7919 + Variation * 104729 + 17);
		const double TimingShared = Random.FRandRange(-1.f, 1.f);
		const double AmplitudeShared = Random.FRandRange(-1.f, 1.f);
		const int32 DriftCycles = Random.RandRange(1, 2);

		struct FControlChange
		{
			double Shift = 0.0;
			double Scale = 1.0;
			FVector DriftAxis = FVector::UpVector;
			double DriftDegrees = 0.0;
			double DriftPhase = 0.0;
		};
		TMap<FName, FControlChange> Changes;
		for (const FName& Name : Controls)
		{
			FControlChange& Change = Changes.Add(Name);
			Change.Shift = Settings.Timing * (0.6 * TimingShared + 0.4 * Random.FRandRange(-1.f, 1.f));
			Change.Scale = 1.0 + Settings.Amplitude * (0.6 * AmplitudeShared + 0.4 * Random.FRandRange(-1.f, 1.f));
			Change.DriftAxis = Random.GetUnitVector();
			if (HighestHips.Contains(Name))
			{
				Change.DriftAxis = FVector::UpVector;
			}
			Change.DriftDegrees = Settings.Drift * Random.FRandRange(0.5f, 1.f);
			Change.DriftPhase = Random.FRandRange(0.f, 2.f * UE_PI);
		}

		while (UsedNames.Contains(FString::Printf(TEXT("Variation %d"), NextNumber)))
		{
			++NextNumber;
		}
		const FString LayerName = FString::Printf(TEXT("Variation %d"), NextNumber);
		UsedNames.Add(LayerName);

		// A new layer on top; new keys go to it.
		UMovieSceneControlRigParameterSection* Layer = CreateLayerSection(*Track, LayerName);
		if (!Layer)
		{
			OutError = LOCTEXT("VariationsNoLayer", "Could not add a layer to the Control Rig track.");
			break;
		}
		NewSections.Add(Layer);
		// Only this variation is on while it is keyed (the others made before it are turned off).
		for (UMovieSceneControlRigParameterSection* Other : NewSections)
		{
			if (Other != Layer && Other->IsActive())
			{
				Other->Modify();
				Other->SetIsActive(false);
			}
		}
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);

		const auto KeyFrame = [&](const int32 Index)
		{
			// Start and end stay the original pose unless the animation loops.
			const double Weight = (Settings.bKeepStartAndEnd && !bLoop) ? SmoothStep01(FMath::Min<double>(Index, Period - Index) / EaseFrames) : 1.0;
			TMap<FName, FTransform> Targets;
			for (const FName& Name : Controls)
			{
				const FTransform* Here = Original[Index].Find(Name);
				const FControlChange& Change = Changes[Name];
				const FTransform& Middle = Mean[Name];
				if (!Here)
				{
					continue;
				}
				const FTransform Pose = Sample(Name, Index - Change.Shift);

				// Bigger or smaller around the middle pose.
				FVector Location = Middle.GetLocation() + (Pose.GetLocation() - Middle.GetLocation()) * Change.Scale;
				if (const double* Highest = HighestHips.Find(Name))
				{
					Location.Z = FMath::Min(Location.Z, *Highest);
				}
				FQuat Delta = Middle.GetRotation().Inverse() * Pose.GetRotation();
				Delta.Normalize();
				FVector Axis;
				double Angle;
				Delta.ToAxisAndAngle(Axis, Angle);
				FQuat Rotation = Angle > UE_KINDA_SMALL_NUMBER ? Middle.GetRotation() * FQuat(Axis, Angle * Change.Scale) : Pose.GetRotation();

				// A slow turn away from it and back.
				const double DriftAngle = FMath::DegreesToRadians(Change.DriftDegrees) * FMath::Sin(2.0 * UE_PI * DriftCycles * Index / Period + Change.DriftPhase);
				Rotation = (FQuat(Change.DriftAxis, DriftAngle) * Rotation).GetNormalized();

				const FTransform Varied(Rotation, Location, Here->GetScale3D());
				Targets.Add(Name, Blend(*Here, Varied, Weight));
			}
			Sequencer->SetLocalTimeDirectly(FFrameTime(Frames[Index]), /*bEvaluate*/ false);
			EvaluateCharacterNow();
			KeyRigOutput(*ControlRig, Controls, Targets);
		};
		for (const int32 Index : KeyIndices)
		{
			Progress.EnterProgressFrame(static_cast<float>(Settings.KeyEvery));
			KeyFrame(Index);
		}
		// The first key of a layer made without an editor tick in between is keyed as if nothing were under it (the whole value, not
		// the difference); keyed again now that the layer has keys, it is the difference.
		KeyFrame(KeyIndices[0]);
		Layer->MarkAsChanged();
	}

	// Show the first new variation alone (the layers that were on before stay off: a variation is meant to be seen on Base).
	Sections = GetLayerSections();
	for (UMovieSceneControlRigParameterSection* Section : NewSections)
	{
		NewLayers.Add(Sections.IndexOfByKey(Section));
	}
	if (!NewSections.IsEmpty())
	{
		for (int32 Index = 1; Index < Sections.Num(); ++Index)
		{
			const bool bOn = Sections[Index] == NewSections[0];
			if (Sections[Index]->IsActive() != bOn)
			{
				Sections[Index]->Modify();
				Sections[Index]->SetIsActive(bOn);
			}
		}
		Track->SetSectionToKey(NewSections[0]);
	}
	else
	{
		// Nothing was made: the layers go back as they were.
		for (int32 Index = 1; Index < Sections.Num() && Index - 1 < WasOn.Num(); ++Index)
		{
			Sections[Index]->SetIsActive(WasOn[Index - 1]);
		}
	}

	Sequencer->SetLocalTimeDirectly(SavedTime, /*bEvaluate*/ false);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	EvaluateCharacterNow();
	Sequence->MarkPackageDirty();
	return NewLayers;
}

//------------------------------------------------------------------------------------------------
// In-betweening
//------------------------------------------------------------------------------------------------

int32 FAnimBenchToolkit::StartInbetweening(int32 StartFrame, int32 EndFrame, const FString& Name, FText& OutError)
{
	using namespace AnimBenchLayersPrivate;

	UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	UMovieSceneControlRigParameterSection* KeySection = nullptr;
	UControlRig* ControlRig = GetRigAndSection(KeySection);
	if (!Track || !ControlRig || !Sequencer.IsValid())
	{
		OutError = LOCTEXT("InbetweenNoRig", "The character has no Control Rig.");
		return INDEX_NONE;
	}
	if (StartFrame == INDEX_NONE && EndFrame == INDEX_NONE)
	{
		Sequence->GetPlaybackFrames(StartFrame, EndFrame);
	}
	if (EndFrame - StartFrame < 2)
	{
		OutError = FText::Format(LOCTEXT("InbetweenShortRange", "From frame {0} to frame {1} there is no frame between to fill: the range needs at least 3 frames."),
			StartFrame, EndFrame);
		return INDEX_NONE;
	}

	// The controls that hold the pose (switches and other number controls are keyed on Base).
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	TArray<FName> Controls;
	for (const FName& ControlName : GetKeyableControls(*ControlRig, KeySection, /*bOnlySelected*/ false))
	{
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(ControlName, ERigElementType::Control));
		if (Control && IsPoseControl(*Control))
		{
			Controls.Add(ControlName);
		}
	}
	if (Controls.IsEmpty())
	{
		OutError = LOCTEXT("InbetweenNoControls", "The rig has no transform control to in-between.");
		return INDEX_NONE;
	}

	// The key poses, control by control: the first and last frames, and the frames between where a layer that is on has a key.
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	const FFrameRate TickRate = MovieScene->GetTickResolution();
	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	const auto ToTicks = [&](int32 Frame) { return FFrameRate::TransformTime(FFrameTime(Frame), DisplayRate, TickRate).RoundToFrame(); };
	const TArray<UMovieSceneControlRigParameterSection*> Sections = GetLayerSections();
	TMap<FName, TSet<int32>> ControlKeyPoses;
	TSet<int32> AllKeyPoses = { StartFrame, EndFrame };
	for (const FName& ControlName : Controls)
	{
		TSet<int32>& Frames = ControlKeyPoses.Add(ControlName, { StartFrame, EndFrame });
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(ControlName, ERigElementType::Control));
		for (int32 Index = 0; Index < Sections.Num(); ++Index)
		{
			if (Index > 0 && !Sections[Index]->IsActive())
			{
				continue;
			}
			for (FMovieSceneChannel* Channel : AnimBenchToolkitPrivate::GetControlChannels(*Sections[Index], *Control))
			{
				TArray<FFrameNumber> Times;
				Channel->GetKeys(TRange<FFrameNumber>::All(), &Times, nullptr);
				for (const FFrameNumber& Time : Times)
				{
					const int32 Frame = FFrameRate::TransformTime(FFrameTime(Time), TickRate, DisplayRate).RoundToFrame().Value;
					if (Frame > StartFrame && Frame < EndFrame)
					{
						Frames.Add(Frame);
						AllKeyPoses.Add(Frame);
					}
				}
			}
		}
	}
	TArray<int32> KeyPoses = AllKeyPoses.Array();
	KeyPoses.Sort();
	bool bHasGap = false;
	for (int32 Index = 1; Index < KeyPoses.Num(); ++Index)
	{
		bHasGap |= KeyPoses[Index] - KeyPoses[Index - 1] >= 2;
	}
	if (!bHasGap)
	{
		OutError = FText::Format(LOCTEXT("InbetweenNoGap", "Every frame from {0} to {1} is a key pose: there is nothing between them to fill."), StartFrame, EndFrame);
		return INDEX_NONE;
	}

	// The pose at each key pose, measured before the layer exists (its first keys are fixed up below from these).
	const FFrameTime SavedTime = Sequencer->GetLocalTime().Time;
	TMap<int32, TMap<FName, FTransform>> Targets;
	for (const int32 Frame : KeyPoses)
	{
		TArray<FName> Here;
		for (const FName& ControlName : Controls)
		{
			if (ControlKeyPoses[ControlName].Contains(Frame))
			{
				Here.Add(ControlName);
			}
		}
		Sequencer->SetLocalTimeDirectly(FFrameTime(ToTicks(Frame)), /*bEvaluate*/ false);
		EvaluateCharacterNow();
		Targets.Add(Frame, CaptureRigOutput(*ControlRig, Here));
	}

	TSet<FString> UsedNames;
	for (int32 Index = 1; Index < Sections.Num(); ++Index)
	{
		UsedNames.Add(GetLayerName(Sections[Index], Index));
	}
	FString LayerName = Name.TrimStartAndEnd();
	if (LayerName.IsEmpty())
	{
		LayerName = TEXT("In-betweens");
		for (int32 Number = 2; UsedNames.Contains(LayerName); ++Number)
		{
			LayerName = FString::Printf(TEXT("In-betweens %d"), Number);
		}
	}

	const FScopedTransaction Transaction(LOCTEXT("StartInbetweening", "Start In-betweening"));
	UMovieSceneControlRigParameterSection* Layer = CreateLayerSection(*Track, LayerName);
	if (!Layer)
	{
		OutError = LOCTEXT("InbetweenNoLayer", "Could not add a layer to the Control Rig track.");
		return INDEX_NONE;
	}
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);

	// Held still: keyed to the pose that is already there, so the layer adds nothing at the key poses.
	const auto KeyFrame = [&](const int32 Frame)
	{
		const TMap<FName, FTransform>& Pose = Targets[Frame];
		TArray<FName> Names;
		Pose.GetKeys(Names);
		Sequencer->SetLocalTimeDirectly(FFrameTime(ToTicks(Frame)), /*bEvaluate*/ false);
		EvaluateCharacterNow();
		KeyRigOutput(*ControlRig, Names, Pose);
	};
	for (const int32 Frame : KeyPoses)
	{
		KeyFrame(Frame);
	}
	// As in Make Variations: the first key of a layer made without an editor tick in between holds the whole value; keyed again, the difference.
	KeyFrame(KeyPoses[0]);
	Layer->MarkAsChanged();
	Sequence->InbetweenKeyPoses.Add(Layer).Frames = KeyPoses;

	Sequencer->SetLocalTimeDirectly(SavedTime, /*bEvaluate*/ false);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	EvaluateCharacterNow();
	Sequence->MarkPackageDirty();
	return GetLayerSections().IndexOfByKey(Layer);
}

void FAnimBenchToolkit::StartInbetweeningFromMenu()
{
	FText Error;
	const int32 Layer = StartInbetweening(INDEX_NONE, INDEX_NONE, FString(), Error);
	if (Layer == INDEX_NONE)
	{
		AnimBenchDialogs::Notify(Error, false);
		return;
	}
	const TArray<FAnimBenchLayerInfo> Layers = GetLayers();
	const int32 NumKeyPoses = Layers.IsValidIndex(Layer) ? Layers[Layer].KeyPoses.Num() : 0;
	AnimBenchDialogs::Notify(FText::Format(LOCTEXT("InbetweenStarted", "{0} added, held still on {1} key poses: keys on it change only the frames between them. Key the in-betweens on it, or ask your AI agent to in-between the animation."),
		FText::FromString(Layers.IsValidIndex(Layer) ? Layers[Layer].Name : FString()), NumKeyPoses), true);
}

//------------------------------------------------------------------------------------------------
// Export Layers
//------------------------------------------------------------------------------------------------

TArray<UAnimSequence*> FAnimBenchToolkit::ExportLayers(const FString& PackageName, const TArray<int32>& InLayers, bool bReport, FText& OutError)
{
	UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	const TArray<UMovieSceneControlRigParameterSection*> Sections = GetLayerSections();
	TArray<UAnimSequence*> Exported;
	if (!Track || Sections.Num() < 2)
	{
		OutError = LOCTEXT("ExportLayersNone", "The character has no layers to export.");
		return Exported;
	}
	TArray<int32> Layers = InLayers;
	if (Layers.IsEmpty())
	{
		for (int32 Index = 1; Index < Sections.Num(); ++Index)
		{
			Layers.Add(Index);
		}
	}
	for (const int32 Layer : Layers)
	{
		if (Layer <= 0 || !Sections.IsValidIndex(Layer))
		{
			OutError = FText::Format(LOCTEXT("ExportLayersBadIndex", "There is no layer {0} (layers are 1 to {1})."), Layer, Sections.Num() - 1);
			return Exported;
		}
	}

	// Each layer alone on Base, then everything back as it was. Not an undoable change: nothing stays different.
	TArray<bool> WasOn;
	for (const UMovieSceneControlRigParameterSection* Section : Sections)
	{
		WasOn.Add(Section->IsActive());
	}
	UMovieSceneSection* SavedKeySection = Track->GetSectionToKey();
	for (const int32 Layer : Layers)
	{
		for (int32 Index = 1; Index < Sections.Num(); ++Index)
		{
			Sections[Index]->SetIsActive(Index == Layer);
		}
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
		EvaluateCharacterNow();
		const FString LayerPackage = PackageName + TEXT("_") + AnimBenchLayersPrivate::ToAssetSuffix(GetLayerName(Sections[Layer], Layer));
		FText Error;
		const TArray<UAnimSequence*> LayerAnimations = ExportAll(LayerPackage, bReport, &Error);
		if (!Error.IsEmpty())
		{
			OutError = Error;
			break;
		}
		Exported.Append(LayerAnimations);
	}
	for (int32 Index = 1; Index < Sections.Num(); ++Index)
	{
		Sections[Index]->SetIsActive(WasOn[Index]);
	}
	if (SavedKeySection && Track->GetAllSections().Contains(SavedKeySection))
	{
		Track->SetSectionToKey(SavedKeySection);
	}
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	EvaluateCharacterNow();
	return Exported;
}

//------------------------------------------------------------------------------------------------
// The Layers menu
//------------------------------------------------------------------------------------------------

TSharedRef<SWidget> FAnimBenchToolkit::MakeLayersMenu()
{
	FMenuBuilder MenuBuilder(/*bShouldCloseWindowAfterMenuSelection*/ true, GetToolkitCommands());
	const TArray<FAnimBenchLayerInfo> Layers = GetLayers();

	MenuBuilder.BeginSection("Layers", LOCTEXT("LayersSection", "Layers (Base, and layers that add to it)"));
	if (Layers.IsEmpty())
	{
		MenuBuilder.AddMenuEntry(LOCTEXT("LayersNoRig", "The character has no Control Rig yet"), FText::GetEmpty(), FSlateIcon(),
			FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([]() { return false; })));
	}
	for (const FAnimBenchLayerInfo& Layer : Layers)
	{
		const int32 Index = Layer.Index;
		FText Label = FText::FromString(Layer.Name);
		if (Layer.bKeysGoHere)
		{
			Label = FText::Format(LOCTEXT("LayerKeysHereLabel", "{0}   (new keys go here)"), Label);
		}
		else if (!Layer.bOn)
		{
			Label = FText::Format(LOCTEXT("LayerOffLabel", "{0}   (off)"), Label);
		}
		if (Index == 0)
		{
			MenuBuilder.AddMenuEntry(Label,
				LOCTEXT("BaseLayerTooltip", "The keys the rig has always had. Click to key on Base."),
				FSlateIcon(),
				FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { SetKeyLayer(0); })));
			continue;
		}
		MenuBuilder.AddSubMenu(Label,
			FText::Format(LOCTEXT("LayerTooltip", "{0}: {1} keyed {1}|plural(one=frame,other=frames). What it keys adds to Base."), FText::FromString(Layer.Name), Layer.KeyedFrames),
			FNewMenuDelegate::CreateSPLambda(this, [this, Index, Name = Layer.Name](FMenuBuilder& SubMenu)
			{
				SubMenu.AddMenuEntry(LOCTEXT("LayerOn", "On"),
					LOCTEXT("LayerOnTooltip", "Off keeps the layer's keys but takes its change away."),
					FSlateIcon(),
					FUIAction(
						FExecuteAction::CreateSPLambda(this, [this, Index]()
						{
							const TArray<FAnimBenchLayerInfo> Now = GetLayers();
							SetLayerOn(Index, !(Now.IsValidIndex(Index) && Now[Index].bOn));
						}),
						FCanExecuteAction(),
						FIsActionChecked::CreateSPLambda(this, [this, Index]()
						{
							const TArray<FAnimBenchLayerInfo> Now = GetLayers();
							return Now.IsValidIndex(Index) && Now[Index].bOn;
						})),
					NAME_None, EUserInterfaceActionType::ToggleButton);
				SubMenu.AddMenuEntry(LOCTEXT("LayerKeyHere", "Key on This Layer"),
					LOCTEXT("LayerKeyHereTooltip", "New keys (Key Pose, dragging a control, the tween slider) go to this layer."),
					FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this, Index]() { SetKeyLayer(Index); })));
				SubMenu.AddMenuEntry(LOCTEXT("LayerSolo", "Show Alone on Base"),
					LOCTEXT("LayerSoloTooltip", "Turns this layer on and every other layer off, and keys go to it: how it would export."),
					FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this, Index]() { SoloLayer(Index); })));
				SubMenu.AddWidget(
					SNew(SBox).MinDesiredWidth(180.f)
					[
						SNew(SEditableTextBox)
						.Text(FText::FromString(Name))
						.ToolTipText(LOCTEXT("LayerRenameTooltip", "The layer's name (Export Layers uses it in the asset names). Press Enter."))
						.OnTextCommitted_Lambda([this, Index](const FText& Text, ETextCommit::Type CommitType)
						{
							if (CommitType == ETextCommit::OnEnter)
							{
								RenameLayer(Index, Text.ToString());
							}
						})
					],
					LOCTEXT("LayerName", "Name"));
				SubMenu.AddMenuEntry(LOCTEXT("LayerDelete", "Delete Layer"),
					LOCTEXT("LayerDeleteTooltip", "Deletes the layer and its keys. Base is not changed."),
					FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Delete"),
					FUIAction(FExecuteAction::CreateSPLambda(this, [this, Index]() { RemoveLayer(Index); })));
			}));
	}
	MenuBuilder.EndSection();

	const bool bHasRig = !Layers.IsEmpty();
	const FCanExecuteAction HasRig = FCanExecuteAction::CreateLambda([bHasRig]() { return bHasRig; });
	const FCanExecuteAction HasLayers = FCanExecuteAction::CreateLambda([Count = Layers.Num()]() { return Count > 1; });
	MenuBuilder.BeginSection("LayerActions");
	MenuBuilder.AddMenuEntry(LOCTEXT("AddLayer", "Add Layer"),
		LOCTEXT("AddLayerTooltip", "Adds an empty layer on top; new keys go to it. Turn it off to take its change away, or delete it."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Plus"),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { AddLayer(FString()); }), HasRig));
	MenuBuilder.AddMenuEntry(LOCTEXT("ShowBaseAlone", "Show Base Alone"),
		LOCTEXT("ShowBaseAloneTooltip", "Turns every layer off; keys go to Base."),
		FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { SoloLayer(0); }), HasLayers));
	MenuBuilder.EndSection();

	MenuBuilder.BeginSection("Variations", LOCTEXT("VariationsSection", "Variations and in-betweens"));
	MenuBuilder.AddMenuEntry(LOCTEXT("MakeVariations", "Make Variations..."),
		LOCTEXT("MakeVariationsTooltip", "Makes a few takes of this animation that differ a little (timing, size of the movements, a slow drift), each on its own layer, from Base alone. Good for idles and hit reactions."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Duplicate"),
		FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchToolkit::MakeVariationsFromMenu), HasRig));
	MenuBuilder.AddMenuEntry(LOCTEXT("StartInbetweening", "Start In-betweening"),
		LOCTEXT("StartInbetweeningTooltip", "Adds an In-betweens layer for filling the frames between your key poses (over the playback range), by hand or by an AI agent: it is held still on every key pose, so what is keyed on it changes only the frames between them. Turn it off to compare, delete it to reject."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Plus"),
		FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchToolkit::StartInbetweeningFromMenu), HasRig));
	MenuBuilder.AddMenuEntry(LOCTEXT("ExportLayers", "Export Layers..."),
		LOCTEXT("ExportLayersTooltip", "Exports Base with each layer alone, one Animation Sequence per layer (AS_Idle_Variation1, AS_Idle_Variation2...)."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Save"),
		FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchToolkit::ExportLayersFromMenu), HasLayers));
	MenuBuilder.EndSection();
	return MenuBuilder.MakeWidget();
}

void FAnimBenchToolkit::MakeVariationsFromMenu()
{
	TStrongObjectPtr<UAnimBenchVariationOptions> Options(NewObject<UAnimBenchVariationOptions>());
	Options->Settings = AnimBenchLayersPrivate::LastVariationSettings;
	if (!AnimBenchDialogs::ShowOptions(LOCTEXT("MakeVariationsTitle", "Make Variations"), Options.Get(), LOCTEXT("MakeVariationsOk", "Make Variations"),
		LOCTEXT("MakeVariationsIntro", "Each variation is this animation (Base alone, over the playback range) changed a little, on its own new layer. Afterwards, use the Layers menu to look at each one alone, and Export Layers to export them.")))
	{
		return;
	}
	AnimBenchLayersPrivate::LastVariationSettings = Options->Settings;
	FText Error;
	const TArray<int32> Made = MakeVariations(Options->Settings, Error);
	if (Made.IsEmpty())
	{
		AnimBenchDialogs::Notify(Error, false);
		return;
	}
	AnimBenchDialogs::Notify(FText::Format(LOCTEXT("VariationsMade", "{0} {0}|plural(one=variation,other=variations) made. The first is shown alone: switch with the Layers menu."), Made.Num()), true);
}

void FAnimBenchToolkit::ExportLayersFromMenu()
{
	if (GetDefault<UAnimBenchSettings>()->bCheckBeforeExport && !ConfirmExportChecks())
	{
		return;
	}
	const FString SequencePackage = Sequence->GetOutermost()->GetName();
	FString DefaultName = FPackageName::GetShortName(SequencePackage);
	DefaultName.RemoveFromStart(TEXT("ABS_"));
	DefaultName.RemoveFromStart(TEXT("AB_"));

	FSaveAssetDialogConfig Config;
	Config.DialogTitleOverride = LOCTEXT("ExportLayersDialogTitle", "Export Layers (one animation per layer: <Name>_<Layer>)");
	Config.DefaultPath = FPackageName::GetLongPackagePath(SequencePackage);
	Config.DefaultAssetName = TEXT("AS_") + DefaultName;
	Config.AssetClassNames.Add(UAnimSequence::StaticClass()->GetClassPathName());
	Config.ExistingAssetPolicy = ESaveAssetDialogExistingAssetPolicy::AllowButWarn;
	FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
	const FString ObjectPath = ContentBrowser.Get().CreateModalSaveAssetDialog(Config);
	if (ObjectPath.IsEmpty())
	{
		return;
	}
	FText Error;
	ExportLayers(FPackageName::ObjectPathToPackageName(ObjectPath), {}, /*bReport*/ true, Error);
	if (!Error.IsEmpty())
	{
		AnimBenchDialogs::Notify(Error, false);
	}
}

#undef LOCTEXT_NAMESPACE
