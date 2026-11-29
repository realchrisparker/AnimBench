// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#pragma once

#include "CoreMinimal.h"

class USkeleton;
class UObject;
struct FAnimBenchFootBones;

/** Small modal dialogs and notifications shared by AnimBench's menus. */
namespace AnimBenchDialogs
{
	/**
	 * Shows Options (a transient object whose EditAnywhere properties are the choices) in Epic's property panel, with OK and Cancel.
	 * Returns true when OK was clicked.
	 */
	ANIMBENCHAUTHORING_API bool ShowOptions(const FText& Title, UObject* Options, const FText& OkText, const FText& Intro = FText::GetEmpty());

	/** Shows read-only text that can be selected and copied, with a Copy button. */
	ANIMBENCHAUTHORING_API void ShowText(const FText& Title, const FString& Text);

	/** A notification in the editor's corner (green tick or red cross). */
	ANIMBENCHAUTHORING_API void Notify(const FText& Text, bool bSuccess);

	/**
	 * The foot bones (and facing) to use for a skeleton: what Project Settings > AnimBench > Foot Bones has for it, else foot_l and foot_r
	 * when the skeleton has them. Otherwise, when bAsk, a dialog asks for them and remembers the answer in the settings. False when the
	 * skeleton has no such bones and the user cancelled (or bAsk is false).
	 */
	ANIMBENCHAUTHORING_API bool GetFootBones(const USkeleton* Skeleton, FAnimBenchFootBones& OutBones, bool bAsk = true);
}
