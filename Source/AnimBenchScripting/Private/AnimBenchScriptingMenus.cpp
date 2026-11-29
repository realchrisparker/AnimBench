// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchScriptingMenus.h"

#include "AnimBenchAnimSequenceLibrary.h"
#include "AnimBenchBlendSpaceLibrary.h"
#include "AnimBenchControlRigBuilder.h"
#include "AnimBenchEditorDialogs.h"
#include "AnimBenchFootAnalysis.h"
#include "AnimBenchLog.h"
#include "AnimBenchMenuOptions.h"
#include "AnimBenchReportLibrary.h"
#include "AnimBenchSettings.h"
#include "AnimBenchSkeletonLibrary.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify_PlaySound.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetToolsModule.h"
#include "Engine/SkeletalMesh.h"
#include "ContentBrowserMenuContexts.h"
#include "Editor.h"
#include "IAssetTools.h"
#include "Misc/PackageName.h"
#include "ScopedTransaction.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ToolMenus.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchMenuOptions)

#define LOCTEXT_NAMESPACE "AnimBenchScriptingMenus"

namespace AnimBenchScriptingMenusPrivate
{
	const FName MenuOwner(TEXT("AnimBenchScripting"));
	const FName LeftFootMarker(TEXT("LeftFootDown"));
	const FName RightFootMarker(TEXT("RightFootDown"));

	/** The selected assets of class T, loaded. */
	template <typename T>
	TArray<T*> LoadSelected(const TArray<FSoftObjectPath>& Paths)
	{
		TArray<T*> Assets;
		for (const FSoftObjectPath& Path : Paths)
		{
			if (T* Asset = Cast<T>(Path.TryLoad()))
			{
				Assets.Add(Asset);
			}
		}
		return Assets;
	}

	/** The selected assets that are (or derive from) Class. */
	TArray<FSoftObjectPath> SelectedOf(const UContentBrowserAssetContextMenuContext& Context, const UClass* Class)
	{
		TArray<FSoftObjectPath> Paths;
		for (const FAssetData& Asset : Context.SelectedAssets)
		{
			if (Asset.IsInstanceOf(Class))
			{
				Paths.Add(Asset.GetSoftObjectPath());
			}
		}
		return Paths;
	}

	/** "A, B, C and 4 more" for a summary. */
	FString ListNames(const TArray<FString>& Names, int32 MaxShown = 4)
	{
		TArray<FString> Shown(Names.GetData(), FMath::Min(Names.Num(), MaxShown));
		FString Text = FString::Join(Shown, TEXT(", "));
		if (Names.Num() > MaxShown)
		{
			Text += FString::Printf(TEXT(" and %d more"), Names.Num() - MaxShown);
		}
		return Text;
	}

	/** Foot bones per skeleton, asked at most once per skeleton for one menu action. */
	struct FFootBonesCache
	{
		TMap<const USkeleton*, TOptional<FAnimBenchFootBones>> Known;

		const FAnimBenchFootBones* Get(const USkeleton* Skeleton)
		{
			if (!Known.Contains(Skeleton))
			{
				FAnimBenchFootBones Bones;
				Known.Add(Skeleton, AnimBenchDialogs::GetFootBones(Skeleton, Bones) ? TOptional<FAnimBenchFootBones>(Bones) : TOptional<FAnimBenchFootBones>());
			}
			const TOptional<FAnimBenchFootBones>& Entry = Known[Skeleton];
			return Entry.IsSet() ? &Entry.GetValue() : nullptr;
		}
	};

	bool HasFootMarkers(const UAnimSequence& Clip)
	{
		return Clip.AuthoredSyncMarkers.ContainsByPredicate([](const FAnimSyncMarker& Marker)
		{
			return Marker.MarkerName == LeftFootMarker || Marker.MarkerName == RightFootMarker;
		});
	}

	// ---- Animation Sequences ----

	void AddFootSyncMarkers(const TArray<FSoftObjectPath>& Paths)
	{
		const TArray<UAnimSequence*> Clips = LoadSelected<UAnimSequence>(Paths);
		FFootBonesCache Feet;
		int32 Markers = 0;
		TArray<FString> Done;
		TArray<FString> Skipped;
		{
			const FScopedTransaction Transaction(LOCTEXT("AddFootSyncMarkers", "AnimBench: Add Foot Sync Markers"));
			for (UAnimSequence* Clip : Clips)
			{
				const FAnimBenchFootBones* Bones = Feet.Get(Clip->GetSkeleton());
				const int32 Count = Bones ? UAnimBenchAnimSequenceLibrary::AddFootSyncMarkers(Clip, Bones->LeftFoot, Bones->RightFoot) : 0;
				(Count > 0 ? Done : Skipped).Add(Clip->GetName());
				Markers += Count;
			}
		}

		FText Message = FText::Format(LOCTEXT("FootMarkersSummary", "Added {0} foot sync markers to {1} of {2} animations."), Markers, Done.Num(), Clips.Num());
		if (!Skipped.IsEmpty())
		{
			Message = FText::Format(LOCTEXT("FootMarkersSkipped", "{0} Skipped (no foot plants found, or no foot bones): {1}. See the Output Log."), Message,
				FText::FromString(ListNames(Skipped)));
		}
		AnimBenchDialogs::Notify(Message, Markers > 0);
	}

