// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchEditorDialogs.h"

#include "AnimBenchChecks.h"
#include "AnimBenchFootBonesOptions.h"
#include "AnimBenchLog.h"
#include "AnimBenchSettings.h"

#include "Animation/Skeleton.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "IDetailsView.h"
#include "Interfaces/IMainFrameModule.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"
#include "Widgets/Text/STextBlock.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchFootBonesOptions)

#define LOCTEXT_NAMESPACE "AnimBenchDialogs"

TArray<FString> UAnimBenchFootBonesOptions::GetBoneNames() const
{
	TArray<FString> Names;
	if (const USkeleton* Bones = Skeleton.Get())
	{
		const FReferenceSkeleton& RefSkeleton = Bones->GetReferenceSkeleton();
		for (int32 Index = 0; Index < RefSkeleton.GetNum(); ++Index)
		{
			Names.Add(RefSkeleton.GetBoneName(Index).ToString());
		}
	}
	return Names;
}

namespace AnimBenchDialogsPrivate
{
	void AddModal(const TSharedRef<SWindow>& Window)
	{
		TSharedPtr<SWindow> Parent;
		if (FModuleManager::Get().IsModuleLoaded("MainFrame"))
		{
			Parent = FModuleManager::LoadModuleChecked<IMainFrameModule>("MainFrame").GetParentWindow();
		}
		FSlateApplication::Get().AddModalWindow(Window, Parent);
	}
}

