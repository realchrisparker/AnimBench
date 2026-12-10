// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchEditorLibrary.h"

#include "AnimBenchContentBrowser.h"
#include "AnimBenchControlGroups.h"
#include "AnimBenchControlRigBuilder.h"
#include "AnimBenchViewAids.h"
#include "AnimBenchLog.h"
#include "AnimBenchRigList.h"
#include "AnimBenchSequence.h"
#include "AnimBenchToolkit.h"
#include "AnimBenchFKPose.h"
#include "AnimBenchSettings.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Tools/ControlRigPose.h"

#include "Animation/Skeleton.h"
#include "ControlRig.h"
#include "Editor.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"
#include "MovieScene.h"
#include "ScopedTransaction.h"
#include "Subsystems/AssetEditorSubsystem.h"

namespace AnimBenchLibraryPrivate
{
	/** The open AnimBench tab for the sequence, or null. */
	FAnimBenchToolkit* FindOpenToolkit(UAnimBenchSequence* Sequence)
	{
		if (!Sequence || !GEditor)
		{
			return nullptr;
		}

		IAssetEditorInstance* Editor = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->FindEditorForAsset(Sequence, false);
		if (!Editor || Editor->GetEditorName() != FName("AnimBenchEditor"))
		{
			return nullptr;
		}
		return static_cast<FAnimBenchToolkit*>(Editor);
	}

	/** The role called Role (None: the first character), or INDEX_NONE with a warning naming the function. */
	int32 FindRole(const UAnimBenchSequence* Sequence, FName Role, const TCHAR* Function)
	{
		const int32 Index = Sequence ? Sequence->FindRoleByName(Role) : INDEX_NONE;
		if (Index == INDEX_NONE && Sequence)
		{
			TArray<FString> Names;
			for (int32 Each = 0; Each < Sequence->GetNumRoles(); ++Each)
			{
				Names.Add(Sequence->GetRoleName(Each).ToString());
			}
			UE_LOG(LogAnimBench, Warning, TEXT("%s: %s has no character called %s (it has %s)."), Function, *Sequence->GetName(), *Role.ToString(), *FString::Join(Names, TEXT(", ")));
		}
		return Index;
	}
}

bool UAnimBenchEditorLibrary::AddSecondCharacter(UAnimBenchSequence* Sequence, USkeletalMesh* Mesh, FName RoleName)
{
	if (!Sequence || Sequence->IsPaired())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddSecondCharacter: %s already has a second character (or is not an AnimBench Sequence)."), *GetNameSafe(Sequence));
		return false;
	}
	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		return Toolkit->AddSecondRole(Mesh, RoleName) != INDEX_NONE;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "AddSecond", "Add Second Character"));
	Sequence->Modify();
	FAnimBenchRole& Role = Sequence->OtherRoles.AddDefaulted_GetRef();
	Role.PreviewMesh = Mesh ? TSoftObjectPtr<USkeletalMesh>(Mesh) : Sequence->PreviewMesh;
	if (!RoleName.IsNone())
	{
		Role.RoleName = RoleName;
	}
	Sequence->ApplyClipPlacement(0);
	return true;
}

bool UAnimBenchEditorLibrary::RemoveSecondCharacter(UAnimBenchSequence* Sequence)
{
	if (!Sequence || !Sequence->IsPaired())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("RemoveSecondCharacter: %s has no second character."), *GetNameSafe(Sequence));
		return false;
	}
	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		return Toolkit->RemoveSecondRole();
	}
	UE_LOG(LogAnimBench, Warning, TEXT("RemoveSecondCharacter: open %s in its AnimBench tab first (its tracks are removed there)."), *Sequence->GetName());
	return false;
}

bool UAnimBenchEditorLibrary::SetRolePlacement(UAnimBenchSequence* Sequence, FName Role, FVector Location, float Yaw)
{
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("SetRolePlacement"));
	if (RoleIndex <= 0)
	{
		if (RoleIndex == 0)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("SetRolePlacement: the first character stands at the origin of the shared space; place the other character instead."));
		}
		return false;
	}
	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		return Toolkit->SetRolePlacement(RoleIndex, Location, Yaw);
	}
	UE_LOG(LogAnimBench, Warning, TEXT("SetRolePlacement: open %s in its AnimBench tab first (the keys are moved there)."), *Sequence->GetName());
	return false;
}

bool UAnimBenchEditorLibrary::SetRoleRootMotion(UAnimBenchSequence* Sequence, FName Role, bool bEnable)
{
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("SetRoleRootMotion"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		Toolkit->SetRoleEnableRootMotion(RoleIndex, bEnable);
		return true;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "SetRoleRootMotion", "Set Enable Root Motion"));
	Sequence->Modify();
	(RoleIndex == 0 ? Sequence->ExportSettings.bEnableRootMotion : Sequence->OtherRoles[RoleIndex - 1].bEnableRootMotion) = bEnable;
	return true;
}

bool UAnimBenchEditorLibrary::SetRoleName(UAnimBenchSequence* Sequence, FName Role, FName NewName)
{
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("SetRoleName"));
	if (RoleIndex == INDEX_NONE || NewName.IsNone())
	{
		return false;
	}
	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		return Toolkit->SetRoleName(RoleIndex, NewName);
	}
	const int32 Existing = Sequence->FindRoleByName(NewName);
	if (Existing != INDEX_NONE && Existing != RoleIndex)
	{
		return false;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "SetRoleName", "Rename Character"));
	Sequence->Modify();
	(RoleIndex == 0 ? Sequence->FirstRoleName : Sequence->OtherRoles[RoleIndex - 1].RoleName) = NewName;
	return true;
}

TArray<FName> UAnimBenchEditorLibrary::GetRoleNames(UAnimBenchSequence* Sequence)
{
	TArray<FName> Names;
	for (int32 Role = 0; Sequence && Role < Sequence->GetNumRoles(); ++Role)
	{
		Names.Add(Sequence->GetRoleName(Role));
	}
	return Names;
}

