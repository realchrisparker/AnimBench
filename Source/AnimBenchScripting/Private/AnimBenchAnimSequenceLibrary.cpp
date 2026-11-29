// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchAnimSequenceLibrary.h"
#include "AnimBenchLog.h"
#include "AnimBenchScriptingUtils.h"
#include "AnimBenchFootAnalysis.h"
#include "AnimationBlueprintLibrary.h"
#include "Animation/AnimBoneCompressionSettings.h"
#include "Animation/AnimCurveCompressionSettings.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "ScopedTransaction.h"

#define LOCTEXT_NAMESPACE "AnimBenchAnimSequenceLibrary"

namespace AnimBenchAnimSequence
{
	void EnsureNotifyTrack(UAnimSequenceBase* Sequence, const FName TrackName)
	{
		if (!UAnimationBlueprintLibrary::IsValidAnimNotifyTrackName(Sequence, TrackName))
		{
			UAnimationBlueprintLibrary::AddAnimationNotifyTrack(Sequence, TrackName);
		}
	}

	bool HasAnyOverride(const FAnimBenchAnimSequenceSettings& Settings)
	{
		return Settings.bOverride_EnableRootMotion || Settings.bOverride_RootMotionRootLock || Settings.bOverride_ForceRootLock
			|| Settings.bOverride_Loop || Settings.bOverride_RateScale || Settings.bOverride_Additive || Settings.bOverride_Interpolation
			|| (Settings.bOverride_BoneCompression && IsValid(Settings.BoneCompressionSettings))
			|| (Settings.bOverride_CurveCompression && IsValid(Settings.CurveCompressionSettings));
	}

	/**
	 * A notify whose class could not be loaded: it keeps its name, but has neither a notify nor a notify state object. A skeleton's named
	 * notifies (Footstep and the like, handled by the Anim Blueprint) have no object either, but are working notifies: they are left out.
	 */
	bool IsMissingClass(const FAnimNotifyEvent& Event, const USkeleton* Skeleton)
	{
		return !Event.NotifyName.IsNone() && !Event.Notify && !Event.NotifyStateClass && !(Skeleton && Skeleton->AnimationNotifies.Contains(Event.NotifyName));
	}
}

