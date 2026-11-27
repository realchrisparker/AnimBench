// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#include "AnimBenchSequenceDetails.h"

#include "AnimBenchRigList.h"
#include "AnimBenchSequence.h"
#include "AnimBenchToolkit.h"

#include "Animation/Skeleton.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Engine/SkeletalMesh.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Misc/PackageName.h"
#include "PropertyCustomizationHelpers.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "AnimBenchSequenceDetails"

void FAnimBenchSequenceDetails::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	TArray<TWeakObjectPtr<UObject>> Objects;
	DetailBuilder.GetObjectsBeingCustomized(Objects);
	const TWeakObjectPtr<UAnimBenchSequence> WeakSequence = Objects.Num() == 1 ? Cast<UAnimBenchSequence>(Objects[0].Get()) : nullptr;
	if (!WeakSequence.IsValid() || !Toolkit.IsValid())
	{
		return;
	}
	const TWeakPtr<FAnimBenchToolkit> WeakToolkit = Toolkit;

	const TSharedRef<IPropertyHandle> MeshHandle = DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, PreviewMesh));
	const TSharedRef<IPropertyHandle> RigHandle = DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, ControlRig));
	const TSharedRef<IPropertyHandle> HelpersHandle = DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, bShowHelperControls));
	DetailBuilder.HideProperty(MeshHandle);
	DetailBuilder.HideProperty(RigHandle);
	DetailBuilder.HideProperty(HelpersHandle);

	IDetailCategoryBuilder& Category = DetailBuilder.EditCategory("Character");

	Category.AddCustomRow(MeshHandle->GetPropertyDisplayName())
		.NameContent()
		[
			MeshHandle->CreatePropertyNameWidget()
		]
		.ValueContent()
		.MinDesiredWidth(250.0f)
		.MaxDesiredWidth(0.0f)
		[
			SNew(SObjectPropertyEntryBox)
			.AllowedClass(USkeletalMesh::StaticClass())
			.ObjectPath_Lambda([WeakSequence]()
			{
				return WeakSequence.IsValid() ? WeakSequence->PreviewMesh.ToSoftObjectPath().ToString() : FString();
			})
			.OnObjectChanged_Lambda([WeakToolkit](const FAssetData& AssetData)
			{
				const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin();
				if (USkeletalMesh* Mesh = Pinned.IsValid() ? Cast<USkeletalMesh>(AssetData.GetAsset()) : nullptr)
				{
					Pinned->ChangePreviewMesh(Mesh, /*bInteractive*/ true);
				}
			})
			.AllowClear(false)
			.ThumbnailPool(DetailBuilder.GetThumbnailPool())
		];

	Category.AddCustomRow(RigHandle->GetPropertyDisplayName())
		.NameContent()
		[
			RigHandle->CreatePropertyNameWidget()
		]
		.ValueContent()
		.MinDesiredWidth(250.0f)
		.MaxDesiredWidth(0.0f)
		[
			SNew(SComboButton)
			.ToolTipText(LOCTEXT("RigTooltip", "The Control Rig used to pose the character. It is always a layer, so an animation can sit under it. The basic FK rig works on any skeleton."))
			.OnGetMenuContent_Static(&FAnimBenchSequenceDetails::MakeRigMenu, WeakToolkit, WeakSequence)
			.ButtonContent()
			[
				SNew(STextBlock)
				.Font(IDetailLayoutBuilder::GetDetailFont())
				.Text_Lambda([WeakSequence]()
				{
					return WeakSequence.IsValid() ? AnimBenchRigs::GetRigDisplayName(WeakSequence->ControlRig) : FText::GetEmpty();
				})
			]
		];

	// Only the basic FK rig (an empty Control Rig) has helper controls to hide.
	Category.AddCustomRow(HelpersHandle->GetPropertyDisplayName())
		.Visibility(TAttribute<EVisibility>::CreateLambda([WeakSequence]()
		{
			return WeakSequence.IsValid() && !WeakSequence->ControlRig.IsValid() ? EVisibility::Visible : EVisibility::Collapsed;
		}))
		.NameContent()
		[
			HelpersHandle->CreatePropertyNameWidget()
		]
		.ValueContent()
		[
			SNew(SCheckBox)
			.ToolTipText(HelpersHandle->GetToolTipText())
			.IsChecked_Lambda([WeakSequence]()
			{
				return WeakSequence.IsValid() && WeakSequence->bShowHelperControls ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
			})
			.OnCheckStateChanged_Lambda([WeakToolkit](ECheckBoxState State)
			{
				if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
				{
					Pinned->SetShowHelperControls(State == ECheckBoxState::Checked);
				}
			})
		];
}

