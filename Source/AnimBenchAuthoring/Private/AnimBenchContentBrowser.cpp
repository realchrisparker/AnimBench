// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchContentBrowser.h"

#include "AnimBenchLog.h"
#include "AnimBenchSequence.h"
#include "AnimBenchSequenceFactory.h"
#include "AnimBenchToolkit.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "ContentBrowserMenuContexts.h"
#include "Editor.h"
#include "Engine/SkeletalMesh.h"
#include "Framework/Notifications/NotificationManager.h"
#include "IAssetTools.h"
#include "Misc/PackageName.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ToolMenus.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "AnimBenchContentBrowser"

namespace AnimBenchContentBrowserPrivate
{
	const FName MenuOwner(TEXT("AnimBench"));

	/** "AS_Punch" becomes "Punch": a leading 1 to 4 capital letter prefix and its underscore are dropped (as for export names). */
	FString WithoutNamingPrefix(const FString& Name)
	{
		int32 Underscore = INDEX_NONE;
		if (Name.FindChar(TEXT('_'), Underscore) && Underscore >= 1 && Underscore <= 4 && Underscore < Name.Len() - 1)
		{
			for (int32 Index = 0; Index < Underscore; ++Index)
			{
				if (!FChar::IsUpper(Name[Index]))
				{
					return Name;
				}
			}
			return Name.Mid(Underscore + 1);
		}
		return Name;
	}

	/** The animation's preview mesh, else its skeleton's, else any mesh in the project made for the skeleton. */
	USkeletalMesh* FindMeshFor(UAnimSequenceBase& Animation)
	{
		if (USkeletalMesh* Mesh = Animation.GetPreviewMesh())
		{
			return Mesh;
		}
		USkeleton* Skeleton = Animation.GetSkeleton();
		if (!Skeleton)
		{
			return nullptr;
		}
		if (USkeletalMesh* Mesh = Skeleton->GetPreviewMesh(/*bFindIfNotSet*/ true))
		{
			return Mesh;
		}
		FARFilter Filter;
		Filter.ClassPaths.Add(USkeletalMesh::StaticClass()->GetClassPathName());
		Filter.TagsAndValues.Add(TEXT("Skeleton"), FAssetData(Skeleton).GetExportTextName());
		TArray<FAssetData> Meshes;
		FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().GetAssets(Filter, Meshes);
		return Meshes.IsEmpty() ? nullptr : Cast<USkeletalMesh>(Meshes[0].GetAsset());
	}

	void ShowResult(const FText& Text, bool bSuccess)
	{
		FNotificationInfo Info(Text);
		Info.ExpireDuration = bSuccess ? 4.0f : 8.0f;
		Info.bUseSuccessFailIcons = true;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
	}
}

