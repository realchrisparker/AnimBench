// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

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
#include "MovieScene.h"
#include "PropertyCustomizationHelpers.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/SBoxPanel.h"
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

	for (const FName Name : { GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, PreviewMesh), GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, ControlRig),
		GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, bShowHelperControls), GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, FirstRoleName),
		GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, OtherRoles) })
	{
		DetailBuilder.HideProperty(DetailBuilder.GetProperty(Name));
	}

	// The first character. In a pair it has a role name, and the second character has a category of its own (issue #34).
	const bool bPaired = WeakSequence->IsPaired();
	IDetailCategoryBuilder& Category = DetailBuilder.EditCategory("Character");
	if (bPaired)
	{
		AddRoleNameRow(Category, WeakToolkit, WeakSequence, 0);
	}
	AddRoleRows(DetailBuilder, Category, WeakToolkit, WeakSequence, 0);

	if (!bPaired)
	{
		Category.AddCustomRow(LOCTEXT("AddSecondRow", "Add Second Character"))
			.WholeRowContent()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				.Padding(0.0f, 2.0f, 8.0f, 2.0f)
				[
					SNew(STextBlock)
					.Font(IDetailLayoutBuilder::GetDetailFont())
					.AutoWrapText(true)
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(LOCTEXT("AddSecondLine", "Paired animations (grapples, takedowns): animate a second character with this one."))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SButton)
					.Text(LOCTEXT("AddSecondButton", "Add Second Character"))
					.ToolTipText(LOCTEXT("AddSecondTooltip", "Adds a second character (the Victim) standing in front of this one (the Attacker), facing it, with the same mesh to start with. Both are posed in this viewport and keyed on one timeline; Export writes one animation per character."))
					.IsEnabled_Lambda([WeakSequence]() { return WeakSequence.IsValid() && !WeakSequence->PreviewMesh.IsNull(); })
					.OnClicked_Lambda([WeakToolkit]()
					{
						if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
						{
							Pinned->AddSecondRole(nullptr);
						}
						return FReply::Handled();
					})
				]
			];
	}

	for (int32 Role = 1; Role < WeakSequence->GetNumRoles(); ++Role)
	{
		IDetailCategoryBuilder& RoleCategory = DetailBuilder.EditCategory(*FString::Printf(TEXT("Role%d"), Role), LOCTEXT("SecondCharacterCategory", "Second Character"));
		AddRoleNameRow(RoleCategory, WeakToolkit, WeakSequence, Role);
		AddRoleRows(DetailBuilder, RoleCategory, WeakToolkit, WeakSequence, Role);
		AddPlacementRows(RoleCategory, WeakToolkit, WeakSequence, Role);
	}

	AddPlaybackCategory(DetailBuilder, WeakToolkit, WeakSequence);

	// Preview Attachments: the list and switch as they are, plus a button to Epic's Skeleton editor for sockets.
	IDetailCategoryBuilder& Attachments = DetailBuilder.EditCategory("Preview Attachments");
	Attachments.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, PreviewAttachments)));
	Attachments.AddProperty(DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, bShowSkeletonPreviewAssets)));
	Attachments.AddCustomRow(LOCTEXT("EditSocketsRow", "Edit Sockets"))
		.ValueContent()
		[
			SNew(SButton)
			.Text(LOCTEXT("EditSockets", "Edit Sockets..."))
			.ToolTipText(LOCTEXT("EditSocketsTooltip", "Opens the Skeleton editor for the character's skeleton, to add or place a socket (right-click a bone > Add Socket), or to add a preview asset to a bone or socket there. New sockets appear in Attach To."))
			.OnClicked_Lambda([WeakToolkit]()
			{
				if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
				{
					Pinned->WithRole(0, [&Pinned]() { Pinned->OpenSkeletonEditor(); });
				}
				return FReply::Handled();
			})
		];

	// Character (and the second character), then Playback, then the viewport's attachments, then what Export writes.
	DetailBuilder.SortCategories([](const TMap<FName, IDetailCategoryBuilder*>& Categories)
	{
		int32 Order = 0;
		for (const FName Name : { FName("Character"), FName("Role1"), FName("Playback"), FName("Preview Attachments"), FName("Export") })
		{
			if (IDetailCategoryBuilder* const* Found = Categories.Find(Name))
			{
				(*Found)->SetSortOrder(Order++);
			}
		}
	});
}