TSharedRef<SWidget> FAnimBenchSequenceDetails::MakeRigMenu(TWeakPtr<FAnimBenchToolkit> WeakToolkit, TWeakObjectPtr<UAnimBenchSequence> WeakSequence)
{
	FMenuBuilder Menu(/*bInShouldCloseWindowAfterMenuSelection*/ true, nullptr);
	if (!WeakSequence.IsValid())
	{
		return Menu.MakeWidget();
	}

	const USkeletalMesh* Mesh = WeakSequence->PreviewMesh.LoadSynchronous();
	const USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;

	const auto MakePick = [WeakToolkit](const FControlRigAssetSoftReference& Rig)
	{
		return FUIAction(FExecuteAction::CreateLambda([WeakToolkit, Rig]()
		{
			if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
			{
				Pinned->ChangeControlRig(Rig, /*bInteractive*/ true);
			}
		}));
	};

	Menu.BeginSection("Basic", LOCTEXT("BasicSection", "Works on any skeleton"));
	Menu.AddMenuEntry(
		AnimBenchRigs::GetRigDisplayName(FControlRigAssetSoftReference()),
		LOCTEXT("FKRigTooltip", "One control per bone, built from the mesh's own skeleton."),
		FSlateIcon(),
		MakePick(FControlRigAssetSoftReference()));
	Menu.EndSection();

	TArray<FAnimBenchRigEntry> Rigs = AnimBenchRigs::FindLayerableRigs(Skeleton);

	// Animation packs often ship their own copy of a rig (several CR_Mannequin_Body, for example), so repeated names get their folder.
	TMap<FString, int32> NameCounts;
	for (const FAnimBenchRigEntry& Entry : Rigs)
	{
		++NameCounts.FindOrAdd(Entry.Name);
	}
	for (FAnimBenchRigEntry& Entry : Rigs)
	{
		if (NameCounts[Entry.Name] > 1)
		{
			Entry.Name = FString::Printf(TEXT("%s  (%s)"), *Entry.Name, *FPackageName::GetLongPackagePath(FSoftObjectPath(Entry.Path).GetLongPackageName()));
		}
	}

	TArray<const FAnimBenchRigEntry*> MadeForSkeleton;
	TArray<const FAnimBenchRigEntry*> Others;
	for (const FAnimBenchRigEntry& Entry : Rigs)
	{
		(Entry.bMadeForSkeleton ? MadeForSkeleton : Others).Add(&Entry);
	}

	Menu.BeginSection("MadeForSkeleton", Skeleton
		? FText::Format(LOCTEXT("MadeForSection", "Made for {0}"), FText::FromString(Skeleton->GetName()))
		: LOCTEXT("MadeForNoMesh", "Made for this skeleton (pick a Preview Mesh first)"));
	if (MadeForSkeleton.IsEmpty())
	{
		Menu.AddWidget(
			SNew(STextBlock)
			.Text(LOCTEXT("NoneMadeFor", "No Control Rig in the project is made for this skeleton."))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground()),
			FText::GetEmpty());
	}
	for (const FAnimBenchRigEntry* Entry : MadeForSkeleton)
	{
		Menu.AddMenuEntry(FText::FromString(Entry->Name), FText::FromString(Entry->Path), FSlateIcon(), MakePick(Entry->Rig));
	}
	Menu.EndSection();

	if (!Others.IsEmpty())
	{
		Menu.BeginSection("Others", LOCTEXT("OthersSection", "Other skeletons"));
		Menu.AddSubMenu(
			FText::Format(LOCTEXT("OthersMenu", "Rigs made for other skeletons ({0})"), Others.Num()),
			LOCTEXT("OthersMenuTooltip", "These rigs were made for other skeletons. One can still work when the bone names match; you are asked before a rig that does not fit is used."),
			FNewMenuDelegate::CreateLambda([Others = TArray<FAnimBenchRigEntry>(Rigs.FilterByPredicate([](const FAnimBenchRigEntry& E) { return !E.bMadeForSkeleton; })), MakePick](FMenuBuilder& SubMenu)
			{
				for (const FAnimBenchRigEntry& Entry : Others)
				{
					SubMenu.AddMenuEntry(FText::FromString(Entry.Name), FText::FromString(Entry.Path), FSlateIcon(), MakePick(Entry.Rig));
				}
			}));
		Menu.EndSection();
	}

	return Menu.MakeWidget();
}

#undef LOCTEXT_NAMESPACE
