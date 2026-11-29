// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchTween.h"

#include "AnimBenchEditorLibrary.h"
#include "AnimBenchLog.h"
#include "AnimBenchSequence.h"
#include "AnimBenchToolkit.h"

#include "Channels/MovieSceneFloatChannel.h"
#include "ControlRig.h"
#include "Editor.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "ISequencer.h"
#include "Math/Abstraction/TweenModelArray.h"
#include "Math/Abstraction/TweenRangeTemplates.h"
#include "Math/Models/TweenModel.h"
#include "MovieScene.h"
#include "Rigs/RigHierarchy.h"
#include "Rigs/RigHierarchyElements.h"
#include "Sequencer/MovieSceneControlRigParameterSection.h"
#include "Styling/AppStyle.h"
#include "Widgets/MVC/TweenControllers.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "AnimBenchTween"

using namespace UE::TweeningUtilsEditor;

FAnimBenchTweenCommands::FAnimBenchTweenCommands()
	: TCommands<FAnimBenchTweenCommands>(TEXT("AnimBenchTween"), LOCTEXT("CommandsContext", "AnimBench Tween"), NAME_None, FAppStyle::GetAppStyleSetName())
{
}

void FAnimBenchTweenCommands::RegisterCommands()
{
	// Made directly (not with UI_COMMAND) to give it an icon from the app style: the tool picker and the slider show it.
	FUICommandInfo::MakeCommandInfo(
		AsShared(),
		SetBlendToCopiedPose,
		TEXT("SetBlendToCopiedPose"),
		LOCTEXT("BlendToCopiedPose", "Blend to Copied Pose"),
		LOCTEXT("BlendToCopiedPoseTooltip", "Blend toward the pose copied with Pose > Copy Pose: drag right to blend in more of it, left to move away from it."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "GenericCommands.Paste"),
		EUserInterfaceActionType::RadioButton,
		FInputChord());
}

/**
 * Base of AnimBench's tween models. StartBlendOperation opens the transaction and collects the channels to blend (at the playhead),
 * BlendValues keys them, StopBlendOperation closes the transaction: a drag or a hotkey is one undoable step.
 */
class FAnimBenchTweenModel : public FTweenModel
{
public:
	FAnimBenchTweenModel(FAnimBenchToolkit& InToolkit, const FText& InTransactionText)
		: Toolkit(InToolkit)
		, TransactionText(InTransactionText)
	{
	}

	virtual ~FAnimBenchTweenModel() override
	{
		StopBlendOperation();
	}

	//~ FTweenModel interface
	virtual void StartBlendOperation() override
	{
		StopBlendOperation();
		if (!GEditor || !Toolkit.Sequencer.IsValid())
		{
			return;
		}
		GEditor->BeginTransaction(TransactionText);
		bInTransaction = true;
		Frame = Toolkit.Sequencer->GetLocalTime().Time.RoundToFrame();
		Gather();
		if (Section)
		{
			Section->Modify();
		}
		if (Channels.IsEmpty())
		{
			ReportNothingToBlend();
		}
	}

	virtual void StopBlendOperation() override
	{
		Channels.Reset();
		Section = nullptr;
		if (bInTransaction)
		{
			bInTransaction = false;
			// An empty transaction (nothing was blended) is dropped by the undo buffer.
			GEditor->EndTransaction();
		}
	}

	virtual void BlendValues(float InNormalizedValue) override
	{
		BlendScaled(ScaleBlendValue(InNormalizedValue));
	}

	/** Keys every collected channel at the playhead with the value for Amount (-1 to 1 is -100 % to +100 %). */
	bool BlendScaled(double Amount)
	{
		if (Channels.IsEmpty() || !Toolkit.Sequencer.IsValid())
		{
			return false;
		}
		// On every step of a drag, not only the first: Modify gives the section a new signature, which is what makes the timeline
		// evaluate the new key values instead of the ones it compiled for the previous step.
		if (Section)
		{
			Section->Modify();
		}
		const EMovieSceneKeyInterpolation DefaultInterpolation = Toolkit.Sequencer->GetKeyInterpolation();
		for (const FChannel& Channel : Channels)
		{
			const float Value = static_cast<float>(ComputeValue(Amount, Channel));
			AddKeyToChannel(Channel.Channel, Frame, Value, GetInterpolationMode(Channel.Channel, Frame, DefaultInterpolation));
		}
		Toolkit.Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
		return true;
	}

protected:
	/** A channel to blend: the values (and times, in seconds) before, at and after the playhead. */
	struct FChannel
	{
		FMovieSceneFloatChannel* Channel = nullptr;
		FVector2d Before = FVector2d::ZeroVector;
		FVector2d Current = FVector2d::ZeroVector;
		FVector2d After = FVector2d::ZeroVector;
	};

