// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#include "AnimBenchBlendSpaceLibrary.h"
#include "AnimBenchLog.h"
#include "AnimBenchScriptingUtils.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/SkeletalMesh.h"
#include "ScopedTransaction.h"
#include "UObject/Package.h"

#define LOCTEXT_NAMESPACE "AnimBenchBlendSpaceLibrary"

namespace AnimBenchBlendSpace
{
	/** Samples within this fraction of the new range from an end are put on the end when an axis is rescaled. */
	constexpr double EndSnapFraction = 0.05;

	int32 NumAxes(const UBlendSpace* BlendSpace)
	{
		return BlendSpace->IsA<UBlendSpace1D>() ? 1 : 2;
	}

	bool CheckAxis(const TCHAR* Function, const UBlendSpace* BlendSpace, const int32 Axis)
	{
		if (!IsValid(BlendSpace))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: needs a blend space."), Function);
			return false;
		}

		if (Axis < 0 || Axis >= NumAxes(BlendSpace))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: %s has no axis %d (a Blend Space 1D has axis 0, a Blend Space axes 0 and 1)."), Function,
				*BlendSpace->GetName(), Axis);
			return false;
		}

		return true;
	}

	/** The axis settings are protected; they are edited through reflection, as the Details panel does. */
	FBlendParameter* GetMutableAxis(UBlendSpace* BlendSpace, const int32 Axis)
	{
		const FStructProperty* ParamsProperty = FindFProperty<FStructProperty>(UBlendSpace::StaticClass(), TEXT("BlendParameters"));
		return ParamsProperty && Axis < ParamsProperty->ArrayDim ? ParamsProperty->ContainerPtrToValuePtr<FBlendParameter>(BlendSpace, Axis) : nullptr;
	}

	/** The samples are protected too; one is reached through reflection, like the Details panel. */
	FBlendSample* GetMutableSample(UBlendSpace* BlendSpace, const int32 Index)
	{
		const FArrayProperty* SamplesProperty = FindFProperty<FArrayProperty>(UBlendSpace::StaticClass(), TEXT("SampleData"));
		if (!SamplesProperty)
		{
			return nullptr;
		}

		FScriptArrayHelper Samples(SamplesProperty, SamplesProperty->ContainerPtrToValuePtr<void>(BlendSpace));
		return Samples.IsValidIndex(Index) ? reinterpret_cast<FBlendSample*>(Samples.GetRawPtr(Index)) : nullptr;
	}

	/** Rebuilds a blend space's runtime data after its samples or axes changed, as the blend space editor does. */
	void Refresh(UBlendSpace* BlendSpace)
	{
		BlendSpace->ValidateSampleData();
		BlendSpace->ResampleData();
		BlendSpace->PostEditChange();
		BlendSpace->MarkPackageDirty();
	}

	/** The engine's test for two samples on the same point. */
	bool IsSamePoint(const FVector& A, const FVector& B)
	{
		return FMath::IsNearlyEqual(A.X, B.X, static_cast<FVector::FReal>(UE_KINDA_SMALL_NUMBER))
			&& FMath::IsNearlyEqual(A.Y, B.Y, static_cast<FVector::FReal>(UE_KINDA_SMALL_NUMBER))
			&& FMath::IsNearlyEqual(A.Z, B.Z, static_cast<FVector::FReal>(UE_KINDA_SMALL_NUMBER));
	}
}

UBlendSpace* UAnimBenchBlendSpaceLibrary::CreateBlendSpace(const FString& PackagePath, const FString& AssetName, USkeleton* Skeleton, const bool bOneDimensional)
{
	if (!IsValid(Skeleton))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("CreateBlendSpace: needs a skeleton."));
		return nullptr;
	}

	FString PackageName;
	if (!AnimBenchScripting::CheckNewAssetPath(TEXT("CreateBlendSpace"), PackagePath, AssetName, PackageName))
	{
		return nullptr;
	}

	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("CreateBlendSpace: could not create the package '%s'."), *PackageName);
		return nullptr;
	}

	// What UBlendSpaceFactoryNew and UBlendSpaceFactory1D do, without the factory.
	UClass* const Class = bOneDimensional ? UBlendSpace1D::StaticClass() : UBlendSpace::StaticClass();
	UBlendSpace* BlendSpace = NewObject<UBlendSpace>(Package, Class, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	BlendSpace->SetSkeleton(Skeleton);
	if (USkeletalMesh* PreviewMesh = Skeleton->GetPreviewMesh())
	{
		BlendSpace->SetPreviewMesh(PreviewMesh, /*bMarkAsDirty*/ false);
	}

	FAssetRegistryModule::AssetCreated(BlendSpace);
	BlendSpace->MarkPackageDirty();
	return BlendSpace;
}

