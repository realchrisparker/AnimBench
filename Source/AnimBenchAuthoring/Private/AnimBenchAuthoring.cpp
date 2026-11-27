// AnimBench - Copyright (c) 2026 Job Studios. License: to be decided before the first release.

#include "AnimBenchLog.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogAnimBench);

/**
 * Editor-only module for the AnimBench authoring asset. The asset, its factory, the Content Browser entry and the editor tab
 * register themselves through UObject and asset definition discovery, so the module itself has nothing to set up.
 */
IMPLEMENT_MODULE(FDefaultModuleImpl, AnimBenchAuthoring);
