// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"

class UAnimBenchSequence;
class UAnimSequenceBase;

namespace AnimBenchContentBrowser
{
	/** Adds "Edit in AnimBench" to the Content Browser's right-click menu of Animation Sequences. */
	void RegisterMenus();

	/** Removes what RegisterMenus added. */
	void UnregisterMenus();

	/**
	 * Creates an AnimBench Sequence next to Animation, named AB_<name> (a naming prefix such as AS_ is dropped first), on a mesh made
	 * for the animation's skeleton (the animation's own preview mesh when it has one), opens it, and makes Animation its base
	 * animation. Returns the new asset, or null with OutError. The new asset is not saved.
	 */
	UAnimBenchSequence* EditInAnimBench(UAnimSequenceBase* Animation, FText& OutError);
}
