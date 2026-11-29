// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "SAnimBenchViewport.h"

#include "AnimBenchPreviewScene.h"
#include "AnimBenchToolkit.h"
#include "AnimBenchViewAids.h"
#include "AnimBenchViewportClient.h"

#include "AdvancedPreviewSceneMenus.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "PreviewProfileController.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "ViewportToolbar/UnrealEdViewportToolbar.h"
#include "ViewportToolbar/UnrealEdViewportToolbarContext.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"

#define LOCTEXT_NAMESPACE "AnimBenchViewport"

namespace AnimBenchViewportPrivate
{
	const FName ToolbarName(TEXT("AnimBench.ViewportToolbar"));

	/** The AnimBench tab a viewport toolbar menu was opened from. */
	TSharedPtr<FAnimBenchToolkit> GetToolkit(const FToolMenuContext& Context)
	{
		const UUnrealEdViewportToolbarContext* ToolbarContext = Context.FindContext<UUnrealEdViewportToolbarContext>();
		// Only AnimBench viewports use this toolbar, so the toolkit is always an AnimBench tab.
		return ToolbarContext ? StaticCastSharedPtr<FAnimBenchToolkit>(ToolbarContext->AssetEditorToolkit.Pin()) : nullptr;
	}

	void SetCameraFollow(EAnimBenchCameraFollow Mode, FName Bone = NAME_None)
	{
		UAnimBenchViewSettings* Settings = GetMutableDefault<UAnimBenchViewSettings>();
		Settings->CameraFollow = Mode;
		if (Mode == EAnimBenchCameraFollow::Bone)
		{
			Settings->CameraFollowBone = Bone;
		}
		Settings->SaveConfig();
	}

