// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "SAnimBenchControlGroups.h"

#include "AnimBenchControlGroups.h"
#include "AnimBenchEditorDialogs.h"
#include "AnimBenchSettings.h"
#include "AnimBenchToolkit.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Misc/MessageDialog.h"
#include "Styling/AppStyle.h"
#include "Widgets/Colors/SColorPicker.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "AnimBenchControlGroupsPanel"

namespace AnimBenchControlGroupsPanelPrivate
{
	/** A one-line name dialog: OK on Enter, Cancel on Escape or the close button. */
	class SNameDialog : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SNameDialog) {}
			SLATE_ARGUMENT(FString, Initial)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, const TSharedRef<SWindow>& InWindow)
		{
			Window = InWindow;
			ChildSlot
			[
				SNew(SBox)
				.Padding(12.0f)
				.MinDesiredWidth(320.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
					[
						SNew(STextBlock).Text(LOCTEXT("NameLabel", "Name"))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
					[
						SAssignNew(NameBox, SEditableTextBox)
						.Text(FText::FromString(InArgs._Initial))
						.SelectAllTextWhenFocused(true)
						.HintText(LOCTEXT("NameHint", "For example Left Arm, Feet or Fist_L"))
						.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Commit)
						{
							if (Commit == ETextCommit::OnEnter)
							{
								Accept();
							}
						})
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
						[
							SNew(SButton)
							.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
							.Text(LOCTEXT("OK", "OK"))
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
		FString Name;

	private:
		void Accept()
		{
			Name = NameBox->GetText().ToString().TrimStartAndEnd();
			if (!Name.IsEmpty())
			{
				Window.Pin()->RequestDestroyWindow();
			}
		}

		TWeakPtr<SWindow> Window;
		TSharedPtr<SEditableTextBox> NameBox;
	};

	/** A group's button: a colored button that also opens the group's menu on a right-click. */
	class SGroupButton : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SGroupButton) {}
			SLATE_ARGUMENT(FText, Label)
			SLATE_ARGUMENT(FText, ToolTip)
			SLATE_ARGUMENT(FLinearColor, Color)
			SLATE_EVENT(FSimpleDelegate, OnClicked)
			SLATE_EVENT(FOnGetContent, OnGetMenu)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			OnGetMenu = InArgs._OnGetMenu;
			const FSimpleDelegate OnClicked = InArgs._OnClicked;
			// The group's own color fills the button (a tinted editor button would darken every color). Dark text on light colors, light
			// text on dark ones, judged on the color as it is seen (sRGB).
			Color = InArgs._Color;
			const FColor Shown = Color.ToFColorSRGB();
			const float Luminance = (0.299f * Shown.R + 0.587f * Shown.G + 0.114f * Shown.B) / 255.0f;
			static const FSlateRoundedBoxBrush Fill(FLinearColor::White, 4.0f);
			ChildSlot
			[
				SAssignNew(Button, SButton)
				.ButtonStyle(FAppStyle::Get(), "SimpleButton")
				.ToolTipText(InArgs._ToolTip)
				.ContentPadding(FMargin(0.0f))
				.OnClicked_Lambda([OnClicked]() { OnClicked.ExecuteIfBound(); return FReply::Handled(); })
				[
					SNew(SBorder)
					.BorderImage(&Fill)
					.BorderBackgroundColor_Lambda([this]()
					{
						// Lighter while hovered, darker while pressed.
						const bool bHovered = Button.IsValid() && Button->IsHovered();
						const bool bPressed = Button.IsValid() && Button->IsPressed();
						return FSlateColor(bPressed ? Color * 0.75f : bHovered ? FLinearColor::LerpUsingHSV(Color, FLinearColor::White, 0.2f) : Color);
					})
					.Padding(FMargin(8.0f, 4.0f))
					[
						SNew(STextBlock)
						.Text(InArgs._Label)
						.ColorAndOpacity(Luminance > 0.6f ? FLinearColor(0.01f, 0.01f, 0.01f) : FLinearColor::White)
					]
				]
			];
		}

		// The button only takes the left mouse button, so a right-click comes here.
		virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
		{
			return MouseEvent.GetEffectingButton() == EKeys::RightMouseButton ? FReply::Handled() : FReply::Unhandled();
		}

		virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
		{
			if (MouseEvent.GetEffectingButton() != EKeys::RightMouseButton || !OnGetMenu.IsBound())
			{
				return FReply::Unhandled();
			}
			const FWidgetPath Path = MouseEvent.GetEventPath() ? *MouseEvent.GetEventPath() : FWidgetPath();
			FSlateApplication::Get().PushMenu(AsShared(), Path, OnGetMenu.Execute(), MouseEvent.GetScreenSpacePosition(), FPopupTransitionEffect(FPopupTransitionEffect::ContextMenu));
			return FReply::Handled();
		}

	private:
		FOnGetContent OnGetMenu;
		TSharedPtr<SButton> Button;
		FLinearColor Color;
	};
}

