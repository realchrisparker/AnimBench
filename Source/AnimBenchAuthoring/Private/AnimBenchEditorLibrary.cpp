// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#include "AnimBenchEditorLibrary.h"

#include "AnimBenchLog.h"
#include "AnimBenchRigList.h"
#include "AnimBenchSequence.h"
#include "AnimBenchToolkit.h"

#include "Animation/Skeleton.h"
#include "ControlRig.h"
#include "Editor.h"
#include "Engine/SkeletalMesh.h"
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
}

bool UAnimBenchEditorLibrary::ExportToAnimSequence(UAnimBenchSequence* Sequence, UAnimSequence* Target)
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

	FText Error;
	if (!Toolkit->ExportToAnimSequence(Target, Error))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("Export failed: %s"), *Error.ToString());
		return false;
	}
	return true;
}

bool UAnimBenchEditorLibrary::SetPreviewMesh(UAnimBenchSequence* Sequence, USkeletalMesh* Mesh)
{
	if (!Sequence || !Mesh)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetPreviewMesh needs a valid AnimBench Sequence and Skeletal Mesh."));
		return false;
	}

	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		return Toolkit->ChangePreviewMesh(Mesh, /*bInteractive*/ false);
	}

	const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "SetMesh", "Set Preview Mesh"));
	Sequence->Modify();
	Sequence->PreviewMesh = Mesh;
	return true;
}

bool UAnimBenchEditorLibrary::SetControlRig(UAnimBenchSequence* Sequence, UObject* Rig, bool bUseEvenIfItDoesNotFit)
{
	const FControlRigAssetSoftReference Reference(Rig);
	if (!Sequence || (Rig && !Reference.IsValid()))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetControlRig needs a valid AnimBench Sequence and a Control Rig Blueprint, class or asset (or None for the FK rig); got %s."), *GetPathNameSafe(Rig));
		return false;
	}

	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		return Toolkit->ChangeControlRig(Reference, /*bInteractive*/ false, bUseEvenIfItDoesNotFit);
	}

	const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "SetRig", "Set Control Rig"));
	Sequence->Modify();
	Sequence->ControlRig = Reference;
	return true;
}

bool UAnimBenchEditorLibrary::SetShowHelperControls(UAnimBenchSequence* Sequence, bool bShow)
{
	if (!Sequence)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetShowHelperControls needs a valid AnimBench Sequence."));
		return false;
	}

	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		Toolkit->SetShowHelperControls(bShow);
		return true;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "SetShowHelpers", "Show Helper Controls"));
	Sequence->Modify();
	Sequence->bShowHelperControls = bShow;
	return true;
}

bool UAnimBenchEditorLibrary::SetBaseAnimation(UAnimBenchSequence* Sequence, UAnimSequenceBase* Animation)
{
	if (!Sequence || !Animation)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetBaseAnimation needs a valid AnimBench Sequence and animation."));
		return false;
	}

	FText Error;
	bool bDone = false;
	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		bDone = Toolkit->SetBaseAnimation(Animation, Error);
	}
	else
	{
		const FScopedTransaction Transaction(NSLOCTEXT("AnimBenchEditorLibrary", "SetBaseAnimation", "Set Base Animation"));
		bDone = Sequence->SetBaseAnimation(Animation, Error) != nullptr;
	}
	if (!bDone)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetBaseAnimation: %s"), *Error.ToString());
	}
	return bDone;
}

int32 UAnimBenchEditorLibrary::KeyPose(UAnimBenchSequence* Sequence, bool bOnlySelected)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("KeyPose: open %s in its AnimBench tab first: the rig lives in that tab."), *GetNameSafe(Sequence));
		return 0;
	}
	return Toolkit->KeyPose(bOnlySelected);
}

bool UAnimBenchEditorLibrary::KeyPoseAndRemoveClips(UAnimBenchSequence* Sequence)
{
	FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence);
	if (!Toolkit)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("KeyPoseAndRemoveClips: open %s in its AnimBench tab first: the rig lives in that tab."), *GetNameSafe(Sequence));
		return false;
	}
	FText Error;
	if (!Toolkit->KeyPoseAndRemoveClips(Error))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("KeyPoseAndRemoveClips: %s"), *Error.ToString());
		return false;
	}
	return true;
}

UObject* UAnimBenchEditorLibrary::GetControlRig(UAnimBenchSequence* Sequence)
{
	return Sequence ? Sequence->ControlRig.LoadSynchronous(/*bForceLoad*/ true) : nullptr;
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