	/** A searchable list of the character's bones, for Camera > Follow > Bone. */
	class SBonePicker : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SBonePicker) {}
			SLATE_ARGUMENT(TArray<FName>, Bones)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			for (const FName Bone : InArgs._Bones)
			{
				AllBones.Add(MakeShared<FName>(Bone));
			}
			Filtered = AllBones;

			ChildSlot
			[
				SNew(SBox)
				.WidthOverride(260.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(4.0f)
					[
						SAssignNew(SearchBox, SSearchBox)
						.HintText(LOCTEXT("SearchBones", "Search bones"))
						.OnTextChanged(this, &SBonePicker::OnFilterChanged)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SBox)
						.MaxDesiredHeight(420.0f)
						[
							SAssignNew(List, SListView<TSharedPtr<FName>>)
							.ListItemsSource(&Filtered)
							.SelectionMode(ESelectionMode::Single)
							.OnGenerateRow_Lambda([](TSharedPtr<FName> Item, const TSharedRef<STableViewBase>& Owner)
							{
								const bool bFollowed = GetDefault<UAnimBenchViewSettings>()->CameraFollow == EAnimBenchCameraFollow::Bone
									&& GetDefault<UAnimBenchViewSettings>()->CameraFollowBone == *Item;
								return SNew(STableRow<TSharedPtr<FName>>, Owner)
									.Padding(FMargin(6.0f, 2.0f))
									[
										SNew(STextBlock)
										.Text(FText::FromName(*Item))
										.Font(bFollowed ? FAppStyle::GetFontStyle("BoldFont") : FAppStyle::GetFontStyle("NormalFont"))
									];
							})
							.OnMouseButtonClick_Lambda([](TSharedPtr<FName> Item)
							{
								if (Item.IsValid())
								{
									SetCameraFollow(EAnimBenchCameraFollow::Bone, *Item);
									FSlateApplication::Get().DismissAllMenus();
								}
							})
						]
					]
				]
			];
		}

		/** The search box takes the keyboard when the menu opens. */
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override
		{
			return FReply::Handled().SetUserFocus(SearchBox.ToSharedRef(), EFocusCause::SetDirectly);
		}

	private:
		void OnFilterChanged(const FText& Text)
		{
			const FString Filter = Text.ToString();
			Filtered.Reset();
			for (const TSharedPtr<FName>& Bone : AllBones)
			{
				if (Filter.IsEmpty() || Bone->ToString().Contains(Filter))
				{
					Filtered.Add(Bone);
				}
			}
			List->RequestListRefresh();
		}

		TArray<TSharedPtr<FName>> AllBones;
		TArray<TSharedPtr<FName>> Filtered;
		TSharedPtr<SSearchBox> SearchBox;
		TSharedPtr<SListView<TSharedPtr<FName>>> List;
	};

	FText GetFollowLabel()
	{
		const UAnimBenchViewSettings* Settings = GetDefault<UAnimBenchViewSettings>();
		switch (Settings->CameraFollow)
		{
		case EAnimBenchCameraFollow::Character:
			return LOCTEXT("FollowCharacterLabel", "Follow: Character");
		case EAnimBenchCameraFollow::Root:
			return LOCTEXT("FollowRootLabel", "Follow: Root");
		case EAnimBenchCameraFollow::Bone:
			return FText::Format(LOCTEXT("FollowBoneLabel", "Follow: {0}"), FText::FromName(Settings->CameraFollowBone));
		default:
			return LOCTEXT("FollowOffLabel", "Follow: Off");
		}
	}

	void FillFollowMenu(UToolMenu* Menu)
	{
		const TWeakPtr<FAnimBenchToolkit> WeakToolkit = GetToolkit(Menu->Context);
		FToolMenuSection& Section = Menu->AddSection("Follow", LOCTEXT("FollowSection", "Camera Follows"));

		const auto AddMode = [&Section](FName Name, const FText& Label, const FText& Tooltip, EAnimBenchCameraFollow Mode)
		{
			Section.AddMenuEntry(Name, Label, Tooltip, FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateLambda([Mode]() { SetCameraFollow(Mode); }),
					FCanExecuteAction(),
					FIsActionChecked::CreateLambda([Mode]() { return GetDefault<UAnimBenchViewSettings>()->CameraFollow == Mode; })),
				EUserInterfaceActionType::RadioButton);
		};
		AddMode("FollowOff", LOCTEXT("FollowOff", "Off"), LOCTEXT("FollowOffTooltip", "The camera stays where you put it."), EAnimBenchCameraFollow::Off);
		AddMode("FollowCharacter", LOCTEXT("FollowCharacter", "Character"), LOCTEXT("FollowCharacterTooltip", "The camera moves with the middle of the character, so a character that travels stays in view."), EAnimBenchCameraFollow::Character);
		AddMode("FollowRoot", LOCTEXT("FollowRoot", "Root"), LOCTEXT("FollowRootTooltip", "The camera moves with the root bone (at the height of the character's middle)."), EAnimBenchCameraFollow::Root);

		Section.AddSubMenu(
			"FollowBone",
			LOCTEXT("FollowBone", "Bone"),
			LOCTEXT("FollowBoneTooltip", "The camera moves with a bone you pick."),
			FNewToolMenuDelegate::CreateLambda([WeakToolkit](UToolMenu* BoneMenu)
			{
				TArray<FName> Bones;
				const TSharedPtr<FAnimBenchToolkit> Toolkit = WeakToolkit.Pin();
				const USkeletalMeshComponent* Mesh = Toolkit ? Toolkit->GetPreviewMeshComponent() : nullptr;
				if (const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr)
				{
					for (int32 Index = 0; Index < Asset->GetRefSkeleton().GetNum(); ++Index)
					{
						Bones.Add(Asset->GetRefSkeleton().GetBoneName(Index));
					}
				}
				BoneMenu->AddSection("Bones").AddEntry(FToolMenuEntry::InitWidget("BonePicker", SNew(SBonePicker).Bones(Bones), FText::GetEmpty(), /*bNoIndent*/ true));
			}));
	}

	void RegisterCameraSection()
	{
		UToolMenu* CameraMenu = UToolMenus::Get()->ExtendMenu(UToolMenus::JoinMenuPaths(ToolbarName, "Camera"));
		CameraMenu->AddDynamicSection("AnimBenchCamera", FNewToolMenuDelegate::CreateLambda([](UToolMenu* Menu)
		{
			const TSharedPtr<FAnimBenchToolkit> Toolkit = GetToolkit(Menu->Context);
			if (!Toolkit)
			{
				return;
			}
			const TWeakPtr<FAnimBenchToolkit> WeakToolkit = Toolkit;
			FToolMenuSection& Section = Menu->AddSection("AnimBenchCamera", LOCTEXT("AnimBenchCameraSection", "AnimBench"));

			Section.AddSubMenu(
				"Follow",
				TAttribute<FText>::CreateStatic(&GetFollowLabel),
				LOCTEXT("FollowTooltip", "Move the camera with the character (or a bone), so a character that travels stays in view."),
				FNewToolMenuDelegate::CreateStatic(&FillFollowMenu),
				false,
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "AnimViewportMenu.CameraFollow"));

			Section.AddMenuEntry(
				"SaveCamera",
				LOCTEXT("SaveCamera", "Save Camera as Default"),
				LOCTEXT("SaveCameraTooltip", "This AnimBench Sequence opens with this view. Saved with the asset (Perspective only)."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Save"),
				FUIAction(
					FExecuteAction::CreateLambda([WeakToolkit]()
					{
						if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
						{
							Pinned->SavePreviewCamera();
						}
					}),
					FCanExecuteAction::CreateLambda([WeakToolkit]()
					{
						const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin();
						return Pinned && Pinned->CanSavePreviewCamera();
					})));

			Section.AddMenuEntry(
				"ClearCamera",
				LOCTEXT("ClearCamera", "Clear Default Camera"),
				LOCTEXT("ClearCameraTooltip", "Forget the saved view: the tab frames the character when it opens."),
				FSlateIcon(),
				FUIAction(
					FExecuteAction::CreateLambda([WeakToolkit]()
					{
						if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
						{
							Pinned->ClearPreviewCamera();
						}
					}),
					FCanExecuteAction::CreateLambda([WeakToolkit]()
					{
						const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin();
						return Pinned && Pinned->HasPreviewCamera();
					})));
		}));
	}

	void RegisterShowSection()
	{
		UToolMenu* ShowMenu = UToolMenus::Get()->ExtendMenu(UToolMenus::JoinMenuPaths(ToolbarName, "Show"));
		FToolMenuSection& Section = ShowMenu->FindOrAddSection("AnimBenchShow", LOCTEXT("AnimBenchShowSection", "AnimBench"));
		Section.InsertPosition = FToolMenuInsert(NAME_None, EToolMenuInsertType::First);
		Section.AddMenuEntry(
			"ReferencePose",
			LOCTEXT("ReferencePose", "Reference Pose"),
			LOCTEXT("ReferencePoseTooltip", "A see-through copy of the character in its reference pose (the pose the mesh was modelled in), to compare against. Not in pose thumbnails or game view."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Persona.ToggleReferencePose"),
			FUIAction(
				FExecuteAction::CreateLambda([]()
				{
					UAnimBenchViewSettings* Settings = GetMutableDefault<UAnimBenchViewSettings>();
					Settings->bShowReferencePose = !Settings->bShowReferencePose;
					Settings->SaveConfig();
				}),
				FCanExecuteAction(),
				FIsActionChecked::CreateLambda([]() { return GetDefault<UAnimBenchViewSettings>()->bShowReferencePose; })),
			EUserInterfaceActionType::ToggleButton);
	}

	void RegisterPreviewSceneSection(FName PreviewSceneMenuName)
	{
		// Epic's Background / Floor / Post Processing toggles (the preview scene's own commands), then the floor height.
		UE::AdvancedPreviewScene::Menus::ExtendAdvancedPreviewSceneSettings(PreviewSceneMenuName);

		UToolMenu* PreviewSceneMenu = UToolMenus::Get()->ExtendMenu(PreviewSceneMenuName);
		PreviewSceneMenu->AddDynamicSection("AnimBenchFloor", FNewToolMenuDelegate::CreateLambda([](UToolMenu* Menu)
		{
			const TSharedPtr<FAnimBenchToolkit> Toolkit = GetToolkit(Menu->Context);
			if (!Toolkit)
			{
				return;
			}
			const TWeakPtr<FAnimBenchToolkit> WeakToolkit = Toolkit;
			FToolMenuSection& Section = Menu->FindOrAddSection("PreviewSceneSettings");
			Section.AddEntry(UE::UnrealEd::CreateNumericEntry(
				"FloorHeight",
				LOCTEXT("FloorHeight", "Floor Height"),
				LOCTEXT("FloorHeightTooltip", "Moves the floor up or down (cm), for characters whose feet are not at the origin. Saved with this AnimBench Sequence; only changes the view."),
				FCanExecuteAction(),
				UE::UnrealEd::FNumericEntryExecuteActionDelegate::CreateLambda([WeakToolkit](float Height)
				{
					if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
					{
						Pinned->SetFloorHeight(Height);
					}
				}),
				TAttribute<float>::CreateLambda([WeakToolkit]()
				{
					const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin();
					return Pinned ? Pinned->GetFloorHeight() : 0.0f;
				}),
				-500.0f, 500.0f, 1));
		}));

		// "Preview Scene Settings...": opens Epic's settings panel (the tab id comes with the toolbar context).
		UE::UnrealEd::ExtendPreviewSceneSettingsWithTabEntry(PreviewSceneMenuName);
	}
}

