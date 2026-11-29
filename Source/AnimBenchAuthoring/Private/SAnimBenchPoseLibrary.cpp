// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "SAnimBenchPoseLibrary.h"

#include "AnimBenchSettings.h"
#include "AnimBenchToolkit.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "ContentBrowserDataSubsystem.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserDataModule.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Misc/MessageDialog.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "AnimBenchPoseLibrary"

namespace AnimBenchPoseLibraryPrivate
{
	/** The Save Pose dialog: name, category, and whether only the selected controls are saved. */
	class SSavePoseDialog : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSavePoseDialog) {}
			SLATE_ARGUMENT(FString, Category)
			SLATE_ARGUMENT(bool, bOnlySelected)
			SLATE_ARGUMENT(bool, bCanSaveSelected)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, const TSharedRef<SWindow>& InWindow)
		{
			Window = InWindow;
			Category = InArgs._Category;
			bOnlySelected = InArgs._bOnlySelected;

			ChildSlot
			[
				SNew(SBox)
				.Padding(12.0f)
				.MinDesiredWidth(380.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
					[
						SNew(STextBlock).Text(LOCTEXT("NameLabel", "Name"))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
					[
						SAssignNew(NameBox, SEditableTextBox)
						.HintText(LOCTEXT("NameHint", "For example Guard_High or Fist_L"))
						.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Commit)
						{
							if (Commit == ETextCommit::OnEnter)
							{
								Accept();
							}
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
					[
						SNew(STextBlock).Text(LOCTEXT("CategoryLabel", "Category (a sub-folder of the library; optional)"))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
					[
						SNew(SEditableTextBox)
						.Text(FText::FromString(Category))
						.HintText(LOCTEXT("CategoryHint", "For example Stances, Hits or Hands"))
						.OnTextChanged_Lambda([this](const FText& Text) { Category = Text.ToString(); })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
					[
						SNew(SCheckBox)
						.IsEnabled(InArgs._bCanSaveSelected)
						.IsChecked_Lambda([this]() { return bOnlySelected ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
						.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bOnlySelected = State == ECheckBoxState::Checked; })
						.ToolTipText(LOCTEXT("OnlySelectedTooltip", "Save only the selected controls (for example a hand pose), so pasting it changes only those. Otherwise every control is saved."))
						[
							SNew(STextBlock).Text(LOCTEXT("OnlySelected", "Selected controls only"))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
						[
							SNew(SButton)
							.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
							.Text(LOCTEXT("Save", "Save"))
							.OnClicked_Lambda([this]() { Accept(); return FReply::Handled(); })
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton)
							.Text(LOCTEXT("Cancel", "Cancel"))
							.OnClicked_Lambda([this]() { Window.Pin()->RequestDestroyWindow(); return FReply::Handled(); })
						]
					]
				]
			];
		}

		TSharedPtr<SEditableTextBox> GetNameBox() const { return NameBox; }

		bool bAccepted = false;
		FString Name;
		FString Category;
		bool bOnlySelected = false;

	private:
		void Accept()
		{
			Name = NameBox->GetText().ToString().TrimStartAndEnd();
			if (Name.IsEmpty())
			{
				return;
			}
			bAccepted = true;
			Window.Pin()->RequestDestroyWindow();
		}

		TWeakPtr<SWindow> Window;
		TSharedPtr<SEditableTextBox> NameBox;
	};
}

void SAnimBenchPoseLibrary::Construct(const FArguments& InArgs, const TSharedRef<FAnimBenchToolkit>& InToolkit)
{
	Toolkit = InToolkit;
	RefreshCategories();

	const auto PoseButton = [this](const FText& Label, const FText& Tooltip, TFunction<void()> Action)
	{
		return SNew(SButton)
			.Text(Label)
			.ToolTipText(Tooltip)
			.IsEnabled(this, &SAnimBenchPoseLibrary::HasSelectedPose)
			.OnClicked_Lambda([Action]() { Action(); return FReply::Handled(); });
	};

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
				.Text(LOCTEXT("SavePose", "Save Pose"))
				.ToolTipText(LOCTEXT("SavePoseTooltip", "Save the pose at the playhead to the library, with a picture from the viewport: the selected controls, or every control."))
				.OnClicked(this, &SAnimBenchPoseLibrary::OnSaveClicked)
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SAssignNew(CategoryCombo, SComboBox<TSharedPtr<FString>>)
				.OptionsSource(&Categories)
				.InitiallySelectedItem(SelectedCategory)
				.ToolTipText_Lambda([]() { return FText::Format(LOCTEXT("CategoryTooltip", "Category: a sub-folder of the library folder {0} (Project Settings > Plugins > AnimBench)."), FText::FromString(GetDefault<UAnimBenchSettings>()->GetPoseLibraryFolder())); })
				.OnComboBoxOpening_Lambda([this]() { RefreshCategories(); })
				.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item) { return SNew(STextBlock).Text(FText::FromString(*Item)); })
				.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Item, ESelectInfo::Type)
				{
					if (Item.IsValid())
					{
						SelectedCategory = Item;
						RebuildPicker();
					}
				})
				[
					SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(SelectedCategory.IsValid() ? *SelectedCategory : FString()); })
				]
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		[
			SAssignNew(PickerBox, SBox)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4)
		[
			SNew(SWrapBox)
			.UseAllottedSize(true)
			.InnerSlotPadding(FVector2D(4.0, 4.0))
			+ SWrapBox::Slot()
			[
				PoseButton(LOCTEXT("Paste", "Paste"), LOCTEXT("PasteTooltip", "Paste the selected pose at the playhead and key it (double-click a pose does the same). Controls not in the pose are left as they are."), [this]() { Paste(false); })
			]
			+ SWrapBox::Slot()
			[
				PoseButton(LOCTEXT("PasteMirrored", "Paste Mirrored"), LOCTEXT("PasteMirroredTooltip", "Paste the selected pose onto the other side (left onto right and right onto left) and key it."), [this]() { Paste(true); })
			]
			+ SWrapBox::Slot()
			[
				PoseButton(LOCTEXT("Blend", "Blend"), LOCTEXT("BlendTooltip", "Get the selected pose ready to blend in: the tween slider switches to Blend to Copied Pose, so dragging it right mixes in more of the pose."), [this]() { Blend(); })
			]
			+ SWrapBox::Slot()
			[
				PoseButton(LOCTEXT("SelectControls", "Select Controls"), LOCTEXT("SelectControlsTooltip", "Select the controls the pose has values for."), [this]() { SelectControls(); })
			]
		]
	];

	RebuildPicker();
}

