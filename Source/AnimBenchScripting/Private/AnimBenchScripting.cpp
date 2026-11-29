// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#include "Modules/ModuleManager.h"

/**
 * Editor-only module for AnimBench's scripting functions: Blueprint function libraries for animation sequences, blend spaces and
 * skeletons, called from editor Python as unreal.AnimBenchAnimSequenceLibrary, unreal.AnimBenchBlendSpaceLibrary and
 * unreal.AnimBenchSkeletonLibrary. The libraries register themselves through UObject discovery; the module has nothing to start.
 */
IMPLEMENT_MODULE(FDefaultModuleImpl, AnimBenchScripting);