void SAnimBenchViewport::Construct(const FArguments& InArgs)
{
	ModeTools = InArgs._ModeTools;
	PreviewScene = InArgs._PreviewScene;
	Toolkit = InArgs._Toolkit;
	PreviewSettingsTabId = InArgs._PreviewSettingsTabId;
	Message = InArgs._Message;

	SEditorViewport::Construct(SEditorViewport::FArguments().IsEnabled(FSlateApplication::Get().GetNormalExecutionAttribute()));

	// The profile's post processing, tone mapping and mesh edges reach this viewport's show flags, as in Epic's asset viewers.
	if (const TSharedPtr<FAnimBenchPreviewScene> Scene = PreviewScene.Pin())
	{
		UE::AdvancedPreviewScene::BindDefaultOnSettingsChangedHandler(Scene, ViewportClient);
	}
}

TSharedRef<FEditorViewportClient> SAnimBenchViewport::MakeEditorViewportClient()
{
	ViewportClient = MakeShared<FAnimBenchViewportClient>(ModeTools, *PreviewScene.Pin(), SharedThis(this));
	return ViewportClient.ToSharedRef();
}

TSharedPtr<IPreviewProfileController> SAnimBenchViewport::CreatePreviewProfileController()
{
	return MakeShared<FPreviewProfileController>();
}