void FAnimBenchSequenceDetails::AddRoleRows(IDetailLayoutBuilder& DetailBuilder, IDetailCategoryBuilder& Category, TWeakPtr<FAnimBenchToolkit> WeakToolkit,
	TWeakObjectPtr<UAnimBenchSequence> WeakSequence, int32 Role)
{
	const TSharedRef<IPropertyHandle> MeshHandle = DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, PreviewMesh));
	const TSharedRef<IPropertyHandle> RigHandle = DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, ControlRig));
	const TSharedRef<IPropertyHandle> HelpersHandle = DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, bShowHelperControls));
	const auto NameWidget = [](const TSharedRef<IPropertyHandle>& Handle)
	{
		return SNew(STextBlock)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.Text(Handle->GetPropertyDisplayName())
			.ToolTipText(Handle->GetToolTipText());
	};

	Category.AddCustomRow(MeshHandle->GetPropertyDisplayName())
		.NameContent()
		[
			NameWidget(MeshHandle)
		]
		.ValueContent()
		.MinDesiredWidth(250.0f)
		.MaxDesiredWidth(0.0f)
		[
			SNew(SObjectPropertyEntryBox)
			.AllowedClass(USkeletalMesh::StaticClass())
			.ObjectPath_Lambda([WeakSequence, Role]()
			{
				return WeakSequence.IsValid() && WeakSequence->IsValidRole(Role) ? WeakSequence->RoleMesh(Role).ToSoftObjectPath().ToString() : FString();
			})
			.OnObjectChanged_Lambda([WeakToolkit, Role](const FAssetData& AssetData)
			{
				const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin();
				if (USkeletalMesh* Mesh = Pinned.IsValid() ? Cast<USkeletalMesh>(AssetData.GetAsset()) : nullptr)
				{
					Pinned->WithRole(Role, [&Pinned, Mesh]() { Pinned->ChangePreviewMesh(Mesh, /*bInteractive*/ true); });
				}
			})
			.AllowClear(false)
			.ThumbnailPool(DetailBuilder.GetThumbnailPool())
		];

	Category.AddCustomRow(RigHandle->GetPropertyDisplayName())
		.NameContent()
		[
			NameWidget(RigHandle)
		]
		.ValueContent()
		.MinDesiredWidth(250.0f)
		.MaxDesiredWidth(0.0f)
		[
			SNew(SComboButton)
			.ToolTipText(LOCTEXT("RigTooltip", "The Control Rig used to pose the character. It is always a layer, so an animation can sit under it. The basic FK rig works on any skeleton."))
			.OnGetMenuContent_Static(&FAnimBenchSequenceDetails::MakeRigMenu, WeakToolkit, WeakSequence, Role)
			.ButtonContent()
			[
				SNew(STextBlock)
				.Font(IDetailLayoutBuilder::GetDetailFont())
				.Text_Lambda([WeakSequence, Role]()
				{
					return WeakSequence.IsValid() && WeakSequence->IsValidRole(Role) ? AnimBenchRigs::GetRigDisplayName(WeakSequence->RoleControlRig(Role)) : FText::GetEmpty();
				})
			]
		];

	// The Basic FK rig because no rig is made for this skeleton: offer to make one (issue #40). Looked up once per skeleton, not per frame.
	struct FNoRigCache
	{
		FSoftObjectPath Skeleton;
		bool bNoRig = false;
	};
	const TSharedRef<FNoRigCache> NoRigCache = MakeShared<FNoRigCache>();
	Category.AddCustomRow(LOCTEXT("CreateRigRow", "Create Control Rig"))
		.Visibility(TAttribute<EVisibility>::CreateLambda([WeakSequence, NoRigCache, Role]()
		{
			const bool bFK = WeakSequence.IsValid() && WeakSequence->IsValidRole(Role) && !WeakSequence->RoleControlRig(Role).IsValid();
			const USkeletalMesh* Mesh = bFK ? WeakSequence->RoleMesh(Role).Get() : nullptr;
			const USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
			if (!Skeleton)
			{
				return EVisibility::Collapsed;
			}
			if (NoRigCache->Skeleton != FSoftObjectPath(Skeleton))
			{
				NoRigCache->Skeleton = FSoftObjectPath(Skeleton);
				NoRigCache->bNoRig = !AnimBenchRigs::FindLayerableRigs(Skeleton).ContainsByPredicate([](const FAnimBenchRigEntry& Entry) { return Entry.bMadeForSkeleton; });
			}
			return NoRigCache->bNoRig ? EVisibility::Visible : EVisibility::Collapsed;
		}))
		.WholeRowContent()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			.Padding(0.0f, 2.0f, 8.0f, 2.0f)
			[
				SNew(STextBlock)
				.Font(IDetailLayoutBuilder::GetDetailFont())
				.AutoWrapText(true)
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Text(LOCTEXT("NoRigLine", "No Control Rig is made for this skeleton; the Basic FK rig is used."))
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SButton)
				.Text(LOCTEXT("CreateRigButton", "Create Control Rig"))
				.ToolTipText(LOCTEXT("CreateRigButtonTooltip", "Makes a Control Rig for this skeleton (FK controls, IK for the arms and legs, and a Backwards Solve so it works as AnimBench's layer), then uses it."))
				.OnClicked_Lambda([WeakToolkit, NoRigCache, Role]()
				{
					if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
					{
						if (Pinned->WithRole(Role, [&Pinned]() { return Pinned->CreateControlRigForCharacter(); }))
						{
							NoRigCache->Skeleton.Reset(); // a rig exists now
						}
					}
					return FReply::Handled();
				})
			]
		];

	// Only the basic FK rig (an empty Control Rig) has helper controls to hide.
	Category.AddCustomRow(HelpersHandle->GetPropertyDisplayName())
		.Visibility(TAttribute<EVisibility>::CreateLambda([WeakSequence, Role]()
		{
			return WeakSequence.IsValid() && WeakSequence->IsValidRole(Role) && !WeakSequence->RoleControlRig(Role).IsValid() ? EVisibility::Visible : EVisibility::Collapsed;
		}))
		.NameContent()
		[
			NameWidget(HelpersHandle)
		]
		.ValueContent()
		[
			SNew(SCheckBox)
			.ToolTipText(HelpersHandle->GetToolTipText())
			.IsChecked_Lambda([WeakSequence, Role]()
			{
				return WeakSequence.IsValid() && WeakSequence->IsValidRole(Role) && WeakSequence->RoleShowHelperControls(Role) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
			})
			.OnCheckStateChanged_Lambda([WeakToolkit, Role](ECheckBoxState State)
			{
				if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
				{
					Pinned->WithRole(Role, [&Pinned, State]() { Pinned->SetShowHelperControls(State == ECheckBoxState::Checked); });
				}
			})
		];
}