	/** Fills Channels (and Section) for a blend at Frame. */
	virtual void Gather() = 0;
	/** The value Channel gets for Amount. */
	virtual double ComputeValue(double Amount, const FChannel& Channel) const = 0;
	/** Tells the user why the slider does nothing. */
	virtual FText GetNothingToBlendText() const = 0;

	/**
	 * The float channels of the keyable controls (sets Section): the selected ones when bSelectedIfAny and any are selected, otherwise
	 * all of them. Booleans and integers have no float channels and are not blended.
	 */
	TArray<FMovieSceneFloatChannel*> CollectChannels(bool bSelectedIfAny)
	{
		TArray<FMovieSceneFloatChannel*> Result;
		UControlRig* ControlRig = Toolkit.GetRigAndSection(Section);
		if (!ControlRig || !Section)
		{
			Section = nullptr;
			return Result;
		}
		URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
		const bool bOnlySelected = bSelectedIfAny && !Hierarchy->GetSelectedKeys(ERigElementType::Control).IsEmpty();
		const TArrayView<FMovieSceneFloatChannel*> FloatChannels = Section->GetChannelProxy().GetChannels<FMovieSceneFloatChannel>();
		for (const FName& Name : Toolkit.GetKeyableControls(*ControlRig, Section, bOnlySelected))
		{
			const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
			const FChannelMapInfo* Info = Section->ControlChannelMap.Find(Name);
			if (!Control || !Info)
			{
				continue;
			}
			const int32 Count = NumFloatChannels(Control->Settings.ControlType);
			for (int32 Index = Info->ChannelIndex; Index < Info->ChannelIndex + Count; ++Index)
			{
				if (FloatChannels.IsValidIndex(Index) && FloatChannels[Index])
				{
					Result.Add(FloatChannels[Index]);
				}
			}
		}
		return Result;
	}

	double ToSeconds(FFrameNumber InFrame) const
	{
		return Toolkit.Sequence->GetMovieScene()->GetTickResolution().AsSeconds(FFrameTime(InFrame));
	}

	static double Evaluate(const FMovieSceneFloatChannel& Channel, FFrameNumber InFrame)
	{
		float Value = 0.f;
		Channel.Evaluate(FFrameTime(InFrame), Value);
		return Value;
	}

	FAnimBenchToolkit& Toolkit;
	FFrameNumber Frame;
	UMovieSceneControlRigParameterSection* Section = nullptr;
	TArray<FChannel> Channels;

private:
	static int32 NumFloatChannels(ERigControlType Type)
	{
		switch (Type)
		{
			case ERigControlType::Float:
			case ERigControlType::ScaleFloat:
				return 1;
			case ERigControlType::Vector2D:
				return 2;
			case ERigControlType::Position:
			case ERigControlType::Scale:
			case ERigControlType::Rotator:
				return 3;
			case ERigControlType::TransformNoScale:
				return 6;
			case ERigControlType::Transform:
			case ERigControlType::EulerTransform:
				return 9;
			default:
				return 0;
		}
	}

	void ReportNothingToBlend() const
	{
		FNotificationInfo Info(GetNothingToBlendText());
		Info.ExpireDuration = 4.0f;
		FSlateNotificationManager::Get().AddNotification(Info);
		UE_LOG(LogAnimBench, Log, TEXT("%s"), *GetNothingToBlendText().ToString());
	}

	FText TransactionText;
	bool bInTransaction = false;
};