void SAnimBenchControlGroups::Construct(const FArguments& InArgs, const TSharedRef<FAnimBenchToolkit>& InToolkit)
{
	Toolkit = InToolkit;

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
				.Text(LOCTEXT("NewGroup", "New Group"))
				.ToolTipText(LOCTEXT("NewGroupTooltip", "Make a group of the selected controls. It is kept for the rig, so every AnimBench Sequence that uses this rig has it."))
				.IsEnabled_Lambda([this]() { const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin(); return Pinned.IsValid() && Pinned->HasSelectedControls(); })
				.OnClicked(this, &SAnimBenchControlGroups::OnNewGroupClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("StarterGroups", "Starter Groups"))
				.ToolTipText(LOCTEXT("StarterGroupsTooltip", "Make the common groups for this rig from its control names: Root, Torso, Legs (both legs), Head, Left/Right Arm, Left/Right Fingers, Hands (both hands' fingers), Left/Right Leg and Feet (both feet). Groups that are already there by name are left as they are."))
				.OnClicked(this, &SAnimBenchControlGroups::OnStarterGroupsClicked)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(6, 0, 6, 4)
		[
			SNew(STextBlock)
			.Font(FAppStyle::GetFontStyle("SmallFont"))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.AutoWrapText(true)
			.Text_Lambda([this]()
			{
				const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
				const FText Owner = Pinned.IsValid() ? Pinned->GetControlGroupsOwnerName() : FText::GetEmpty();
				return Owner.IsEmpty() ? LOCTEXT("NoRigYet", "The character has no Control Rig.") : FText::Format(LOCTEXT("GroupsFor", "Groups of {0}"), Owner);
			})
		]
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(4, 0)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(ButtonBox, SWrapBox)
				.UseAllottedSize(true)
				.InnerSlotPadding(FVector2D(4.0, 4.0))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)
		[
			SNew(STextBlock)
			.Font(FAppStyle::GetFontStyle("SmallFont"))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.AutoWrapText(true)
			.Text(LOCTEXT("Help", "Click: select. Shift+click: add. Ctrl+click: remove. Alt+click: the other side. Right-click: more."))
		]
	];

	RebuildButtons();
}

void SAnimBenchControlGroups::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (ComputeShownState() != ShownState)
	{
		RebuildButtons();
	}
}

uint32 SAnimBenchControlGroups::ComputeShownState() const
{
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	if (!Pinned.IsValid())
	{
		return 0;
	}
	const UAnimBenchControlGroups* Groups = Pinned->GetControlGroups(/*bCreate*/ false);
	uint32 Hash = GetTypeHash(Groups);
	if (Groups)
	{
		for (const FAnimBenchControlGroup& Group : Groups->Groups)
		{
			Hash = HashCombine(Hash, GetTypeHash(Group.Name));
			Hash = HashCombine(Hash, GetTypeHash(Group.Color));
			Hash = HashCombine(Hash, GetTypeHash(Group.Controls.Num()));
		}
	}
	return Hash;
}

