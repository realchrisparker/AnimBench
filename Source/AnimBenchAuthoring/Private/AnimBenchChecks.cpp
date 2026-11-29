// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchChecks.h"

#include "AnimBenchEditorDialogs.h"
#include "AnimBenchFootAnalysis.h"
#include "AnimBenchSettings.h"

#include "AnimationBlueprintLibrary.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimBoneCompressionSettings.h"
#include "Animation/AnimCurveCompressionSettings.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/Skeleton.h"
#include "Misc/PackageName.h"
#include "UObject/UnrealType.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchChecks)

namespace AnimBenchChecksPrivate
{
	const FName ZeroLength(TEXT("ZeroLength"));
	const FName WrongSkeleton(TEXT("WrongSkeleton"));
	const FName AdditiveBasePose(TEXT("AdditiveBasePose"));
	const FName MissingNotifyClass(TEXT("MissingNotifyClass"));
	const FName MontageSlot(TEXT("MontageSlot"));
	const FName MontageSections(TEXT("MontageSections"));
	const FName LoopSeam(TEXT("LoopSeam"));
	const FName RootMotion(TEXT("RootMotion"));
	const FName FootSyncMarkers(TEXT("FootSyncMarkers"));
	const FName StretchedBones(TEXT("StretchedBones"));
	const FName BlendSpaceSamples(TEXT("BlendSpaceSamples"));
	const FName BlendSpaceSync(TEXT("BlendSpaceSync"));
	const FName BlendSpaceAdditiveMix(TEXT("BlendSpaceAdditiveMix"));
	const FName BlendSpaceRootMotionMix(TEXT("BlendSpaceRootMotionMix"));

	FString SkeletonName(const USkeleton* Skeleton)
	{
		return Skeleton ? Skeleton->GetName() : TEXT("(none)");
	}

	int32 FrameAt(const UAnimSequenceBase& Animation, float Time)
	{
		return Animation.GetSamplingFrameRate().AsFrameTime(Time).RoundToFrame().Value;
	}

	/** Notifies with a name but no class, which the skeleton does not know as a named notify: their class was deleted. */
	void CheckNotifies(const UAnimSequenceBase& Animation, const FString& Label, TArray<FAnimBenchCheckResult>& Results)
	{
		const USkeleton* Skeleton = Animation.GetSkeleton();
		for (const FAnimNotifyEvent& Event : Animation.Notifies)
		{
			if (!Event.NotifyName.IsNone() && !Event.Notify && !Event.NotifyStateClass && !(Skeleton && Skeleton->AnimationNotifies.Contains(Event.NotifyName)))
			{
				AnimBenchChecks::Add(Results, Label, MissingNotifyClass, FString::Printf(
					TEXT("Notify '%s' has no class (it was probably a Blueprint that was deleted), so it does nothing. Give it a class with Content Browser > AnimBench > Fix Missing Notifies."),
					*Event.NotifyName.ToString()), FrameAt(Animation, Event.GetTriggerTime()));
			}
		}
	}

	void CheckMontage(const UAnimMontage& Montage, const FString& Label, TArray<FAnimBenchCheckResult>& Results)
	{
		const USkeleton* Skeleton = Montage.GetSkeleton();
		if (Skeleton)
		{
			for (const FSlotAnimationTrack& Track : Montage.SlotAnimTracks)
			{
				if (!Skeleton->ContainsSlotName(Track.SlotName))
				{
					AnimBenchChecks::Add(Results, Label, MontageSlot, FString::Printf(
						TEXT("Slot '%s' is not on skeleton %s, so the montage does not play. Add the slot to the skeleton (Skeleton editor > Anim Slot Manager) or use another slot."),
						*Track.SlotName.ToString(), *Skeleton->GetName()));
				}
			}
		}

		TSet<FName> Names;
		TMap<int32, FName> Frames;
		for (const FCompositeSection& Section : Montage.CompositeSections)
		{
			const int32 Frame = FrameAt(Montage, Section.GetTime());
			if (Section.SectionName.IsNone())
			{
				AnimBenchChecks::Add(Results, Label, MontageSections, TEXT("A section has no name."), Frame);
			}
			else if (Names.Contains(Section.SectionName))
			{
				AnimBenchChecks::Add(Results, Label, MontageSections, FString::Printf(TEXT("Two sections are called '%s'."), *Section.SectionName.ToString()), Frame);
			}
			Names.Add(Section.SectionName);
			if (const FName* Other = Frames.Find(Frame))
			{
				AnimBenchChecks::Add(Results, Label, MontageSections, FString::Printf(TEXT("Sections '%s' and '%s' are on the same frame."), *Other->ToString(), *Section.SectionName.ToString()), Frame);
			}
			Frames.Add(Frame, Section.SectionName);
		}
		for (const FCompositeSection& Section : Montage.CompositeSections)
		{
			if (!Section.NextSectionName.IsNone() && !Names.Contains(Section.NextSectionName))
			{
				AnimBenchChecks::Add(Results, Label, MontageSections, FString::Printf(TEXT("Section '%s' goes on to '%s', which does not exist."),
					*Section.SectionName.ToString(), *Section.NextSectionName.ToString()), FrameAt(Montage, Section.GetTime()));
			}
		}

		CheckNotifies(Montage, Label, Results);
	}