	void AddFootstepNotifies(const TArray<FSoftObjectPath>& Paths)
	{
		UAnimBenchFootstepOptions* Options = NewObject<UAnimBenchFootstepOptions>();
		Options->NotifyClass = UAnimNotify_PlaySound::StaticClass();
		if (!AnimBenchDialogs::ShowOptions(LOCTEXT("FootstepsTitle", "Add Footstep Notifies at Markers"), Options, LOCTEXT("FootstepsOk", "Add Notifies"),
			LOCTEXT("FootstepsIntro", "A notify goes at each LeftFootDown and RightFootDown sync marker of the selected animations.")))
		{
			return;
		}

		if (!Options->NotifyClass || Options->TrackName.IsNone())
		{
			AnimBenchDialogs::Notify(LOCTEXT("FootstepsNoClass", "Pick a notify class and a track name."), false);
			return;
		}

		const TArray<UAnimSequence*> Clips = LoadSelected<UAnimSequence>(Paths);
		FFootBonesCache Feet;
		int32 Notifies = 0;
		TArray<FString> Skipped;
		{
			const FScopedTransaction Transaction(LOCTEXT("AddFootsteps", "AnimBench: Add Footstep Notifies"));
			for (UAnimSequence* Clip : Clips)
			{
				if (!HasFootMarkers(*Clip) && Options->bAddMarkersWhereMissing)
				{
					if (const FAnimBenchFootBones* Bones = Feet.Get(Clip->GetSkeleton()))
					{
						UAnimBenchAnimSequenceLibrary::AddFootSyncMarkers(Clip, Bones->LeftFoot, Bones->RightFoot);
					}
				}

				const int32 Count = HasFootMarkers(*Clip)
					? UAnimBenchAnimSequenceLibrary::AddNotifiesAtSyncMarkers(Clip, { LeftFootMarker, RightFootMarker }, Options->NotifyClass, Options->TrackName, true)
					: 0;
				if (Count == 0)
				{
					Skipped.Add(Clip->GetName());
				}
				Notifies += Count;
			}
		}

		FText Message = FText::Format(LOCTEXT("FootstepsSummary", "Added {0} {1} notifies to {2} animations."), Notifies,
			Options->NotifyClass->GetDisplayNameText(), Clips.Num() - Skipped.Num());
		if (!Skipped.IsEmpty())
		{
			Message = FText::Format(LOCTEXT("FootstepsSkipped", "{0} Skipped (no foot sync markers): {1}."), Message, FText::FromString(ListNames(Skipped)));
		}
		AnimBenchDialogs::Notify(Message, Notifies > 0);
	}

	void MeasureMoveSpeed(const TArray<FSoftObjectPath>& Paths)
	{
		FFootBonesCache Feet;
		FString Report = FString::Printf(TEXT("%-40s %10s %10s  %s\n"), TEXT("Animation"), TEXT("cm/s"), TEXT("degrees"), TEXT(""));
		for (UAnimSequence* Clip : LoadSelected<UAnimSequence>(Paths))
		{
			const FAnimBenchFootBones* Bones = Feet.Get(Clip->GetSkeleton());
			FAnimBenchFootAnalysis Analysis;
			FString Error;
			if (!Bones)
			{
				Report += FString::Printf(TEXT("%-40s  no foot bones picked\n"), *Clip->GetName());
			}
			else if (!AnimBenchAnalyzeFeet(*Clip, Bones->LeftFoot, Bones->RightFoot, Analysis, Error))
			{
				Report += FString::Printf(TEXT("%-40s  %s\n"), *Clip->GetName(), *Error);
			}
			else if (!Analysis.bTravels)
			{
				Report += FString::Printf(TEXT("%-40s %10s %10s  does not travel\n"), *Clip->GetName(), TEXT("-"), TEXT("-"));
			}
			else
			{
				const float Direction = Analysis.GetDirection(Bones->ForwardYaw);
				Report += FString::Printf(TEXT("%-40s %10.1f %10.1f  %s, %s\n"), *Clip->GetName(), Analysis.GetSpeed(), Direction, *AnimBenchDescribeDirection(Direction),
					Analysis.bFromRoot ? TEXT("root motion") : TEXT("in place (planted feet)"));
			}
		}
		UE_LOG(LogAnimBench, Display, TEXT("Move speed:\n%s"), *Report);
		AnimBenchDialogs::ShowText(LOCTEXT("SpeedTitle", "Move Speed"), Report);
	}

