// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchSkeletonLibrary.h"
#include "AnimBenchLog.h"
#include "Animation/BlendProfile.h"
#include "Animation/Skeleton.h"
#include "ScopedTransaction.h"

#define LOCTEXT_NAMESPACE "AnimBenchSkeletonLibrary"

bool UAnimBenchSkeletonLibrary::AddSkeletonSlot(USkeleton* Skeleton, const FName SlotName, const FName GroupName)
{
	if (!IsValid(Skeleton) || SlotName.IsNone() || GroupName.IsNone())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddSkeletonSlot: needs a skeleton, a slot name and a group name."));
		return false;
	}

	if (Skeleton->ContainsSlotName(SlotName))
	{
		const FName CurrentGroup = Skeleton->GetSlotGroupName(SlotName);
		if (CurrentGroup == GroupName)
		{
			UE_LOG(LogAnimBench, Display, TEXT("AddSkeletonSlot: %s already has slot '%s' in group '%s'."), *Skeleton->GetName(), *SlotName.ToString(),
				*GroupName.ToString());
			return true;
		}

		UE_LOG(LogAnimBench, Warning, TEXT("AddSkeletonSlot: %s already has slot '%s', in group '%s', not '%s'."), *Skeleton->GetName(),
			*SlotName.ToString(), *CurrentGroup.ToString(), *GroupName.ToString());
		return false;
	}

	const FScopedTransaction Transaction(LOCTEXT("AddSkeletonSlot", "Add Skeleton Slot"));
	Skeleton->Modify();
	Skeleton->AddSlotGroupName(GroupName);
	Skeleton->SetSlotGroupName(SlotName, GroupName);
	Skeleton->MarkPackageDirty();
	return true;
}

bool UAnimBenchSkeletonLibrary::AddVirtualBone(USkeleton* Skeleton, const FName SourceBone, const FName TargetBone, const FName BoneName)
{
	if (!IsValid(Skeleton) || BoneName.IsNone())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddVirtualBone: needs a skeleton and a bone name."));
		return false;
	}

	// The engine does not check that the two bones exist, so check here.
	const FReferenceSkeleton& RefSkeleton = Skeleton->GetReferenceSkeleton();
	if (RefSkeleton.FindBoneIndex(SourceBone) == INDEX_NONE || RefSkeleton.FindBoneIndex(TargetBone) == INDEX_NONE)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddVirtualBone: %s has no '%s' or '%s' bone."), *Skeleton->GetName(), *SourceBone.ToString(),
			*TargetBone.ToString());
		return false;
	}

	if (SourceBone == TargetBone)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddVirtualBone: the source and target bone are both '%s'."), *SourceBone.ToString());
		return false;
	}

	// Virtual bone names start with "VB "; the prefix is added here, so callers pass the plain name.
	const FString PlainName = BoneName.ToString();
	const FName VirtualBoneName(*(VirtualBoneNameHelpers::CheckVirtualBonePrefix(PlainName) ? PlainName : VirtualBoneNameHelpers::AddVirtualBonePrefix(PlainName)));
	if (RefSkeleton.FindBoneIndex(VirtualBoneName) != INDEX_NONE)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddVirtualBone: %s already has a bone named '%s'."), *Skeleton->GetName(), *VirtualBoneName.ToString());
		return false;
	}

	for (const FVirtualBone& Existing : Skeleton->GetVirtualBones())
	{
		if (Existing.SourceBoneName == SourceBone && Existing.TargetBoneName == TargetBone)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("AddVirtualBone: %s already has a virtual bone from '%s' to '%s' ('%s')."), *Skeleton->GetName(),
				*SourceBone.ToString(), *TargetBone.ToString(), *Existing.VirtualBoneName.ToString());
			return false;
		}
	}

	const FScopedTransaction Transaction(LOCTEXT("AddVirtualBone", "Add Virtual Bone"));
	Skeleton->Modify();
	if (!Skeleton->AddNewNamedVirtualBone(SourceBone, TargetBone, VirtualBoneName))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddVirtualBone: %s refused '%s'."), *Skeleton->GetName(), *VirtualBoneName.ToString());
		return false;
	}

	// Adding the bone already rebuilt every loaded mesh on this skeleton; only the save is left.
	Skeleton->MarkPackageDirty();
	return true;
}