UAnimBenchSequence* AnimBenchContentBrowser::EditInAnimBench(UAnimSequenceBase* Animation, FText& OutError)
{
	using namespace AnimBenchContentBrowserPrivate;

	if (!Animation || !GEditor)
	{
		OutError = LOCTEXT("NoAnimation", "No animation was given.");
		return nullptr;
	}
	USkeletalMesh* Mesh = FindMeshFor(*Animation);
	if (!Mesh)
	{
		OutError = FText::Format(LOCTEXT("NoMesh", "No skeletal mesh was found for {0}'s skeleton. Create an AnimBench Sequence, pick a Preview Mesh, then use Base Animation."), FText::FromString(Animation->GetName()));
		return nullptr;
	}

	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	const FString Folder = FPackageName::GetLongPackagePath(Animation->GetOutermost()->GetName());
	FString PackageName, AssetName;
	AssetTools.CreateUniqueAssetName(Folder / (TEXT("AB_") + WithoutNamingPrefix(Animation->GetName())), FString(), PackageName, AssetName);

	UAnimBenchSequenceFactory* Factory = NewObject<UAnimBenchSequenceFactory>();
	UAnimBenchSequence* NewSequence = Cast<UAnimBenchSequence>(AssetTools.CreateAsset(AssetName, Folder, UAnimBenchSequence::StaticClass(), Factory));
	if (!NewSequence)
	{
		OutError = FText::Format(LOCTEXT("CreateFailed", "{0} could not be created."), FText::FromString(AssetName));
		return nullptr;
	}
	NewSequence->PreviewMesh = Mesh;

	// Opening the tab builds the character (and its binding), which the base animation goes under.
	UAssetEditorSubsystem* AssetEditors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>();
	AssetEditors->OpenEditorForAsset(NewSequence);
	IAssetEditorInstance* Editor = AssetEditors->FindEditorForAsset(NewSequence, /*bFocusIfOpen*/ false);
	FAnimBenchToolkit* Toolkit = Editor && Editor->GetEditorName() == FName("AnimBenchEditor") ? static_cast<FAnimBenchToolkit*>(Editor) : nullptr;
	if (!Toolkit || !Toolkit->SetBaseAnimation(Animation, OutError))
	{
		if (OutError.IsEmpty())
		{
			OutError = LOCTEXT("OpenFailed", "The AnimBench tab could not be opened.");
		}
		return NewSequence;
	}
	UE_LOG(LogAnimBench, Log, TEXT("Created %s to edit %s."), *NewSequence->GetPathName(), *Animation->GetPathName());
	return NewSequence;
}

void AnimBenchContentBrowser::RegisterMenus()
{
	using namespace AnimBenchContentBrowserPrivate;

	FToolMenuOwnerScoped OwnerScoped(MenuOwner);
	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("ContentBrowser.AssetContextMenu.AnimSequence");
	if (!Menu)
	{
		return;
	}
	FToolMenuSection& Section = Menu->FindOrAddSection("GetAssetActions");
	Section.AddDynamicEntry("AnimBenchEditIn", FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& InSection)
	{
		const UContentBrowserAssetContextMenuContext* Context = InSection.FindContext<UContentBrowserAssetContextMenuContext>();
		if (!Context)
		{
			return;
		}
		TArray<FSoftObjectPath> Animations;
		for (const FAssetData& Asset : Context->SelectedAssets)
		{
			if (Asset.IsInstanceOf(UAnimSequence::StaticClass()))
			{
				Animations.Add(Asset.GetSoftObjectPath());
			}
		}
		if (Animations.IsEmpty())
		{
			return;
		}
		InSection.AddMenuEntry(
			"AnimBench_EditInAnimBench",
			LOCTEXT("EditInAnimBench", "Edit in AnimBench"),
			LOCTEXT("EditInAnimBenchTooltip", "Create an AnimBench Sequence next to this animation (AB_<name>), with the animation under the Control Rig as its base, and open it. Export writes a new animation; pick this one in the export dialog to replace it."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.AnimSequence"),
			FToolUIActionChoice(FExecuteAction::CreateLambda([Animations]()
			{
				for (const FSoftObjectPath& Path : Animations)
				{
					FText Error;
					UAnimSequenceBase* Animation = Cast<UAnimSequenceBase>(Path.TryLoad());
					UAnimBenchSequence* NewSequence = EditInAnimBench(Animation, Error);
					if (!Error.IsEmpty())
					{
						UE_LOG(LogAnimBench, Warning, TEXT("Edit in AnimBench: %s"), *Error.ToString());
						ShowResult(Error, false);
					}
					else if (NewSequence)
					{
						ShowResult(FText::Format(LOCTEXT("Created", "Created {0}. Save it to keep it."), FText::FromString(NewSequence->GetName())), true);
					}
				}
			})));
	}));
}

void AnimBenchContentBrowser::UnregisterMenus()
{
	if (UToolMenus* ToolMenus = UToolMenus::TryGet())
	{
		ToolMenus->UnregisterOwner(AnimBenchContentBrowserPrivate::MenuOwner);
	}
}

#undef LOCTEXT_NAMESPACE