void SAnimBenchControlGroups::RebuildButtons()
{
	using namespace AnimBenchControlGroupsPanelPrivate;
	ShownState = ComputeShownState();
	if (!ButtonBox.IsValid())
	{
		return;
	}
	ButtonBox->ClearChildren();
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	const UAnimBenchControlGroups* Groups = Pinned.IsValid() ? Pinned->GetControlGroups(/*bCreate*/ false) : nullptr;
	if (!Groups || Groups->Groups.IsEmpty())
	{
		ButtonBox->AddSlot()
		[
			SNew(STextBlock)
			.AutoWrapText(true)
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.Text(LOCTEXT("NoGroups", "No groups yet. Select some controls and click New Group, or click Starter Groups."))
		];
		return;
	}
	for (const FAnimBenchControlGroup& Group : Groups->Groups)
	{
		const FString Name = Group.Name;
		ButtonBox->AddSlot()
		[
			SNew(SGroupButton)
			.Label(FText::Format(LOCTEXT("ButtonLabel", "{0} ({1})"), FText::FromString(Name), Group.Controls.Num()))
			.ToolTip(FText::Format(LOCTEXT("ButtonTooltip", "{0}: {1}"), FText::FromString(Name), FText::FromString(FString::JoinBy(Group.Controls, TEXT(", "), [](const FName& Control) { return Control.ToString(); }))))
			.Color(Group.Color)
			.OnClicked(FSimpleDelegate::CreateSP(this, &SAnimBenchControlGroups::OnGroupClicked, Name))
			.OnGetMenu(FOnGetContent::CreateSP(this, &SAnimBenchControlGroups::MakeGroupMenu, Name))
		];
	}
}

void SAnimBenchControlGroups::OnGroupClicked(FString Group)
{
	const FModifierKeysState Modifiers = FSlateApplication::Get().GetModifierKeys();
	const FAnimBenchToolkit::EGroupSelect Mode = Modifiers.IsShiftDown() ? FAnimBenchToolkit::EGroupSelect::Add
		: Modifiers.IsControlDown() ? FAnimBenchToolkit::EGroupSelect::Remove
		: FAnimBenchToolkit::EGroupSelect::Replace;
	Select(Group, static_cast<int32>(Mode), Modifiers.IsAltDown());
}

void SAnimBenchControlGroups::Select(FString Group, int32 Mode, bool bMirrored)
{
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	if (!Pinned.IsValid())
	{
		return;
	}
	int32 Missing = 0;
	const int32 Found = Pinned->SelectControlGroup(Group, static_cast<FAnimBenchToolkit::EGroupSelect>(Mode), bMirrored, &Missing);
	if (Found == 0)
	{
		AnimBenchDialogs::Notify(FText::Format(LOCTEXT("NoneOnRig", "None of {0}'s controls are on this character's rig."), FText::FromString(Group)), false);
	}
	else if (Missing > 0)
	{
		AnimBenchDialogs::Notify(FText::Format(LOCTEXT("SomeMissing", "{0}: {1} of its controls are not on this character's rig and were skipped."), FText::FromString(Group), Missing), false);
	}
}

FReply SAnimBenchControlGroups::OnNewGroupClicked()
{
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	if (!Pinned.IsValid())
	{
		return FReply::Handled();
	}
	const FString Name = AskForName(LOCTEXT("NewGroupTitle", "New Control Group"), FString());
	if (Name.IsEmpty())
	{
		return FReply::Handled();
	}
	FText Error;
	if (!Pinned->CreateControlGroup(Name, TArray<FName>(), Error))
	{
		AnimBenchDialogs::Notify(Error, false);
	}
	return FReply::Handled();
}

FReply SAnimBenchControlGroups::OnStarterGroupsClicked()
{
	if (const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin())
	{
		FText Message;
		const int32 Made = Pinned->CreateStarterControlGroups(Message);
		AnimBenchDialogs::Notify(Message, Made > 0);
	}
	return FReply::Handled();
}

