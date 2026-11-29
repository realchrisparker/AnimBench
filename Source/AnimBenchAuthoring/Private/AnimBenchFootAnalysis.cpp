// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchFootAnalysis.h"

#include "AnimPose.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"

namespace AnimBenchFootAnalysisPrivate
{
	/** Fraction of a foot's height range above its lowest point that still counts as low (on or near the ground). */
	constexpr double PlantedHeightFraction = 0.2;

	/** A foot whose height range is under this (cm) is not stepping. */
	constexpr double MinFootHeightRange = 1.0;

	/** A clip whose root travels less than this (cm) over its length is in place: its speed comes from the feet. */
	constexpr double MinRootTravel = 1.0;

	/** Below this (cm/s) the feet are treated as not sliding: the clip steps in place. */
	constexpr double MinSpeed = 10.0;

	/** Upper quartile of the low frames' backward speed: stays on the planted frames, leaves out landing and heel lift. */
	constexpr double SpeedQuantile = 0.75;

	/** A low frame is planted when its velocity is within this fraction of the planted velocity (or MinSpeed). */
	constexpr double RelativeTolerance = 0.15;

	/** Gaps of up to this many frames inside one plant are filled, so a plant is not counted twice. */
	constexpr int32 MaxGap = 2;

	/** Positions of both feet relative to the root (component space), one per sampled frame, and the root's own travel. */
	struct FFootTrack
	{
		TArray<double> Times;
		TArray<FVector> Left;
		TArray<FVector> Right;
		FVector2D RootTravel = FVector2D::ZeroVector;
		double Length = 0.0;
	};

	/** One foot over the loop: horizontal velocity relative to the root (from each frame to the next, wrapping) and whether it is low. */
	struct FFootMotion
	{
		TArray<FVector2D> Velocity;
		TBitArray<> Low;
	};

	bool SampleFeet(const UAnimSequence& Sequence, const FName LeftFootBone, const FName RightFootBone, FFootTrack& OutTrack)
	{
		const FName RootBone = Sequence.GetSkeleton()->GetReferenceSkeleton().GetBoneName(0);
		OutTrack.Length = Sequence.GetPlayLength();
		const double FrameRate = Sequence.GetSamplingFrameRate().AsDecimal();
		const int32 NumSamples = FMath::Max(FMath::RoundToInt32(OutTrack.Length * FrameRate), 2);

		// The last frame of a loop repeats the first, so the feet are sampled over [0, Length); the pose at Length is for the root's travel.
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
		UAnimPoseExtensions::GetAnimPoseAtTimeIntervals(&Sequence, Times, Options, Poses);
		if (Poses.Num() != NumSamples + 1)
		{
			return false;
		}

		const FVector RootStart = UAnimPoseExtensions::GetBonePose(Poses[0], RootBone, EAnimPoseSpaces::World).GetLocation();
		const FVector RootEnd = UAnimPoseExtensions::GetBonePose(Poses.Last(), RootBone, EAnimPoseSpaces::World).GetLocation();
		OutTrack.RootTravel = FVector2D(RootEnd.X - RootStart.X, RootEnd.Y - RootStart.Y);
		Poses.Pop();
		Times.Pop();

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

		const bool bSteps = MaxZ - MinZ >= MinFootHeightRange;
		const double Threshold = MinZ + PlantedHeightFraction * (MaxZ - MinZ);
		const double FrameTime = Track.Length / Num;
		Motion.Low.Init(false, Num);
		Motion.Velocity.SetNum(Num);
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const FVector& Next = Foot[(Index + 1) % Num];
			Motion.Velocity[Index] = FVector2D(Next.X - Foot[Index].X, Next.Y - Foot[Index].Y) / FrameTime;
			Motion.Low[Index] = bSteps && Foot[Index].Z <= Threshold;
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
	 * The velocity a planted foot has relative to the root. The direction is the median of the low frames' velocities (planted frames
	 * are the majority); the speed along it is the upper quartile, which leaves out the slower landing and heel-lift frames.
	 */
	bool EstimatePlantedVelocity(const FFootMotion& Left, const FFootMotion& Right, FVector2D& OutVelocity)
	{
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
		OutVelocity = Direction * Speeds[FMath::Min(static_cast<int32>(SpeedQuantile * Speeds.Num()), Speeds.Num() - 1)];
		return true;
	}