bool UAnimBenchEditorLibrary::MatchToOtherCharacter(UAnimBenchSequence* Sequence, FName Control, FName Target, bool bMatchRotation, int32 StartFrame, int32 EndFrame, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("MatchToOtherCharacter: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("MatchToOtherCharacter"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	FText Message;
	const bool bDone = Toolkit->MatchToOtherCharacter(Control, Target, bMatchRotation, StartFrame, EndFrame, Message);
	if (bDone)
	{
		UE_LOG(LogAnimBench, Display, TEXT("MatchToOtherCharacter: %s"), *Message.ToString());
	}
	else
	{
		UE_LOG(LogAnimBench, Warning, TEXT("MatchToOtherCharacter: %s"), *Message.ToString());
	}
	return bDone;
}

bool UAnimBenchEditorLibrary::SetActiveRole(UAnimBenchSequence* Sequence, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("SetActiveRole"));
	if (!Toolkit || RoleIndex == INDEX_NONE)
	{
		return false;
	}
	Toolkit->SetActiveRole(RoleIndex);
	return true;
}

FName UAnimBenchEditorLibrary::GetActiveRole(UAnimBenchSequence* Sequence)
{
	const FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	return Toolkit ? Sequence->GetRoleName(Toolkit->GetActiveRole()) : NAME_None;
}

bool UAnimBenchEditorLibrary::ExportToAnimSequence(UAnimBenchSequence* Sequence, UAnimSequence* Target, FName Role)
{
	if (!Sequence || !Target || !GEditor)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ExportToAnimSequence needs a valid AnimBench Sequence and Animation Sequence."));
		return false;
	}

	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("Open %s in its AnimBench tab first: the character lives in that tab."), *Sequence->GetName());
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("ExportToAnimSequence"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);

	if (GetDefault<UAnimBenchSettings>()->bCheckBeforeExport)
	{
		const TArray<FAnimBenchCheckResult> Results = Toolkit->CheckExport();
		for (const FAnimBenchCheckResult& Result : Results)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("Export check: %s"), *AnimBenchChecks::ToLine(Result));
		}
		if (AnimBenchChecks::HasErrors(Results))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("Export of %s stopped by the export checks (errors above). Fix them, or change their severity in Project Settings > AnimBench > Export Checks."),
				*Sequence->GetName());
			return false;
		}
	}

	FText Error;
	if (!Toolkit->ExportToAnimSequence(Target, Error))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("Export failed: %s"), *Error.ToString());
		return false;
	}
	return true;
}

TArray<UAnimSequence*> UAnimBenchEditorLibrary::ExportAnimations(UAnimBenchSequence* Sequence, const FString& PackageName)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	FText Reason;
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ExportAnimations: open %s in its AnimBench tab first: the characters live in that tab."), *GetNameSafe(Sequence));
		return {};
	}
	const FString Package = PackageName.Contains(TEXT(".")) ? FPackageName::ObjectPathToPackageName(PackageName) : PackageName;
	if (!FPackageName::IsValidLongPackageName(Package, /*bIncludeReadOnlyRoots*/ false, &Reason))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ExportAnimations: %s is not a package path (%s). Use one such as /Game/Anims/AS_Takedown."), *PackageName, *Reason.ToString());
		return {};
	}
	if (GetDefault<UAnimBenchSettings>()->bCheckBeforeExport)
	{
		const TArray<FAnimBenchCheckResult> Results = Toolkit->CheckExport();
		for (const FAnimBenchCheckResult& Result : Results)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("Export check: %s"), *AnimBenchChecks::ToLine(Result));
		}
		if (AnimBenchChecks::HasErrors(Results))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("Export of %s stopped by the export checks (errors above)."), *Sequence->GetName());
			return {};
		}
	}
	FText Error;
	const TArray<UAnimSequence*> Exported = Toolkit->ExportAll(Package, /*bReport*/ false, &Error);
	if (!Error.IsEmpty())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ExportAnimations: %s"), *Error.ToString());
		return {};
	}
	return Exported;
}

TArray<FAnimBenchCheckResult> UAnimBenchEditorLibrary::CheckExport(UAnimBenchSequence* Sequence)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("CheckExport: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return {};
	}
	return Toolkit->CheckExport();
}

bool UAnimBenchEditorLibrary::SetPreviewMesh(UAnimBenchSequence* Sequence, USkeletalMesh* Mesh, FName Role)
{
	if (!Sequence || !Mesh)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetPreviewMesh needs a valid AnimBench Sequence and Skeletal Mesh."));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("SetPreviewMesh"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}

	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
		return Toolkit->ChangePreviewMesh(Mesh, /*bInteractive*/ false);
	}

	const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "SetMesh", "Set Preview Mesh"));
	Sequence->Modify();
	Sequence->RoleMesh(RoleIndex) = Mesh;
	return true;
}

bool UAnimBenchEditorLibrary::SetControlRig(UAnimBenchSequence* Sequence, UObject* Rig, bool bUseEvenIfItDoesNotFit, FName Role)
{
	const FControlRigAssetSoftReference Reference(Rig);
	if (!Sequence || (Rig && !Reference.IsValid()))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetControlRig needs a valid AnimBench Sequence and a Control Rig Blueprint, class or asset (or None for the FK rig); got %s."), *GetPathNameSafe(Rig));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("SetControlRig"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}

	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
		return Toolkit->ChangeControlRig(Reference, /*bInteractive*/ false, bUseEvenIfItDoesNotFit);
	}

	const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "SetRig", "Set Control Rig"));
	Sequence->Modify();
	Sequence->RoleControlRig(RoleIndex) = Reference;
	return true;
}

bool UAnimBenchEditorLibrary::SetShowHelperControls(UAnimBenchSequence* Sequence, bool bShow, FName Role)
{
	if (!Sequence)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetShowHelperControls needs a valid AnimBench Sequence."));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("SetShowHelperControls"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}

	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
		Toolkit->SetShowHelperControls(bShow);
		return true;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "SetShowHelpers", "Show Helper Controls"));
	Sequence->Modify();
	Sequence->RoleShowHelperControls(RoleIndex) = bShow;
	return true;
}