	void CreateLocomotionBlendSpace(const TArray<FSoftObjectPath>& Paths)
	{
		const TArray<UAnimSequence*> Clips = LoadSelected<UAnimSequence>(Paths);
		if (Clips.IsEmpty())
		{
			return;
		}

		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		const FString Folder = FPackageName::GetLongPackagePath(Clips[0]->GetOutermost()->GetName());
		FString PackageName;
		FString AssetName;
		AssetTools.CreateUniqueAssetName(Folder / TEXT("BS_Locomotion"), FString(), PackageName, AssetName);

		UAnimBenchLocomotionBlendSpaceOptions* Options = NewObject<UAnimBenchLocomotionBlendSpaceOptions>();
		Options->Name = AssetName;
		Options->Folder.Path = Folder;
		if (!AnimBenchDialogs::ShowOptions(LOCTEXT("LocomotionTitle", "Create Locomotion Blend Space"), Options, LOCTEXT("LocomotionOk", "Create"),
			FText::Format(LOCTEXT("LocomotionIntro", "Each of the {0} selected animations that travels goes on a Direction by Speed blend space at its own direction and speed. The first one that does not travel becomes the idle at the centre."), Clips.Num())))
		{
			return;
		}

		FAnimBenchFootBones Bones;
		if (!AnimBenchDialogs::GetFootBones(Clips[0]->GetSkeleton(), Bones))
		{
			return;
		}

		FString TargetFolder = Options->Folder.Path;
		if (!TargetFolder.StartsWith(TEXT("/")))
		{
			TargetFolder = TEXT("/Game/") + TargetFolder;
		}

		UBlendSpace* BlendSpace = UAnimBenchBlendSpaceLibrary::CreateLocomotionBlendSpace(Clips, TargetFolder, Options->Name, Options->DirectionStep, Options->MinSpeed,
			Bones.LeftFoot, Bones.RightFoot, Bones.ForwardYaw);
		if (!BlendSpace)
		{
			AnimBenchDialogs::Notify(LOCTEXT("LocomotionFailed", "No blend space was made: none of the animations travels, or the name is taken. See the Output Log."), false);
			return;
		}

		AnimBenchDialogs::Notify(FText::Format(LOCTEXT("LocomotionDone", "Created {0} with {1} samples. Save it to keep it."), FText::FromString(BlendSpace->GetName()),
			BlendSpace->GetNumberOfBlendSamples()), true);
		GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(BlendSpace);
	}

	void ApplySequenceSettings(const TArray<FSoftObjectPath>& Paths)
	{
		UAnimBenchSequenceSettingsOptions* Options = NewObject<UAnimBenchSequenceSettingsOptions>();
		const TArray<UAnimSequence*> Clips = LoadSelected<UAnimSequence>(Paths);
		if (!AnimBenchDialogs::ShowOptions(LOCTEXT("SettingsTitle", "Sequence Settings"), Options, LOCTEXT("SettingsOk", "Apply"),
			FText::Format(LOCTEXT("SettingsIntro", "Tick the settings to write to the {0} selected animations. Unticked settings are left as they are."), Clips.Num())))
		{
			return;
		}

		const int32 Changed = UAnimBenchAnimSequenceLibrary::ApplySequenceSettings(Clips, Options->Settings);
		AnimBenchDialogs::Notify(Changed > 0
			? FText::Format(LOCTEXT("SettingsDone", "Changed {0} of {1} animations."), Changed, Clips.Num())
			: LOCTEXT("SettingsNone", "Nothing was changed: tick at least one setting (see the Output Log)."), Changed > 0);
	}