void SAnimBenchViewport::RegisterToolbarMenus()
{
	using namespace AnimBenchViewportPrivate;

	if (UToolMenus::Get()->IsMenuRegistered(ToolbarName))
	{
		return;
	}

	UToolMenu* const Toolbar = UToolMenus::Get()->RegisterMenu(ToolbarName, NAME_None, EMultiBoxType::SlimHorizontalToolBar);
	Toolbar->StyleName = "ViewportToolbar";

	FToolMenuSection& LeftSection = Toolbar->AddSection("Left");
	LeftSection.AddEntry(UE::UnrealEd::CreateTransformsSubmenu());
	LeftSection.AddEntry(UE::UnrealEd::CreateSnappingSubmenu());

	FToolMenuSection& RightSection = Toolbar->AddSection("Right");
	RightSection.Alignment = EToolMenuSectionAlign::Last;

	RightSection.AddEntry(UE::UnrealEd::CreateCameraSubmenu(UE::UnrealEd::FViewportCameraMenuOptions().ShowAll()));
	RegisterCameraSection();

	// View modes: registered under Epic's shared View menu first, as Epic's editors do, so its view mode entries are found.
	{
		const FName ParentMenuName("UnrealEd.ViewportToolbar.View");
		if (!UToolMenus::Get()->IsMenuRegistered(ParentMenuName))
		{
			UToolMenus::Get()->RegisterMenu(ParentMenuName);
		}
		UToolMenus::Get()->RegisterMenu(UToolMenus::JoinMenuPaths(ToolbarName, "ViewModes"), ParentMenuName);
		RightSection.AddEntry(UE::UnrealEd::CreateViewModesSubmenu());
	}

	RightSection.AddEntry(UE::UnrealEd::CreateDefaultShowSubmenu());
	RegisterShowSection();

	RightSection.AddEntry(UE::UnrealEd::CreatePerformanceAndScalabilitySubmenu());

	RightSection.AddEntry(UE::UnrealEd::CreateAssetViewerProfileSubmenu());
	RegisterPreviewSceneSection(UToolMenus::JoinMenuPaths(ToolbarName, "AssetViewerProfile"));
}

TSharedPtr<SWidget> SAnimBenchViewport::BuildViewportToolbar()
{
	RegisterToolbarMenus();

	FToolMenuContext Context;
	if (const TSharedPtr<FAnimBenchPreviewScene> Scene = PreviewScene.Pin())
	{
		Context.AppendCommandList(Scene->GetCommandList());
	}
	Context.AppendCommandList(GetCommandList());

	UUnrealEdViewportToolbarContext* const ToolbarContext = UE::UnrealEd::CreateViewportToolbarDefaultContext(SharedThis(this));
	ToolbarContext->AssetEditorToolkit = Toolkit;
	ToolbarContext->PreviewSettingsTabId = FTabId(PreviewSettingsTabId);
	Context.AddObject(ToolbarContext);

	return UToolMenus::Get()->GenerateWidget(AnimBenchViewportPrivate::ToolbarName, Context);
}

void SAnimBenchViewport::PopulateViewportOverlays(TSharedRef<SOverlay> Overlay)
{
	SEditorViewport::PopulateViewportOverlays(Overlay);

	Overlay->AddSlot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("FloatingBorder"))
			.Padding(FMargin(16.0f, 10.0f))
			.Visibility_Lambda([this]() { return Message.Get().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return Message.Get(); })
				.Justification(ETextJustify::Center)
				.AutoWrapText(true)
			]
		];
}

#undef LOCTEXT_NAMESPACE