bool UAnimBenchEditorLibrary::SetBaseAnimation(UAnimBenchSequence* Sequence, UAnimSequenceBase* Animation, FName Role)
{
	if (!Sequence || !Animation)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetBaseAnimation needs a valid AnimBench Sequence and animation."));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("SetBaseAnimation"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}

	FText Error;
	bool bDone = false;
	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		bDone = Toolkit->WithRole(RoleIndex, [&]() { return Toolkit->SetBaseAnimation(Animation, Error); });
	}
	else
	{
		const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "SetBaseAnimation", "Set Base Animation"));
		bDone = Sequence->SetBaseAnimation(Animation, Error, RoleIndex) != nullptr;
	}
	if (!bDone)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetBaseAnimation: %s"), *Error.ToString());
	}
	return bDone;
}

int32 UAnimBenchEditorLibrary::KeyPose(UAnimBenchSequence* Sequence, bool bOnlySelected, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("KeyPose: open %s in its AnimBench tab first: the rig lives in that tab."), *GetNameSafe(Sequence));
		return 0;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("KeyPose"));
	if (RoleIndex == INDEX_NONE)
	{
		return 0;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	return Toolkit->KeyPose(bOnlySelected);
}

bool UAnimBenchEditorLibrary::KeyPoseAndRemoveClips(UAnimBenchSequence* Sequence, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("KeyPoseAndRemoveClips: open %s in its AnimBench tab first: the rig lives in that tab."), *GetNameSafe(Sequence));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("KeyPoseAndRemoveClips"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	FText Error;
	if (!Toolkit->KeyPoseAndRemoveClips(Error))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("KeyPoseAndRemoveClips: %s"), *Error.ToString());
		return false;
	}
	return true;
}

int32 UAnimBenchEditorLibrary::MatchSelectedToAnimation(UAnimBenchSequence* Sequence, UAnimSequenceBase* Animation, bool bWholeRange, const TArray<FName>& Controls, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("MatchSelectedToAnimation: open %s in its AnimBench tab first: the rig lives in that tab."), *GetNameSafe(Sequence));
		return 0;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("MatchSelectedToAnimation"));
	if (RoleIndex == INDEX_NONE)
	{
		return 0;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	FText Error;
	const int32 Keyed = Toolkit->MatchSelectedToAnimation(Animation, bWholeRange, Error, Controls);
	if (Keyed == 0)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("MatchSelectedToAnimation: %s"), *Error.ToString());
	}
	return Keyed;
}

bool UAnimBenchEditorLibrary::BakeClipsToRigKeys(UAnimBenchSequence* Sequence, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("BakeClipsToRigKeys: open %s in its AnimBench tab first: the rig lives in that tab."), *GetNameSafe(Sequence));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("BakeClipsToRigKeys"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	FText Error;
	if (!Toolkit->BakeClipsToRigKeys(Error))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("BakeClipsToRigKeys: %s"), *Error.ToString());
		return false;
	}
	return true;
}

UAnimBenchSequence* UAnimBenchEditorLibrary::EditInAnimBench(UAnimSequenceBase* Animation)
{
	FText Error;
	UAnimBenchSequence* NewSequence = AnimBenchContentBrowser::EditInAnimBench(Animation, Error);
	if (!Error.IsEmpty())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("EditInAnimBench: %s"), *Error.ToString());
	}
	return NewSequence;
}

int32 UAnimBenchEditorLibrary::CopyPose(UAnimBenchSequence* Sequence, bool bOnlySelected, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("CopyPose: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return 0;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("CopyPose"));
	if (RoleIndex == INDEX_NONE)
	{
		return 0;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	return Toolkit->CopyPose(bOnlySelected);
}

bool UAnimBenchEditorLibrary::PastePose(UAnimBenchSequence* Sequence, bool bMirrored, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("PastePose: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("PastePose"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	return Toolkit->PastePose(bMirrored);
}

bool UAnimBenchEditorLibrary::MirrorPose(UAnimBenchSequence* Sequence, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("MirrorPose: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("MirrorPose"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	return Toolkit->MirrorPose();
}

UObject* UAnimBenchEditorLibrary::SavePoseToLibrary(UAnimBenchSequence* Sequence, const FString& Name, const FString& Category, bool bOnlySelected, bool bReplace, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SavePoseToLibrary: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return nullptr;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("SavePoseToLibrary"));
	if (RoleIndex == INDEX_NONE)
	{
		return nullptr;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	FText Error;
	UObject* Pose = Toolkit->SavePoseToLibrary(Name, Category, bOnlySelected, bReplace, Error);
	if (!Pose)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SavePoseToLibrary: %s"), *Error.ToString());
	}
	return Pose;
}

bool UAnimBenchEditorLibrary::ApplyLibraryPose(UAnimBenchSequence* Sequence, UObject* Pose, bool bMirrored, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ApplyLibraryPose: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("ApplyLibraryPose"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	FText Message;
	const bool bPasted = Toolkit->ApplyLibraryPose(Pose, bMirrored, Message);
	if (!Message.IsEmpty())
	{
		UE_LOG(LogAnimBench, Log, TEXT("ApplyLibraryPose: %s"), *Message.ToString());
	}
	return bPasted;
}

bool UAnimBenchEditorLibrary::CopyLibraryPose(UAnimBenchSequence* Sequence, UObject* Pose, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("CopyLibraryPose: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("CopyLibraryPose"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	FText Error;
	if (!Toolkit->CopyLibraryPose(Pose, Error))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("CopyLibraryPose: %s"), *Error.ToString());
		return false;
	}
	return true;
}

bool UAnimBenchEditorLibrary::SelectLibraryPoseControls(UAnimBenchSequence* Sequence, UObject* Pose, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SelectLibraryPoseControls: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("SelectLibraryPoseControls"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	return Toolkit->SelectLibraryPoseControls(Pose);
}

TArray<FString> UAnimBenchEditorLibrary::ListLibraryPoses(const FString& Category)
{
	FString Folder = GetPoseLibraryFolder();
	if (!Category.IsEmpty())
	{
		Folder += TEXT("/") + Category;
	}
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(*Folder));
	Filter.bRecursivePaths = true;
	Filter.ClassPaths.Add(UAnimBenchFKPose::StaticClass()->GetClassPathName());
	Filter.ClassPaths.Add(UControlRigPoseAsset::StaticClass()->GetClassPathName());
	TArray<FAssetData> Assets;
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssets(Filter, Assets);
	TArray<FString> Paths;
	for (const FAssetData& Asset : Assets)
	{
		Paths.Add(Asset.GetObjectPathString());
	}
	Paths.Sort();
	return Paths;
}

FString UAnimBenchEditorLibrary::GetPoseLibraryFolder()
{
	return GetDefault<UAnimBenchSettings>()->GetPoseLibraryFolder();
}

//------------------------------------------------------------------------------------------------
// Control Groups (issue #42)
//------------------------------------------------------------------------------------------------

namespace AnimBenchLibraryPrivate
{
	/** Runs Function on the open tab with Role as the active character; Fallback when the tab is closed or there is no such role. */
	template <typename ResultType, typename FunctionType>
	ResultType WithOpenRole(UAnimBenchSequence* Sequence, FName Role, const TCHAR* Name, ResultType Fallback, FunctionType&& Function)
	{
		FAnimBenchToolkit* Toolkit = FindOpenToolkit(Sequence);
		if (!Toolkit)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: open %s in its AnimBench tab first: the rig lives in that tab."), Name, *GetNameSafe(Sequence));
			return Fallback;
		}
		const int32 RoleIndex = FindRole(Sequence, Role, Name);
		if (RoleIndex == INDEX_NONE)
		{
			return Fallback;
		}
		const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
		return Function(*Toolkit);
	}
}

TArray<FString> UAnimBenchEditorLibrary::GetControlGroups(UAnimBenchSequence* Sequence, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("GetControlGroups"), TArray<FString>(), [](FAnimBenchToolkit& Toolkit)
	{
		TArray<FString> Names;
		if (const UAnimBenchControlGroups* Groups = Toolkit.GetControlGroups(/*bCreate*/ false))
		{
			for (const FAnimBenchControlGroup& Group : Groups->Groups)
			{
				Names.Add(Group.Name);
			}
		}
		return Names;
	});
}

TArray<FName> UAnimBenchEditorLibrary::GetControlGroupControls(UAnimBenchSequence* Sequence, const FString& Group, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("GetControlGroupControls"), TArray<FName>(), [&Group](FAnimBenchToolkit& Toolkit)
	{
		const UAnimBenchControlGroups* Groups = Toolkit.GetControlGroups(/*bCreate*/ false);
		const int32 Index = Groups ? Groups->FindGroup(Group) : INDEX_NONE;
		return Index == INDEX_NONE ? TArray<FName>() : Groups->Groups[Index].Controls;
	});
}