int32 UAnimBenchSkeletonLibrary::CopyBlendProfiles(USkeleton* Source, USkeleton* Target)
{
	if (!IsValid(Source) || !IsValid(Target) || Source == Target)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("CopyBlendProfiles: needs two different skeletons."));
		return 0;
	}

	const bool bHasProfiles = Source->BlendProfiles.ContainsByPredicate([](const UBlendProfile* Profile) { return IsValid(Profile); });
	if (!bHasProfiles)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("CopyBlendProfiles: %s has no blend profiles."), *Source->GetName());
		return 0;
	}

	const FScopedTransaction Transaction(LOCTEXT("CopyBlendProfiles", "Copy Blend Profiles"));
	Target->Modify();

	const FReferenceSkeleton& TargetRefSkeleton = Target->GetReferenceSkeleton();
	int32 NumProfiles = 0;
	for (const UBlendProfile* SourceProfile : Source->BlendProfiles)
	{
		if (!IsValid(SourceProfile))
		{
			continue;
		}

		// Reuse a profile of the same name, otherwise make a new one.
		const FName ProfileName = SourceProfile->GetFName();
		UBlendProfile* TargetProfile = Target->GetBlendProfile(ProfileName);
		if (!IsValid(TargetProfile))
		{
			TargetProfile = Target->CreateNewBlendProfile(ProfileName);
		}

		if (!IsValid(TargetProfile))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("CopyBlendProfiles: could not create '%s' on %s."), *ProfileName.ToString(), *Target->GetName());
			continue;
		}

		// Mode first: it decides the default scale, and entries at the default are not stored.
		TargetProfile->Modify();
		TargetProfile->Mode = SourceProfile->Mode;
		TargetProfile->ProfileEntries.Reset(SourceProfile->ProfileEntries.Num());

		int32 NumBones = 0;
		TArray<FString> Skipped;
		for (const FBlendProfileBoneEntry& Entry : SourceProfile->ProfileEntries)
		{
			const FName BoneName = Entry.BoneReference.BoneName;
			if (TargetRefSkeleton.FindBoneIndex(BoneName) == INDEX_NONE)
			{
				Skipped.Add(BoneName.ToString());
				continue;
			}

			// Only this bone, not its children: the source lists every bone it scales.
			TargetProfile->SetBoneBlendScale(BoneName, Entry.BlendScale, /*bRecurse*/ false, /*bCreate*/ true);
			++NumBones;
		}

		if (!Skipped.IsEmpty())
		{
			UE_LOG(LogAnimBench, Warning, TEXT("CopyBlendProfiles: '%s' skipped %d bones %s does not have: %s"), *ProfileName.ToString(), Skipped.Num(),
				*Target->GetName(), *FString::Join(Skipped, TEXT(", ")));
		}

		UE_LOG(LogAnimBench, Display, TEXT("CopyBlendProfiles: '%s' copied %d of %d bones to %s."), *ProfileName.ToString(), NumBones,
			SourceProfile->ProfileEntries.Num(), *Target->GetName());
		++NumProfiles;
	}

	Target->MarkPackageDirty();
	return NumProfiles;
}

TMap<FName, FName> UAnimBenchSkeletonLibrary::GetSkeletonSlots(const USkeleton* Skeleton)
{
	TMap<FName, FName> Slots;
	if (IsValid(Skeleton))
	{
		for (const FAnimSlotGroup& Group : Skeleton->GetSlotGroups())
		{
			for (const FName& Slot : Group.SlotNames)
			{
				Slots.Add(Slot, Group.GroupName);
			}
		}
	}
	return Slots;
}

TArray<FAnimBenchVirtualBone> UAnimBenchSkeletonLibrary::GetVirtualBones(const USkeleton* Skeleton)
{
	TArray<FAnimBenchVirtualBone> Bones;
	if (IsValid(Skeleton))
	{
		for (const FVirtualBone& Bone : Skeleton->GetVirtualBones())
		{
			FAnimBenchVirtualBone& Entry = Bones.AddDefaulted_GetRef();
			Entry.Name = Bone.VirtualBoneName;
			Entry.SourceBone = Bone.SourceBoneName;
			Entry.TargetBone = Bone.TargetBoneName;
		}
	}
	return Bones;
}

TArray<FName> UAnimBenchSkeletonLibrary::GetBlendProfileNames(const USkeleton* Skeleton)
{
	TArray<FName> Names;
	if (IsValid(Skeleton))
	{
		for (const UBlendProfile* Profile : Skeleton->BlendProfiles)
		{
			if (IsValid(Profile))
			{
				Names.Add(Profile->GetFName());
			}
		}
	}
	return Names;
}

bool UAnimBenchSkeletonLibrary::GetBlendProfileBoneScales(USkeleton* Skeleton, const FName ProfileName, FName& OutMode, TMap<FName, float>& OutBoneScales)
{
	OutMode = NAME_None;
	OutBoneScales.Reset();
	const UBlendProfile* Profile = IsValid(Skeleton) ? Skeleton->GetBlendProfile(ProfileName) : nullptr;
	if (!IsValid(Profile))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("GetBlendProfileBoneScales: %s has no blend profile '%s'."), *GetNameSafe(Skeleton), *ProfileName.ToString());
		return false;
	}

	OutMode = FName(*StaticEnum<EBlendProfileMode>()->GetNameStringByValue(static_cast<int64>(Profile->GetMode())));
	for (const FBlendProfileBoneEntry& Entry : Profile->ProfileEntries)
	{
		OutBoneScales.Add(Entry.BoneReference.BoneName, Entry.BlendScale);
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