int32 UAnimBenchAnimSequenceLibrary::ApplySequenceSettings(const TArray<UAnimSequence*>& Sequences, const FAnimBenchAnimSequenceSettings& Settings)
{
	if (!AnimBenchAnimSequence::HasAnyOverride(Settings))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ApplySequenceSettings: no setting has its override turned on, so there is nothing to write."));
		return 0;
	}

	const bool bNeedsBaseClip = Settings.bOverride_Additive && Settings.AdditiveAnimType != AAT_None
		&& (Settings.RefPoseType == ABPT_AnimScaled || Settings.RefPoseType == ABPT_AnimFrame);
	if (bNeedsBaseClip && !IsValid(Settings.RefPoseSeq))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ApplySequenceSettings: Ref Pose Type %s needs a base pose clip (Ref Pose Seq)."),
			*StaticEnum<EAdditiveBasePoseType>()->GetNameStringByValue(Settings.RefPoseType));
		return 0;
	}

	if (bNeedsBaseClip && Settings.RefPoseSeq->AdditiveAnimType != AAT_None)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ApplySequenceSettings: base pose clip %s is itself additive."), *Settings.RefPoseSeq->GetName());
		return 0;
	}

	TOptional<FScopedTransaction> Transaction;
	int32 NumChanged = 0;
	for (UAnimSequence* Sequence : Sequences)
	{
		if (!IsValid(Sequence))
		{
			continue;
		}

		if (bNeedsBaseClip && Settings.RefPoseSeq->GetSkeleton() != Sequence->GetSkeleton())
		{
			UE_LOG(LogAnimBench, Warning, TEXT("ApplySequenceSettings: skipped %s: base pose clip %s is on another skeleton."),
				*Sequence->GetName(), *Settings.RefPoseSeq->GetName());
			continue;
		}

		if (bNeedsBaseClip && Settings.RefPoseSeq == Sequence)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("ApplySequenceSettings: skipped %s: it cannot be its own base pose clip."), *Sequence->GetName());
			continue;
		}

		if (!Transaction.IsSet())
		{
			Transaction.Emplace(LOCTEXT("ApplySequenceSettings", "Apply Sequence Settings"));
		}

		Sequence->Modify();
		if (Settings.bOverride_EnableRootMotion)
		{
			Sequence->bEnableRootMotion = Settings.bEnableRootMotion;
		}

		if (Settings.bOverride_RootMotionRootLock)
		{
			Sequence->RootMotionRootLock = Settings.RootMotionRootLock;
		}

		if (Settings.bOverride_ForceRootLock)
		{
			Sequence->bForceRootLock = Settings.bForceRootLock;
		}

		if (Settings.bOverride_Loop)
		{
			Sequence->bLoop = Settings.bLoop;
		}

		if (Settings.bOverride_RateScale)
		{
			Sequence->RateScale = Settings.RateScale;
		}

		if (Settings.bOverride_Additive)
		{
			Sequence->AdditiveAnimType = Settings.AdditiveAnimType;
			Sequence->RefPoseType = Settings.RefPoseType;
			Sequence->RefPoseSeq = Settings.RefPoseSeq;
			Sequence->RefFrameIndex = Settings.RefFrameIndex;
		}

		if (Settings.bOverride_Interpolation)
		{
			Sequence->Interpolation = Settings.Interpolation;
		}

		if (Settings.bOverride_BoneCompression && IsValid(Settings.BoneCompressionSettings))
		{
			Sequence->BoneCompressionSettings = Settings.BoneCompressionSettings;
		}

		if (Settings.bOverride_CurveCompression && IsValid(Settings.CurveCompressionSettings))
		{
			Sequence->CurveCompressionSettings = Settings.CurveCompressionSettings;
		}

		// One rebuild per sequence: recompresses and re-caches additive data, like an edit in the Details panel.
		Sequence->PostEditChange();
		Sequence->MarkPackageDirty();
		++NumChanged;
	}

	return NumChanged;
}

int32 UAnimBenchAnimSequenceLibrary::AddFootSyncMarkers(UAnimSequence* Sequence, const FName LeftFootBone, const FName RightFootBone,
	const FName LeftMarker, const FName RightMarker, const FName TrackName)
{
	if (!IsValid(Sequence) || LeftMarker.IsNone() || RightMarker.IsNone() || TrackName.IsNone())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddFootSyncMarkers: needs a sequence, two marker names and a track name."));
		return 0;
	}

	if (AnimBenchScripting::IsExportNotifyTrack(TEXT("AddFootSyncMarkers"), TrackName))
	{
		return 0;
	}

	FAnimBenchFootAnalysis Analysis;
	FString Error;
	if (!AnimBenchAnalyzeFeet(*Sequence, LeftFootBone, RightFootBone, Analysis, Error))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddFootSyncMarkers: %s"), *Error);
		return 0;
	}

	if (Analysis.LeftPlants.IsEmpty() && Analysis.RightPlants.IsEmpty())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddFootSyncMarkers: %s: no foot plants found (the feet barely move up and down)."), *Sequence->GetName());
		return 0;
	}

	const FScopedTransaction Transaction(LOCTEXT("AddFootSyncMarkers", "Add Foot Sync Markers"));
	Sequence->Modify();
	AnimBenchAnimSequence::EnsureNotifyTrack(Sequence, TrackName);
	UAnimationBlueprintLibrary::RemoveAnimationSyncMarkersByName(Sequence, LeftMarker);
	UAnimationBlueprintLibrary::RemoveAnimationSyncMarkersByName(Sequence, RightMarker);

	for (const float Time : Analysis.LeftPlants)
	{
		UAnimationBlueprintLibrary::AddAnimationSyncMarker(Sequence, LeftMarker, Time, TrackName);
	}

	for (const float Time : Analysis.RightPlants)
	{
		UAnimationBlueprintLibrary::AddAnimationSyncMarker(Sequence, RightMarker, Time, TrackName);
	}

	Sequence->MarkPackageDirty();
	return Analysis.LeftPlants.Num() + Analysis.RightPlants.Num();
}