void SAnimBenchPoseLibrary::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	// The rig (FK or not) decides which poses are shown; the folder comes from the project settings.
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	if (Pinned.IsValid() && (ShownClass.Get() != Pinned->GetLibraryPoseClass() || ShownFolder != GetCategoryFolder()))
	{
		RebuildPicker();
	}
}

void SAnimBenchPoseLibrary::RefreshCategories()
{
	const FString Root = GetDefault<UAnimBenchSettings>()->GetPoseLibraryFolder();
	TArray<FString> SubPaths;
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetSubPaths(Root, SubPaths, /*bInRecurse*/ true);
	SubPaths.Sort();

	const FString Previous = SelectedCategory.IsValid() ? *SelectedCategory : FString();
	Categories.Reset();
	Categories.Add(MakeShared<FString>(LOCTEXT("AllPoses", "All poses").ToString()));
	SelectedCategory = Categories[0];
	for (const FString& Path : SubPaths)
	{
		TSharedPtr<FString> Item = MakeShared<FString>(Path.RightChop(Root.Len() + 1));
		if (*Item == Previous)
		{
			SelectedCategory = Item;
		}
		Categories.Add(Item);
	}
	if (CategoryCombo.IsValid())
	{
		CategoryCombo->RefreshOptions();
		CategoryCombo->SetSelectedItem(SelectedCategory);
	}
}

FString SAnimBenchPoseLibrary::GetCategoryFolder() const
{
	const FString Root = GetDefault<UAnimBenchSettings>()->GetPoseLibraryFolder();
	const bool bAll = !SelectedCategory.IsValid() || SelectedCategory == (Categories.IsEmpty() ? nullptr : Categories[0]);
	return bAll ? Root : Root + TEXT("/") + *SelectedCategory;
}