void FAnimBenchSequenceDetails::AddRoleNameRow(IDetailCategoryBuilder& Category, TWeakPtr<FAnimBenchToolkit> WeakToolkit, TWeakObjectPtr<UAnimBenchSequence> WeakSequence, int32 Role)
{
	Category.AddCustomRow(LOCTEXT("RoleNameRow", "Role Name"))
		.NameContent()
		[
			SNew(STextBlock)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.Text(LOCTEXT("RoleName", "Role Name"))
			.ToolTipText(LOCTEXT("RoleNameTooltip", "What this character is called: its timeline row and its exported animation (AS_Takedown_Attacker)."))
		]
		.ValueContent()
		.MinDesiredWidth(250.0f)
		[
			SNew(SEditableTextBox)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.Text_Lambda([WeakSequence, Role]()
			{
				return WeakSequence.IsValid() && WeakSequence->IsValidRole(Role) ? FText::FromName(WeakSequence->GetRoleName(Role)) : FText::GetEmpty();
			})
			.OnTextCommitted_Lambda([WeakToolkit, Role](const FText& Text, ETextCommit::Type)
			{
				const FString Name = Text.ToString().TrimStartAndEnd().Replace(TEXT(" "), TEXT("_"));
				if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin(); Pinned && !Name.IsEmpty())
				{
					Pinned->SetRoleName(Role, FName(*Name));
				}
			})
		];
}