bool UAnimBenchEditorLibrary::CreateControlGroup(UAnimBenchSequence* Sequence, const FString& Group, const TArray<FName>& Controls, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("CreateControlGroup"), false, [&](FAnimBenchToolkit& Toolkit)
	{
		FText Error;
		if (!Toolkit.CreateControlGroup(Group, Controls, Error))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("CreateControlGroup: %s"), *Error.ToString());
			return false;
		}
		return true;
	});
}

int32 UAnimBenchEditorLibrary::SelectControlGroup(UAnimBenchSequence* Sequence, const FString& Group, bool bAdd, bool bMirrored, bool bRemove, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("SelectControlGroup"), -1, [&](FAnimBenchToolkit& Toolkit)
	{
		using EGroupSelect = FAnimBenchToolkit::EGroupSelect;
		const EGroupSelect Mode = bRemove ? EGroupSelect::Remove : bAdd ? EGroupSelect::Add : EGroupSelect::Replace;
		const int32 Selected = Toolkit.SelectControlGroup(Group, Mode, bMirrored);
		if (Selected < 0)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("SelectControlGroup: there is no group called %s."), *Group);
		}
		return Selected;
	});
}

bool UAnimBenchEditorLibrary::DeleteControlGroup(UAnimBenchSequence* Sequence, const FString& Group, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("DeleteControlGroup"), false, [&Group](FAnimBenchToolkit& Toolkit)
	{
		return Toolkit.DeleteControlGroup(Group);
	});
}

int32 UAnimBenchEditorLibrary::CreateStarterControlGroups(UAnimBenchSequence* Sequence, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("CreateStarterControlGroups"), -1, [](FAnimBenchToolkit& Toolkit)
	{
		FText Message;
		const int32 Made = Toolkit.CreateStarterControlGroups(Message);
		UE_LOG(LogAnimBench, Log, TEXT("CreateStarterControlGroups: %s"), *Message.ToString());
		return Made;
	});
}

UAnimBenchControlGroups* UAnimBenchEditorLibrary::GetControlGroupsAsset(UAnimBenchSequence* Sequence, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("GetControlGroupsAsset"), static_cast<UAnimBenchControlGroups*>(nullptr), [](FAnimBenchToolkit& Toolkit)
	{
		return Toolkit.GetControlGroups(/*bCreate*/ false);
	});
}

TArray<FName> UAnimBenchEditorLibrary::GetSelectedControls(UAnimBenchSequence* Sequence, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("GetSelectedControls"), TArray<FName>(), [](FAnimBenchToolkit& Toolkit)
	{
		return Toolkit.GetSelectedControls();
	});
}

bool UAnimBenchEditorLibrary::BlendPose(UAnimBenchSequence* Sequence, EAnimBenchTweenTool Tool, float Amount, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("BlendPose: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("BlendPose"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	return Toolkit->BlendPose(Tool, Amount);
}

namespace AnimBenchLibraryPrivate
{
	bool FitPlaybackRange(UAnimBenchSequence* Sequence, bool bToClips)
	{
		if (!Sequence)
		{
			return false;
		}
		if (FAnimBenchToolkit* Toolkit = FindOpenToolkit(Sequence))
		{
			return Toolkit->FitPlaybackRange(bToClips);
		}
		FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "FitRange", "Fit Playback Range"));
		const bool bFitted = bToClips ? Sequence->FitPlaybackRangeToClips() : Sequence->FitPlaybackRangeToKeys();
		if (!bFitted)
		{
			Transaction.Cancel();
		}
		return bFitted;
	}
}

