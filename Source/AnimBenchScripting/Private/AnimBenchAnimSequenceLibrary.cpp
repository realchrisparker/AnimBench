// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#include "AnimBenchAnimSequenceLibrary.h"
#include "AnimBenchLog.h"
#include "AnimBenchScriptingUtils.h"
#include "AnimationBlueprintLibrary.h"
#include "AnimPose.h"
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
	/** Fraction of a foot's height range above its lowest point that still counts as planted. */
	constexpr double PlantedHeightFraction = 0.2;

	/** A foot whose height range is under this (cm) is not stepping: there is nothing to find. */
	constexpr double MinFootHeightRange = 1.0;

	/** A clip whose root travels less than this (cm) over its length is in place: its speed comes from the feet. */
	constexpr double MinRootTravel = 1.0;

	/**
	 * Positions of both feet relative to the root bone (component space), one entry per sampled frame of the clip, and how far the
	 * root itself travels (root motion) from the start to the end.
	 */
	struct FFootTrack
	{
		TArray<double> Times;
		TArray<FVector> Left;
		TArray<FVector> Right;
		FVector2D RootTravel = FVector2D::ZeroVector;
		double Length = 0.0;
	};

	bool HasFeet(const TCHAR* Function, const UAnimSequence* Sequence, const FName LeftFootBone, const FName RightFootBone)
	{
		const USkeleton* Skeleton = Sequence->GetSkeleton();
		if (!IsValid(Skeleton))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: %s has no skeleton."), Function, *Sequence->GetName());
			return false;
		}

		const FReferenceSkeleton& RefSkeleton = Skeleton->GetReferenceSkeleton();
		if (RefSkeleton.FindBoneIndex(LeftFootBone) == INDEX_NONE || RefSkeleton.FindBoneIndex(RightFootBone) == INDEX_NONE)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: skeleton %s has no '%s' or '%s' bone."), Function, *Skeleton->GetName(),
				*LeftFootBone.ToString(), *RightFootBone.ToString());
			return false;
		}

		return true;
	}

	bool SampleFeet(const UAnimSequence* Sequence, const FName LeftFootBone, const FName RightFootBone, FFootTrack& OutTrack)
	{
		const FName RootBone = Sequence->GetSkeleton()->GetReferenceSkeleton().GetBoneName(0);
		OutTrack.Length = Sequence->GetPlayLength();
		const double FrameRate = Sequence->GetSamplingFrameRate().AsDecimal();
		const int32 NumSamples = FMath::Max(FMath::RoundToInt32(OutTrack.Length * FrameRate), 2);

		// The last frame of a loop repeats the first, so the feet are sampled over [0, Length); the pose at Length is only for the
		// root's travel.
		TArray<double> Times;
		Times.Reserve(NumSamples + 1);
		for (int32 Index = 0; Index < NumSamples; ++Index)
		{
			Times.Add(OutTrack.Length * Index / NumSamples);
		}
		Times.Add(OutTrack.Length);

		FAnimPoseEvaluationOptions Options;
		Options.EvaluationType = EAnimDataEvalType::Raw;
		Options.bEvaluateCurves = false;
		TArray<FAnimPose> Poses;
		UAnimPoseExtensions::GetAnimPoseAtTimeIntervals(Sequence, Times, Options, Poses);
		if (Poses.Num() != NumSamples + 1)
		{
			return false;
		}

		const FVector RootStart = UAnimPoseExtensions::GetBonePose(Poses[0], RootBone, EAnimPoseSpaces::World).GetLocation();
		const FVector RootEnd = UAnimPoseExtensions::GetBonePose(Poses.Last(), RootBone, EAnimPoseSpaces::World).GetLocation();
		OutTrack.RootTravel = FVector2D(RootEnd.X - RootStart.X, RootEnd.Y - RootStart.Y);
		Poses.Pop();
		Times.Pop();

		OutTrack.Left.Reserve(NumSamples);
		OutTrack.Right.Reserve(NumSamples);
		for (const FAnimPose& Pose : Poses)
		{
			// Relative to the root, a planted foot moves at minus the ground speed whether or not the clip has root motion.
			const FVector Root = UAnimPoseExtensions::GetBonePose(Pose, RootBone, EAnimPoseSpaces::World).GetLocation();
			OutTrack.Left.Add(UAnimPoseExtensions::GetBonePose(Pose, LeftFootBone, EAnimPoseSpaces::World).GetLocation() - Root);
			OutTrack.Right.Add(UAnimPoseExtensions::GetBonePose(Pose, RightFootBone, EAnimPoseSpaces::World).GetLocation() - Root);
		}

		OutTrack.Times = MoveTemp(Times);
		return true;
	}

	/**
	 * One foot over the loop: its horizontal velocity relative to the root (cm/s, from each frame to the next, wrapping) and whether it
	 * is low enough to be on the ground.
	 */
	struct FFootMotion
	{
		TArray<FVector2D> Velocity;
		TBitArray<> Low;
		bool bSteps = false;
	};

	FFootMotion MeasureFoot(const FFootTrack& Track, const TArray<FVector>& Foot)
	{
		FFootMotion Motion;
		const int32 Num = Foot.Num();
		double MinZ = TNumericLimits<double>::Max();
		double MaxZ = TNumericLimits<double>::Lowest();
		for (const FVector& Position : Foot)
		{
			MinZ = FMath::Min(MinZ, Position.Z);
			MaxZ = FMath::Max(MaxZ, Position.Z);
		}

		Motion.bSteps = MaxZ - MinZ >= MinFootHeightRange;
		const double Threshold = MinZ + PlantedHeightFraction * (MaxZ - MinZ);
		const double FrameTime = Track.Length / Num;
		Motion.Low.Init(false, Num);
		Motion.Velocity.SetNum(Num);
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const FVector& Next = Foot[(Index + 1) % Num];
			Motion.Velocity[Index] = FVector2D(Next.X - Foot[Index].X, Next.Y - Foot[Index].Y) / FrameTime;
			Motion.Low[Index] = Motion.bSteps && Foot[Index].Z <= Threshold;
		}

		return Motion;
	}

	double Median(TArray<double>& Values)
	{
		Values.Sort();
		const int32 Num = Values.Num();
		return Num % 2 == 1 ? Values[Num / 2] : 0.5 * (Values[Num / 2 - 1] + Values[Num / 2]);
	}

	/**
	 * The velocity a planted foot has relative to the root: minus the body's ground velocity. A foot is low while planted, but also just
	 * before it lands (still moving forward) and as its heel lifts (starting to move forward), so the low frames mix the planted
	 * velocity with slower backward ones. The direction is the median of the low frames' velocities (the planted frames are the
	 * majority); the speed along it is the upper quartile, which stays on the planted frames and leaves out the slower transitions.
	 */
	bool EstimatePlantedVelocity(const FFootMotion& Left, const FFootMotion& Right, FVector2D& OutVelocity)
	{
		constexpr double MinSpeed = 10.0; // cm/s: below this the clip is treated as standing still
		constexpr double SpeedQuantile = 0.75;

		TArray<FVector2D> LowVelocities;
		for (const FFootMotion* Motion : { &Left, &Right })
		{
			for (int32 Index = 0; Index < Motion->Velocity.Num(); ++Index)
			{
				if (Motion->Low[Index])
				{
					LowVelocities.Add(Motion->Velocity[Index]);
				}
			}
		}

		if (LowVelocities.IsEmpty())
		{
			return false;
		}

		TArray<double> X;
		TArray<double> Y;
		for (const FVector2D& Velocity : LowVelocities)
		{
			X.Add(Velocity.X);
			Y.Add(Velocity.Y);
		}

		const FVector2D MedianVelocity(Median(X), Median(Y));
		const double MedianSpeed = MedianVelocity.Size();
		if (MedianSpeed < MinSpeed)
		{
			OutVelocity = MedianVelocity;
			return true;
		}

		const FVector2D Direction = MedianVelocity / MedianSpeed;
		TArray<double> Speeds;
		for (const FVector2D& Velocity : LowVelocities)
		{
			Speeds.Add(FVector2D::DotProduct(Velocity, Direction));
		}

		Speeds.Sort();
		const int32 QuantileIndex = FMath::Min(static_cast<int32>(SpeedQuantile * Speeds.Num()), Speeds.Num() - 1);
		OutVelocity = Direction * Speeds[QuantileIndex];
		return true;
	}

	/**
	 * Planted frames: low, and moving with the planted velocity (within 15%). Gaps of up to two frames inside a plant are filled, so one
	 * plant is not counted twice.
	 */
	TBitArray<> FindPlanted(const FFootMotion& Motion, const FVector2D& PlantedVelocity)
	{
		constexpr double RelativeTolerance = 0.15;
		constexpr double MinTolerance = 10.0; // cm/s, for clips that barely travel
		constexpr int32 MaxGap = 2;
		const double Tolerance = FMath::Max(RelativeTolerance * PlantedVelocity.Size(), MinTolerance);

		const int32 Num = Motion.Velocity.Num();
		TBitArray<> Planted(false, Num);
		for (int32 Index = 0; Index < Num; ++Index)
		{
			Planted[Index] = Motion.Low[Index] && FVector2D::Distance(Motion.Velocity[Index], PlantedVelocity) <= Tolerance;
		}

		TBitArray<> Filled = Planted;
		for (int32 Index = 0; Index < Num; ++Index)
		{
			if (Planted[Index])
			{
				continue;
			}

			int32 Before = 0;
			int32 After = 0;
			for (int32 Step = 1; Step <= MaxGap && Before == 0; ++Step)
			{
				Before = Planted[((Index - Step) % Num + Num) % Num] ? Step : 0;
			}

			for (int32 Step = 1; Step <= MaxGap && After == 0; ++Step)
			{
				After = Planted[(Index + Step) % Num] ? Step : 0;
			}

			if (Before > 0 && After > 0 && Before + After - 1 <= MaxGap)
			{
				Filled[Index] = true;
			}
		}

		return Filled;
	}

	/** Times the foot comes down: the first frame of each plant, wrapping around the loop. */
	void FindPlantTimes(const FFootTrack& Track, const TBitArray<>& Planted, TArray<float>& OutTimes)
	{
		const int32 Num = Planted.Num();
		for (int32 Index = 0; Index < Num; ++Index)
		{
			if (Planted[Index] && !Planted[(Index + Num - 1) % Num])
			{
				OutTimes.Add(static_cast<float>(Track.Times[Index]));
			}
		}
	}

	/** Measures both feet, the planted velocity and each foot's planted frames. False when neither foot steps. */
	bool FindPlants(const FFootTrack& Track, TBitArray<>& OutLeft, TBitArray<>& OutRight, FVector2D& OutPlantedVelocity)
	{
		const FFootMotion LeftMotion = MeasureFoot(Track, Track.Left);
		const FFootMotion RightMotion = MeasureFoot(Track, Track.Right);
		if (!EstimatePlantedVelocity(LeftMotion, RightMotion, OutPlantedVelocity))
		{
			return false;
		}

		OutLeft = FindPlanted(LeftMotion, OutPlantedVelocity);
		OutRight = FindPlanted(RightMotion, OutPlantedVelocity);
		return true;
	}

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

	if (AnimBenchScripting::IsExportNotifyTrack(TEXT("AddFootSyncMarkers"), TrackName)
		|| !AnimBenchAnimSequence::HasFeet(TEXT("AddFootSyncMarkers"), Sequence, LeftFootBone, RightFootBone))
	{
		return 0;
	}

	AnimBenchAnimSequence::FFootTrack Track;
	if (!AnimBenchAnimSequence::SampleFeet(Sequence, LeftFootBone, RightFootBone, Track))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddFootSyncMarkers: %s could not be sampled."), *Sequence->GetName());
		return 0;
	}

	TArray<float> LeftTimes;
	TArray<float> RightTimes;
	TBitArray<> LeftPlanted;
	TBitArray<> RightPlanted;
	FVector2D PlantedVelocity;
	if (AnimBenchAnimSequence::FindPlants(Track, LeftPlanted, RightPlanted, PlantedVelocity))
	{
		AnimBenchAnimSequence::FindPlantTimes(Track, LeftPlanted, LeftTimes);
		AnimBenchAnimSequence::FindPlantTimes(Track, RightPlanted, RightTimes);
	}

	if (LeftTimes.IsEmpty() && RightTimes.IsEmpty())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddFootSyncMarkers: %s: no foot plants found (the feet barely move up and down)."), *Sequence->GetName());
		return 0;
	}

	const FScopedTransaction Transaction(LOCTEXT("AddFootSyncMarkers", "Add Foot Sync Markers"));
	Sequence->Modify();
	AnimBenchAnimSequence::EnsureNotifyTrack(Sequence, TrackName);
	UAnimationBlueprintLibrary::RemoveAnimationSyncMarkersByName(Sequence, LeftMarker);
	UAnimationBlueprintLibrary::RemoveAnimationSyncMarkersByName(Sequence, RightMarker);

	for (const float Time : LeftTimes)
	{
		UAnimationBlueprintLibrary::AddAnimationSyncMarker(Sequence, LeftMarker, Time, TrackName);
	}

	for (const float Time : RightTimes)
	{
		UAnimationBlueprintLibrary::AddAnimationSyncMarker(Sequence, RightMarker, Time, TrackName);
	}

	Sequence->MarkPackageDirty();
	return LeftTimes.Num() + RightTimes.Num();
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

	AnimBenchAnimSequence::FFootTrack Track;
	if (!AnimBenchAnimSequence::HasFeet(TEXT("GetAnimMoveSpeed"), Sequence, LeftFootBone, RightFootBone)
		|| !AnimBenchAnimSequence::SampleFeet(Sequence, LeftFootBone, RightFootBone, Track))
	{
		return false;
	}

	if (Track.RootTravel.Size() >= AnimBenchAnimSequence::MinRootTravel && Track.Length > UE_KINDA_SMALL_NUMBER)
	{
		// Root motion: the root's own travel is exactly how far the clip moves the character.
		const FVector2D RootVelocity = Track.RootTravel / Track.Length;
		OutVelocity = FVector(RootVelocity.X, RootVelocity.Y, 0.0);
	}
	else
	{
		TBitArray<> LeftPlanted;
		TBitArray<> RightPlanted;
		FVector2D PlantedVelocity;
		if (!AnimBenchAnimSequence::FindPlants(Track, LeftPlanted, RightPlanted, PlantedVelocity))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("GetAnimMoveSpeed: %s: the root does not move and the feet barely move up and down, so there is nothing to measure."),
				*Sequence->GetName());
			return false;
		}

		// In place: a planted foot stays on the ground, so relative to the root it slides back at the speed the body would move.
		OutVelocity = FVector(-PlantedVelocity.X, -PlantedVelocity.Y, 0.0);
	}
	OutSpeed = static_cast<float>(OutVelocity.Size2D());
	OutDirection = OutSpeed > UE_KINDA_SMALL_NUMBER
		? FMath::UnwindDegrees(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(OutVelocity.Y, OutVelocity.X))) - MeshForwardYaw)
		: 0.f;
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