void FAnimBenchSequenceDetails::AddPlacementRows(IDetailCategoryBuilder& Category, TWeakPtr<FAnimBenchToolkit> WeakToolkit, TWeakObjectPtr<UAnimBenchSequence> WeakSequence, int32 Role)
{
	const auto GetRole = [WeakSequence, Role]() -> const FAnimBenchRole*
	{
		return WeakSequence.IsValid() && WeakSequence->OtherRoles.IsValidIndex(Role - 1) ? &WeakSequence->OtherRoles[Role - 1] : nullptr;
	};
	// Axis 0-2: Start Location X, Y, Z; 3: Start Yaw.
	const auto GetValue = [GetRole](int32 Axis) -> TOptional<double>
	{
		const FAnimBenchRole* Data = GetRole();
		if (!Data)
		{
			return TOptional<double>();
		}
		return Axis < 3 ? Data->StartLocation[Axis] : static_cast<double>(Data->StartYaw);
	};
	const auto SetValue = [GetRole, WeakToolkit, Role](int32 Axis, double Value)
	{
		const FAnimBenchRole* Data = GetRole();
		const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin();
		if (!Data || !Pinned)
		{
			return;
		}
		FVector Location = Data->StartLocation;
		float Yaw = Data->StartYaw;
		if (Axis < 3)
		{
			Location[Axis] = Value;
		}
		else
		{
			Yaw = static_cast<float>(Value);
		}
		Pinned->SetRolePlacement(Role, Location, Yaw);
	};
	const auto MakeBox = [&GetValue, &SetValue](int32 Axis, const FText& Label, const FLinearColor& Color) -> TSharedRef<SWidget>
	{
		return SNew(SNumericEntryBox<double>)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.Label()
			[
				SNumericEntryBox<double>::BuildLabel(Label, FLinearColor::White, Color)
			]
			.Value_Lambda([GetValue, Axis]() { return GetValue(Axis); })
			.OnValueCommitted_Lambda([SetValue, Axis](double Value, ETextCommit::Type) { SetValue(Axis, Value); });
	};

	Category.AddCustomRow(LOCTEXT("StartLocationRow", "Start Location"))
		.NameContent()
		[
			SNew(STextBlock)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.Text(LOCTEXT("StartLocation", "Start Location"))
			.ToolTipText(LOCTEXT("StartLocationTooltip", "Where this character stands, in cm, from the first character (which faces +Y, so +Y is in front of it). Its keys and clips move with it."))
		]
		.ValueContent()
		.MinDesiredWidth(250.0f)
		.MaxDesiredWidth(0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().Padding(0.0f, 0.0f, 3.0f, 0.0f)[ MakeBox(0, LOCTEXT("X", "X"), FLinearColor(0.59f, 0.06f, 0.02f)) ]
			+ SHorizontalBox::Slot().Padding(0.0f, 0.0f, 3.0f, 0.0f)[ MakeBox(1, LOCTEXT("Y", "Y"), FLinearColor(0.15f, 0.40f, 0.02f)) ]
			+ SHorizontalBox::Slot()[ MakeBox(2, LOCTEXT("Z", "Z"), FLinearColor(0.02f, 0.13f, 0.59f)) ]
		];

	Category.AddCustomRow(LOCTEXT("StartYawRow", "Start Yaw"))
		.NameContent()
		[
			SNew(STextBlock)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.Text(LOCTEXT("StartYaw", "Start Yaw"))
			.ToolTipText(LOCTEXT("StartYawTooltip", "Which way this character faces, in degrees turned from the first character's facing. 180 faces the first character."))
		]
		.ValueContent()
		.MinDesiredWidth(120.0f)
		[
			MakeBox(3, LOCTEXT("Yaw", "Yaw"), FLinearColor(0.2f, 0.2f, 0.2f))
		];

	Category.AddCustomRow(LOCTEXT("RoleRootMotionRow", "Enable Root Motion"))
		.NameContent()
		[
			SNew(STextBlock)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.Text(LOCTEXT("RoleRootMotion", "Enable Root Motion"))
			.ToolTipText(LOCTEXT("RoleRootMotionTooltip", "Export > Enable Root Motion for this character's animation. The other export settings are shared by both characters."))
		]
		.ValueContent()
		[
			SNew(SCheckBox)
			.IsChecked_Lambda([GetRole]()
			{
				const FAnimBenchRole* Data = GetRole();
				return Data && Data->bEnableRootMotion ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
			})
			.OnCheckStateChanged_Lambda([WeakToolkit, Role](ECheckBoxState State)
			{
				if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
				{
					Pinned->SetRoleEnableRootMotion(Role, State == ECheckBoxState::Checked);
				}
			})
		];

	Category.AddCustomRow(LOCTEXT("RemoveRoleRow", "Remove Second Character"))
		.ValueContent()
		[
			SNew(SButton)
			.Text(LOCTEXT("RemoveRole", "Remove Second Character"))
			.ToolTipText(LOCTEXT("RemoveRoleTooltip", "Removes this character, its tracks and its keys. You can undo this."))
			.OnClicked_Lambda([WeakToolkit]()
			{
				if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
				{
					Pinned->RemoveSecondRole();
				}
				return FReply::Handled();
			})
		];
}