bool UAnimBenchBlendSpaceLibrary::SetBlendSpaceAxis(UBlendSpace* BlendSpace, const int32 Axis, const FString& DisplayName, const float Min,
	const float Max, const int32 GridNum, const bool bSnapToGrid, const bool bWrapInput)
{
	if (!AnimBenchBlendSpace::CheckAxis(TEXT("SetBlendSpaceAxis"), BlendSpace, Axis))
	{
		return false;
	}

	if (Max <= Min)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetBlendSpaceAxis: needs Max above Min (got %.2f to %.2f)."), Min, Max);
		return false;
	}

	if (GridNum < 1)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetBlendSpaceAxis: needs Grid Num of 1 or more (got %d)."), GridNum);
		return false;
	}

	if (!AnimBenchBlendSpace::GetMutableAxis(BlendSpace, Axis))
	{
		return false;
	}

	const FScopedTransaction Transaction(LOCTEXT("SetAxis", "Set Blend Space Axis"));
	BlendSpace->Modify();

	FBlendParameter* Param = AnimBenchBlendSpace::GetMutableAxis(BlendSpace, Axis);
	Param->DisplayName = DisplayName;
	Param->Min = Min;
	Param->Max = Max;
	Param->GridNum = GridNum;
	Param->bSnapToGrid = bSnapToGrid;
	Param->bWrapInput = bWrapInput;

	AnimBenchBlendSpace::Refresh(BlendSpace);
	return true;
}

bool UAnimBenchBlendSpaceLibrary::RescaleBlendSpaceAxis(UBlendSpace* BlendSpace, const int32 Axis, const float Min, const float Max)
{
	if (!AnimBenchBlendSpace::CheckAxis(TEXT("RescaleBlendSpaceAxis"), BlendSpace, Axis))
	{
		return false;
	}

	if (Max <= Min)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("RescaleBlendSpaceAxis: needs Max above Min (got %.2f to %.2f)."), Min, Max);
		return false;
	}

	const FBlendParameter* OldParam = AnimBenchBlendSpace::GetMutableAxis(BlendSpace, Axis);
	if (!OldParam)
	{
		return false;
	}

	// Work out every sample's new value first, so a clash is found before anything changes.
	const double OldMin = OldParam->Min;
	const double OldRange = OldParam->Max - OldParam->Min;
	const double EndTolerance = AnimBenchBlendSpace::EndSnapFraction * (Max - Min);
	TArray<FVector> NewValues;
	for (const FBlendSample& Sample : BlendSpace->GetBlendSamples())
	{
		FVector Value = Sample.SampleValue;
		if (OldRange > UE_KINDA_SMALL_NUMBER)
		{
			double Scaled = Min + (Value[Axis] - OldMin) / OldRange * (Max - Min);
			if (FMath::IsNearlyEqual(Scaled, static_cast<double>(Min), EndTolerance))
			{
				Scaled = Min;
			}
			else if (FMath::IsNearlyEqual(Scaled, static_cast<double>(Max), EndTolerance))
			{
				Scaled = Max;
			}

			Value[Axis] = Scaled;
		}

		NewValues.Add(Value);
	}

	for (int32 A = 0; A < NewValues.Num(); ++A)
	{
		for (int32 B = A + 1; B < NewValues.Num(); ++B)
		{
			if (AnimBenchBlendSpace::IsSamePoint(NewValues[A], NewValues[B]))
			{
				UE_LOG(LogAnimBench, Warning, TEXT("RescaleBlendSpaceAxis: %s: samples %d and %d would both land on (%.2f, %.2f) (snapped to an end of the axis)."),
					*BlendSpace->GetName(), A, B, NewValues[A].X, NewValues[A].Y);
				return false;
			}
		}
	}

	const FScopedTransaction Transaction(LOCTEXT("RescaleAxis", "Rescale Blend Space Axis"));
	BlendSpace->Modify();

	FBlendParameter* Param = AnimBenchBlendSpace::GetMutableAxis(BlendSpace, Axis);
	Param->Min = Min;
	Param->Max = Max;

	// Written directly rather than through UBlendSpace::EditSampleValue, which checks each new value against the samples not moved
	// yet and would refuse a sample whose new place another sample is about to leave.
	for (int32 Index = 0; Index < NewValues.Num(); ++Index)
	{
		if (FBlendSample* Sample = AnimBenchBlendSpace::GetMutableSample(BlendSpace, Index))
		{
			Sample->SampleValue = NewValues[Index];
		}
	}

	AnimBenchBlendSpace::Refresh(BlendSpace);
	return true;
}