/** Epic's blend function BlendFunction between the keys before and after the playhead, the same as Epic's Control Rig tweening. */
template<EBlendFunction BlendFunction>
class TAnimBenchKeyTween : public FAnimBenchTweenModel
{
public:
	explicit TAnimBenchKeyTween(FAnimBenchToolkit& InToolkit)
		: FAnimBenchTweenModel(InToolkit, FText::Format(LOCTEXT("TweenTransaction", "Tween: {0}"), GetLabelForBlendFunction(BlendFunction)))
	{
	}

protected:
	virtual void Gather() override
	{
		for (FMovieSceneFloatChannel* Channel : CollectChannels(/*bSelectedIfAny*/ true))
		{
			// The nearest key before the playhead and the nearest after it. A key on the playhead is the one being changed.
			const TArrayView<const FFrameNumber> Times = Channel->GetTimes();
			const TArrayView<const FMovieSceneFloatValue> Values = Channel->GetValues();
			int32 BeforeIndex = INDEX_NONE;
			int32 AfterIndex = INDEX_NONE;
			for (int32 Index = 0; Index < Times.Num(); ++Index)
			{
				if (Times[Index] < Frame)
				{
					BeforeIndex = Index;
				}
				else if (Times[Index] > Frame)
				{
					AfterIndex = Index;
					break;
				}
			}
			if (BeforeIndex == INDEX_NONE || AfterIndex == INDEX_NONE)
			{
				continue;
			}
			FChannel& Entry = Channels.AddDefaulted_GetRef();
			Entry.Channel = Channel;
			Entry.Before = FVector2d(ToSeconds(Times[BeforeIndex]), Values[BeforeIndex].Value);
			Entry.Current = FVector2d(ToSeconds(Frame), Evaluate(*Channel, Frame));
			Entry.After = FVector2d(ToSeconds(Times[AfterIndex]), Values[AfterIndex].Value);
		}
	}

	virtual double ComputeValue(double Amount, const FChannel& Channel) const override
	{
		FBlendRangesData Keys({ Channel.Before, Channel.Current, Channel.After });
		Keys.AddBlendRange({ 1 });
		return TweenRange<BlendFunction>(Amount, Keys, Keys.KeysArray[0], 0);
	}

	virtual FText GetNothingToBlendText() const override
	{
		return LOCTEXT("NothingToTween", "Nothing to tween: the controls need a key before and a key after the playhead.");
	}
};

/** Blends the pose at the playhead toward the pose copied with Pose > Copy Pose: 0 is the pose as it is, 1 the copied pose. */
class FAnimBenchBlendToCopiedPose : public FAnimBenchTweenModel
{
public:
	explicit FAnimBenchBlendToCopiedPose(FAnimBenchToolkit& InToolkit)
		: FAnimBenchTweenModel(InToolkit, LOCTEXT("BlendToCopiedPoseTransaction", "Blend to Copied Pose"))
	{
	}

protected:
	virtual void Gather() override
	{
		if (!Toolkit.HasCopiedPose())
		{
			return;
		}
		// The pose as it is, then the copied pose pasted (keyed, inside this blend's transaction): the blend goes between the two, in
		// each control's own values. The paste works out what the copied pose is for each rig (bone poses on the FK rig).
		const TArray<FMovieSceneFloatChannel*> AllChannels = CollectChannels(/*bSelectedIfAny*/ false);
		TArray<double> Before;
		Before.Reserve(AllChannels.Num());
		for (const FMovieSceneFloatChannel* Channel : AllChannels)
		{
			Before.Add(Evaluate(*Channel, Frame));
		}
		if (!Toolkit.PastePose(/*bMirrored*/ false))
		{
			return;
		}
		const double Now = ToSeconds(Frame);
		for (int32 Index = 0; Index < AllChannels.Num(); ++Index)
		{
			const double Pasted = Evaluate(*AllChannels[Index], Frame);
			if (FMath::IsNearlyEqual(Pasted, Before[Index], 1.e-5))
			{
				continue;
			}
			FChannel& Entry = Channels.AddDefaulted_GetRef();
			Entry.Channel = AllChannels[Index];
			Entry.Before = FVector2d(Now, Before[Index]);
			Entry.Current = Entry.Before;
			Entry.After = FVector2d(Now, Pasted);
		}
	}