bool AnimBenchDialogs::ShowOptions(const FText& Title, UObject* Options, const FText& OkText, const FText& Intro)
{
	if (!Options || !FSlateApplication::IsInitialized())
	{
		return false;
	}

	FDetailsViewArgs Args;
	Args.bAllowSearch = false;
	Args.bHideSelectionTip = true;
	Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	Args.bShowOptions = false;
	Args.bShowPropertyMatrixButton = false;
	const TSharedRef<IDetailsView> Details = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(Args);
	Details->SetObject(Options);

	bool bOk = false;
	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(Title)
		.SizingRule(ESizingRule::UserSized)
		.ClientSize(FVector2D(520, 420))
		.SupportsMinimize(false)
		.SupportsMaximize(false);

	TWeakPtr<SWindow> WeakWindow = Window;
	Window->SetContent(
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(8)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(STextBlock)
				.Text(Intro)
				.AutoWrapText(true)
				.Visibility(Intro.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				Details
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 8, 0, 0)
			[
				SNew(SUniformGridPanel).SlotPadding(FMargin(4, 0))
				+ SUniformGridPanel::Slot(0, 0)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.Text(OkText)
					.OnClicked_Lambda([&bOk, WeakWindow]()
					{
						bOk = true;
						if (const TSharedPtr<SWindow> Pinned = WeakWindow.Pin())
						{
							Pinned->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
				+ SUniformGridPanel::Slot(1, 0)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.Text(LOCTEXT("Cancel", "Cancel"))
					.OnClicked_Lambda([WeakWindow]()
					{
						if (const TSharedPtr<SWindow> Pinned = WeakWindow.Pin())
						{
							Pinned->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
			]
		]);

	AnimBenchDialogsPrivate::AddModal(Window);
	return bOk;
}

void AnimBenchDialogs::ShowText(const FText& Title, const FString& Text)
{
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}

	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(Title)
		.SizingRule(ESizingRule::UserSized)
		.ClientSize(FVector2D(640, 420))
		.SupportsMinimize(false)
		.SupportsMaximize(false);

	TWeakPtr<SWindow> WeakWindow = Window;
	Window->SetContent(
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(8)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SMultiLineEditableTextBox)
				.Text(FText::FromString(Text))
				.IsReadOnly(true)
				.Font(FAppStyle::GetFontStyle("MonoFont"))
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 8, 0, 0)
			[
				SNew(SUniformGridPanel).SlotPadding(FMargin(4, 0))
				+ SUniformGridPanel::Slot(0, 0)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.Text(LOCTEXT("Copy", "Copy"))
					.OnClicked_Lambda([Text]()
					{
						FPlatformApplicationMisc::ClipboardCopy(*Text);
						return FReply::Handled();
					})
				]
				+ SUniformGridPanel::Slot(1, 0)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.Text(LOCTEXT("Close", "Close"))
					.OnClicked_Lambda([WeakWindow]()
					{
						if (const TSharedPtr<SWindow> Pinned = WeakWindow.Pin())
						{
							Pinned->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
			]
		]);

	AnimBenchDialogsPrivate::AddModal(Window);
}

bool AnimBenchDialogs::ShowCheckResults(const FText& Title, const FText& Intro, const TArray<FAnimBenchCheckResult>& InResults, const FText& ContinueText,
	TFunction<void(const FAnimBenchCheckResult&)> OnOpen)
{
	if (!FSlateApplication::IsInitialized())
	{
		return false;
	}

	TArray<FAnimBenchCheckResult> Sorted = InResults;
	AnimBenchChecks::Sort(Sorted);
	using FRow = TSharedPtr<FAnimBenchCheckResult>;
	TSharedRef<TArray<FRow>> Rows = MakeShared<TArray<FRow>>();
	FString AllText;
	for (const FAnimBenchCheckResult& Result : Sorted)
	{
		Rows->Add(MakeShared<FAnimBenchCheckResult>(Result));
		AllText += AnimBenchChecks::ToLine(Result) + LINE_TERMINATOR;
	}

	const bool bModal = !ContinueText.IsEmpty();
	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(Title)
		.SizingRule(ESizingRule::UserSized)
		.ClientSize(FVector2D(900, 420))
		.SupportsMinimize(!bModal)
		.SupportsMaximize(!bModal);
	TWeakPtr<SWindow> WeakWindow = Window;
	TSharedRef<bool> bContinue = MakeShared<bool>(false);

	const auto Close = [WeakWindow]()
	{
		if (const TSharedPtr<SWindow> Pinned = WeakWindow.Pin())
		{
			Pinned->RequestDestroyWindow();
		}
		return FReply::Handled();
	};

	TSharedRef<SUniformGridPanel> Buttons = SNew(SUniformGridPanel).SlotPadding(FMargin(4, 0));
	int32 Column = 0;
	Buttons->AddSlot(Column++, 0)
	[
		SNew(SButton)
		.HAlign(HAlign_Center)
		.Text(LOCTEXT("Copy", "Copy"))
		.OnClicked_Lambda([AllText]()
		{
			FPlatformApplicationMisc::ClipboardCopy(*AllText);
			return FReply::Handled();
		})
	];
	if (bModal)
	{
		Buttons->AddSlot(Column++, 0)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.Text(ContinueText)
			.OnClicked_Lambda([bContinue, Close]()
			{
				*bContinue = true;
				return Close();
			})
		];
	}
	Buttons->AddSlot(Column++, 0)
	[
		SNew(SButton)
		.HAlign(HAlign_Center)
		.Text(bModal ? LOCTEXT("Cancel", "Cancel") : LOCTEXT("Close", "Close"))
		.OnClicked_Lambda(Close)
	];

	Window->SetContent(
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(8)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(STextBlock)
				.Text(Intro)
				.AutoWrapText(true)
				.Visibility(Intro.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SListView<FRow>)
				.ListItemsSource(&Rows.Get())
				.SelectionMode(ESelectionMode::Single)
				.OnMouseButtonDoubleClick_Lambda([OnOpen](FRow Row)
				{
					if (Row.IsValid() && OnOpen)
					{
						OnOpen(*Row);
					}
				})
				.OnGenerateRow_Lambda([Rows](FRow Row, const TSharedRef<STableViewBase>& Owner)
				{
					const bool bError = Row->Severity == EAnimBenchCheckSeverity::Error;
					return SNew(STableRow<FRow>, Owner)
						.ToolTipText(FText::FromString(Row->Asset + TEXT("\n") + Row->Check.ToString()))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(2, 2, 8, 2).VAlign(VAlign_Top)
							[
								SNew(SBox).WidthOverride(64)
								[
									SNew(STextBlock)
									.Text(bError ? LOCTEXT("Error", "Error") : LOCTEXT("Warning", "Warning"))
									.ColorAndOpacity(bError ? FLinearColor(1.0f, 0.25f, 0.2f) : FLinearColor(1.0f, 0.75f, 0.1f))
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(2, 2, 8, 2).VAlign(VAlign_Top)
							[
								SNew(SBox).WidthOverride(200)
								[
									SNew(STextBlock)
									.Text(FText::FromString(FPackageName::ObjectPathToObjectName(Row->Asset)))
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(2, 2, 8, 2).VAlign(VAlign_Top)
							[
								SNew(SBox).WidthOverride(70)
								[
									SNew(STextBlock)
									.Text(Row->Frame >= 0 ? FText::Format(LOCTEXT("Frame", "frame {0}"), Row->Frame) : FText::GetEmpty())
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(2)
							[
								SNew(STextBlock)
								.Text(FText::FromString(Row->Message))
								.AutoWrapText(true)
							]
						];
				})
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 8, 0, 0)
			[
				Buttons
			]
		]);

	if (bModal)
	{
		AnimBenchDialogsPrivate::AddModal(Window);
		return *bContinue;
	}

	TSharedPtr<SWindow> Parent;
	if (FModuleManager::Get().IsModuleLoaded("MainFrame"))
	{
		Parent = FModuleManager::LoadModuleChecked<IMainFrameModule>("MainFrame").GetParentWindow();
	}
	if (Parent.IsValid())
	{
		FSlateApplication::Get().AddWindowAsNativeChild(Window, Parent.ToSharedRef());
	}
	else
	{
		FSlateApplication::Get().AddWindow(Window);
	}
	return false;
}

void AnimBenchDialogs::Notify(const FText& Text, const bool bSuccess)
{
	UE_LOG(LogAnimBench, Display, TEXT("%s"), *Text.ToString());
	FNotificationInfo Info(Text);
	Info.ExpireDuration = bSuccess ? 5.0f : 8.0f;
	Info.bUseSuccessFailIcons = true;
	if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
	{
		Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
	}
}

bool AnimBenchDialogs::GetFootBones(const USkeleton* Skeleton, FAnimBenchFootBones& OutBones, const bool bAsk)
{
	OutBones = FAnimBenchFootBones();
	if (!Skeleton)
	{
		return false;
	}

	UAnimBenchSettings* Settings = GetMutableDefault<UAnimBenchSettings>();
	if (const FAnimBenchFootBones* Stored = Settings->FootBones.Find(TSoftObjectPtr<USkeleton>(const_cast<USkeleton*>(Skeleton))))
	{
		OutBones = *Stored;
		return true;
	}

	const FReferenceSkeleton& RefSkeleton = Skeleton->GetReferenceSkeleton();
	if (RefSkeleton.FindBoneIndex(OutBones.LeftFoot) != INDEX_NONE && RefSkeleton.FindBoneIndex(OutBones.RightFoot) != INDEX_NONE)
	{
		return true;
	}

	if (!bAsk)
	{
		return false;
	}

	UAnimBenchFootBonesOptions* Options = NewObject<UAnimBenchFootBonesOptions>();
	Options->Skeleton = Skeleton;
	// A guess to start from: the first bones whose names look like a left and a right foot.
	for (int32 Index = 0; Index < RefSkeleton.GetNum(); ++Index)
	{
		const FString Name = RefSkeleton.GetBoneName(Index).ToString().ToLower();
		const bool bFoot = Name.Contains(TEXT("foot")) && !Name.Contains(TEXT("ik"));
		if (bFoot && Options->LeftFoot.IsNone() && (Name.EndsWith(TEXT("_l")) || Name.Contains(TEXT("left"))))
		{
			Options->LeftFoot = RefSkeleton.GetBoneName(Index);
		}
		else if (bFoot && Options->RightFoot.IsNone() && (Name.EndsWith(TEXT("_r")) || Name.Contains(TEXT("right"))))
		{
			Options->RightFoot = RefSkeleton.GetBoneName(Index);
		}
	}

	const FText Intro = FText::Format(LOCTEXT("FootBonesIntro", "{0} has no foot_l and foot_r bones. Which bones are its feet (ankles)? The answer is remembered in Project Settings > AnimBench > Foot Tools."),
		FText::FromString(Skeleton->GetName()));
	if (!ShowOptions(LOCTEXT("FootBonesTitle", "Which bones are the feet?"), Options, LOCTEXT("FootBonesOk", "Use These Bones"), Intro))
	{
		return false;
	}

	if (RefSkeleton.FindBoneIndex(Options->LeftFoot) == INDEX_NONE || RefSkeleton.FindBoneIndex(Options->RightFoot) == INDEX_NONE)
	{
		Notify(LOCTEXT("FootBonesMissing", "Pick a left and a right foot bone."), false);
		return false;
	}

	OutBones.LeftFoot = Options->LeftFoot;
	OutBones.RightFoot = Options->RightFoot;
	OutBones.ForwardYaw = Options->ForwardYaw;
	Settings->FootBones.Add(TSoftObjectPtr<USkeleton>(const_cast<USkeleton*>(Skeleton)), OutBones);
	Settings->TryUpdateDefaultConfigFile();
	return true;
}

#undef LOCTEXT_NAMESPACE
