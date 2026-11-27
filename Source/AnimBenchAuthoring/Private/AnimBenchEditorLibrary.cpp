// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

#include "AnimBenchEditorLibrary.h"

#include "AnimBenchLog.h"
#include "AnimBenchSequence.h"
#include "AnimBenchToolkit.h"

#include "Editor.h"
#include "Subsystems/AssetEditorSubsystem.h"

bool UAnimBenchEditorLibrary::ExportToAnimSequence(UAnimBenchSequence* Sequence, UAnimSequence* Target)
{
	if (!Sequence || !Target || !GEditor)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("ExportToAnimSequence needs a valid AnimBench Sequence and Animation Sequence."));
		return false;
	}

	IAssetEditorInstance* Editor = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->FindEditorForAsset(Sequence, false);
	if (!Editor || Editor->GetEditorName() != FName("AnimBenchEditor"))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("Open %s in its AnimBench tab first: the character lives in that tab."), *Sequence->GetName());
		return false;
	}

	FText Error;
	if (!static_cast<FAnimBenchToolkit*>(Editor)->ExportToAnimSequence(Target, Error))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("Export failed: %s"), *Error.ToString());
		return false;
	}
	return true;
}