	virtual double ComputeValue(double Amount, const FChannel& Channel) const override
	{
		return Channel.Before.Y + (Channel.After.Y - Channel.Before.Y) * Amount;
	}

	virtual FText GetNothingToBlendText() const override
	{
		return Toolkit.HasCopiedPose()
			? LOCTEXT("SameAsCopiedPose", "Nothing to blend: the pose is already the copied pose.")
			: LOCTEXT("NoCopiedPose", "Nothing to blend: copy a pose first (Pose > Copy Pose).");
	}
};

namespace AnimBenchTweenPrivate
{
	/** In the order of EAnimBenchTweenTool. */
	TArray<FTweenModelUIEntry> MakeModels(FAnimBenchToolkit& Toolkit)
	{
		TArray<FTweenModelUIEntry> Result;
		const auto AddKeyTween = [&Toolkit, &Result]<EBlendFunction BlendFunction>()
		{
			Result.Emplace(MakeUnique<TAnimBenchKeyTween<BlendFunction>>(Toolkit), FTweenModelDisplayInfo(BlendFunction));
		};
		AddKeyTween.template operator()<EBlendFunction::ControlsToTween>();
		AddKeyTween.template operator()<EBlendFunction::BlendNeighbor>();
		AddKeyTween.template operator()<EBlendFunction::PushPull>();
		AddKeyTween.template operator()<EBlendFunction::BlendEase>();
		AddKeyTween.template operator()<EBlendFunction::BlendRelative>();
		AddKeyTween.template operator()<EBlendFunction::SmoothRough>();

		const TSharedPtr<FUICommandInfo> Command = FAnimBenchTweenCommands::Get().SetBlendToCopiedPose;
		Result.Emplace(
			MakeUnique<FAnimBenchBlendToCopiedPose>(Toolkit),
			FTweenModelDisplayInfo(
				Command,
				FAppStyle::GetBrush("GenericCommands.Paste"),
				FLinearColor(FColor(90, 190, 250)),
				Command->GetLabel(),
				Command->GetDescription(),
				TEXT("AnimBenchBlendToCopiedPose")));
		return Result;
	}
}

FAnimBenchTween::FAnimBenchTween(FAnimBenchToolkit& InToolkit, const TSharedRef<FUICommandList>& InCommandList)
	: Models(MakeShared<FTweenModelArray>(AnimBenchTweenPrivate::MakeModels(InToolkit)))
	, Controllers(MakeUnique<FTweenControllers>(InCommandList, Models, TEXT("AnimBenchTween")))
{
}

FAnimBenchTween::~FAnimBenchTween()
{
	// The controllers unbind their commands and point at the models, so they go first.
	Controllers.Reset();
}

void FAnimBenchTween::AddToToolbar(FToolBarBuilder& ToolbarBuilder) const
{
	FTweenToolbarController::FMakeWidgetArgs Args;
	// The slider follows U + drag and the hotkeys too, so the user sees where the blend is.
	Args.OverrideSliderPositionAttr = TAttribute<TOptional<float>>::CreateLambda([Controllers = Controllers.Get()]()
	{
		return Controllers->GetCurrentSliderPosition();
	});
	Controllers->ToolbarController.AddToToolbar(ToolbarBuilder, MoveTemp(Args));
	// Epic's controller leaves labels hidden for whatever is added after it; the buttons after the slider keep theirs.
	ToolbarBuilder.SetLabelVisibility(EVisibility::Visible);
}

void FAnimBenchTween::SelectTool(EAnimBenchTweenTool Tool) const
{
	if (FTweenModel* Model = Models->GetModel(static_cast<int32>(Tool)))
	{
		Controllers->ToolbarController.SetSelectedTweenModel(*Model);
	}
}

bool FAnimBenchTween::BlendOnce(EAnimBenchTweenTool Tool, float Amount) const
{
	FAnimBenchTweenModel* Model = static_cast<FAnimBenchTweenModel*>(Models->GetModel(static_cast<int32>(Tool)));
	if (!Model)
	{
		return false;
	}
	Model->StartBlendOperation();
	const bool bBlended = Model->BlendScaled(FMath::Clamp(Amount, -2.f, 2.f));
	Model->StopBlendOperation();
	return bBlended;
}

#undef LOCTEXT_NAMESPACE