	void CheckBlendSpace(const UBlendSpace& BlendSpace, const FString& Label, TArray<FAnimBenchCheckResult>& Results)
	{
		const TArray<FBlendSample>& Samples = BlendSpace.GetBlendSamples();
		if (Samples.IsEmpty())
		{
			AnimBenchChecks::Add(Results, Label, BlendSpaceSamples, TEXT("It has no samples."));
			return;
		}

		float MinLength = TNumericLimits<float>::Max();
		float MaxLength = 0.f;
		int32 NumAnimated = 0;
		int32 NumWithMarkers = 0;
		int32 NumAdditive = 0;
		int32 NumRootMotion = 0;
		TSet<FName> SharedMarkers;
		bool bFirst = true;
		for (const FBlendSample& Sample : Samples)
		{
			const UAnimSequence* Animation = Sample.Animation;
			if (!Animation)
			{
				AnimBenchChecks::Add(Results, Label, BlendSpaceSamples, FString::Printf(TEXT("The sample at (%.1f, %.1f) has no animation."), Sample.SampleValue.X, Sample.SampleValue.Y));
				continue;
			}
#if WITH_EDITORONLY_DATA
			if (!Sample.bIsValid)
			{
				AnimBenchChecks::Add(Results, Label, BlendSpaceSamples, FString::Printf(TEXT("The sample %s at (%.1f, %.1f) is invalid (outside the axes, or on top of another)."),
					*Animation->GetName(), Sample.SampleValue.X, Sample.SampleValue.Y));
			}
#endif
			++NumAnimated;
			MinLength = FMath::Min(MinLength, Animation->GetPlayLength());
			MaxLength = FMath::Max(MaxLength, Animation->GetPlayLength());
			NumAdditive += Animation->AdditiveAnimType != AAT_None ? 1 : 0;
			NumRootMotion += Animation->bEnableRootMotion ? 1 : 0;

			TSet<FName> Markers;
			for (const FAnimSyncMarker& Marker : Animation->AuthoredSyncMarkers)
			{
				Markers.Add(Marker.MarkerName);
			}
			NumWithMarkers += Markers.IsEmpty() ? 0 : 1;
			SharedMarkers = bFirst ? Markers : SharedMarkers.Intersect(Markers);
			bFirst = false;
		}
		if (NumAnimated == 0)
		{
			return;
		}

		const float Percent = GetDefault<UAnimBenchSettings>()->BlendSpaceLengthPercent;
		if (MaxLength > 0.f && (MaxLength - MinLength) > Percent * 0.01f * MaxLength && SharedMarkers.IsEmpty())
		{
			AnimBenchChecks::Add(Results, Label, BlendSpaceSync, FString::Printf(
				TEXT("Sample lengths run from %.2fs to %.2fs and no sync marker is shared by every sample, so the feet will drift as it blends. Add foot sync markers to the clips (Content Browser > AnimBench > Add Foot Sync Markers)."),
				MinLength, MaxLength));
		}
		else if (NumWithMarkers > 0 && NumWithMarkers < NumAnimated)
		{
			AnimBenchChecks::Add(Results, Label, BlendSpaceSync, FString::Printf(TEXT("Only %d of %d samples have sync markers."), NumWithMarkers, NumAnimated));
		}
		if (NumAdditive > 0 && NumAdditive < NumAnimated)
		{
			AnimBenchChecks::Add(Results, Label, BlendSpaceAdditiveMix, FString::Printf(TEXT("It mixes additive and full-pose samples (%d of %d additive)."), NumAdditive, NumAnimated));
		}
		if (NumRootMotion > 0 && NumRootMotion < NumAnimated)
		{
			AnimBenchChecks::Add(Results, Label, BlendSpaceRootMotionMix, FString::Printf(TEXT("It mixes root motion and in-place samples (%d of %d with root motion)."), NumRootMotion, NumAnimated));
		}
	}