	TBitArray<> FindPlanted(const FFootMotion& Motion, const FVector2D& PlantedVelocity)
	{
		const double Tolerance = FMath::Max(RelativeTolerance * PlantedVelocity.Size(), MinSpeed);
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
}

float FAnimBenchFootAnalysis::GetDirection(const float MeshForwardYaw) const
{
	return GetSpeed() > UE_KINDA_SMALL_NUMBER
		? FMath::UnwindDegrees(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Velocity.Y, Velocity.X))) - MeshForwardYaw)
		: 0.f;
}

bool AnimBenchAnalyzeFeet(const UAnimSequence& Sequence, const FName LeftFootBone, const FName RightFootBone, FAnimBenchFootAnalysis& OutAnalysis,
	FString& OutError)
{
	using namespace AnimBenchFootAnalysisPrivate;

	OutAnalysis = FAnimBenchFootAnalysis();
	const USkeleton* Skeleton = Sequence.GetSkeleton();
	if (!IsValid(Skeleton))
	{
		OutError = FString::Printf(TEXT("%s has no skeleton."), *Sequence.GetName());
		return false;
	}

	const FReferenceSkeleton& RefSkeleton = Skeleton->GetReferenceSkeleton();
	if (RefSkeleton.FindBoneIndex(LeftFootBone) == INDEX_NONE || RefSkeleton.FindBoneIndex(RightFootBone) == INDEX_NONE)
	{
		OutError = FString::Printf(TEXT("skeleton %s has no '%s' or '%s' bone."), *Skeleton->GetName(), *LeftFootBone.ToString(), *RightFootBone.ToString());
		return false;
	}

	FFootTrack Track;
	if (!SampleFeet(Sequence, LeftFootBone, RightFootBone, Track))
	{
		OutError = FString::Printf(TEXT("%s could not be sampled."), *Sequence.GetName());
		return false;
	}

	const FFootMotion LeftMotion = MeasureFoot(Track, Track.Left);
	const FFootMotion RightMotion = MeasureFoot(Track, Track.Right);
	FVector2D PlantedVelocity;
	const bool bSteps = EstimatePlantedVelocity(LeftMotion, RightMotion, PlantedVelocity);
	if (bSteps)
	{
		FindPlantTimes(Track, FindPlanted(LeftMotion, PlantedVelocity), OutAnalysis.LeftPlants);
		FindPlantTimes(Track, FindPlanted(RightMotion, PlantedVelocity), OutAnalysis.RightPlants);
	}

	if (Track.RootTravel.Size() >= MinRootTravel && Track.Length > UE_KINDA_SMALL_NUMBER)
	{
		OutAnalysis.Velocity = Track.RootTravel / Track.Length;
		OutAnalysis.bFromRoot = true;
		OutAnalysis.bTravels = true;
	}
	else if (bSteps)
	{
		OutAnalysis.Velocity = -PlantedVelocity;
		OutAnalysis.bTravels = true;
	}

	return true;
}

FString AnimBenchDescribeDirection(const float Degrees)
{
	static const TCHAR* Names[] = { TEXT("forward"), TEXT("forward-right"), TEXT("right"), TEXT("back-right"), TEXT("back"), TEXT("back-left"),
		TEXT("left"), TEXT("forward-left") };
	const int32 Index = (FMath::RoundToInt32(FMath::UnwindDegrees(Degrees) / 45.f) + 8) % 8;
	return Names[Index];
}