bool UAnimBenchAnimSequenceLibrary::GetAnimMoveSpeed(UAnimSequence* Sequence, FVector& OutVelocity, float& OutSpeed, float& OutDirection,
	const FName LeftFootBone, const FName RightFootBone, const float MeshForwardYaw)
{
	OutVelocity = FVector::ZeroVector;
	OutSpeed = 0.f;
	OutDirection = 0.f;

	if (!IsValid(Sequence))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("GetAnimMoveSpeed: needs a sequence."));
		return false;
	}

	FAnimBenchFootAnalysis Analysis;
	FString Error;
	if (!AnimBenchAnalyzeFeet(*Sequence, LeftFootBone, RightFootBone, Analysis, Error))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("GetAnimMoveSpeed: %s"), *Error);
		return false;
	}

	if (!Analysis.bTravels)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("GetAnimMoveSpeed: %s: the root does not move and the feet barely move up and down, so there is nothing to measure."),
			*Sequence->GetName());
		return false;
	}

	OutVelocity = FVector(Analysis.Velocity.X, Analysis.Velocity.Y, 0.0);
	OutSpeed = Analysis.GetSpeed();
	OutDirection = Analysis.GetDirection(MeshForwardYaw);
	return true;
}

int32 UAnimBenchAnimSequenceLibrary::AddNotifiesAtSyncMarkers(UAnimSequence* Sequence, const TArray<FName>& MarkerNames,
	const TSubclassOf<UAnimNotify> NotifyClass, const FName NotifyTrackName, const bool bClearTrack)
{
	if (!IsValid(Sequence) || !NotifyClass || MarkerNames.IsEmpty() || NotifyTrackName.IsNone())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddNotifiesAtSyncMarkers: needs a sequence, marker names, a notify class and a track name."));
		return 0;
	}

	if (AnimBenchScripting::IsExportNotifyTrack(TEXT("AddNotifiesAtSyncMarkers"), NotifyTrackName))
	{
		return 0;
	}

	TArray<FAnimSyncMarker> Markers;
	UAnimationBlueprintLibrary::GetAnimationSyncMarkers(Sequence, Markers);
	Markers.RemoveAll([&MarkerNames](const FAnimSyncMarker& Marker) { return !MarkerNames.Contains(Marker.MarkerName); });
	if (Markers.IsEmpty())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddNotifiesAtSyncMarkers: %s has no sync marker with one of the given names."), *Sequence->GetName());
		return 0;
	}

	const FScopedTransaction Transaction(LOCTEXT("AddNotifiesAtMarkers", "Add Notifies at Sync Markers"));
	Sequence->Modify();
	if (bClearTrack && UAnimationBlueprintLibrary::IsValidAnimNotifyTrackName(Sequence, NotifyTrackName))
	{
		UAnimationBlueprintLibrary::RemoveAnimationNotifyEventsByTrack(Sequence, NotifyTrackName);
	}

	AnimBenchAnimSequence::EnsureNotifyTrack(Sequence, NotifyTrackName);

	int32 NumAdded = 0;
	for (const FAnimSyncMarker& Marker : Markers)
	{
		if (UAnimationBlueprintLibrary::AddAnimationNotifyEvent(Sequence, NotifyTrackName, Marker.Time, NotifyClass))
		{
			++NumAdded;
		}
	}

	Sequence->MarkPackageDirty();
	return NumAdded;
}