	FString Enum(const UEnum* Type, int64 Value)
	{
		return Type ? Type->GetNameStringByValue(Value) : FString::FromInt(static_cast<int32>(Value));
	}
}

EAnimBenchCheckSeverity AnimBenchChecks::GetSeverity(FName Check)
{
	const FEnumProperty* Property = FindFProperty<FEnumProperty>(UAnimBenchSettings::StaticClass(), Check);
	if (!Property || Property->GetEnum() != StaticEnum<EAnimBenchCheckSeverity>())
	{
		return EAnimBenchCheckSeverity::Off;
	}
	return *Property->ContainerPtrToValuePtr<EAnimBenchCheckSeverity>(GetDefault<UAnimBenchSettings>());
}

void AnimBenchChecks::Add(TArray<FAnimBenchCheckResult>& Results, const FString& Asset, FName Check, const FString& Message, int32 Frame)
{
	const EAnimBenchCheckSeverity Severity = GetSeverity(Check);
	if (Severity == EAnimBenchCheckSeverity::Off)
	{
		return;
	}
	FAnimBenchCheckResult& Result = Results.AddDefaulted_GetRef();
	Result.Asset = Asset;
	Result.Check = Check;
	Result.Severity = Severity;
	Result.Message = Message;
	Result.Frame = Frame;
}

void AnimBenchChecks::CheckAdditiveBase(const FString& AssetLabel, const USkeleton* Skeleton, EAdditiveAnimationType AdditiveType,
	EAdditiveBasePoseType BasePoseType, const UAnimSequence* BaseClip, int32 BaseFrame, TArray<FAnimBenchCheckResult>& Results)
{
	using namespace AnimBenchChecksPrivate;
	if (AdditiveType == AAT_None || (BasePoseType != ABPT_AnimScaled && BasePoseType != ABPT_AnimFrame))
	{
		return;
	}
	const FString Type = Enum(StaticEnum<EAdditiveBasePoseType>(), BasePoseType);
	if (!BaseClip)
	{
		Add(Results, AssetLabel, AdditiveBasePose, FString::Printf(TEXT("It is additive with base pose type %s, which needs a base pose animation, and it has none."), *Type));
	}
	else if (Skeleton && BaseClip->GetSkeleton() != Skeleton)
	{
		Add(Results, AssetLabel, AdditiveBasePose, FString::Printf(TEXT("Its additive base pose animation %s is for skeleton %s, not %s: the character will be distorted or vanish."),
			*BaseClip->GetName(), *SkeletonName(BaseClip->GetSkeleton()), *SkeletonName(Skeleton)));
	}
	else if (BasePoseType == ABPT_AnimFrame && BaseFrame >= BaseClip->GetNumberOfSampledKeys())
	{
		Add(Results, AssetLabel, AdditiveBasePose, FString::Printf(TEXT("Its base pose frame %d is past the end of %s (%d frames)."),
			BaseFrame, *BaseClip->GetName(), BaseClip->GetNumberOfSampledKeys()));
	}
}