bool UAnimBenchEditorLibrary::FitPlaybackRangeToClips(UAnimBenchSequence* Sequence)
{
	return AnimBenchLibraryPrivate::FitPlaybackRange(Sequence, /*bToClips*/ true);
}

bool UAnimBenchEditorLibrary::FitPlaybackRangeToKeys(UAnimBenchSequence* Sequence)
{
	return AnimBenchLibraryPrivate::FitPlaybackRange(Sequence, /*bToClips*/ false);
}

bool UAnimBenchEditorLibrary::SetCurrentFrame(UAnimBenchSequence* Sequence, int32 Frame)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetCurrentFrame: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return false;
	}
	Toolkit->SetCurrentFrame(Frame);
	return true;
}

int32 UAnimBenchEditorLibrary::GetCurrentFrame(UAnimBenchSequence* Sequence)
{
	const FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	return Toolkit ? Toolkit->GetCurrentFrame() : 0;
}

bool UAnimBenchEditorLibrary::GetPlaybackRange(UAnimBenchSequence* Sequence, int32& OutStart, int32& OutEnd, float& OutFrameRate)
{
	OutStart = OutEnd = 0;
	OutFrameRate = 0.f;
	if (!Sequence || !Sequence->GetMovieScene())
	{
		return false;
	}
	Sequence->GetPlaybackFrames(OutStart, OutEnd);
	OutFrameRate = static_cast<float>(Sequence->GetMovieScene()->GetDisplayRate().AsDecimal());
	return true;
}

bool UAnimBenchEditorLibrary::SetPlaybackRange(UAnimBenchSequence* Sequence, int32 Start, int32 End)
{
	if (!Sequence || !Sequence->GetMovieScene())
	{
		return false;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "SetPlaybackRange", "Set Playback Range"));
	Sequence->SetPlaybackFrames(Start, End);
	return true;
}

TArray<FAnimBenchControlInfo> UAnimBenchEditorLibrary::GetRigControls(UAnimBenchSequence* Sequence, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("GetRigControls"), TArray<FAnimBenchControlInfo>(), [](FAnimBenchToolkit& Toolkit)
	{
		return Toolkit.GetControlInfos();
	});
}

TArray<FAnimBenchControlValue> UAnimBenchEditorLibrary::GetControlValues(UAnimBenchSequence* Sequence, const TArray<FName>& Controls, int32 Frame, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("GetControlValues"), TArray<FAnimBenchControlValue>(), [&](FAnimBenchToolkit& Toolkit)
	{
		TArray<FAnimBenchControlValue> Values;
		FText Error;
		if (!Toolkit.GetControlValues(Controls, Frame, Values, Error))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("GetControlValues: %s"), *Error.ToString());
		}
		return Values;
	});
}

int32 UAnimBenchEditorLibrary::SetControlValues(UAnimBenchSequence* Sequence, const TArray<FAnimBenchControlValue>& Values, int32 Frame, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("SetControlValues"), 0, [&](FAnimBenchToolkit& Toolkit)
	{
		FText Error;
		const int32 Keyed = Toolkit.SetControlValues(Values, Frame, Error);
		if (Keyed == 0)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("SetControlValues: %s"), *Error.ToString());
		}
		return Keyed;
	});
}

TArray<FAnimBenchBoneTransform> UAnimBenchEditorLibrary::GetBoneTransforms(UAnimBenchSequence* Sequence, const TArray<FName>& Bones, int32 Frame, bool bReferencePose, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("GetBoneTransforms"), TArray<FAnimBenchBoneTransform>(), [&](FAnimBenchToolkit& Toolkit)
	{
		TArray<FAnimBenchBoneTransform> Result;
		FText Error;
		if (!Toolkit.GetBoneTransforms(Bones, Frame, bReferencePose, Result, Error))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("GetBoneTransforms: %s"), *Error.ToString());
		}
		return Result;
	});
}

int32 UAnimBenchEditorLibrary::SelectControls(UAnimBenchSequence* Sequence, const TArray<FName>& Controls, bool bAdd, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("SelectControls"), 0, [&](FAnimBenchToolkit& Toolkit)
	{
		return Toolkit.SelectControls(Controls, bAdd);
	});
}

TArray<int32> UAnimBenchEditorLibrary::GetKeyedFrames(UAnimBenchSequence* Sequence, const TArray<FName>& Controls, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("GetKeyedFrames"), TArray<int32>(), [&](FAnimBenchToolkit& Toolkit)
	{
		return Toolkit.GetKeyedFrames(Controls);
	});
}

int32 UAnimBenchEditorLibrary::RemoveKeys(UAnimBenchSequence* Sequence, const TArray<int32>& Frames, const TArray<FName>& Controls, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("RemoveKeys"), 0, [&](FAnimBenchToolkit& Toolkit)
	{
		return Toolkit.RemoveKeys(Frames, Controls);
	});
}

//------------------------------------------------------------------------------------------------
// Layers and variations (issue #32)
//------------------------------------------------------------------------------------------------

namespace AnimBenchLibraryPrivate
{
	/** False (and a warning) when Layer is not one of the character's layers, or is Base and bAllowBase is false. */
	bool CheckLayer(FAnimBenchToolkit& Toolkit, int32 Layer, bool bAllowBase, const TCHAR* Name)
	{
		const int32 Count = Toolkit.GetLayers().Num();
		if (Count == 0)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: the character has no Control Rig."), Name);
			return false;
		}
		if (Layer < (bAllowBase ? 0 : 1) || Layer >= Count)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: there is no layer %d (%s)."), Name, Layer,
				Count > 1 ? *FString::Printf(TEXT("0 is Base, the layers are 1 to %d"), Count - 1) : TEXT("0 is Base; there are no other layers"));
			return false;
		}
		return true;
	}
}

TArray<FAnimBenchLayerInfo> UAnimBenchEditorLibrary::GetLayers(UAnimBenchSequence* Sequence, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("GetLayers"), TArray<FAnimBenchLayerInfo>(), [](FAnimBenchToolkit& Toolkit)
	{
		return Toolkit.GetLayers();
	});
}