TSharedRef<SWidget> SAnimBenchControlGroups::MakeGroupMenu(FString Group)
{
	using EGroupSelect = FAnimBenchToolkit::EGroupSelect;
	FMenuBuilder MenuBuilder(/*bShouldCloseWindowAfterMenuSelection*/ true, nullptr);
	TWeakPtr<FAnimBenchToolkit> WeakToolkit = Toolkit;
	const auto WithToolkit = [WeakToolkit](TFunction<void(FAnimBenchToolkit&)> Action)
	{
		return FUIAction(FExecuteAction::CreateLambda([WeakToolkit, Action]()
		{
			if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
			{
				Action(*Pinned);
			}
		}));
	};
	const auto HasSelection = [WeakToolkit]()
	{
		const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin();
		return Pinned.IsValid() && Pinned->HasSelectedControls();
	};

	MenuBuilder.BeginSection("Select", LOCTEXT("SelectSection", "Select"));
	MenuBuilder.AddMenuEntry(LOCTEXT("Select", "Select"), LOCTEXT("SelectTooltip", "Select the group's controls (Click)."), FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(this, &SAnimBenchControlGroups::Select, Group, static_cast<int32>(EGroupSelect::Replace), false)));
	MenuBuilder.AddMenuEntry(LOCTEXT("AddToSelection", "Add to Selection"), LOCTEXT("AddToSelectionTooltip", "Add the group's controls to the selection (Shift+click)."), FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(this, &SAnimBenchControlGroups::Select, Group, static_cast<int32>(EGroupSelect::Add), false)));
	MenuBuilder.AddMenuEntry(LOCTEXT("RemoveFromSelection", "Remove from Selection"), LOCTEXT("RemoveFromSelectionTooltip", "Take the group's controls out of the selection (Ctrl+click)."), FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(this, &SAnimBenchControlGroups::Select, Group, static_cast<int32>(EGroupSelect::Remove), false)));
	MenuBuilder.AddMenuEntry(LOCTEXT("SelectMirrored", "Select Mirrored"), LOCTEXT("SelectMirroredTooltip", "Select the controls on the other side: right for left and left for right (Alt+click). Uses Unreal's mirror name settings (Project Settings > Animation > Mirroring)."), FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(this, &SAnimBenchControlGroups::Select, Group, static_cast<int32>(EGroupSelect::Replace), true)));
	MenuBuilder.AddMenuEntry(LOCTEXT("KeyGroup", "Key Group"), LOCTEXT("KeyGroupTooltip", "Key the group's controls at the playhead with the pose they have now. The selection stays as it is."), FSlateIcon(),
		WithToolkit([Group](FAnimBenchToolkit& T)
		{
			if (T.KeyControlGroup(Group) == 0)
			{
				AnimBenchDialogs::Notify(FText::Format(LOCTEXT("NothingKeyed", "{0} has no controls on this rig that can be keyed."), FText::FromString(Group)), false);
			}
		}));
	MenuBuilder.EndSection();

	MenuBuilder.BeginSection("Edit", LOCTEXT("EditSection", "Group"));
	FUIAction AddAction = WithToolkit([Group](FAnimBenchToolkit& T) { T.ChangeControlGroupMembers(Group, /*bAdd*/ true); });
	AddAction.CanExecuteAction = FCanExecuteAction::CreateLambda(HasSelection);
	MenuBuilder.AddMenuEntry(LOCTEXT("AddSelected", "Add Selected Controls"), LOCTEXT("AddSelectedTooltip", "Put the selected controls in the group."), FSlateIcon(), AddAction);
	FUIAction RemoveAction = WithToolkit([Group](FAnimBenchToolkit& T) { T.ChangeControlGroupMembers(Group, /*bAdd*/ false); });
	RemoveAction.CanExecuteAction = FCanExecuteAction::CreateLambda(HasSelection);
	MenuBuilder.AddMenuEntry(LOCTEXT("RemoveSelected", "Remove Selected Controls"), LOCTEXT("RemoveSelectedTooltip", "Take the selected controls out of the group."), FSlateIcon(), RemoveAction);
	MenuBuilder.AddMenuEntry(LOCTEXT("CreateMirrored", "Create Mirrored Group"), LOCTEXT("CreateMirroredTooltip", "Make the group for the other side: Left Arm makes Right Arm, with the right side's controls."), FSlateIcon(),
		WithToolkit([Group](FAnimBenchToolkit& T)
		{
			FText Message;
			const bool bMade = T.CreateMirroredControlGroup(Group, Message);
			AnimBenchDialogs::Notify(Message, bMade);
		}));
	MenuBuilder.AddMenuEntry(LOCTEXT("Rename", "Rename..."), FText(), FSlateIcon(FAppStyle::GetAppStyleSetName(), "GenericCommands.Rename"),
		FUIAction(FExecuteAction::CreateSP(this, &SAnimBenchControlGroups::Rename, Group)));
	MenuBuilder.AddMenuEntry(LOCTEXT("Color", "Color..."), FText(), FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(this, &SAnimBenchControlGroups::PickColor, Group)));
	MenuBuilder.AddMenuEntry(LOCTEXT("Delete", "Delete"), FText(), FSlateIcon(FAppStyle::GetAppStyleSetName(), "GenericCommands.Delete"),
		WithToolkit([Group](FAnimBenchToolkit& T) { T.DeleteControlGroup(Group); }));
	MenuBuilder.EndSection();

	MenuBuilder.BeginSection("Asset", LOCTEXT("AssetSection", "Asset"));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("ShowInContentBrowser", "Show Asset in Content Browser"),
		LOCTEXT("ShowInContentBrowserTooltip", "Find this rig's Control Groups asset in the Content Browser. Save it (File > Save All) to keep the groups."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "SystemWideCommands.FindInContentBrowser"),
		WithToolkit([](FAnimBenchToolkit& T)
		{
			if (UAnimBenchControlGroups* Groups = T.GetControlGroups(/*bCreate*/ false); Groups && GEditor)
			{
				TArray<FAssetData> ToSync = { FAssetData(Groups) };
				GEditor->SyncBrowserToObjects(ToSync);
			}
		}));
	MenuBuilder.EndSection();
	return MenuBuilder.MakeWidget();
}