void AnimBenchChecks::CheckMotion(const UAnimSequence& Animation, const FString& AssetLabel, const FAnimBenchMotionSettings& Settings,
	TArray<FAnimBenchCheckResult>& Results)
{
	using namespace AnimBenchChecksPrivate;
	const IAnimationDataModel* Model = Animation.GetDataModel();
	const USkeleton* Skeleton = Animation.GetSkeleton();
	if (!Model || !Skeleton || Model->GetNumberOfKeys() < 2)
	{
		return;
	}
	const UAnimBenchSettings* Thresholds = GetDefault<UAnimBenchSettings>();
	const FReferenceSkeleton& RefSkeleton = Skeleton->GetReferenceSkeleton();
	const int32 LastKey = Model->GetNumberOfKeys() - 1;
	const FName RootName = RefSkeleton.GetNum() > 0 ? RefSkeleton.GetBoneName(0) : NAME_None;
	TArray<FName> Tracks;
	Model->GetBoneTrackNames(Tracks);

	// Loop seam: every bone but the root (whose travel is root motion) should end where it started.
	if (Settings.bLoop)
	{
		FName WorstBone;
		double WorstDistance = 0.0;
		double WorstAngle = 0.0;
		for (const FName& Track : Tracks)
		{
			if (Track == RootName)
			{
				continue;
			}
			const FTransform First = Model->GetBoneTrackTransform(Track, FFrameNumber(0));
			const FTransform Last = Model->GetBoneTrackTransform(Track, FFrameNumber(LastKey));
			const double Distance = (First.GetLocation() - Last.GetLocation()).Size();
			const double Angle = FMath::RadiansToDegrees(First.GetRotation().AngularDistance(Last.GetRotation()));
			if ((Distance > Thresholds->LoopSeamDistance || Angle > Thresholds->LoopSeamAngle)
				&& Distance / FMath::Max(Thresholds->LoopSeamDistance, 0.001f) + Angle / FMath::Max(Thresholds->LoopSeamAngle, 0.001f)
					> WorstDistance / FMath::Max(Thresholds->LoopSeamDistance, 0.001f) + WorstAngle / FMath::Max(Thresholds->LoopSeamAngle, 0.001f))
			{
				WorstBone = Track;
				WorstDistance = Distance;
				WorstAngle = Angle;
			}
		}
		if (!WorstBone.IsNone())
		{
			Add(Results, AssetLabel, LoopSeam, FString::Printf(
				TEXT("Loop is on, but the last frame does not match the first (%s is %.2f cm and %.1f degrees off), so it pops each time it loops. Make the last frame match the first, or turn Loop off."),
				*WorstBone.ToString(), WorstDistance, WorstAngle), LastKey + Settings.FrameOffset);
		}
	}

	// Root motion: on with a root that stays put, or off with a root that travels (the character snaps back).
	if (!RootName.IsNone() && Tracks.Contains(RootName))
	{
		const FTransform First = Model->GetBoneTrackTransform(RootName, FFrameNumber(0));
		const FTransform Last = Model->GetBoneTrackTransform(RootName, FFrameNumber(LastKey));
		const double Travel = (Last.GetLocation() - First.GetLocation()).Size();
		const double Turn = FMath::RadiansToDegrees(First.GetRotation().AngularDistance(Last.GetRotation()));
		if (Settings.bEnableRootMotion && Travel < 1.0 && Turn < 1.0)
		{
			Add(Results, AssetLabel, RootMotion, TEXT("Root motion is on, but the root bone does not move, so nothing moves the character. Turn root motion off, or animate the root."), LastKey + Settings.FrameOffset);
		}
		else if (!Settings.bEnableRootMotion && !Settings.bForceRootLock && Travel > 5.0)
		{
			Add(Results, AssetLabel, RootMotion, FString::Printf(
				TEXT("The root bone travels %.0f cm, but root motion is off and Force Root Lock is off, so the character snaps back %s. Turn on root motion, or Force Root Lock for an in-place animation."),
				Travel, Settings.bLoop ? TEXT("each time it loops") : TEXT("when it ends")), LastKey + Settings.FrameOffset);
		}
	}

	// Foot sync markers: a loop that travels needs them to blend with other locomotion without the feet drifting.
	if (Settings.bLoop && !Settings.bHasSyncMarkers)
	{
		FAnimBenchFootBones Feet;
		FAnimBenchFootAnalysis Analysis;
		FString Error;
		if (AnimBenchDialogs::GetFootBones(Skeleton, Feet, /*bAsk*/ false) && AnimBenchAnalyzeFeet(Animation, Feet.LeftFoot, Feet.RightFoot, Analysis, Error)
			&& Analysis.bTravels && Analysis.GetSpeed() > 20.0f)
		{
			Add(Results, AssetLabel, FootSyncMarkers, FString::Printf(
				TEXT("It loops and travels (%.0f cm/s) but has no sync markers, so in a blend space the feet will drift. Add them with Timing > Add Foot Sync Markers (or Content Browser > AnimBench)."),
				Analysis.GetSpeed()));
		}
	}

	// Stretched bones: a bone whose length (its offset from its parent) changes during the animation by more than the threshold, measured
	// against its reference length. (Not the difference from the reference pose itself: bought and retargeted animations are often a few
	// percent off it on purpose, the whole way through.) The root, the root's children (the pelvis moves) and helper bones are left out.
	struct FStretch { FName Bone; double Percent; int32 Key; };
	TArray<FStretch> Stretched;
	for (const FName& Track : Settings.bCheckStretch ? Tracks : TArray<FName>())
	{
		const int32 Index = RefSkeleton.FindBoneIndex(Track);
		const int32 Parent = Index > 0 ? RefSkeleton.GetParentIndex(Index) : INDEX_NONE;
		if (Index <= 0 || Parent <= 0 || Thresholds->IsHelperBone(Track))
		{
			continue;
		}
		const double RefLength = RefSkeleton.GetRefBonePose()[Index].GetLocation().Size();
		if (RefLength < 0.5)
		{
			continue;
		}
		TArray<FTransform> Keys;
		Model->GetBoneTrackTransforms(Track, Keys);
		if (Keys.IsEmpty())
		{
			continue;
		}
		double Shortest = TNumericLimits<double>::Max();
		double Longest = 0.0;
		int32 LongestKey = 0;
		int32 ShortestKey = 0;
		for (int32 Key = 0; Key < Keys.Num(); ++Key)
		{
			const double Length = Keys[Key].GetLocation().Size();
			if (Length < Shortest) { Shortest = Length; ShortestKey = Key; }
			if (Length > Longest) { Longest = Length; LongestKey = Key; }
		}
		const double Percent = (Longest - Shortest) / RefLength * 100.0;
		if (Percent > Thresholds->StretchedBonePercent)
		{
			Stretched.Add({ Track, Percent, FMath::Max(LongestKey, ShortestKey) });
		}
	}
	if (!Stretched.IsEmpty())
	{
		Stretched.Sort([](const FStretch& A, const FStretch& B) { return FMath::Abs(A.Percent) > FMath::Abs(B.Percent); });
		TArray<FString> Parts;
		for (int32 Index = 0; Index < FMath::Min(Stretched.Num(), 5); ++Index)
		{
			Parts.Add(FString::Printf(TEXT("%s %.1f%%"), *Stretched[Index].Bone.ToString(), Stretched[Index].Percent));
		}
		Add(Results, AssetLabel, StretchedBones, FString::Printf(
			TEXT("%d bone(s) change length during the animation (by this much of their length): %s%s. A bone that stretches and shrinks usually comes from moving an FK control; key its location back."),
			Stretched.Num(), *FString::Join(Parts, TEXT(", ")), Stretched.Num() > 5 ? TEXT(", ...") : TEXT("")), Stretched[0].Key + Settings.FrameOffset);
	}
}