int32 UAnimBenchEditorLibrary::AddLayer(UAnimBenchSequence* Sequence, const FString& Name, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("AddLayer"), int32(INDEX_NONE), [&Name](FAnimBenchToolkit& Toolkit)
	{
		const int32 Layer = Toolkit.AddLayer(Name);
		if (Layer == INDEX_NONE)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("AddLayer: the character has no Control Rig."));
		}
		return Layer;
	});
}

bool UAnimBenchEditorLibrary::RemoveLayer(UAnimBenchSequence* Sequence, int32 Layer, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("RemoveLayer"), false, [Layer](FAnimBenchToolkit& Toolkit)
	{
		return AnimBenchLibraryPrivate::CheckLayer(Toolkit, Layer, /*bAllowBase*/ false, TEXT("RemoveLayer")) && Toolkit.RemoveLayer(Layer);
	});
}

bool UAnimBenchEditorLibrary::RenameLayer(UAnimBenchSequence* Sequence, int32 Layer, const FString& Name, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("RenameLayer"), false, [Layer, &Name](FAnimBenchToolkit& Toolkit)
	{
		if (!AnimBenchLibraryPrivate::CheckLayer(Toolkit, Layer, /*bAllowBase*/ false, TEXT("RenameLayer")))
		{
			return false;
		}
		if (Name.TrimStartAndEnd().IsEmpty())
		{
			UE_LOG(LogAnimBench, Warning, TEXT("RenameLayer: the name is empty."));
			return false;
		}
		return Toolkit.RenameLayer(Layer, Name);
	});
}

bool UAnimBenchEditorLibrary::SetLayerOn(UAnimBenchSequence* Sequence, int32 Layer, bool bOn, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("SetLayerOn"), false, [Layer, bOn](FAnimBenchToolkit& Toolkit)
	{
		return AnimBenchLibraryPrivate::CheckLayer(Toolkit, Layer, /*bAllowBase*/ false, TEXT("SetLayerOn")) && Toolkit.SetLayerOn(Layer, bOn);
	});
}

bool UAnimBenchEditorLibrary::SoloLayer(UAnimBenchSequence* Sequence, int32 Layer, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("SoloLayer"), false, [Layer](FAnimBenchToolkit& Toolkit)
	{
		return AnimBenchLibraryPrivate::CheckLayer(Toolkit, Layer, /*bAllowBase*/ true, TEXT("SoloLayer")) && Toolkit.SoloLayer(Layer);
	});
}

bool UAnimBenchEditorLibrary::SetKeyLayer(UAnimBenchSequence* Sequence, int32 Layer, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("SetKeyLayer"), false, [Layer](FAnimBenchToolkit& Toolkit)
	{
		return AnimBenchLibraryPrivate::CheckLayer(Toolkit, Layer, /*bAllowBase*/ true, TEXT("SetKeyLayer")) && Toolkit.SetKeyLayer(Layer);
	});
}

TArray<int32> UAnimBenchEditorLibrary::MakeVariations(UAnimBenchSequence* Sequence, const FAnimBenchVariationSettings& Settings, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("MakeVariations"), TArray<int32>(), [&Settings](FAnimBenchToolkit& Toolkit)
	{
		FText Error;
		const TArray<int32> Made = Toolkit.MakeVariations(Settings, Error);
		if (Made.IsEmpty())
		{
			UE_LOG(LogAnimBench, Warning, TEXT("MakeVariations: %s"), *Error.ToString());
		}
		return Made;
	});
}

TArray<UAnimSequence*> UAnimBenchEditorLibrary::ExportLayers(UAnimBenchSequence* Sequence, const FString& PackageName, const TArray<int32>& Layers, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("ExportLayers"), TArray<UAnimSequence*>(), [&](FAnimBenchToolkit& Toolkit) -> TArray<UAnimSequence*>
	{
		FText Reason;
		const FString Package = PackageName.Contains(TEXT(".")) ? FPackageName::ObjectPathToPackageName(PackageName) : PackageName;
		if (!FPackageName::IsValidLongPackageName(Package, /*bIncludeReadOnlyRoots*/ false, &Reason))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("ExportLayers: %s is not a package path (%s). Use one such as /Game/Anims/AS_Idle."), *PackageName, *Reason.ToString());
			return {};
		}
		if (GetDefault<UAnimBenchSettings>()->bCheckBeforeExport)
		{
			const TArray<FAnimBenchCheckResult> Results = Toolkit.CheckExport();
			for (const FAnimBenchCheckResult& Result : Results)
			{
				UE_LOG(LogAnimBench, Warning, TEXT("Export check: %s"), *AnimBenchChecks::ToLine(Result));
			}
			if (AnimBenchChecks::HasErrors(Results))
			{
				UE_LOG(LogAnimBench, Warning, TEXT("Export of %s's layers stopped by the export checks (errors above)."), *Sequence->GetName());
				return {};
			}
		}
		FText Error;
		const TArray<UAnimSequence*> Exported = Toolkit.ExportLayers(Package, Layers, /*bReport*/ false, Error);
		if (!Error.IsEmpty())
		{
			UE_LOG(LogAnimBench, Warning, TEXT("ExportLayers: %s"), *Error.ToString());
			return {};
		}
		return Exported;
	});
}

int32 UAnimBenchEditorLibrary::StartInbetweening(UAnimBenchSequence* Sequence, int32 StartFrame, int32 EndFrame, const FString& Name, FName Role)
{
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("StartInbetweening"), int32(INDEX_NONE), [&](FAnimBenchToolkit& Toolkit)
	{
		FText Error;
		const int32 Layer = Toolkit.StartInbetweening(StartFrame, EndFrame, Name, Error);
		if (Layer == INDEX_NONE)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("StartInbetweening: %s"), *Error.ToString());
		}
		return Layer;
	});
}