TArray<UAnimNotifyState*> UAnimBenchAnimSequenceLibrary::ReplaceNotifyStates(UAnimSequenceBase* Asset, const FName NotifyName,
	const TSubclassOf<UAnimNotifyState> NotifyStateClass)
{
	TArray<UAnimNotifyState*> Created;
	if (!IsValid(Asset) || NotifyName.IsNone() || !NotifyStateClass)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ReplaceNotifyStates: needs an animation, a notify name and a notify state class."));
		return Created;
	}

	const bool bHasMatch = Asset->Notifies.ContainsByPredicate([NotifyName](const FAnimNotifyEvent& Event) { return Event.NotifyName == NotifyName; });
	if (!bHasMatch)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ReplaceNotifyStates: %s has no notify named '%s'."), *Asset->GetName(), *NotifyName.ToString());
		return Created;
	}

	const FScopedTransaction Transaction(LOCTEXT("ReplaceNotifyStates", "Replace Notify States"));
	Asset->Modify();

	// The name the editor gives a notify state added by hand: the class name without the AnimNotifyState_ prefix.
	const FName NewNotifyName(*NotifyStateClass->GetName().Replace(TEXT("AnimNotifyState_"), TEXT(""), ESearchCase::CaseSensitive));

	for (FAnimNotifyEvent& Event : Asset->Notifies)
	{
		if (Event.NotifyName != NotifyName)
		{
			continue;
		}

		// A new instance owned by the asset, as the editor creates when a notify state is added by hand.
		UAnimNotifyState* NotifyState = NewObject<UAnimNotifyState>(Asset, NotifyStateClass, NAME_None, RF_Transactional);
		Event.NotifyStateClass = NotifyState;
		Event.Notify = nullptr;
		Event.NotifyName = NewNotifyName;
		Event.TriggerWeightThreshold = NotifyState->GetDefaultTriggerWeightThreshold();
		Created.Add(NotifyState);
	}

	// Rebuild the notify tracks and the cached data the runtime reads.
	Asset->RefreshCacheData();
	Asset->MarkPackageDirty();

	UE_LOG(LogAnimBench, Display, TEXT("ReplaceNotifyStates: %s: %d '%s' notifies now use %s."), *Asset->GetName(), Created.Num(),
		*NotifyName.ToString(), *NotifyStateClass->GetName());
	return Created;
}

TArray<UAnimNotify*> UAnimBenchAnimSequenceLibrary::ReplaceNotifies(UAnimSequenceBase* Asset, const FName NotifyName, const TSubclassOf<UAnimNotify> NotifyClass)
{
	TArray<UAnimNotify*> Created;
	if (!IsValid(Asset) || NotifyName.IsNone() || !NotifyClass)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ReplaceNotifies: needs an animation, a notify name and a notify class."));
		return Created;
	}

	const bool bHasMatch = Asset->Notifies.ContainsByPredicate([NotifyName](const FAnimNotifyEvent& Event) { return Event.NotifyName == NotifyName; });
	if (!bHasMatch)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ReplaceNotifies: %s has no notify named '%s'."), *Asset->GetName(), *NotifyName.ToString());
		return Created;
	}

	const FScopedTransaction Transaction(LOCTEXT("ReplaceNotifies", "Replace Notifies"));
	Asset->Modify();

	// The name the editor gives a notify added by hand: the class name without the AnimNotify_ prefix.
	const FName NewNotifyName(*NotifyClass->GetName().Replace(TEXT("AnimNotify_"), TEXT(""), ESearchCase::CaseSensitive));

	for (FAnimNotifyEvent& Event : Asset->Notifies)
	{
		if (Event.NotifyName != NotifyName)
		{
			continue;
		}

		UAnimNotify* Notify = NewObject<UAnimNotify>(Asset, NotifyClass, NAME_None, RF_Transactional);
		Event.Notify = Notify;
		Event.NotifyStateClass = nullptr;
		Event.NotifyName = NewNotifyName;
		Event.SetDuration(0.f);
		Event.TriggerWeightThreshold = Notify->GetDefaultTriggerWeightThreshold();
		Created.Add(Notify);
	}

	Asset->RefreshCacheData();
	Asset->MarkPackageDirty();

	UE_LOG(LogAnimBench, Display, TEXT("ReplaceNotifies: %s: %d '%s' notifies now use %s."), *Asset->GetName(), Created.Num(),
		*NotifyName.ToString(), *NotifyClass->GetName());
	return Created;
}

TArray<FAnimBenchMissingNotify> UAnimBenchAnimSequenceLibrary::FindMissingNotifies(UAnimSequenceBase* Asset)
{
	TArray<FAnimBenchMissingNotify> Missing;
	if (!IsValid(Asset))
	{
		return Missing;
	}

	for (const FAnimNotifyEvent& Event : Asset->Notifies)
	{
		if (!AnimBenchAnimSequence::IsMissingClass(Event, Asset->GetSkeleton()))
		{
			continue;
		}

		FAnimBenchMissingNotify* Entry = Missing.FindByPredicate([&Event](const FAnimBenchMissingNotify& Existing) { return Existing.NotifyName == Event.NotifyName; });
		if (!Entry)
		{
			Entry = &Missing.AddDefaulted_GetRef();
			Entry->NotifyName = Event.NotifyName;
		}

		++Entry->Count;
		Entry->bHasLength |= Event.GetDuration() > 0.f;
	}

	return Missing;
}