void SAnimBenchPoseLibrary::RebuildPicker()
{
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	if (!Pinned.IsValid() || !PickerBox.IsValid())
	{
		return;
	}
	UClass* PoseClass = Pinned->GetLibraryPoseClass();
	ShownClass = PoseClass;
	ShownFolder = GetCategoryFolder();

	FAssetPickerConfig Config;
	Config.Filter.ClassPaths.Add(PoseClass->GetClassPathName());
	// The picker takes Content Browser (virtual) paths, which differ from package paths when the Content Browser shows the All folder.
	Config.Filter.PackagePaths.Add(IContentBrowserDataModule::Get().GetSubsystem()->ConvertInternalPathToVirtual(FName(*ShownFolder)));
	Config.Filter.bRecursivePaths = true;
	Config.SelectionMode = ESelectionMode::Single;
	Config.InitialAssetViewType = EAssetViewType::Tile;
	Config.InitialThumbnailSize = EThumbnailSize::Medium;
	Config.SaveSettingsName = TEXT("AnimBenchPoseLibrary");
	Config.bAllowNullSelection = false;
	Config.ThumbnailLabel = EThumbnailLabel::AssetName;
	Config.bAllowDragging = false;
	Config.bCanShowFolders = false;
	Config.bAddFilterUI = false;
	Config.bShowPathInColumnView = true;
	Config.bFocusSearchBoxWhenOpened = false;
	Config.AssetShowWarningText = LOCTEXT("NoPoses", "No poses here yet. Pose the character, then click Save Pose.");
	Config.GetCurrentSelectionDelegates.Add(&GetCurrentSelection);
	Config.RefreshAssetViewDelegates.Add(&RefreshAssetView);
	Config.OnAssetDoubleClicked = FOnAssetDoubleClicked::CreateLambda([this](const FAssetData&) { Paste(false); });
	Config.OnGetAssetContextMenu = FOnGetAssetContextMenu::CreateSP(this, &SAnimBenchPoseLibrary::OnGetContextMenu);

	FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
	PickerBox->SetContent(ContentBrowser.Get().CreateAssetPicker(Config));
}

UObject* SAnimBenchPoseLibrary::GetSelectedPose() const
{
	if (!GetCurrentSelection.IsBound())
	{
		return nullptr;
	}
	const TArray<FAssetData> Selection = GetCurrentSelection.Execute();
	return Selection.IsEmpty() ? nullptr : Selection[0].GetAsset();
}

bool SAnimBenchPoseLibrary::HasSelectedPose() const
{
	return GetCurrentSelection.IsBound() && !GetCurrentSelection.Execute().IsEmpty();
}

FReply SAnimBenchPoseLibrary::OnSaveClicked()
{
	using namespace AnimBenchPoseLibraryPrivate;
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	if (!Pinned.IsValid())
	{
		return FReply::Handled();
	}

	// Saving only the selected controls is the default when some are selected (a hand pose); otherwise the whole pose.
	const bool bAnySelected = Pinned->HasSelectedControls();
	const bool bAll = !SelectedCategory.IsValid() || Categories.IsEmpty() || SelectedCategory == Categories[0];

	const TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(LOCTEXT("SavePoseTitle", "Save Pose to Library"))
		.SizingRule(ESizingRule::Autosized)
		.SupportsMaximize(false)
		.SupportsMinimize(false);
	const TSharedRef<SSavePoseDialog> Dialog = SNew(SSavePoseDialog, Window)
		.Category(bAll ? FString() : *SelectedCategory)
		.bOnlySelected(bAnySelected)
		.bCanSaveSelected(bAnySelected);
	Window->SetContent(Dialog);
	Window->SetWidgetToFocusOnActivate(Dialog->GetNameBox());
	FSlateApplication::Get().AddModalWindow(Window, AsShared());
	if (!Dialog->bAccepted)
	{
		return FReply::Handled();
	}

	// A pose of that name: replace it, or keep both (the new one gets a number).
	FText Error;
	const FString PackageName = FAnimBenchToolkit::GetLibraryPosePackage(Dialog->Name, Dialog->Category, Error);
	if (PackageName.IsEmpty())
	{
		ShowResult(Error, false);
		return FReply::Handled();
	}
	bool bReplace = false;
	TArray<FAssetData> Existing;
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssetsByPackageName(*PackageName, Existing);
	if (!Existing.IsEmpty())
	{
		const EAppReturnType::Type Answer = FMessageDialog::Open(EAppMsgType::YesNoCancel,
			FText::Format(LOCTEXT("ReplacePose", "There is already a pose called {0}.\n\nYes replaces it. No keeps it and saves the new pose under a numbered name."), FText::FromString(Dialog->Name)));
		if (Answer == EAppReturnType::Cancel)
		{
			return FReply::Handled();
		}
		bReplace = Answer == EAppReturnType::Yes;
	}

	if (UObject* Pose = Pinned->SavePoseToLibrary(Dialog->Name, Dialog->Category, Dialog->bOnlySelected, bReplace, Error))
	{
		ShowResult(FText::Format(LOCTEXT("PoseSaved", "Saved {0}. Save it (File > Save All) to keep it."), FText::FromString(Pose->GetPathName())), true);
		RefreshCategories();
		RebuildPicker();
	}
	else
	{
		ShowResult(Error, false);
	}
	return FReply::Handled();
}

