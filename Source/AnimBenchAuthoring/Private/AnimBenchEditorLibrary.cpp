// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#include "AnimBenchEditorLibrary.h"

#include "AnimBenchLog.h"
#include "AnimBenchSequence.h"
#include "AnimBenchToolkit.h"

#include "ControlRig.h"
#include "Editor.h"
#include "Engine/SkeletalMesh.h"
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
		return Toolkit->ChangePreviewMesh(Mesh, /*bAskBeforeDiscardingKeys*/ false);
	}

	Sequence->Modify();
	Sequence->PreviewMesh = Mesh;
	return true;
}

bool UAnimBenchEditorLibrary::SetControlRigClass(UAnimBenchSequence* Sequence, UClass* ControlRigClass)
{
	if (!Sequence || (ControlRigClass && !ControlRigClass->IsChildOf(UControlRig::StaticClass())))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("SetControlRigClass needs a valid AnimBench Sequence and a Control Rig class (or none for the FK rig)."));
		return false;
	}

	Sequence->Modify();
	Sequence->ControlRigClass = ControlRigClass;

	if (FAnimBenchToolkit* Toolkit = AnimBenchLibraryPrivate::FindOpenToolkit(Sequence))
	{
		return Toolkit->ChangeControlRigClass(/*bAskBeforeDiscardingKeys*/ false);
	}
	return true;
}