void AnimBenchChecks::CheckAsset(const UObject* Asset, const USkeleton* ExpectedSkeleton, TArray<FAnimBenchCheckResult>& Results)
{
	using namespace AnimBenchChecksPrivate;
	const UAnimationAsset* Animation = Cast<UAnimationAsset>(Asset);
	if (!Animation)
	{
		return;
	}
	const FString Label = Animation->GetPathName();
	const USkeleton* Skeleton = Animation->GetSkeleton();
	if (ExpectedSkeleton && Skeleton != ExpectedSkeleton)
	{
		Add(Results, Label, WrongSkeleton, FString::Printf(TEXT("It uses skeleton %s, not %s."), *SkeletonName(Skeleton), *ExpectedSkeleton->GetName()));
	}

	if (const UAnimSequence* Sequence = Cast<UAnimSequence>(Animation))
	{
		if (Sequence->GetPlayLength() <= UE_KINDA_SMALL_NUMBER)
		{
			Add(Results, Label, ZeroLength, TEXT("It has no length."));
			return;
		}
		CheckAdditiveBase(Label, Skeleton, Sequence->AdditiveAnimType, Sequence->RefPoseType, Sequence->RefPoseSeq, Sequence->RefFrameIndex, Results);
		CheckNotifies(*Sequence, Label, Results);

		FAnimBenchMotionSettings Motion;
		Motion.bLoop = Sequence->bLoop;
		Motion.bEnableRootMotion = Sequence->bEnableRootMotion;
		Motion.bForceRootLock = Sequence->bForceRootLock;
		Motion.bHasSyncMarkers = !Sequence->AuthoredSyncMarkers.IsEmpty();
		if (Sequence->AdditiveAnimType == AAT_None) // an additive clip's keys are offsets, not a pose
		{
			CheckMotion(*Sequence, Label, Motion, Results);
		}
	}
	else if (const UAnimMontage* Montage = Cast<UAnimMontage>(Animation))
	{
		if (Montage->GetPlayLength() <= UE_KINDA_SMALL_NUMBER)
		{
			Add(Results, Label, ZeroLength, TEXT("It has no length."));
		}
		CheckMontage(*Montage, Label, Results);
	}
	else if (const UBlendSpace* BlendSpace = Cast<UBlendSpace>(Animation))
	{
		CheckBlendSpace(*BlendSpace, Label, Results);
	}
}