FAnimBenchAutoPoseResult UAnimBenchEditorLibrary::AutoPose(UAnimBenchSequence* Sequence, const FAnimBenchAutoPoseSettings& Settings, int32 Frame, FName Role)
{
	FAnimBenchAutoPoseResult NotRun;
	NotRun.Message = TEXT("The sequence is not open in an AnimBench tab.");
	return AnimBenchLibraryPrivate::WithOpenRole(Sequence, Role, TEXT("AutoPose"), NotRun, [&](FAnimBenchToolkit& Toolkit)
	{
		if (Frame >= 0)
		{
			Toolkit.SetCurrentFrame(Frame);
		}
		FAnimBenchAutoPoseResult Result;
		Toolkit.AutoPose(Settings, Result);
		if (!Result.bDone)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("AutoPose: %s"), *Result.Message);
		}
		return Result;
	});
}

TArray<UAnimBenchSequence*> UAnimBenchEditorLibrary::GetOpenSequences()
{
	TArray<UAnimBenchSequence*> Sequences;
	if (GEditor)
	{
		for (UObject* Asset : GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->GetAllEditedAssets())
		{
			UAnimBenchSequence* Sequence = Cast<UAnimBenchSequence>(Asset);
			if (Sequence && AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
			{
				Sequences.AddUnique(Sequence);
			}
		}
	}
	return Sequences;
}

FString UAnimBenchEditorLibrary::TakeLastWarning()
{
	return AnimBenchLog::TakeLastWarning();
}

void UAnimBenchEditorLibrary::SetOnionSkin(bool bShow, int32 GhostsBefore, int32 GhostsAfter, int32 FramesBetween)
{
	UAnimBenchViewSettings* Settings = GetMutableDefault<UAnimBenchViewSettings>();
	Settings->bShowOnionSkin = bShow;
	Settings->GhostsBefore = FMath::Clamp(GhostsBefore, 0, 10);
	Settings->GhostsAfter = FMath::Clamp(GhostsAfter, 0, 10);
	Settings->GhostStep = FMath::Clamp(FramesBetween, 1, 60);
	Settings->SaveConfig();
}

void UAnimBenchEditorLibrary::SetTrajectories(bool bShow)
{
	UAnimBenchViewSettings* Settings = GetMutableDefault<UAnimBenchViewSettings>();
	Settings->bShowTrajectories = bShow;
	Settings->SaveConfig();
}

void UAnimBenchEditorLibrary::SetAutoPoseAfterDragging(bool bOn)
{
	UAnimBenchViewSettings* Settings = GetMutableDefault<UAnimBenchViewSettings>();
	Settings->bAutoPoseAfterDrag = bOn;
	Settings->SaveConfig();
}

bool UAnimBenchEditorLibrary::IsAutoPoseAfterDraggingOn()
{
	return GetDefault<UAnimBenchViewSettings>()->bAutoPoseAfterDrag;
}

void UAnimBenchEditorLibrary::GetViewAidCounts(UAnimBenchSequence* Sequence, int32& OutGhosts, int32& OutTrajectoryPoints)
{
	OutGhosts = OutTrajectoryPoints = 0;
	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		Toolkit->GetViewAidCounts(OutGhosts, OutTrajectoryPoints);
	}
}

void UAnimBenchEditorLibrary::SetCameraFollow(EAnimBenchCameraFollow Mode, FName Bone)
{
	UAnimBenchViewSettings* Settings = GetMutableDefault<UAnimBenchViewSettings>();
	Settings->CameraFollow = Mode;
	if (Mode == EAnimBenchCameraFollow::Bone)
	{
		Settings->CameraFollowBone = Bone;
	}
	Settings->SaveConfig();
}

void UAnimBenchEditorLibrary::SetShowReferencePose(bool bShow)
{
	UAnimBenchViewSettings* Settings = GetMutableDefault<UAnimBenchViewSettings>();
	Settings->bShowReferencePose = bShow;
	Settings->SaveConfig();
}

bool UAnimBenchEditorLibrary::IsReferencePoseShown(UAnimBenchSequence* Sequence)
{
	const FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	return Toolkit && Toolkit->IsReferencePoseShown();
}

bool UAnimBenchEditorLibrary::SetPreviewFloorHeight(UAnimBenchSequence* Sequence, float Height)
{
	if (!Sequence)
	{
		return false;
	}
	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		Toolkit->SetFloorHeight(Height);
	}
	else
	{
		Sequence->PreviewFloorHeight = Height;
		Sequence->MarkPackageDirty();
	}
	return true;
}

float UAnimBenchEditorLibrary::GetPreviewFloorHeight(UAnimBenchSequence* Sequence)
{
	if (const FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		return Toolkit->GetFloorHeight();
	}
	return Sequence ? Sequence->PreviewFloorHeight : 0.0f;
}

bool UAnimBenchEditorLibrary::SavePreviewCamera(UAnimBenchSequence* Sequence)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit || !Toolkit->SavePreviewCamera())
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SavePreviewCamera: open %s in its AnimBench tab, with the viewport in Perspective."), *GetNameSafe(Sequence));
		return false;
	}
	return true;
}

bool UAnimBenchEditorLibrary::ClearPreviewCamera(UAnimBenchSequence* Sequence)
{
	if (!Sequence)
	{
		return false;
	}
	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		Toolkit->ClearPreviewCamera();
	}
	else if (Sequence->PreviewCamera.bSaved)
	{
		Sequence->PreviewCamera = FAnimBenchPreviewCamera();
		Sequence->MarkPackageDirty();
	}
	return true;
}

bool UAnimBenchEditorLibrary::GetViewportCamera(UAnimBenchSequence* Sequence, FVector& OutLocation, FRotator& OutRotation)
{
	OutLocation = FVector::ZeroVector;
	OutRotation = FRotator::ZeroRotator;
	const FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	return Toolkit && Toolkit->GetViewportCamera(OutLocation, OutRotation);
}

bool UAnimBenchEditorLibrary::SetViewportCamera(UAnimBenchSequence* Sequence, FVector Location, FRotator Rotation)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		return false;
	}
	Toolkit->SetViewportCamera(Location, Rotation);
	return true;
}

UObject* UAnimBenchEditorLibrary::GetControlRig(UAnimBenchSequence* Sequence, FName Role)
{
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("GetControlRig"));
	return RoleIndex != INDEX_NONE ? Sequence->RoleControlRig(RoleIndex).LoadSynchronous(/*bForceLoad*/ true) : nullptr;
}