void FAnimBenchSequenceDetails::AddPlaybackCategory(IDetailLayoutBuilder& DetailBuilder, TWeakPtr<FAnimBenchToolkit> WeakToolkit, TWeakObjectPtr<UAnimBenchSequence> WeakSequence)
{
	IDetailCategoryBuilder& Category = DetailBuilder.EditCategory("Playback", LOCTEXT("PlaybackCategory", "Playback"));

	const auto GetFrame = [WeakSequence](bool bStart) -> TOptional<int32>
	{
		int32 Start = 0, End = 0;
		if (WeakSequence.IsValid())
		{
			WeakSequence->GetPlaybackFrames(Start, End);
		}
		return bStart ? Start : End;
	};
	const auto SetFrame = [WeakToolkit, WeakSequence](bool bStart, int32 Value)
	{
		const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin();
		if (!Pinned.IsValid() || !WeakSequence.IsValid())
		{
			return;
		}
		int32 Start = 0, End = 0;
		WeakSequence->GetPlaybackFrames(Start, End);
		(bStart ? Start : End) = Value;
		if (bStart && End <= Start)
		{
			End = Start + 1; // moving the start past the end keeps a one-frame range
		}
		Pinned->SetPlaybackFrames(Start, FMath::Max(End, Start + 1));
	};
	const auto MakeFrameBox = [&GetFrame, &SetFrame](bool bStart, const FText& Label, const FText& Tooltip) -> TSharedRef<SWidget>
	{
		return SNew(SNumericEntryBox<int32>)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.ToolTipText(Tooltip)
			.Label()
			[
				SNumericEntryBox<int32>::BuildLabel(Label, FLinearColor::White, FLinearColor(0.1f, 0.1f, 0.1f))
			]
			.Value_Lambda([GetFrame, bStart]() { return GetFrame(bStart); })
			.OnValueCommitted_Lambda([SetFrame, bStart](int32 Value, ETextCommit::Type) { SetFrame(bStart, Value); });
	};

	Category.AddCustomRow(LOCTEXT("RangeRow", "Playback Range"))
		.NameContent()
		[
			SNew(STextBlock)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.Text(LOCTEXT("RangeName", "Playback Range"))
			.ToolTipText(LOCTEXT("RangeNameTooltip", "The frames Export bakes, the same as the timeline's green and red markers. The end frame is included."))
		]
		.ValueContent()
		.MinDesiredWidth(250.0f)
		.MaxDesiredWidth(0.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					MakeFrameBox(true, LOCTEXT("StartLabel", "Start"), LOCTEXT("StartTooltip", "First frame of the playback range."))
				]
				+ SHorizontalBox::Slot()
				[
					MakeFrameBox(false, LOCTEXT("EndLabel", "End"), LOCTEXT("EndTooltip", "Last frame of the playback range."))
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 3.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Font(IDetailLayoutBuilder::GetDetailFont())
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Text_Lambda([WeakSequence]()
				{
					if (!WeakSequence.IsValid() || !WeakSequence->GetMovieScene())
					{
						return FText::GetEmpty();
					}
					int32 Start = 0, End = 0;
					WeakSequence->GetPlaybackFrames(Start, End);
					const double Fps = WeakSequence->GetMovieScene()->GetDisplayRate().AsDecimal();
					FNumberFormattingOptions Seconds;
					Seconds.SetMinimumFractionalDigits(2).SetMaximumFractionalDigits(2);
					return FText::Format(LOCTEXT("RangeLength", "{0} frames, {1} s at {2} fps"), End - Start, FText::AsNumber((End - Start) / Fps, &Seconds), FText::AsNumber(Fps));
				})
			]
		];

	Category.AddCustomRow(LOCTEXT("FitRow", "Fit Playback Range"))
		.ValueContent()
		.MinDesiredWidth(250.0f)
		.MaxDesiredWidth(0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("FitClips", "Fit to Clips"))
				.ToolTipText(LOCTEXT("FitClipsTooltip", "Set the playback range to the start and end of the animation clips under the rig."))
				.OnClicked_Lambda([WeakToolkit]()
				{
					if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
					{
						Pinned->FitPlaybackRange(/*bToClips*/ true);
					}
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("FitKeys", "Fit to Keys"))
				.ToolTipText(LOCTEXT("FitKeysTooltip", "Set the playback range from the first key to the last."))
				.OnClicked_Lambda([WeakToolkit]()
				{
					if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
					{
						Pinned->FitPlaybackRange(/*bToClips*/ false);
					}
					return FReply::Handled();
				})
			]
		];

	Category.AddCustomRow(LOCTEXT("LoopRow", "Loop Playback"))
		.NameContent()
		[
			SNew(STextBlock)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.Text(LOCTEXT("LoopName", "Loop Playback"))
		]
		.ValueContent()
		[
			SNew(SCheckBox)
			.ToolTipText(LOCTEXT("LoopTooltip", "Play the playback range over and over in the timeline (the same as the loop button under the timeline). This is only the preview: whether the exported animation loops is Export > Loop."))
			.IsChecked_Lambda([WeakToolkit]()
			{
				const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin();
				return Pinned.IsValid() && Pinned->IsLoopingPlayback() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
			})
			.OnCheckStateChanged_Lambda([WeakToolkit](ECheckBoxState State)
			{
				if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
				{
					Pinned->SetLoopingPlayback(State == ECheckBoxState::Checked);
				}
			})
		];
}