	void FixMissingNotifies(const TArray<FSoftObjectPath>& Paths)
	{
		const TArray<UAnimSequenceBase*> Assets = LoadSelected<UAnimSequenceBase>(Paths);
		UAnimBenchFixNotifiesOptions* Options = NewObject<UAnimBenchFixNotifiesOptions>();
		for (UAnimSequenceBase* Asset : Assets)
		{
			for (const FAnimBenchMissingNotify& Missing : UAnimBenchAnimSequenceLibrary::FindMissingNotifies(Asset))
			{
				FAnimBenchNotifyFix* Fix = Options->Fixes.FindByPredicate([&Missing](const FAnimBenchNotifyFix& Existing) { return Existing.NotifyName == Missing.NotifyName; });
				if (!Fix)
				{
					Fix = &Options->Fixes.AddDefaulted_GetRef();
					Fix->NotifyName = Missing.NotifyName;
				}
				Fix->Count += Missing.Count;
				Fix->bHasLength |= Missing.bHasLength;
			}
		}

		if (Options->Fixes.IsEmpty())
		{
			AnimBenchDialogs::Notify(FText::Format(LOCTEXT("FixNone", "None of the {0} selected animations has a notify whose class is missing."), Assets.Num()), true);
			return;
		}

		if (!AnimBenchDialogs::ShowOptions(LOCTEXT("FixTitle", "Fix Missing Notifies"), Options, LOCTEXT("FixOk", "Replace"),
			LOCTEXT("FixIntro", "These notifies lost their class (often after migrating content) and do nothing. Pick a class for the ones to fix; they keep their times, lengths and tracks.")))
		{
			return;
		}

		int32 Replaced = 0;
		{
			const FScopedTransaction Transaction(LOCTEXT("FixNotifies", "AnimBench: Fix Missing Notifies"));
			for (const FAnimBenchNotifyFix& Fix : Options->Fixes)
			{
				for (UAnimSequenceBase* Asset : Assets)
				{
					if (!UAnimBenchAnimSequenceLibrary::FindMissingNotifies(Asset).ContainsByPredicate([&Fix](const FAnimBenchMissingNotify& M) { return M.NotifyName == Fix.NotifyName; }))
					{
						continue;
					}
					if (Fix.bHasLength && Fix.NotifyStateClass)
					{
						Replaced += UAnimBenchAnimSequenceLibrary::ReplaceNotifyStates(Asset, Fix.NotifyName, Fix.NotifyStateClass).Num();
					}
					else if (!Fix.bHasLength && Fix.NotifyClass)
					{
						Replaced += UAnimBenchAnimSequenceLibrary::ReplaceNotifies(Asset, Fix.NotifyName, Fix.NotifyClass).Num();
					}
				}
			}
		}
		AnimBenchDialogs::Notify(FText::Format(LOCTEXT("FixDone", "Replaced {0} notifies."), Replaced), Replaced > 0);
	}

	// ---- Blend Spaces ----

	void RescaleAxis(const TArray<FSoftObjectPath>& Paths)
	{
		const TArray<UBlendSpace*> BlendSpaces = LoadSelected<UBlendSpace>(Paths);
		if (BlendSpaces.IsEmpty())
		{
			return;
		}

		const UBlendSpace* First = BlendSpaces[0];
		const bool b1D = First->IsA<UBlendSpace1D>();
		UAnimBenchRescaleAxisOptions* Options = NewObject<UAnimBenchRescaleAxisOptions>();
		Options->Axis = b1D ? EAnimBenchBlendSpaceAxis::Horizontal : EAnimBenchBlendSpaceAxis::Vertical;
		const FBlendParameter& Current = First->GetBlendParameter(static_cast<int32>(Options->Axis));
		Options->Min = Current.Min;
		Options->Max = Current.Max;

		const FBlendParameter& Horizontal = First->GetBlendParameter(0);
		const FBlendParameter& Vertical = First->GetBlendParameter(1);
		const FText Intro = b1D
			? FText::Format(LOCTEXT("RescaleIntro1D", "{0}: {1} runs {2} to {3}. The samples move with the new range, keeping their places along it."),
				FText::FromString(First->GetName()), FText::FromString(Horizontal.DisplayName), Horizontal.Min, Horizontal.Max)
			: FText::Format(LOCTEXT("RescaleIntro", "{0}: horizontal ({1}) runs {2} to {3}, vertical ({4}) {5} to {6}. The samples move with the new range, keeping their places along it."),
				FText::FromString(First->GetName()), FText::FromString(Horizontal.DisplayName), Horizontal.Min, Horizontal.Max, FText::FromString(Vertical.DisplayName),
				Vertical.Min, Vertical.Max);
		if (!AnimBenchDialogs::ShowOptions(LOCTEXT("RescaleTitle", "Rescale Axis"), Options, LOCTEXT("RescaleOk", "Rescale"), Intro))
		{
			return;
		}

		int32 Done = 0;
		{
			const FScopedTransaction Transaction(LOCTEXT("RescaleAxis", "AnimBench: Rescale Axis"));
			for (UBlendSpace* BlendSpace : BlendSpaces)
			{
				Done += UAnimBenchBlendSpaceLibrary::RescaleBlendSpaceAxis(BlendSpace, static_cast<int32>(Options->Axis), Options->Min, Options->Max) ? 1 : 0;
			}
		}
		AnimBenchDialogs::Notify(Done > 0
			? FText::Format(LOCTEXT("RescaleDone", "Rescaled {0} of {1} blend spaces."), Done, BlendSpaces.Num())
			: LOCTEXT("RescaleFailed", "Nothing was rescaled; see the Output Log."), Done > 0);
	}

