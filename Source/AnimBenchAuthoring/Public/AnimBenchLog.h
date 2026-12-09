// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"

/** One log category for the whole plugin. */
ANIMBENCHAUTHORING_API DECLARE_LOG_CATEGORY_EXTERN(LogAnimBench, Log, All);

namespace AnimBenchLog
{
	/** The last warning or error written to LogAnimBench (any thread), and forgets it. Empty when there was none since the last call. */
	ANIMBENCHAUTHORING_API FString TakeLastWarning();
}