TSharedRef<SWidget> FAnimBenchSequenceDetails::MakeRigMenu(TWeakPtr<FAnimBenchToolkit> WeakToolkit, TWeakObjectPtr<UAnimBenchSequence> WeakSequence, int32 Role)
{
	FMenuBuilder Menu(/*bInShouldCloseWindowAfterMenuSelection*/ true, nullptr);
	if (!WeakSequence.IsValid() || !WeakSequence->IsValidRole(Role))
	{
		return Menu.MakeWidget();
	}

	const USkeletalMesh* Mesh = WeakSequence->RoleMesh(Role).LoadSynchronous();
	const USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;

	const auto MakePick = [WeakToolkit, Role](const FControlRigAssetSoftReference& Rig)
	{
		return FUIAction(FExecuteAction::CreateLambda([WeakToolkit, Rig, Role]()
		{
			if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
			{
				Pinned->WithRole(Role, [&Pinned, &Rig]() { Pinned->ChangeControlRig(Rig, /*bInteractive*/ true); });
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
	if (Skeleton)
	{
		Menu.AddMenuEntry(
			FText::Format(LOCTEXT("CreateRigEntry", "Create Control Rig for {0}..."), FText::FromString(Skeleton->GetName())),
			LOCTEXT("CreateRigEntryTooltip", "Makes a new Control Rig for this skeleton: FK controls for its bones, IK for the arms and legs it finds, and a Backwards Solve so it works as AnimBench's layer. The character then uses it."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Plus"),
			FUIAction(FExecuteAction::CreateLambda([WeakToolkit, Role]()
			{
				if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakToolkit.Pin())
				{
					Pinned->WithRole(Role, [&Pinned]() { Pinned->CreateControlRigForCharacter(); });
				}
			})));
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