int32 UAnimBenchBlendSpaceLibrary::AddBlendSpaceSample(UBlendSpace* BlendSpace, UAnimSequence* Animation, const float X, const float Y,
	const float RateScale)
{
	if (!IsValid(BlendSpace) || !IsValid(Animation))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddBlendSpaceSample: needs a blend space and an animation."));
		return INDEX_NONE;
	}

	const FVector Value(X, AnimBenchBlendSpace::NumAxes(BlendSpace) == 1 ? 0.0 : Y, 0.0);
	const FString What = FString::Printf(TEXT("%s refused %s at (%.2f, %.2f)"), *BlendSpace->GetName(), *Animation->GetName(), Value.X, Value.Y);

	// The engine's own checks, made first so that a refused sample leaves the blend space unchanged (UBlendSpace::AddSample would
	// widen an axis to fit the point even when it then refuses the sample).
	if (!BlendSpace->IsAnimationCompatibleWithSkeleton(Animation))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddBlendSpaceSample: %s: the animation is on skeleton %s, the blend space on %s."), *What,
			*GetNameSafe(Animation->GetSkeleton()), *GetNameSafe(BlendSpace->GetSkeleton()));
		return INDEX_NONE;
	}

	if (!BlendSpace->IsAnimationCompatible(Animation))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddBlendSpaceSample: %s: this kind of blend space does not take additive type %s (an Aim Offset needs mesh space additive clips; a Blend Space takes full poses or local space additive)."),
			*What, *StaticEnum<EAdditiveAnimationType>()->GetNameStringByValue(Animation->AdditiveAnimType));
		return INDEX_NONE;
	}

	if (!BlendSpace->ValidateAnimationSequence(Animation))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddBlendSpaceSample: %s: its additive type (%s) differs from the samples already there."), *What,
			*StaticEnum<EAdditiveAnimationType>()->GetNameStringByValue(Animation->AdditiveAnimType));
		return INDEX_NONE;
	}

	if (!BlendSpace->IsSampleWithinBounds(Value))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddBlendSpaceSample: %s: the point is outside the axis ranges. Widen the axis with SetBlendSpaceAxis or RescaleBlendSpaceAxis first."),
			*What);
		return INDEX_NONE;
	}

	if (BlendSpace->IsTooCloseToExistingSamplePoint(Value, INDEX_NONE))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddBlendSpaceSample: %s: a sample is already at that point."), *What);
		return INDEX_NONE;
	}

	const FScopedTransaction Transaction(LOCTEXT("AddSample", "Add Blend Space Sample"));
	BlendSpace->Modify();

	const int32 Index = BlendSpace->AddSample(Animation, Value);
	if (Index == INDEX_NONE)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddBlendSpaceSample: %s."), *What);
		return INDEX_NONE;
	}

	if (FBlendSample* Sample = AnimBenchBlendSpace::GetMutableSample(BlendSpace, Index))
	{
		Sample->RateScale = FMath::Max(RateScale, 0.01f);
	}

	AnimBenchBlendSpace::Refresh(BlendSpace);
	return Index;
}

bool UAnimBenchBlendSpaceLibrary::ClearBlendSpaceSamples(UBlendSpace* BlendSpace)
{
	if (!IsValid(BlendSpace))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ClearBlendSpaceSamples: needs a blend space."));
		return false;
	}

	if (BlendSpace->GetNumberOfBlendSamples() == 0)
	{
		return true;
	}

	const FScopedTransaction Transaction(LOCTEXT("ClearSamples", "Clear Blend Space Samples"));
	BlendSpace->Modify();
	for (int32 Index = BlendSpace->GetNumberOfBlendSamples() - 1; Index >= 0; --Index)
	{
		BlendSpace->DeleteSample(Index);
	}

	AnimBenchBlendSpace::Refresh(BlendSpace);
	return true;
}

#undef LOCTEXT_NAMESPACE