bool UAnimBenchEditorLibrary::RemoveAnimationClips(UAnimBenchSequence* Sequence, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("RemoveAnimationClips: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("RemoveAnimationClips"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);
	return Toolkit->RemoveAllAnimationClipsOfRole();
}

TArray<FString> UAnimBenchEditorLibrary::FindControlRigs(USkeletalMesh* Mesh, bool bOnlyMadeForMesh)
{
	TArray<FString> Paths;
	for (const FAnimBenchRigEntry& Entry : AnimBenchRigs::FindLayerableRigs(Mesh ? Mesh->GetSkeleton() : nullptr))
	{
		if (!bOnlyMadeForMesh || Entry.bMadeForSkeleton)
		{
			Paths.Add(Entry.Path);
		}
	}
	return Paths;
}

UObject* UAnimBenchEditorLibrary::CreateControlRig(UObject* MeshOrSkeleton, const FString& ObjectPath)
{
	USkeletalMesh* Mesh = Cast<USkeletalMesh>(MeshOrSkeleton);
	USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : Cast<USkeleton>(MeshOrSkeleton);
	if (!Mesh)
	{
		Mesh = AnimBenchRigBuilder::FindMeshForSkeleton(Skeleton);
	}
	if (!Mesh || !Skeleton)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("CreateControlRig needs a skeletal mesh, or a skeleton that a skeletal mesh uses; got %s."), *GetPathNameSafe(MeshOrSkeleton));
		return nullptr;
	}

	FString Path = ObjectPath.IsEmpty() ? AnimBenchRigBuilder::GetDefaultRigObjectPath(*Skeleton) : ObjectPath;
	if (!Path.Contains(TEXT(".")))
	{
		Path += TEXT(".") + FPackageName::GetLongPackageAssetName(Path); // /Game/Rigs/CR_Hero -> /Game/Rigs/CR_Hero.CR_Hero
	}
	FAnimBenchRigBuildReport Report;
	FText Error;
	UObject* Rig = AnimBenchRigBuilder::CreateControlRig(*Mesh, Path, Report, Error);
	if (!Rig)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("CreateControlRig: %s"), *Error.ToString());
	}
	return Rig;
}

int32 UAnimBenchEditorLibrary::AddFootSyncMarkers(UAnimBenchSequence* Sequence, const FName LeftFoot, const FName RightFoot, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddFootSyncMarkers: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return -1;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("AddFootSyncMarkers"));
	if (RoleIndex == INDEX_NONE)
	{
		return -1;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);

	FText Message;
	const int32 Count = Toolkit->AddFootSyncMarkers(Message, /*bAsk*/ false, LeftFoot, RightFoot);
	UE_LOG(LogAnimBench, Display, TEXT("AddFootSyncMarkers: %s"), *Message.ToString());
	return Count;
}

int32 UAnimBenchEditorLibrary::AddFootstepNotifies(UAnimBenchSequence* Sequence, const TSubclassOf<UAnimNotify> NotifyClass, FName Role)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddFootstepNotifies: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return -1;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("AddFootstepNotifies"));
	if (RoleIndex == INDEX_NONE)
	{
		return -1;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);

	FText Message;
	const int32 Count = Toolkit->AddFootstepNotifies(NotifyClass, Message, /*bAsk*/ false);
	UE_LOG(LogAnimBench, Display, TEXT("AddFootstepNotifies: %s"), *Message.ToString());
	return Count;
}

bool UAnimBenchEditorLibrary::MeasureMoveSpeed(UAnimBenchSequence* Sequence, FVector& OutVelocity, float& OutSpeed, float& OutDirection, FName Role)
{
	OutVelocity = FVector::ZeroVector;
	OutSpeed = 0.f;
	OutDirection = 0.f;
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("MeasureMoveSpeed: open %s in its AnimBench tab first."), *GetNameSafe(Sequence));
		return false;
	}
	const int32 RoleIndex = AnimBenchLibraryPrivate::FindRole(Sequence, Role, TEXT("MeasureMoveSpeed"));
	if (RoleIndex == INDEX_NONE)
	{
		return false;
	}
	const FAnimBenchToolkit::FScopedRole RoleScope(*Toolkit, RoleIndex);

	FVector2D Velocity;
	FText Message;
	const bool bOk = Toolkit->MeasureMoveSpeed(Velocity, OutSpeed, OutDirection, Message, /*bAsk*/ false);
	OutVelocity = FVector(Velocity.X, Velocity.Y, 0.0);
	UE_LOG(LogAnimBench, Display, TEXT("MeasureMoveSpeed: %s"), *Message.ToString());
	return bOk;
}

bool UAnimBenchEditorLibrary::AddPreviewAttachment(UAnimBenchSequence* Sequence, UObject* Mesh, const FName AttachTo, const FVector Location,
	const FRotator Rotation, const FVector Scale)
{
	if (!Sequence || !(Cast<UStaticMesh>(Mesh) || Cast<USkeletalMesh>(Mesh)))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("AddPreviewAttachment: needs an AnimBench Sequence and a static or skeletal mesh (got %s)."), *GetNameSafe(Mesh));
		return false;
	}

	FAnimBenchPreviewAttachment Attachment;
	Attachment.Mesh = Mesh;
	Attachment.AttachTo = AttachTo;
	Attachment.Location = Location;
	Attachment.Rotation = Rotation;
	Attachment.Scale = Scale;

	const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "AddAttachment", "Add Preview Attachment"));
	Sequence->Modify();
	Sequence->PreviewAttachments.Add(Attachment);
	return true;
}

void UAnimBenchEditorLibrary::ClearPreviewAttachments(UAnimBenchSequence* Sequence)
{
	if (Sequence && !Sequence->PreviewAttachments.IsEmpty())
	{
		const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "ClearAttachments", "Clear Preview Attachments"));
		Sequence->Modify();
		Sequence->PreviewAttachments.Reset();
	}
}

TArray<FString> UAnimBenchEditorLibrary::GetShownPreviewAttachments(UAnimBenchSequence* Sequence)
{
	const FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	return Toolkit ? Toolkit->GetShownPreviewAttachments() : TArray<FString>();
}