void SAnimBenchControlGroups::Rename(FString Group)
{
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	if (!Pinned.IsValid())
	{
		return;
	}
	const FString NewName = AskForName(FText::Format(LOCTEXT("RenameTitle", "Rename {0}"), FText::FromString(Group)), Group);
	FText Error;
	if (!NewName.IsEmpty() && !Pinned->RenameControlGroup(Group, NewName, Error))
	{
		AnimBenchDialogs::Notify(Error, false);
	}
}

void SAnimBenchControlGroups::PickColor(FString Group)
{
	const TSharedPtr<FAnimBenchToolkit> Pinned = Toolkit.Pin();
	const UAnimBenchControlGroups* Groups = Pinned.IsValid() ? Pinned->GetControlGroups(/*bCreate*/ false) : nullptr;
	const int32 Index = Groups ? Groups->FindGroup(Group) : INDEX_NONE;
	if (Index == INDEX_NONE)
	{
		return;
	}
	// Only OK sets the color, so picking is one undo step.
	FColorPickerArgs Args(Groups->Groups[Index].Color, FOnLinearColorValueChanged::CreateLambda([WeakToolkit = Toolkit, Group](FLinearColor Color)
	{
		if (const TSharedPtr<FAnimBenchToolkit> Toolkit = WeakToolkit.Pin())
		{
			Toolkit->SetControlGroupColor(Group, Color);
		}
	}));
	Args.bUseAlpha = false;
	Args.bOnlyRefreshOnOk = true;
	Args.bIsModal = true;
	Args.ParentWidget = AsShared();
	OpenColorPicker(Args);
}

FString SAnimBenchControlGroups::AskForName(const FText& Title, const FString& Initial)
{
	using namespace AnimBenchControlGroupsPanelPrivate;
	const TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(Title)
		.SizingRule(ESizingRule::Autosized)
		.SupportsMaximize(false)
		.SupportsMinimize(false);
	const TSharedRef<SNameDialog> Dialog = SNew(SNameDialog, Window).Initial(Initial);
	Window->SetContent(Dialog);
	Window->SetWidgetToFocusOnActivate(Dialog->GetNameBox());
	FSlateApplication::Get().AddModalWindow(Window, AsShared());
	return Dialog->Name;
}

#undef LOCTEXT_NAMESPACE
