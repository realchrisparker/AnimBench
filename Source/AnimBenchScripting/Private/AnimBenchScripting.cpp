// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchScriptingMenus.h"
#include "Modules/ModuleManager.h"
#include "ToolMenus.h"

/**
 * Editor-only module for AnimBench's scripting tools: Blueprint function libraries for animation sequences, blend spaces and skeletons
 * (called from editor Python as unreal.AnimBenchAnimSequenceLibrary, unreal.AnimBenchBlendSpaceLibrary and unreal.AnimBenchSkeletonLibrary)
 * and the Content Browser's right-click > AnimBench menu that runs them on the selected assets.
 */
class FAnimBenchScriptingModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		MenusStartupHandle = UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&AnimBenchScriptingMenus::Register));
	}

	virtual void ShutdownModule() override
	{
		UToolMenus::UnRegisterStartupCallback(MenusStartupHandle);
		AnimBenchScriptingMenus::Unregister();
	}

private:
	FDelegateHandle MenusStartupHandle;
};

IMPLEMENT_MODULE(FAnimBenchScriptingModule, AnimBenchScripting);