	// ---- Skeletons ----

	void CopyBlendProfiles(const TArray<FSoftObjectPath>& Paths)
	{
		UAnimBenchCopyBlendProfilesOptions* Options = NewObject<UAnimBenchCopyBlendProfilesOptions>();
		if (!AnimBenchDialogs::ShowOptions(LOCTEXT("ProfilesTitle", "Copy Blend Profiles From"), Options, LOCTEXT("ProfilesOk", "Copy"),
			LOCTEXT("ProfilesIntro", "Every blend profile (and blend mask) of the source skeleton is copied onto the selected skeletons. Profiles with the same name are overwritten; bones a skeleton lacks are skipped and listed in the Output Log.")))
		{
			return;
		}

		if (!Options->Source)
		{
			AnimBenchDialogs::Notify(LOCTEXT("ProfilesNoSource", "Pick the skeleton to copy from."), false);
			return;
		}

		int32 Copied = 0;
		int32 Targets = 0;
		{
			const FScopedTransaction Transaction(LOCTEXT("CopyProfiles", "AnimBench: Copy Blend Profiles"));
			for (USkeleton* Target : LoadSelected<USkeleton>(Paths))
			{
				const int32 Count = UAnimBenchSkeletonLibrary::CopyBlendProfiles(Options->Source, Target);
				Copied += Count;
				Targets += Count > 0 ? 1 : 0;
			}
		}
		AnimBenchDialogs::Notify(Copied > 0
			? FText::Format(LOCTEXT("ProfilesDone", "Copied {0} blend profiles onto {1} skeletons. Skipped bones are listed in the Output Log."), Copied, Targets)
			: LOCTEXT("ProfilesFailed", "Nothing was copied; see the Output Log."), Copied > 0);
	}

	/** Skeleton or Skeletal Mesh > Create Control Rig...: a Save dialog per skeleton, then the rig is built (issue #40). */
	void CreateControlRigs(const TArray<FSoftObjectPath>& Paths)
	{
		TSet<USkeleton*> Done;
		for (const FSoftObjectPath& Path : Paths)
		{
			UObject* Asset = Path.TryLoad();
			USkeletalMesh* Mesh = Cast<USkeletalMesh>(Asset);
			USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : Cast<USkeleton>(Asset);
			if (!Mesh)
			{
				Mesh = AnimBenchRigBuilder::FindMeshForSkeleton(Skeleton);
			}
			if (!Skeleton || !Mesh)
			{
				AnimBenchDialogs::Notify(FText::Format(LOCTEXT("RigNoMesh", "{0}: no skeletal mesh uses this skeleton, so there is nothing to build a rig from."), FText::FromString(GetNameSafe(Asset))), false);
				continue;
			}
			if (Done.Contains(Skeleton))
			{
				continue; // two meshes of one skeleton: one rig
			}
			Done.Add(Skeleton);

			const FString ObjectPath = AnimBenchRigBuilder::AskForRigObjectPath(*Skeleton);
			if (ObjectPath.IsEmpty())
			{
				continue;
			}
			FAnimBenchRigBuildReport Report;
			FText Error;
			if (UObject* Rig = AnimBenchRigBuilder::CreateControlRig(*Mesh, ObjectPath, Report, Error))
			{
				AnimBenchDialogs::Notify(FText::Format(LOCTEXT("RigMade", "{0} Save it with File > Save All."), Report.Describe(Rig)), true);
			}
			else
			{
				AnimBenchDialogs::Notify(Error, false);
			}
		}
	}

	// ---- Checks and reports (issue #20) ----

