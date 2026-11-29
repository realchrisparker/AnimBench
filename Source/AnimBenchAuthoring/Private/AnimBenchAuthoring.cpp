// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchContentBrowser.h"
#include "AnimBenchLog.h"
#include "AnimBenchTimingTrackEditors.h"
#include "AnimBenchTween.h"
#include "ISequencerModule.h"
#include "Modules/ModuleManager.h"
#include "ToolMenus.h"

DEFINE_LOG_CATEGORY(LogAnimBench);

/**
 * Editor-only module for the AnimBench authoring asset. The asset, its factory, the Content Browser entry and the editor tab register
 * themselves through UObject and asset definition discovery. The module registers the Sequencer editors of the timing tracks
 * (notifies, sync markers, montage sections); they only appear in AnimBench Sequences.
 */
class FAnimBenchAuthoringModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		ISequencerModule& Sequencer = FModuleManager::LoadModuleChecked<ISequencerModule>("Sequencer");
		TrackEditorHandles.Add(Sequencer.RegisterTrackEditor(FOnCreateTrackEditor::CreateStatic(&FAnimBenchNotifyTrackEditor::Create)));
		TrackEditorHandles.Add(Sequencer.RegisterTrackEditor(FOnCreateTrackEditor::CreateStatic(&FAnimBenchMarkerTrackEditor::CreateSyncMarkers)));
		TrackEditorHandles.Add(Sequencer.RegisterTrackEditor(FOnCreateTrackEditor::CreateStatic(&FAnimBenchMarkerTrackEditor::CreateMontageSections)));

		MenusStartupHandle = UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&AnimBenchContentBrowser::RegisterMenus));

		FAnimBenchTweenCommands::Register();
	}

	virtual void ShutdownModule() override
	{
		FAnimBenchTweenCommands::Unregister();

		UToolMenus::UnRegisterStartupCallback(MenusStartupHandle);
		AnimBenchContentBrowser::UnregisterMenus();

		if (ISequencerModule* Sequencer = FModuleManager::GetModulePtr<ISequencerModule>("Sequencer"))
		{
			for (const FDelegateHandle& Handle : TrackEditorHandles)
			{
				Sequencer->UnRegisterTrackEditor(Handle);
			}
		}
		TrackEditorHandles.Reset();
	}

private:
	TArray<FDelegateHandle> TrackEditorHandles;
	FDelegateHandle MenusStartupHandle;
};

IMPLEMENT_MODULE(FAnimBenchAuthoringModule, AnimBenchAuthoring);