void SAnimBenchPoseLibrary::Paste(bool bMirrored)
{
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	UObject* Pose = GetSelectedPose();
	if (!Pinned.IsValid() || !Pose)
	{
		return;
	}
	FText Message;
	const bool bPasted = Pinned->ApplyLibraryPose(Pose, bMirrored, Message);
	if (!Message.IsEmpty())
	{
		ShowResult(Message, bPasted);
	}
}

void SAnimBenchPoseLibrary::Blend()
{
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	UObject* Pose = GetSelectedPose();
	if (!Pinned.IsValid() || !Pose)
	{
		return;
	}
	FText Error;
	if (Pinned->CopyLibraryPose(Pose, Error))
	{
		ShowResult(FText::Format(LOCTEXT("ReadyToBlend", "{0} is ready to blend: drag the tween slider right (Blend to Copied Pose)."), FText::FromString(Pose->GetName())), true);
	}
	else
	{
		ShowResult(Error, false);
	}
}

void SAnimBenchPoseLibrary::SelectControls()
{
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	if (UObject* Pose = GetSelectedPose(); Pinned.IsValid() && Pose && !Pinned->SelectLibraryPoseControls(Pose))
	{
		ShowResult(LOCTEXT("NoControlsToSelect", "None of the pose's controls are on this character."), false);
	}
}

void SAnimBenchPoseLibrary::ShowResult(const FText& Message, bool bSuccess) const
{
	FNotificationInfo Info(Message);
	Info.ExpireDuration = bSuccess ? 4.0f : 8.0f;
	Info.bUseSuccessFailIcons = true;
	if (const TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
	{
		Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
	}
}

TSharedPtr<SWidget> SAnimBenchPoseLibrary::OnGetContextMenu(const TArray<FAssetData>& Assets)
{
	if (Assets.IsEmpty())
	{
		return nullptr;
	}
	FMenuBuilder MenuBuilder(/*bShouldCloseWindowAfterMenuSelection*/ true, nullptr);
	MenuBuilder.BeginSection("Pose", LOCTEXT("PoseSection", "Pose"));
	MenuBuilder.AddMenuEntry(LOCTEXT("Paste", "Paste"), FText(), FSlateIcon(FAppStyle::GetAppStyleSetName(), "GenericCommands.Paste"), FUIAction(FExecuteAction::CreateLambda([this]() { Paste(false); })));
	MenuBuilder.AddMenuEntry(LOCTEXT("PasteMirrored", "Paste Mirrored"), FText(), FSlateIcon(FAppStyle::GetAppStyleSetName(), "GenericCommands.Paste"), FUIAction(FExecuteAction::CreateLambda([this]() { Paste(true); })));
	MenuBuilder.AddMenuEntry(LOCTEXT("Blend", "Blend"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([this]() { Blend(); })));
	MenuBuilder.AddMenuEntry(LOCTEXT("SelectControls", "Select Controls"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([this]() { SelectControls(); })));
	MenuBuilder.EndSection();
	MenuBuilder.BeginSection("Asset", LOCTEXT("AssetSection", "Asset"));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("ShowInContentBrowser", "Show in Content Browser"),
		LOCTEXT("ShowInContentBrowserTooltip", "Find the pose asset in the Content Browser (to rename, move or delete it)."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "SystemWideCommands.FindInContentBrowser"),
		FUIAction(FExecuteAction::CreateLambda([Assets]()
		{
			if (GEditor)
			{
				TArray<FAssetData> ToSync = Assets;
				GEditor->SyncBrowserToObjects(ToSync);
			}
		})));
	MenuBuilder.EndSection();
	return MenuBuilder.MakeWidget();
}

#undef LOCTEXT_NAMESPACE