	/** Opens the asset of a check result (double-click in the results list). */
	void OpenResultAsset(const FAnimBenchCheckResult& Result)
	{
		if (UObject* Asset = FSoftObjectPath(Result.Asset).TryLoad(); Asset && GEditor)
		{
			GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Asset);
		}
	}

	void ShowResults(const TArray<FAnimBenchCheckResult>& Results, int32 NumChecked, const FText& What)
	{
		if (Results.IsEmpty())
		{
			AnimBenchDialogs::Notify(FText::Format(LOCTEXT("CheckClean", "No problems found in {0} ({1} animations checked)."), What, NumChecked), true);
			return;
		}
		AnimBenchDialogs::ShowCheckResults(
			FText::Format(LOCTEXT("CheckResultsTitle", "Check Animations: {0} problem(s) in {1}"), Results.Num(), What),
			LOCTEXT("CheckResultsIntro", "Double-click a line to open its asset. Project Settings > AnimBench > Export Checks sets what counts as an error, and turns checks off."),
			Results, FText::GetEmpty(), &OpenResultAsset);
	}

	/** Animation asset > AnimBench > Check. */
	void CheckAssets(const TArray<FSoftObjectPath>& Paths)
	{
		TArray<UObject*> Assets = LoadSelected<UObject>(Paths);
		ShowResults(UAnimBenchReportLibrary::CheckAnimAssets(Assets), Assets.Num(),
			Assets.Num() == 1 ? FText::FromString(Assets[0]->GetName()) : FText::Format(LOCTEXT("SelectedAssets", "{0} selected assets"), Assets.Num()));
	}

	/** Animation asset > AnimBench > Describe. */
	void DescribeAssets(const TArray<FSoftObjectPath>& Paths)
	{
		TArray<FString> Lines;
		for (UObject* Asset : LoadSelected<UObject>(Paths))
		{
			if (!Lines.IsEmpty())
			{
				Lines.Add(FString());
			}
			Lines.Append(UAnimBenchReportLibrary::DescribeAnimAsset(Asset));
		}
		AnimBenchDialogs::ShowText(LOCTEXT("DescribeTitle", "Describe"), FString::Join(Lines, LINE_TERMINATOR));
	}

	/** Folder > AnimBench > Check Animations... */
	void CheckFolders(const TArray<FString>& Folders)
	{
		UAnimBenchCheckFolderOptions* Options = NewObject<UAnimBenchCheckFolderOptions>();
		if (!AnimBenchDialogs::ShowOptions(LOCTEXT("CheckFolderTitle", "Check Animations"), Options, LOCTEXT("CheckFolderOk", "Check"),
			FText::Format(LOCTEXT("CheckFolderIntro", "Checks every animation sequence, montage and blend space in {0}."), FText::FromString(FString::Join(Folders, TEXT(", "))))))
		{
			return;
		}

		TArray<FAnimBenchCheckResult> Results;
		for (const FString& Folder : Folders)
		{
			Results.Append(UAnimBenchReportLibrary::CheckAnimFolder(Folder, Options->ExpectedSkeleton, Options->bIncludeSubfolders));
		}
		// How many assets were looked at, for the summary.
		FARFilter Filter;
		for (const FString& Folder : Folders)
		{
			Filter.PackagePaths.Add(FName(*Folder));
		}
		Filter.bRecursivePaths = Options->bIncludeSubfolders;
		Filter.bRecursiveClasses = true;
		Filter.ClassPaths.Add(UAnimSequence::StaticClass()->GetClassPathName());
		Filter.ClassPaths.Add(UAnimMontage::StaticClass()->GetClassPathName());
		Filter.ClassPaths.Add(UBlendSpace::StaticClass()->GetClassPathName());
		TArray<FAssetData> Found;
		IAssetRegistry::GetChecked().GetAssets(Filter, Found);

		AnimBenchChecks::Sort(Results);
		ShowResults(Results, Found.Num(), FText::FromString(FString::Join(Folders, TEXT(", "))));
	}

	// ---- Menu building ----

	using FAction = void (*)(const TArray<FSoftObjectPath>&);

	void AddEntry(FToolMenuSection& Section, const FName Name, const FText& Label, const FText& Tooltip, const FName Icon, const TArray<FSoftObjectPath>& Paths, FAction Action)
	{
		Section.AddMenuEntry(Name, Label, Tooltip, FSlateIcon(FAppStyle::GetAppStyleSetName(), Icon),
			FToolUIActionChoice(FExecuteAction::CreateLambda([Paths, Action]() { Action(Paths); })));
	}

	/** Adds the AnimBench submenu to an asset context menu, filled by Fill with the selected assets of Class. */
	void ExtendAssetMenu(const FName MenuName, UClass* Class, TFunction<void(FToolMenuSection&, const TArray<FSoftObjectPath>&)> Fill)
	{
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(MenuName);
		if (!Menu)
		{
			return;
		}

		FToolMenuSection& Section = Menu->FindOrAddSection("GetAssetActions");
		Section.AddDynamicEntry("AnimBenchTools", FNewToolMenuSectionDelegate::CreateLambda([Class, Fill](FToolMenuSection& InSection)
		{
			const UContentBrowserAssetContextMenuContext* Context = InSection.FindContext<UContentBrowserAssetContextMenuContext>();
			const TArray<FSoftObjectPath> Paths = Context ? SelectedOf(*Context, Class) : TArray<FSoftObjectPath>();
			if (Paths.IsEmpty())
			{
				return;
			}

			InSection.AddSubMenu(
				"AnimBench_Tools",
				LOCTEXT("AnimBenchSubMenu", "AnimBench"),
				LOCTEXT("AnimBenchSubMenuTooltip", "AnimBench tools for the selected assets."),
				FNewToolMenuDelegate::CreateLambda([Paths, Fill](UToolMenu* SubMenu)
				{
					FToolMenuSection& Tools = SubMenu->AddSection("AnimBenchTools");
					Fill(Tools, Paths);
				}),
				false,
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.AnimSequence"));
		}));
	}
}