bool UAnimBenchAnimSequenceLibrary::SetCurveWindows(UAnimSequenceBase* Sequence, const FName CurveName, const TArray<FVector2D>& Windows,
	const float BlendTime, const float InsideValue, const float OutsideValue)
{
	if (!IsValid(Sequence) || CurveName.IsNone())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetCurveWindows: needs an animation and a curve name."));
		return false;
	}

	const float Length = Sequence->GetPlayLength();
	if (Length <= UE_KINDA_SMALL_NUMBER)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetCurveWindows: %s has no length."), *Sequence->GetName());
		return false;
	}

	const float Blend = FMath::Max(BlendTime, 0.f);

	// Clamp the windows to the clip and order them; overlapping windows merge.
	TArray<FVector2D> Sorted;
	Sorted.Reserve(Windows.Num());
	for (const FVector2D& Window : Windows)
	{
		const double Start = FMath::Clamp(FMath::Min(Window.X, Window.Y), 0.0, static_cast<double>(Length));
		const double End = FMath::Clamp(FMath::Max(Window.X, Window.Y), 0.0, static_cast<double>(Length));
		if (End > Start)
		{
			Sorted.Emplace(Start, End);
		}
	}

	Sorted.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X; });

	TArray<FVector2D> Merged;
	Merged.Reserve(Sorted.Num());
	for (const FVector2D& Window : Sorted)
	{
		// Windows closer than two ramps would overlap their ramps; join them.
		if (!Merged.IsEmpty() && Window.X <= Merged.Last().Y + 2.0 * Blend)
		{
			Merged.Last().Y = FMath::Max(Merged.Last().Y, Window.Y);
		}
		else
		{
			Merged.Add(Window);
		}
	}

	TArray<float> Times;
	TArray<float> Values;
	Times.Reserve(2 + Merged.Num() * 4);
	Values.Reserve(Times.Max());
	auto AddKey = [&Times, &Values](const double Time, const float Value)
	{
		// Keys must rise strictly; a ramp clipped at a clip end can land on the previous key.
		if (Times.IsEmpty() || Time > Times.Last() + UE_KINDA_SMALL_NUMBER)
		{
			Times.Add(static_cast<float>(Time));
			Values.Add(Value);
		}
		else
		{
			Values.Last() = Value;
		}
	};

	AddKey(0.0, Merged.IsEmpty() || Merged[0].X > 0.0 ? OutsideValue : InsideValue);
	for (const FVector2D& Window : Merged)
	{
		AddKey(FMath::Max(Window.X - Blend, 0.0), Window.X <= 0.0 ? InsideValue : OutsideValue);
		AddKey(Window.X, InsideValue);
		AddKey(Window.Y, InsideValue);
		AddKey(FMath::Min(Window.Y + Blend, static_cast<double>(Length)), Window.Y >= Length ? InsideValue : OutsideValue);
	}

	AddKey(Length, Merged.IsEmpty() || Merged.Last().Y < Length ? OutsideValue : InsideValue);

	const FScopedTransaction Transaction(LOCTEXT("SetCurveWindows", "Set Curve Windows"));
	Sequence->Modify();
	if (UAnimationBlueprintLibrary::DoesCurveExist(Sequence, CurveName, ERawCurveTrackTypes::RCT_Float))
	{
		UAnimationBlueprintLibrary::RemoveCurve(Sequence, CurveName);
	}

	UAnimationBlueprintLibrary::AddCurve(Sequence, CurveName, ERawCurveTrackTypes::RCT_Float);
	UAnimationBlueprintLibrary::AddFloatCurveKeys(Sequence, CurveName, Times, Values);
	Sequence->MarkPackageDirty();
	return true;
}

#undef LOCTEXT_NAMESPACE