TArray<FString> AnimBenchChecks::Describe(const UObject* Asset)
{
	using namespace AnimBenchChecksPrivate;
	TArray<FString> Lines;
	const UAnimationAsset* Animation = Cast<UAnimationAsset>(Asset);
	if (!Animation)
	{
		Lines.Add(FString::Printf(TEXT("%s is not an animation asset."), *GetNameSafe(Asset)));
		return Lines;
	}
	Lines.Add(FString::Printf(TEXT("%s (%s), skeleton %s"), *Animation->GetPathName(), *Animation->GetClass()->GetName(), *SkeletonName(Animation->GetSkeleton())));

	const auto NotifiesAndCurves = [&Lines](const UAnimSequenceBase& Base)
	{
		for (const FAnimNotifyEvent& Event : Base.Notifies)
		{
			const FString Name = Event.NotifyStateClass ? Event.NotifyStateClass->GetClass()->GetName()
				: (Event.Notify ? Event.Notify->GetClass()->GetName() : Event.NotifyName.ToString());
			if (Event.GetDuration() > 0.f)
			{
				Lines.Add(FString::Printf(TEXT("Notify state %s at %.3fs for %.3fs"), *Name, Event.GetTriggerTime(), Event.GetDuration()));
			}
			else
			{
				Lines.Add(FString::Printf(TEXT("Notify %s at %.3fs"), *Name, Event.GetTriggerTime()));
			}
		}
		TArray<FName> Curves;
		UAnimationBlueprintLibrary::GetAnimationCurveNames(&Base, ERawCurveTrackTypes::RCT_Float, Curves);
		for (const FName& Curve : Curves)
		{
			TArray<float> Times;
			TArray<float> Values;
			UAnimationBlueprintLibrary::GetFloatKeys(const_cast<UAnimSequenceBase*>(&Base), Curve, Times, Values); // only reads
			Lines.Add(FString::Printf(TEXT("Curve %s, %d keys"), *Curve.ToString(), Times.Num()));
		}
	};

	if (const UAnimSequence* Sequence = Cast<UAnimSequence>(Animation))
	{
		Lines.Add(FString::Printf(TEXT("Length %.3fs, %d frames at %s, rate scale %.2f, loop %s"), Sequence->GetPlayLength(), Sequence->GetNumberOfSampledKeys(),
			*Sequence->GetSamplingFrameRate().ToPrettyText().ToString(), Sequence->RateScale, Sequence->bLoop ? TEXT("on") : TEXT("off")));
		Lines.Add(FString::Printf(TEXT("Root motion %s, root lock %s%s"), Sequence->bEnableRootMotion ? TEXT("on") : TEXT("off"),
			*Enum(StaticEnum<ERootMotionRootLock::Type>(), Sequence->RootMotionRootLock), Sequence->bForceRootLock ? TEXT(" (forced)") : TEXT("")));
		if (Sequence->AdditiveAnimType != AAT_None)
		{
			Lines.Add(FString::Printf(TEXT("Additive %s, base %s, base clip %s (frame %d)"), *Enum(StaticEnum<EAdditiveAnimationType>(), Sequence->AdditiveAnimType),
				*Enum(StaticEnum<EAdditiveBasePoseType>(), Sequence->RefPoseType), *GetPathNameSafe(Sequence->RefPoseSeq), Sequence->RefFrameIndex));
		}
		else
		{
			Lines.Add(TEXT("Not additive"));
		}
		Lines.Add(FString::Printf(TEXT("Interpolation %s, bone compression %s, curve compression %s"),
			*Enum(StaticEnum<EAnimInterpolationType>(), static_cast<int64>(Sequence->Interpolation)),
			*GetNameSafe(Sequence->BoneCompressionSettings.Get()), *GetNameSafe(Sequence->CurveCompressionSettings.Get())));
		TArray<FAnimSyncMarker> Markers = Sequence->AuthoredSyncMarkers;
		Markers.Sort([](const FAnimSyncMarker& A, const FAnimSyncMarker& B) { return A.Time < B.Time; });
		for (const FAnimSyncMarker& Marker : Markers)
		{
			Lines.Add(FString::Printf(TEXT("Sync marker %s at %.3fs"), *Marker.MarkerName.ToString(), Marker.Time));
		}
		NotifiesAndCurves(*Sequence);
	}
	else if (const UAnimMontage* Montage = Cast<UAnimMontage>(Animation))
	{
		Lines.Add(FString::Printf(TEXT("Length %.3fs, rate scale %.2f, blend in %.2fs, blend out %.2fs"), Montage->GetPlayLength(), Montage->RateScale,
			Montage->BlendIn.GetBlendTime(), Montage->BlendOut.GetBlendTime()));
		for (const FSlotAnimationTrack& Track : Montage->SlotAnimTracks)
		{
			Lines.Add(FString::Printf(TEXT("Slot %s, %d segments"), *Track.SlotName.ToString(), Track.AnimTrack.AnimSegments.Num()));
		}
		for (const FCompositeSection& Section : Montage->CompositeSections)
		{
			Lines.Add(FString::Printf(TEXT("Section %s at %.3fs, next %s"), *Section.SectionName.ToString(), Section.GetTime(), *Section.NextSectionName.ToString()));
		}
		NotifiesAndCurves(*Montage);
	}
	else if (const UBlendSpace* BlendSpace = Cast<UBlendSpace>(Animation))
	{
		const int32 NumAxes = BlendSpace->IsA<UBlendSpace1D>() ? 1 : 2;
		for (int32 Axis = 0; Axis < NumAxes; ++Axis)
		{
			const FBlendParameter& Parameter = BlendSpace->GetBlendParameter(Axis);
			Lines.Add(FString::Printf(TEXT("Axis %d '%s': %.2f to %.2f, %d divisions%s%s"), Axis, *Parameter.DisplayName, Parameter.Min, Parameter.Max,
				Parameter.GridNum, Parameter.bSnapToGrid ? TEXT(", snap") : TEXT(""), Parameter.bWrapInput ? TEXT(", wraps") : TEXT("")));
		}
		for (const FBlendSample& Sample : BlendSpace->GetBlendSamples())
		{
			Lines.Add(FString::Printf(TEXT("Sample (%.2f, %.2f) %s, rate %.2f"), Sample.SampleValue.X, Sample.SampleValue.Y, *GetNameSafe(Sample.Animation), Sample.RateScale));
		}
	}
	return Lines;
}

void AnimBenchChecks::Sort(TArray<FAnimBenchCheckResult>& Results)
{
	Results.StableSort([](const FAnimBenchCheckResult& A, const FAnimBenchCheckResult& B)
	{
		if (A.Severity != B.Severity)
		{
			return A.Severity > B.Severity; // errors first
		}
		if (A.Asset != B.Asset)
		{
			return A.Asset < B.Asset;
		}
		return A.Frame < B.Frame;
	});
}

bool AnimBenchChecks::HasErrors(const TArray<FAnimBenchCheckResult>& Results)
{
	return Results.ContainsByPredicate([](const FAnimBenchCheckResult& Result) { return Result.Severity == EAnimBenchCheckSeverity::Error; });
}

FString AnimBenchChecks::ToLine(const FAnimBenchCheckResult& Result)
{
	return FString::Printf(TEXT("%-7s %s%s: %s"), Result.Severity == EAnimBenchCheckSeverity::Error ? TEXT("Error") : TEXT("Warning"),
		*FPackageName::ObjectPathToObjectName(Result.Asset), Result.Frame >= 0 ? *FString::Printf(TEXT(" (frame %d)"), Result.Frame) : TEXT(""), *Result.Message);
}
