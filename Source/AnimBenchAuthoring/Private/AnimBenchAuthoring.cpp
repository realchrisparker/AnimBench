// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchContentBrowser.h"
#include "AnimBenchLog.h"
#include "AnimBenchTimingTrackEditors.h"
#include "AnimBenchTween.h"
#include "ISequencerModule.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/ScopeLock.h"
#include "Modules/ModuleManager.h"
#include "ToolMenus.h"

DEFINE_LOG_CATEGORY(LogAnimBench);

namespace AnimBenchLog
{
	/** Keeps the last warning or error written to LogAnimBench, so scripts and agent tools can say why a call failed. */
	class FWarningCatcher : public FOutputDevice
	{
	public:
		virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			if (Category == LogAnimBench.GetCategoryName() && (Verbosity & ELogVerbosity::VerbosityMask) <= ELogVerbosity::Warning)
			{
				const FScopeLock Lock(&Mutex);
				LastWarning = Text;
			}
		}

		virtual bool CanBeUsedOnAnyThread() const override
		{
			return true;
		}

		// Unbuffered: the log redirector then hands each line over right away, on the thread that logs it, so a script calling
		// TakeLastWarning just after a failed call sees its warning. Serialize takes its own lock.
		virtual bool CanBeUsedOnMultipleThreads() const override
		{
			return true;
		}

		FString Take()
		{
			const FScopeLock Lock(&Mutex);
			FString Taken = MoveTemp(LastWarning);
			LastWarning.Reset();
			return Taken;
		}

	private:
		FCriticalSection Mutex;
		FString LastWarning;
	};

	FWarningCatcher& GetCatcher()
	{
		static FWarningCatcher Catcher;
		return Catcher;
	}

	FString TakeLastWarning()
	{
		return GetCatcher().Take();
	}
}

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

		GLog->AddOutputDevice(&AnimBenchLog::GetCatcher());
	}

	virtual void ShutdownModule() override
	{
		if (GLog)
		{
			GLog->RemoveOutputDevice(&AnimBenchLog::GetCatcher());
		}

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