void AnimBenchScriptingMenus::Register()
{
	using namespace AnimBenchScriptingMenusPrivate;
	FToolMenuOwnerScoped OwnerScoped(MenuOwner);

	// Check and Describe, on every kind of animation asset (issue #20).
	const auto AddReportEntries = [](FToolMenuSection& Section, const TArray<FSoftObjectPath>& Paths)
	{
		AddEntry(Section, "AnimBench_Check", LOCTEXT("MenuCheck", "Check"),
			LOCTEXT("MenuCheckTooltip", "Runs AnimBench's checks on the selected animations (wrong skeleton, additive base pose, missing notify classes, montage slots and sections, loop seam, root motion, blend space sync...) and lists what they find."),
			"Icons.Check", Paths, &CheckAssets);
		AddEntry(Section, "AnimBench_Describe", LOCTEXT("MenuDescribe", "Describe"),
			LOCTEXT("MenuDescribeTooltip", "A summary of each selected animation (length, settings, markers, notifies, curves, slots, sections, samples) that you can copy."),
			"Icons.Info", Paths, &DescribeAssets);
	};

	// Folder > AnimBench > Check Animations...
	if (UToolMenu* FolderMenu = UToolMenus::Get()->ExtendMenu("ContentBrowser.FolderContextMenu"))
	{
		FToolMenuSection& Section = FolderMenu->FindOrAddSection("PathContextBulkOperations");
		Section.AddDynamicEntry("AnimBenchFolderTools", FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& InSection)
		{
			const UContentBrowserFolderContext* Context = InSection.FindContext<UContentBrowserFolderContext>();
			const TArray<FString> Folders = Context ? Context->GetSelectedPackagePaths() : TArray<FString>();
			if (Folders.IsEmpty())
			{
				return;
			}
			InSection.AddSubMenu(
				"AnimBench_FolderTools",
				LOCTEXT("AnimBenchFolderSubMenu", "AnimBench"),
				LOCTEXT("AnimBenchFolderSubMenuTooltip", "AnimBench tools for the animations in this folder."),
				FNewToolMenuDelegate::CreateLambda([Folders](UToolMenu* SubMenu)
				{
					SubMenu->AddSection("AnimBenchTools").AddMenuEntry("AnimBench_CheckFolder",
						LOCTEXT("MenuCheckFolder", "Check Animations..."),
						LOCTEXT("MenuCheckFolderTooltip", "Runs AnimBench's checks on every animation sequence, montage and blend space in the folder (and its sub-folders), optionally against the skeleton they should all use."),
						FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Check"),
						FToolUIActionChoice(FExecuteAction::CreateLambda([Folders]() { CheckFolders(Folders); })));
				}),
				false,
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.AnimSequence"));
		}));
	}

	ExtendAssetMenu("ContentBrowser.AssetContextMenu.AnimSequence", UAnimSequence::StaticClass(), [AddReportEntries](FToolMenuSection& Section, const TArray<FSoftObjectPath>& Paths)
	{
		AddReportEntries(Section, Paths);
		AddEntry(Section, "AnimBench_FootSyncMarkers", LOCTEXT("MenuFootMarkers", "Add Foot Sync Markers"),
			LOCTEXT("MenuFootMarkersTooltip", "Finds where the feet plant in each selected animation and adds LeftFootDown / RightFootDown sync markers there (on a Sync notify track), replacing ones with those names. For walks, jogs, runs and strafes."),
			"AnimNotifyEditor.AnimSyncMarker", Paths, &AddFootSyncMarkers);
		AddEntry(Section, "AnimBench_Footsteps", LOCTEXT("MenuFootsteps", "Add Footstep Notifies at Markers..."),
			LOCTEXT("MenuFootstepsTooltip", "Pick a notify class: a notify goes at each foot sync marker of the selected animations (the markers are added first where missing)."),
			"AnimNotifyEditor.AnimNotify", Paths, &AddFootstepNotifies);
		AddEntry(Section, "AnimBench_MoveSpeed", LOCTEXT("MenuMoveSpeed", "Measure Move Speed"),
			LOCTEXT("MenuMoveSpeedTooltip", "How fast and which way each selected animation travels, in a list you can copy."),
			"Icons.Info", Paths, &MeasureMoveSpeed);
		AddEntry(Section, "AnimBench_LocomotionBlendSpace", LOCTEXT("MenuLocomotion", "Create Locomotion Blend Space..."),
			LOCTEXT("MenuLocomotionTooltip", "A Direction by Speed blend space with each selected animation at its own direction and speed (and the idle at the centre)."),
			"ClassIcon.BlendSpace", Paths, &CreateLocomotionBlendSpace);
		AddEntry(Section, "AnimBench_SequenceSettings", LOCTEXT("MenuSettings", "Sequence Settings..."),
			LOCTEXT("MenuSettingsTooltip", "Root motion, loop, rate scale, additive, interpolation and compression, written to all the selected animations at once."),
			"Icons.Settings", Paths, &ApplySequenceSettings);
		AddEntry(Section, "AnimBench_FixNotifies", LOCTEXT("MenuFixNotifies", "Fix Missing Notifies..."),
			LOCTEXT("MenuFixNotifiesTooltip", "Finds notifies whose class is missing (they do nothing) and gives them a class you pick."),
			"Icons.Refresh", Paths, &FixMissingNotifies);
	});

	ExtendAssetMenu("ContentBrowser.AssetContextMenu.AnimMontage", UAnimMontage::StaticClass(), [AddReportEntries](FToolMenuSection& Section, const TArray<FSoftObjectPath>& Paths)
	{
		AddReportEntries(Section, Paths);
		AddEntry(Section, "AnimBench_FixNotifies", LOCTEXT("MenuFixNotifies", "Fix Missing Notifies..."),
			LOCTEXT("MenuFixNotifiesTooltip", "Finds notifies whose class is missing (they do nothing) and gives them a class you pick."),
			"Icons.Refresh", Paths, &FixMissingNotifies);
	});

	for (const TCHAR* ClassName : { TEXT("BlendSpace"), TEXT("BlendSpace1D"), TEXT("AimOffsetBlendSpace"), TEXT("AimOffsetBlendSpace1D") })
	{
		ExtendAssetMenu(FName(FString(TEXT("ContentBrowser.AssetContextMenu.")) + ClassName), UBlendSpace::StaticClass(),
			[AddReportEntries](FToolMenuSection& Section, const TArray<FSoftObjectPath>& Paths)
			{
				AddReportEntries(Section, Paths);
				AddEntry(Section, "AnimBench_RescaleAxis", LOCTEXT("MenuRescale", "Rescale Axis..."),
					LOCTEXT("MenuRescaleTooltip", "Changes an axis range and moves the samples with it, so they keep their places (the blend space editor leaves them behind)."),
					"Icons.Transform", Paths, &RescaleAxis);
			});
	}

	ExtendAssetMenu("ContentBrowser.AssetContextMenu.Skeleton", USkeleton::StaticClass(), [](FToolMenuSection& Section, const TArray<FSoftObjectPath>& Paths)
	{
		AddEntry(Section, "AnimBench_CopyProfiles", LOCTEXT("MenuProfiles", "Copy Blend Profiles From..."),
			LOCTEXT("MenuProfilesTooltip", "Copies every blend profile of a skeleton you pick onto the selected skeletons."),
			"Icons.Duplicate", Paths, &CopyBlendProfiles);
		AddEntry(Section, "AnimBench_CreateRig", LOCTEXT("MenuCreateRig", "Create Control Rig..."),
			LOCTEXT("MenuCreateRigTooltip", "Makes a Control Rig for the skeleton: FK controls for its bones, IK for the arms and legs it finds, and a Backwards Solve so it can be an AnimBench layer. Built from the skeleton's preview mesh."),
			"ClassIcon.ControlRigBlueprint", Paths, &CreateControlRigs);
	});

	ExtendAssetMenu("ContentBrowser.AssetContextMenu.SkeletalMesh", USkeletalMesh::StaticClass(), [](FToolMenuSection& Section, const TArray<FSoftObjectPath>& Paths)
	{
		AddEntry(Section, "AnimBench_CreateRig", LOCTEXT("MenuCreateRig", "Create Control Rig..."),
			LOCTEXT("MenuCreateRigMeshTooltip", "Makes a Control Rig for the mesh's skeleton: FK controls for the bones the mesh skins, IK for the arms and legs it finds, and a Backwards Solve so it can be an AnimBench layer."),
			"ClassIcon.ControlRigBlueprint", Paths, &CreateControlRigs);
	});
}

void AnimBenchScriptingMenus::Unregister()
{
	if (UToolMenus* ToolMenus = UToolMenus::TryGet())
	{
		ToolMenus->UnregisterOwner(AnimBenchScriptingMenusPrivate::MenuOwner);
	}
}

#undef LOCTEXT_NAMESPACE
