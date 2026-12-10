// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchToolkit.h"

#include "AnimBenchChecks.h"
#include "AnimBenchControlRigBuilder.h"
#include "AnimBenchLog.h"
#include "AnimBenchPreviewCharacter.h"
#include "AnimBenchPreviewScene.h"
#include "AnimBenchRigList.h"
#include "AnimBenchSequence.h"
#include "AnimBenchSequenceDetails.h"
#include "AnimBenchSettings.h"
#include "AnimBenchTimingTracks.h"
#include "AnimBenchTween.h"
#include "AnimBenchFKPose.h"
#include "AnimBenchEditorLibrary.h"
#include "AnimBenchEditorDialogs.h"
#include "AnimBenchFootAnalysis.h"
#include "AnimBenchPreviewAttachments.h"
#include "ClassViewerFilter.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ClassViewerModule.h"
#include "SAnimBenchControlGroups.h"
#include "SAnimBenchPoseLibrary.h"
#include "ObjectTools.h"
#include "ImageUtils.h"
#include "Misc/ObjectThumbnail.h"
#include "AnimationBlueprintLibrary.h"
#include "Channels/MovieSceneBoolChannel.h"
#include "Channels/MovieSceneByteChannel.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "Channels/MovieSceneIntegerChannel.h"
#include "MovieSceneTimeHelpers.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "UObject/MetaData.h"
#include "AnimBenchViewAids.h"
#include "AnimBenchViewportClient.h"
#include "SAnimBenchViewport.h"
#include "SAdvancedPreviewDetailsTab.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Animation/SkeletalMeshActor.h"
#include "AssetEditorModeManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "ContentBrowserModule.h"
#include "ControlRig.h"
#include "ControlRigAssetReference.h"
#include "ControlRigObjectBinding.h"
#include "DetailsViewArgs.h"
#include "EditMode/ControlRigEditMode.h"
#include "Editor.h"
#include "Editor/TransBuffer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Exporters/AnimSeqExportOption.h"
#include "Factories/AnimMontageFactory.h"
#include "Factories/AnimSequenceFactory.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "IAssetTools.h"
#include "IContentBrowserSingleton.h"
#include "ISequencer.h"
#include "ISequencerModule.h"
#include "IDetailsView.h"
#include "Misc/MessageDialog.h"
#include "Misc/ScopedSlowTask.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "MovieScene.h"
#include "MovieSceneToolHelpers.h"
#include "PropertyEditorModule.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rigs/FKControlRig.h"
#include "Rigs/RigHierarchy.h"
#include "Rigs/RigHierarchyElements.h"
#include "ScopedTransaction.h"
#include "Sections/MovieSceneSkeletalAnimationSection.h"
#include "Sequencer/MovieSceneControlRigParameterSection.h"
#include "Tools/ControlRigPose.h"
#include "Tools/ControlRigPoseMirrorSettings.h"
#include "Animation/MirrorDataTable.h"
#include "Sequencer/MovieSceneControlRigParameterTrack.h"
#include "SequencerSettings.h"
#include "Tracks/MovieSceneSkeletalAnimationTrack.h"
#include "TwoBoneIK.h"
#include "Units/Execution/RigUnit_InverseExecution.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "AnimBenchToolkit"

const FName FAnimBenchToolkit::ViewportTabId(TEXT("AnimBench_Viewport"));
const FName FAnimBenchToolkit::DetailsTabId(TEXT("AnimBench_Details"));
const FName FAnimBenchToolkit::TimelineTabId(TEXT("AnimBench_Timeline"));
const FName FAnimBenchToolkit::SequencerCurvesTabId(TEXT("SequencerGraphEditor"));
const FName FAnimBenchToolkit::PoseLibraryTabId(TEXT("AnimBench_PoseLibrary"));
const FName FAnimBenchToolkit::ControlGroupsTabId(TEXT("AnimBench_ControlGroups"));
const FName FAnimBenchToolkit::PreviewSettingsTabId(TEXT("AnimBench_PreviewSceneSettings"));

namespace AnimBenchToolkitPrivate
{
	const FName AppIdentifier(TEXT("AnimBenchEditorApp"));

	/** A layered rig adds to whatever pose is underneath it; an absolute rig replaces it. */
	bool IsLayeredRig(const UControlRig* ControlRig)
	{
		if (const UFKControlRig* FKRig = Cast<UFKControlRig>(ControlRig))
		{
			return FKRig->GetApplyMode() == EControlRigFKRigExecuteMode::Additive;
		}
		return ControlRig && ControlRig->IsAdditive();
	}

	bool IsFKRig(const FControlRigAssetStrongReference& Rig)
	{
		return Rig.GetBlueprintClass().Get() == UFKControlRig::StaticClass();
	}

	FString GetRigName(const FControlRigAssetStrongReference& Rig)
	{
		FString Name = Rig.GetName();
		Name.RemoveFromEnd(TEXT("_C"));
		return Name;
	}

	bool SectionHasKeys(const UMovieSceneSection* Section)
	{
		for (const FMovieSceneChannelEntry& Entry : Section->GetChannelProxy().GetAllEntries())
		{
			for (const FMovieSceneChannel* Channel : Entry.GetChannels())
			{
				if (Channel && Channel->GetNumKeys() > 0)
				{
					return true;
				}
			}
		}
		return false;
	}

	/**
	 * The name without an asset-type prefix such as "AB_" or "AS_" (one to four capital letters and an underscore), so exported assets
	 * get Epic's prefixes without doubling up: AB_Punch exports to AS_Punch, which plays in AM_Punch.
	 */
	FString WithoutNamingPrefix(const FString& Name)
	{
		int32 Underscore = INDEX_NONE;
		if (Name.FindChar(TEXT('_'), Underscore) && Underscore >= 1 && Underscore <= 4 && Underscore < Name.Len() - 1)
		{
			bool bAllCapitals = true;
			for (int32 Index = 0; Index < Underscore; ++Index)
			{
				bAllCapitals &= FChar::IsUpper(Name[Index]);
			}
			if (bAllCapitals)
			{
				return Name.Mid(Underscore + 1);
			}
		}
		return Name;
	}

	/** A control that places something in space (as opposed to a number channel such as a float or a 2D vector). */
	bool IsTransformControl(const FRigControlElement& Control)
	{
		switch (Control.Settings.ControlType)
		{
			case ERigControlType::Transform:
			case ERigControlType::TransformNoScale:
			case ERigControlType::EulerTransform:
			case ERigControlType::Position:
			case ERigControlType::Rotator:
			case ERigControlType::Scale:
				return true;
			default:
				return false;
		}
	}

	/** How many float channels a control of this type keys in a Control Rig section (booleans and integers have none). */
	int32 NumFloatChannels(ERigControlType Type)
	{
		switch (Type)
		{
			case ERigControlType::Float:
			case ERigControlType::ScaleFloat:
				return 1;
			case ERigControlType::Vector2D:
				return 2;
			case ERigControlType::Position:
			case ERigControlType::Scale:
			case ERigControlType::Rotator:
				return 3;
			case ERigControlType::TransformNoScale:
				return 6;
			case ERigControlType::Transform:
			case ERigControlType::EulerTransform:
				return 9;
			default:
				return 0;
		}
	}

	void ShowToast(const FText& Text, bool bSuccess, const FSimpleDelegate& OnHyperlink = FSimpleDelegate(), const FText& HyperlinkText = FText())
	{
		FNotificationInfo Info(Text);
		Info.ExpireDuration = bSuccess ? 6.0f : 10.0f;
		Info.bUseSuccessFailIcons = true;
		if (OnHyperlink.IsBound())
		{
			Info.Hyperlink = OnHyperlink;
			Info.HyperlinkText = HyperlinkText;
		}
		if (const TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
	}

	/** A layered rig is solved backwards from the pose underneath it, so it needs a Backwards Solve event. The FK rig handles layering itself. */
	bool SupportsBackwardsSolve(const FControlRigAssetStrongReference& Rig)
	{
		return IsFKRig(Rig) || Rig.GetSupportedEvents().Contains(FRigUnit_InverseExecution::EventName);
	}

	/**
	 * A rig fits a mesh when it has most of the mesh's bones, by name. This is the direction that matters: a full body rig often has
	 * extra bones of its own that the mesh lacks (the Mannequin rig has 346 against the mesh's 89), so the rig's bones missing from
	 * the mesh say nothing. Rigs and meshes from different packs but the same skeleton layout still fit.
	 */
	bool RigFitsMesh(const UControlRig& ControlRig, const USkeletalMesh& Mesh, FText& OutWhyNot)
	{
		constexpr int32 MinCoveragePercent = 60;

		if (Cast<UFKControlRig>(&ControlRig))
		{
			return true; // builds itself from whatever skeleton it is bound to
		}

		const URigHierarchy* Hierarchy = ControlRig.GetHierarchy();
		if (!Hierarchy)
		{
			return true;
		}

		TSet<FName> RigBones;
		for (const FRigBoneElement* Bone : Hierarchy->GetBones())
		{
			RigBones.Add(Bone->GetFName());
		}

		const FReferenceSkeleton& RefSkeleton = Mesh.GetRefSkeleton();
		const int32 MeshBoneCount = RefSkeleton.GetNum();
		if (RigBones.IsEmpty() || MeshBoneCount == 0)
		{
			return true; // a rig without bones (controls only) has nothing to compare
		}

		int32 Covered = 0;
		FName FirstMissing;
		for (int32 BoneIndex = 0; BoneIndex < MeshBoneCount; ++BoneIndex)
		{
			const FName BoneName = RefSkeleton.GetBoneName(BoneIndex);
			if (RigBones.Contains(BoneName))
			{
				++Covered;
			}
			else if (FirstMissing.IsNone())
			{
				FirstMissing = BoneName;
			}
		}

		if (Covered * 100 >= MeshBoneCount * MinCoveragePercent)
		{
			return true;
		}

		OutWhyNot = FText::Format(
			LOCTEXT("RigDoesNotFit", "It was made for another skeleton: it has only {0} of the {1} bones in {2} (for example {3} is missing)."),
			Covered, MeshBoneCount, FText::FromString(Mesh.GetName()), FText::FromName(FirstMissing));
		return false;
	}
}

FAnimBenchToolkit::FAnimBenchToolkit()
{
}

FAnimBenchToolkit::~FAnimBenchToolkit()
{
	Tween.Reset();
	ViewAids.Reset();
	PreviewAttachments.Reset();
}

void FAnimBenchToolkit::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(Sequence);
	Collector.AddReferencedObject(PoseClipboard);
}

//------------------------------------------------------------------------------------------------
// Roles (issue #34): the tools act on the active role through these
//------------------------------------------------------------------------------------------------

TSoftObjectPtr<USkeletalMesh>& FAnimBenchToolkit::RoleMesh() const { return Sequence->RoleMesh(ActiveRole); }
FControlRigAssetSoftReference& FAnimBenchToolkit::RoleRig() const { return Sequence->RoleControlRig(ActiveRole); }
bool& FAnimBenchToolkit::RoleShowHelpers() const { return Sequence->RoleShowHelperControls(ActiveRole); }
TSoftObjectPtr<USkeleton>& FAnimBenchToolkit::RoleRigSkeleton() const { return Sequence->RoleRigSkeleton(ActiveRole); }
FGuid& FAnimBenchToolkit::RoleBinding() const { return Sequence->RoleBindingId(ActiveRole); }

AActor* FAnimBenchToolkit::RoleCharacter() const
{
	return PreviewCharacters.IsValidIndex(ActiveRole) ? PreviewCharacters[ActiveRole].Get() : nullptr;
}

TWeakObjectPtr<AActor>& FAnimBenchToolkit::RoleCharacterSlot()
{
	if (!PreviewCharacters.IsValidIndex(ActiveRole))
	{
		PreviewCharacters.SetNum(FMath::Max(ActiveRole + 1, 1));
	}
	return PreviewCharacters[FMath::Max(ActiveRole, 0)];
}

USkeletalMeshComponent* FAnimBenchToolkit::GetRoleMeshComponent(int32 Role) const
{
	const ASkeletalMeshActor* Character = PreviewCharacters.IsValidIndex(Role) ? Cast<ASkeletalMeshActor>(PreviewCharacters[Role].Get()) : nullptr;
	return Character ? Character->GetSkeletalMeshComponent() : nullptr;
}

void FAnimBenchToolkit::SetActiveRole(int32 Role)
{
	if (!Sequence || !Sequence->IsValidRole(Role) || Role == ActiveRole)
	{
		return;
	}
	ActiveRole = Role;
	if (ViewAids)
	{
		ViewAids->MarkDirty(); // the trajectories are the active character's
	}
}

FName FAnimBenchToolkit::FindRootControl(UControlRig& ControlRig) const
{
	const URigHierarchy* Hierarchy = ControlRig.GetHierarchy();
	const USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	const USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	if (!Hierarchy || !Mesh || Mesh->GetRefSkeleton().GetNum() == 0)
	{
		return NAME_None;
	}
	// The root bone's control: the basic FK rig's root_CONTROL, Create Control Rig's root_ctrl, CR_Mannequin_Body's root_ctrl.
	const FString Root = Mesh->GetRefSkeleton().GetBoneName(0).ToString();
	if (ControlRig.IsA<UFKControlRig>())
	{
		const FName Name = UFKControlRig::GetControlName(FName(*Root), ERigElementType::Bone);
		return Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control)) ? Name : NAME_None;
	}
	// Create Control Rig calls it root_ctrl whatever the bone's name is.
	for (const FString& Candidate : { Root + TEXT("_ctrl"), Root + TEXT("_fk_ctrl"), Root + TEXT("_CONTROL"), Root + TEXT("_ctl"), FString(TEXT("root_ctrl")) })
	{
		const FName Name(*Candidate);
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		if (Control && AnimBenchToolkitPrivate::IsTransformControl(*Control) && Control->Settings.IsAnimatable())
		{
			return Name;
		}
	}
	return NAME_None;
}

void FAnimBenchToolkit::ApplyRolePlacement(const FTransform& From, bool bPlaced)
{
	if (!Sequence || !Sequencer.IsValid() || !Sequence->IsValidRole(ActiveRole))
	{
		return;
	}
	Sequence->ApplyClipPlacement(ActiveRole, bPlaced);
	if (ActiveRole == 0 || !GetAllAnimationClips().IsEmpty())
	{
		return; // the first character is the origin of the shared space; clips carry the placement themselves
	}

	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	const FName RootControl = ControlRig ? FindRootControl(*ControlRig) : NAME_None;
	if (!ControlRig || !Section || (RootControl.IsNone() && ControlRig->IsA<UFKControlRig>()))
	{
		UE_LOG(LogAnimBench, Warning, TEXT("%s: %s cannot be placed: its Control Rig has no control for the root bone."), *GetNameSafe(Sequence), *Sequence->GetRoleName(ActiveRole).ToString());
		return;
	}

	// The controls that place the character: the ones at the top of the rig, which every other control sits under. The basic FK rig
	// keys each bone in its parent's space, so that is its root control. CR_Mannequin_Body has global_ctrl above root_ctrl, the body
	// and the IK controls.
	const bool bFKRig = ControlRig->IsA<UFKControlRig>();
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	TArray<FName> Controls;
	if (bFKRig)
	{
		Controls.Add(RootControl);
	}
	else
	{
		for (const FName& Name : GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false))
		{
			const FRigElementKey Key(Name, ERigElementType::Control);
			const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(Key);
			if (!Control || !AnimBenchToolkitPrivate::IsTransformControl(*Control))
			{
				continue;
			}
			bool bUnderAnotherControl = false;
			for (FRigElementKey Parent = Hierarchy->GetFirstParent(Key); Parent.IsValid(); Parent = Hierarchy->GetFirstParent(Parent))
			{
				const FRigControlElement* ParentControl = Parent.Type == ERigElementType::Control ? Hierarchy->Find<FRigControlElement>(Parent) : nullptr;
				if (ParentControl && AnimBenchToolkitPrivate::IsTransformControl(*ParentControl))
				{
					bUnderAnotherControl = true;
					break;
				}
			}
			if (!bUnderAnotherControl)
			{
				Controls.Add(Name);
			}
		}
	}
	if (Controls.IsEmpty())
	{
		return;
	}

	// A control without keys stands where the pose underneath puts it, at the origin: it gets a key at the start of the playback range,
	// moved to the placement. A keyed control is moved on each of its keys from where it stood (From) to the placement.
	const FTransform To = bPlaced ? Sequence->GetRolePlacement(ActiveRole) : FTransform::Identity;
	const FTransform KeyedChange = From.Inverse() * To;
	const bool bKeyUnkeyed = !To.Equals(FTransform::Identity, 1e-4);
	const bool bMoveKeyed = !From.Equals(To, 1e-4);
	const FFrameNumber StartFrame = Sequence->GetMovieScene()->GetPlaybackRange().GetLowerBoundValue();
	const TArrayView<FMovieSceneFloatChannel*> Channels = Section->GetChannelProxy().GetChannels<FMovieSceneFloatChannel>();
	TMap<FFrameNumber, TMap<FName, FTransform>> ChangesByFrame;
	for (const FName& Name : Controls)
	{
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		const FChannelMapInfo* Info = Section->ControlChannelMap.Find(Name);
		TArray<FFrameNumber> Times;
		for (int32 Index = Info ? Info->ChannelIndex : 0; Info && Control && Index < Info->ChannelIndex + AnimBenchToolkitPrivate::NumFloatChannels(Control->Settings.ControlType); ++Index)
		{
			if (Channels.IsValidIndex(Index) && Channels[Index])
			{
				for (const FFrameNumber& Time : Channels[Index]->GetTimes())
				{
					Times.AddUnique(Time);
				}
			}
		}
		if (Times.IsEmpty())
		{
			if (bKeyUnkeyed)
			{
				ChangesByFrame.FindOrAdd(StartFrame).Add(Name, To);
			}
		}
		else if (bMoveKeyed)
		{
			for (const FFrameNumber& Time : Times)
			{
				ChangesByFrame.FindOrAdd(Time).Add(Name, KeyedChange);
			}
		}
	}
	if (ChangesByFrame.IsEmpty())
	{
		return;
	}
	ChangesByFrame.KeySort(TLess<FFrameNumber>());

	// Set straight on the rig and recorded into the section (as PasteFKPose does): a rig made a moment ago is not yet keyed by Sequencer
	// when its controls change.
	const FFrameTime SavedTime = Sequencer->GetLocalTime().Time;
	ControlRig->Modify();
	Section->Modify();
	URigHierarchyController* Controller = Hierarchy->GetController(/*bCreateIfNeeded*/ true);
	if (!Controller)
	{
		return;
	}
	const TArray<FRigElementKey> UserSelection = Hierarchy->GetSelectedKeys(ERigElementType::Control);
	const FRigControlModifiedContext Context(EControlRigSetKey::Never);
	for (const TPair<FFrameNumber, TMap<FName, FTransform>>& Pair : ChangesByFrame)
	{
		Sequencer->SetLocalTimeDirectly(FFrameTime(Pair.Key), /*bEvaluate*/ false);
		EvaluateCharacterNow();
		TArray<FName> Names;
		Pair.Value.GetKeys(Names);
		const TMap<FName, FTransform> Output = CaptureRigOutput(*ControlRig, Names);
		TMap<FName, FTransform> Targets;
		for (const FName& Name : Names)
		{
			if (const FTransform* Current = Output.Find(Name))
			{
				Targets.Add(Name, *Current * Pair.Value[Name]);
			}
		}

		if (bFKRig)
		{
			// The FK rig adds its value to the bone underneath: Bone = Value * Underneath. Looked up after evaluating: the rig may rebuild
			// its hierarchy when the timeline changes, which moves the elements.
			const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(RootControl, ERigElementType::Control));
			const int32 RootBone = Hierarchy->GetIndex(FRigElementKey(UFKControlRig::GetControlTargetName(RootControl, ERigElementType::Bone), ERigElementType::Bone));
			const FTransform* Target = Targets.Find(RootControl);
			if (!Control || RootBone == INDEX_NONE || !Target)
			{
				continue;
			}
			const FTransform Current = Hierarchy->GetLocalTransform(RootBone);
			const FTransform Value = ControlRig->GetControlValue(RootControl).GetAsTransform(Control->Settings.ControlType, Control->Settings.PrimaryAxis);
			FTransform NewValue = *Target * Current.Inverse() * Value;
			NewValue.NormalizeRotation();
			FRigControlValue RigValue;
			RigValue.SetFromTransform(NewValue, Control->Settings.ControlType, Control->Settings.PrimaryAxis);
			ControlRig->SetControlValueImpl(RootControl, RigValue, /*bNotify*/ false, Context, /*bSetupUndo*/ false, /*bPrintPythonCommands*/ false, /*bFixEulerFlips*/ true);
		}
		else
		{
			// Placing a control moves the controls under it, and the rig does not list its controls parents first: go over them again
			// until none has moved (see KeyRigOutput).
			for (int32 Pass = 0; Pass < 4; ++Pass)
			{
				bool bMovedAny = false;
				for (const TPair<FName, FTransform>& Target : Targets)
				{
					const int32 Index = Hierarchy->GetIndex(FRigElementKey(Target.Key, ERigElementType::Control));
					if (Index == INDEX_NONE || (Pass > 0 && Hierarchy->GetGlobalTransform(Index).Equals(Target.Value, 0.01)))
					{
						continue;
					}
					ControlRig->SetControlGlobalTransform(Target.Key, Target.Value, /*bNotify*/ false, Context, /*bSetupUndo*/ false, /*bPrintPythonCommands*/ false, /*bFixEulerFlips*/ true);
					bMovedAny = true;
				}
				if (!bMovedAny)
				{
					break;
				}
			}
		}
		ControlRig->Evaluate_AnyThread();
		TArray<FRigElementKey> Keys;
		for (const TPair<FName, FTransform>& Target : Targets)
		{
			Keys.Add(FRigElementKey(Target.Key, ERigElementType::Control));
		}
		Controller->SetSelection(Keys, /*bPrintPythonCommand*/ false, /*bSetupUndo*/ false);
		Section->RecordControlRigKey(Pair.Key, /*bSetDefault*/ false, Sequencer->GetSequencerSettings()->GetKeyInterpolation(), /*bOntoSelectedControls*/ true);
	}
	Controller->SetSelection(UserSelection, /*bPrintPythonCommand*/ false, /*bSetupUndo*/ false);
	// Keys recorded straight into the section: tell Sequencer the section changed, so it evaluates them (it would not for a new track).
	Section->MarkAsChanged();
	Sequencer->SetLocalTimeDirectly(SavedTime);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
}

void FAnimBenchToolkit::NameRoleBindings()
{
	UMovieScene* MovieScene = Sequence ? Sequence->GetMovieScene() : nullptr;
	for (int32 Role = 0; MovieScene && Role < Sequence->GetNumRoles(); ++Role)
	{
		FMovieScenePossessable* Possessable = MovieScene->FindPossessable(Sequence->RoleBindingId(Role));
		const FString Name = Sequence->IsPaired() ? Sequence->GetRoleName(Role).ToString() : FString(TEXT("Character"));
		if (Possessable && Possessable->GetName() != Name)
		{
			MovieScene->Modify();
			Possessable->SetName(Name);
		}
	}
}

void FAnimBenchToolkit::ListenToRigSelection()
{
	StopListeningToRigSelection();
	for (int32 Role = 0; Sequence && Role < Sequence->GetNumRoles(); ++Role)
	{
		TGuardValue<int32> Guard(ActiveRole, Role);
		UMovieSceneControlRigParameterSection* Section = nullptr;
		if (UControlRig* ControlRig = GetRigAndSection(Section))
		{
			ControlRig->ControlSelected().AddSP(this, &FAnimBenchToolkit::OnControlSelected);
			ListenedRigs.Add(ControlRig);
		}
	}
}

void FAnimBenchToolkit::StopListeningToRigSelection()
{
	for (const TWeakObjectPtr<UControlRig>& Weak : ListenedRigs)
	{
		if (UControlRig* ControlRig = Weak.Get())
		{
			ControlRig->ControlSelected().RemoveAll(this);
		}
	}
	ListenedRigs.Reset();
}

void FAnimBenchToolkit::OnControlSelected(UControlRig* ControlRig, FRigControlElement* Control, bool bSelected)
{
	if (!bSelected || !ControlRig || !Sequence)
	{
		return;
	}
	for (int32 Role = 0; Role < Sequence->GetNumRoles(); ++Role)
	{
		const bool bThisRole = WithRole(Role, [this, ControlRig]()
		{
			UMovieSceneControlRigParameterSection* Section = nullptr;
			return GetRigAndSection(Section) == ControlRig;
		});
		if (bThisRole)
		{
			SetActiveRole(Role);
			return;
		}
	}
}

int32 FAnimBenchToolkit::AddSecondRole(USkeletalMesh* Mesh, FName RoleName)
{
	if (!Sequence || Sequence->IsPaired() || !Sequencer.IsValid())
	{
		return INDEX_NONE;
	}
	const FScopedTransaction Transaction(LOCTEXT("AddSecondCharacter", "Add Second Character"));
	Sequence->Modify();
	FAnimBenchRole& NewRole = Sequence->OtherRoles.AddDefaulted_GetRef();
	NewRole.PreviewMesh = Mesh ? TSoftObjectPtr<USkeletalMesh>(Mesh) : Sequence->PreviewMesh;
	if (!RoleName.IsNone() && Sequence->FindRoleByName(RoleName) == INDEX_NONE)
	{
		NewRole.RoleName = RoleName;
	}
	if (Sequence->FirstRoleName.IsNone())
	{
		Sequence->FirstRoleName = TEXT("Attacker");
	}
	const int32 Role = Sequence->GetNumRoles() - 1;

	// The first character's clips play their root travel now, like the second's (see ApplyClipPlacement).
	{
		TGuardValue<int32> Guard(ActiveRole, 0);
		ApplyRolePlacement();
	}
	{
		TGuardValue<int32> Guard(ActiveRole, Role);
		SetupCharacter();
		ApplyRolePlacement();
	}
	NameRoleBindings();
	SyncCharacterWithAsset();
	if (DetailsView.IsValid())
	{
		DetailsView->ForceRefresh();
	}
	FrameCharacter();
	return Role;
}

bool FAnimBenchToolkit::RemoveSecondRole()
{
	if (!Sequence || !Sequence->IsPaired() || !Sequencer.IsValid())
	{
		return false;
	}
	const int32 Role = Sequence->GetNumRoles() - 1;
	const FScopedTransaction Transaction(LOCTEXT("RemoveSecondCharacter", "Remove Second Character"));
	Sequence->Modify();
	UMovieScene* MovieScene = Sequence->GetMovieScene();
	MovieScene->Modify();
	{
		TGuardValue<int32> Guard(ActiveRole, Role);
		RemoveRigTracks();
		const FGuid Binding = RoleBinding();
		if (Binding.IsValid())
		{
			MovieScene->RemovePossessable(Binding);
		}
		Sequence->SetPreviewCharacter(Role, nullptr);
		if (AActor* Character = RoleCharacter())
		{
			Character->Destroy();
		}
		RoleCharacterSlot().Reset();
	}
	Sequence->OtherRoles.RemoveAt(Role - 1);
	PreviewCharacters.SetNum(Sequence->GetNumRoles());
	ActiveRole = 0;
	{
		TGuardValue<int32> Guard(ActiveRole, 0);
		ApplyRolePlacement(); // one character again: its clips lose their offset
	}
	NameRoleBindings();
	Sequencer->RestorePreAnimatedState();
	Sequencer->GetEvaluationState()->ClearObjectCaches(*Sequencer);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	ListenToRigSelection();
	if (DetailsView.IsValid())
	{
		DetailsView->ForceRefresh();
	}
	return true;
}

bool FAnimBenchToolkit::SetRolePlacement(int32 Role, const FVector& Location, float Yaw)
{
	if (!Sequence || Role <= 0 || !Sequence->IsValidRole(Role))
	{
		return false;
	}
	FAnimBenchRole& Data = Sequence->OtherRoles[Role - 1];
	const FTransform From = Data.GetPlacement();
	if (Data.StartLocation.Equals(Location, 1e-3) && FMath::IsNearlyEqual(Data.StartYaw, Yaw, 1e-3f))
	{
		return true;
	}
	const FScopedTransaction Transaction(LOCTEXT("SetRolePlacement", "Set Start Placement"));
	Sequence->Modify();
	Data.StartLocation = Location;
	Data.StartYaw = Yaw;
	TGuardValue<int32> Guard(ActiveRole, Role);
	ApplyRolePlacement(From);
	if (Sequencer.IsValid())
	{
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
	}
	return true;
}

bool FAnimBenchToolkit::SetRoleName(int32 Role, FName Name)
{
	if (!Sequence || !Sequence->IsValidRole(Role) || Name.IsNone())
	{
		return false;
	}
	const int32 Existing = Sequence->FindRoleByName(Name);
	if (Existing != INDEX_NONE && Existing != Role)
	{
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("SetRoleName", "Rename Character"));
	Sequence->Modify();
	(Role == 0 ? Sequence->FirstRoleName : Sequence->OtherRoles[Role - 1].RoleName) = Name;
	NameRoleBindings();
	if (Sequencer.IsValid())
	{
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	}
	return true;
}

void FAnimBenchToolkit::SetRoleEnableRootMotion(int32 Role, bool bEnable)
{
	if (!Sequence || !Sequence->IsValidRole(Role) || Sequence->GetRoleEnableRootMotion(Role) == bEnable)
	{
		return;
	}
	const FScopedTransaction Transaction(LOCTEXT("SetRoleRootMotion", "Set Enable Root Motion"));
	Sequence->Modify();
	(Role == 0 ? Sequence->ExportSettings.bEnableRootMotion : Sequence->OtherRoles[Role - 1].bEnableRootMotion) = bEnable;
}

//------------------------------------------------------------------------------------------------
// Match to Other Character (#34): a contact between the two characters
//------------------------------------------------------------------------------------------------

void FAnimBenchToolkit::EvaluateAllCharactersNow()
{
	if (Sequencer.IsValid())
	{
		Sequencer->ForceEvaluate();
	}
	for (int32 Role = 0; Role < PreviewCharacters.Num(); ++Role)
	{
		if (USkeletalMeshComponent* MeshComponent = GetRoleMeshComponent(Role))
		{
			// Without a tick function the animation (and the Control Rig in it) is evaluated right here, on this thread.
			MeshComponent->TickAnimation(0.f, false);
			MeshComponent->RefreshBoneTransforms();
		}
	}
}

bool FAnimBenchToolkit::MatchToOtherCharacter(FName Control, FName Target, bool bInMatchRotation, int32 StartFrame, int32 EndFrame, FText& OutMessage)
{
	if (!Sequence || !Sequence->IsPaired() || !Sequencer.IsValid())
	{
		OutMessage = LOCTEXT("MatchNoPair", "Match to Other Character needs a second character: Details > Character > Add Second Character.");
		return false;
	}
	const int32 OtherRole = ActiveRole == 0 ? 1 : 0;
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	UControlRig* OtherRig = WithRole(OtherRole, [this]()
	{
		UMovieSceneControlRigParameterSection* OtherSection = nullptr;
		return GetRigAndSection(OtherSection);
	});
	if (!ControlRig || !OtherRig || !Section)
	{
		OutMessage = LOCTEXT("MatchNoRig", "Both characters need their Control Rig track.");
		return false;
	}
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	URigHierarchy* OtherHierarchy = OtherRig->GetHierarchy();
	const bool bFKRig = ControlRig->IsA<UFKControlRig>();
	const bool bOtherFKRig = OtherRig->IsA<UFKControlRig>();
	const FText RoleName = FText::FromName(Sequence->GetRoleName(ActiveRole));
	const FText OtherName = FText::FromName(Sequence->GetRoleName(OtherRole));

	// The control to move: on the Basic FK rig a bone's name is taken for its control too.
	if (!Hierarchy->Find<FRigControlElement>(FRigElementKey(Control, ERigElementType::Control)) && bFKRig)
	{
		Control = UFKControlRig::GetControlName(Control, ERigElementType::Bone);
	}
	const FRigControlElement* ControlElement = Hierarchy->Find<FRigControlElement>(FRigElementKey(Control, ERigElementType::Control));
	if (!ControlElement || !AnimBenchToolkitPrivate::IsTransformControl(*ControlElement))
	{
		OutMessage = FText::Format(LOCTEXT("MatchNoControl", "{0} has no control called {1} that can be moved."), RoleName, FText::FromName(Control));
		return false;
	}
	const bool bTargetIsControl = OtherHierarchy->Find<FRigControlElement>(FRigElementKey(Target, ERigElementType::Control)) != nullptr;
	if (!bTargetIsControl && OtherHierarchy->GetIndex(FRigElementKey(Target, ERigElementType::Bone)) == INDEX_NONE)
	{
		OutMessage = FText::Format(LOCTEXT("MatchNoTarget", "{0} has no control or bone called {1}."), OtherName, FText::FromName(Target));
		return false;
	}

	// Where something is in the viewport: every mesh is at the origin, so a rig's global space is the world. A Basic FK rig control
	// stands for its bone (the control is drawn where the bone was before the animation underneath moved it).
	const auto WhereIs = [](URigHierarchy* InHierarchy, bool bInFKRig, FName Name, bool bIsControl) -> TOptional<FTransform>
	{
		FRigElementKey Key(Name, bIsControl ? ERigElementType::Control : ERigElementType::Bone);
		if (bIsControl && bInFKRig)
		{
			Key = FRigElementKey(UFKControlRig::GetControlTargetName(Name, ERigElementType::Bone), ERigElementType::Bone);
		}
		const int32 Index = InHierarchy->GetIndex(Key);
		return Index != INDEX_NONE ? TOptional<FTransform>(InHierarchy->GetGlobalTransform(Index)) : TOptional<FTransform>();
	};

	// The frames, in the timeline's display rate.
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	const FFrameRate TickResolution = MovieScene->GetTickResolution();
	const FFrameTime SavedTime = Sequencer->GetLocalTime().Time;
	if (StartFrame < 0)
	{
		StartFrame = EndFrame = GetCurrentFrame();
	}
	EndFrame = FMath::Max(EndFrame, StartFrame);

	const FScopedTransaction Transaction(LOCTEXT("MatchToOther", "Match to Other Character"));
	ControlRig->Modify();
	Section->Modify();
	FScopedSlowTask Progress(static_cast<float>(EndFrame - StartFrame + 1), LOCTEXT("Matching", "Match to Other Character"));
	Progress.MakeDialogDelayed(1.0f);
	bool bBent = false;
	double WorstMiss = 0.0;
	int32 WorstFrame = StartFrame;
	for (int32 Frame = StartFrame; Frame <= EndFrame; ++Frame)
	{
		Progress.EnterProgressFrame();
		const FFrameTime Time = FFrameRate::TransformTime(FFrameTime(Frame), DisplayRate, TickResolution);
		Sequencer->SetLocalTimeDirectly(Time, /*bEvaluate*/ false);
		EvaluateAllCharactersNow();
		const TOptional<FTransform> Goal = WhereIs(OtherHierarchy, bOtherFKRig, Target, bTargetIsControl);
		if (!Goal.IsSet())
		{
			continue;
		}
		// How far from the target it ended: what was keyed, evaluated again (an arm out of reach, an IK control of a limb in FK).
		ON_SCOPE_EXIT
		{
			Sequencer->SetLocalTimeDirectly(Time, /*bEvaluate*/ false);
			EvaluateAllCharactersNow();
			if (const TOptional<FTransform> Reached = WhereIs(Hierarchy, bFKRig, Control, /*bIsControl*/ true))
			{
				const double Miss = FVector::Dist(Reached->GetLocation(), Goal->GetLocation());
				if (Miss > WorstMiss)
				{
					WorstMiss = Miss;
					WorstFrame = Frame;
				}
			}
		};

		if (!bFKRig)
		{
			// A rig's control is put where the target is (an IK control takes its limb with it).
			const FTransform Current = Hierarchy->GetGlobalTransform(Hierarchy->GetIndex(FRigElementKey(Control, ERigElementType::Control)));
			const FTransform Wanted(bInMatchRotation ? Goal->GetRotation() : Current.GetRotation(), Goal->GetLocation(), Current.GetScale3D());
			KeyRigOutput(*ControlRig, { Control }, { { Control, Wanted } });
			continue;
		}

		// The Basic FK rig: the root and the pelvis (a child of the root) move to the target. Any other bone is reached by bending the two
		// bones above it, in the plane they bend in now (an arm for a hand, a leg for a foot), and keeps its own turn unless asked.
		const FRigElementKey Bone(UFKControlRig::GetControlTargetName(Control, ERigElementType::Bone), ERigElementType::Bone);
		const FRigElementKey Parent = Hierarchy->GetFirstParent(Bone);
		const FRigElementKey GrandParent = Parent.IsValid() ? Hierarchy->GetFirstParent(Parent) : FRigElementKey();
		const FName ParentControl = Parent.IsValid() ? UFKControlRig::GetControlName(Parent.Name, ERigElementType::Bone) : NAME_None;
		const FName GrandParentControl = GrandParent.IsValid() ? UFKControlRig::GetControlName(GrandParent.Name, ERigElementType::Bone) : NAME_None;
		const bool bBend = GrandParent.IsValid() && Hierarchy->GetFirstParent(GrandParent).IsValid()
			&& Hierarchy->Find<FRigControlElement>(FRigElementKey(ParentControl, ERigElementType::Control))
			&& Hierarchy->Find<FRigControlElement>(FRigElementKey(GrandParentControl, ERigElementType::Control));
		const FTransform End = Hierarchy->GetGlobalTransform(Bone);
		const FTransform EndWanted(bInMatchRotation ? Goal->GetRotation() : End.GetRotation(), Goal->GetLocation(), End.GetScale3D());
		if (!bBend)
		{
			const FTransform ParentGlobal = Parent.IsValid() ? Hierarchy->GetGlobalTransform(Parent) : FTransform::Identity;
			KeyRigOutput(*ControlRig, { Control }, { { Control, EndWanted.GetRelativeTransform(ParentGlobal) } });
			continue;
		}
		FTransform Upper = Hierarchy->GetGlobalTransform(GrandParent);
		FTransform Lower = Hierarchy->GetGlobalTransform(Parent);
		FTransform Tip = End;
		AnimationCore::SolveTwoBoneIK(Upper, Lower, Tip, Lower.GetLocation(), Goal->GetLocation(), /*bAllowStretching*/ false, 1.0, 1.0);
		Tip.SetRotation(EndWanted.GetRotation());
		const FTransform AboveUpper = Hierarchy->GetGlobalTransform(Hierarchy->GetFirstParent(GrandParent));
		KeyRigOutput(*ControlRig, { GrandParentControl, ParentControl, Control }, {
			{ GrandParentControl, Upper.GetRelativeTransform(AboveUpper) },
			{ ParentControl, Lower.GetRelativeTransform(Upper) },
			{ Control, Tip.GetRelativeTransform(Lower) } });
		bBent = true;
	}
	Sequencer->SetLocalTimeDirectly(SavedTime);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);

	const FText Frames = StartFrame == EndFrame ? FText::Format(LOCTEXT("MatchAtFrame", "at frame {0}"), StartFrame)
		: FText::Format(LOCTEXT("MatchOverFrames", "on frames {0} to {1}"), StartFrame, EndFrame);
	OutMessage = FText::Format(LOCTEXT("MatchDone", "{0}'s {1} matched to {2}'s {3} {4}{5}."), RoleName, FText::FromName(Control), OtherName,
		FText::FromName(Target), Frames, bBent ? LOCTEXT("MatchBent", " (the two bones above it bend to reach)") : FText::GetEmpty());
	if (WorstMiss > 1.0)
	{
		FNumberFormattingOptions OneDecimal;
		OneDecimal.SetMaximumFractionalDigits(1);
		const FText Why = bFKRig
			? LOCTEXT("MatchOutOfReach", "it is out of reach: the limb is stretched as far as it goes (move the characters closer, or move the body too)")
			: LOCTEXT("MatchDidNotMove", "the control did not get there. If it is the IK control of a limb that is in FK (CR_Mannequin_Body's arms are, by default), key the limb's switch to IK first (arm_r_fk_ik_switch)");
		OutMessage = FText::Format(LOCTEXT("MatchMissed", "{0} It is still {1} cm away (frame {2}): {3}."), OutMessage, FText::AsNumber(WorstMiss, &OneDecimal), WorstFrame, Why);
	}
	return true;
}

void FAnimBenchToolkit::MatchSelectedToOtherCharacter(bool bOverSelectionRange)
{
	using namespace AnimBenchToolkitPrivate;
	if (!Sequence || !Sequence->IsPaired() || !Sequencer.IsValid())
	{
		ShowToast(LOCTEXT("MatchNoPair", "Match to Other Character needs a second character: Details > Character > Add Second Character."), false);
		return;
	}
	const int32 OtherRole = ActiveRole == 0 ? 1 : 0;
	const auto SelectedOf = [this](int32 Role)
	{
		return WithRole(Role, [this]()
		{
			UMovieSceneControlRigParameterSection* Section = nullptr;
			const UControlRig* ControlRig = GetRigAndSection(Section);
			TArray<FRigElementKey> Selected = ControlRig ? ControlRig->GetHierarchy()->GetSelectedKeys(ERigElementType::Control) : TArray<FRigElementKey>();
			// Only controls that place something: selecting an IK control on CR_Mannequin_Body also selects the channels on it
			// (stretch switch, softness).
			Selected.RemoveAll([ControlRig](const FRigElementKey& Key)
			{
				const FRigControlElement* Control = ControlRig->GetHierarchy()->Find<FRigControlElement>(Key);
				return !Control || !AnimBenchToolkitPrivate::IsTransformControl(*Control);
			});
			return Selected;
		});
	};
	const TArray<FRigElementKey> Moving = SelectedOf(ActiveRole);
	const TArray<FRigElementKey> Targets = SelectedOf(OtherRole);
	if (Moving.Num() != 1 || Targets.Num() != 1)
	{
		ShowToast(FText::Format(LOCTEXT("MatchSelect",
			"Select one control on each character: first the one to reach ({1}'s hand, say), then Ctrl+click the one to move. The control clicked last moves; its character is the active one ({0} now)."),
			FText::FromName(Sequence->GetRoleName(ActiveRole)), FText::FromName(Sequence->GetRoleName(OtherRole))), false);
		return;
	}

	int32 Start = -1, End = -1;
	if (bOverSelectionRange)
	{
		const TRange<FFrameNumber> Range = Sequencer->GetSelectionRange();
		if (Range.IsEmpty() || !Range.GetLowerBound().IsClosed() || !Range.GetUpperBound().IsClosed())
		{
			ShowToast(LOCTEXT("MatchNoRange", "Set a selection range first: in the timeline, put the playhead on the first frame and press I, then on the last frame and press O."), false);
			return;
		}
		const UMovieScene* MovieScene = Sequence->GetMovieScene();
		Start = FFrameRate::TransformTime(FFrameTime(Range.GetLowerBoundValue()), MovieScene->GetTickResolution(), MovieScene->GetDisplayRate()).RoundToFrame().Value;
		End = FFrameRate::TransformTime(FFrameTime(Range.GetUpperBoundValue()), MovieScene->GetTickResolution(), MovieScene->GetDisplayRate()).RoundToFrame().Value;
	}

	FText Message;
	const bool bDone = MatchToOtherCharacter(Moving[0].Name, Targets[0].Name, bMatchRotation, Start, End, Message);
	ShowToast(Message, bDone);
}

TSharedRef<SWidget> FAnimBenchToolkit::MakeMatchMenu()
{
	FMenuBuilder MenuBuilder(/*bShouldCloseWindowAfterMenuSelection*/ true, nullptr);
	MenuBuilder.BeginSection("Match", LOCTEXT("MatchSection", "Match to Other Character"));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("MatchRotation", "Match Rotation Too"),
		LOCTEXT("MatchRotationTooltip", "Also turn the control the way the other character's control is turned. Off: only its location is matched, it keeps its own turn."),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateSPLambda(this, [this]() { bMatchRotation = !bMatchRotation; }),
			FCanExecuteAction(),
			FIsActionChecked::CreateSPLambda(this, [this]() { return bMatchRotation; })),
		NAME_None,
		EUserInterfaceActionType::ToggleButton);
	MenuBuilder.AddMenuEntry(
		LOCTEXT("MatchOverRange", "Keep Matched Over the Selection Range"),
		LOCTEXT("MatchOverRangeTooltip", "Match on every frame of the timeline's selection range (set it with I and O), so the contact holds while both characters move: a hand stays on a shoulder."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Snap"),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { MatchSelectedToOtherCharacter(/*bOverSelectionRange*/ true); })));
	MenuBuilder.EndSection();
	return MenuBuilder.MakeWidget();
}

//------------------------------------------------------------------------------------------------
// Setup
//------------------------------------------------------------------------------------------------

void FAnimBenchToolkit::Initialize(const EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& InitToolkitHost, UAnimBenchSequence* InSequence)
{
	Sequence = InSequence;

	// The Control Rig edit mode and the Control Rig track editor are loaded on demand by the engine; make sure they exist first.
	FModuleManager::Get().LoadModuleChecked(TEXT("ControlRigEditor"));
	FModuleManager::Get().LoadModuleChecked(TEXT("Sequencer"));

	// The preview world and the editor mode manager have to exist before the tabs are created.
	PreviewScene = MakeShared<FAnimBenchPreviewScene>(FPreviewScene::ConstructionValues().AllowAudioPlayback(false).ShouldSimulatePhysics(false).ForceUseMovementComponentInNonGameWorld(true));
	ApplyFloorHeight();
	CreateEditorModeManager();

	CreateDetailsView();

	// Left: the viewport over the timeline. Right: Details (with the Preview Scene Settings tab beside it, closed) over the Pose Library
	// and the Control Groups, which share a tab well.
	const TSharedRef<FTabManager::FLayout> Layout = FTabManager::NewLayout("AnimBench_Layout_v4")
		->AddArea
		(
			FTabManager::NewPrimaryArea()
			->SetOrientation(Orient_Horizontal)
			->Split
			(
				FTabManager::NewSplitter()
				->SetOrientation(Orient_Vertical)
				->SetSizeCoefficient(0.76f)
				->Split
				(
					FTabManager::NewStack()
					->SetSizeCoefficient(0.62f)
					->SetHideTabWell(true)
					->AddTab(ViewportTabId, ETabState::OpenedTab)
				)
				->Split
				(
					FTabManager::NewStack()
					->SetSizeCoefficient(0.38f)
					->SetHideTabWell(true)
					->AddTab(TimelineTabId, ETabState::OpenedTab)
				)
			)
			->Split
			(
				FTabManager::NewSplitter()
				->SetOrientation(Orient_Vertical)
				->SetSizeCoefficient(0.24f)
				->Split
				(
					FTabManager::NewStack()
					->SetSizeCoefficient(0.55f)
					->AddTab(DetailsTabId, ETabState::OpenedTab)
					->AddTab(PreviewSettingsTabId, ETabState::ClosedTab)
					->SetForegroundTab(DetailsTabId)
				)
				->Split
				(
					FTabManager::NewStack()
					->SetSizeCoefficient(0.45f)
					->AddTab(PoseLibraryTabId, ETabState::OpenedTab)
					->AddTab(ControlGroupsTabId, ETabState::OpenedTab)
					->SetForegroundTab(PoseLibraryTabId)
				)
			)
		);

	const bool bCreateDefaultStandaloneMenu = true;
	const bool bCreateDefaultToolbar = true;
	FAssetEditorToolkit::InitAssetEditor(Mode, InitToolkitHost, AnimBenchToolkitPrivate::AppIdentifier, Layout, bCreateDefaultStandaloneMenu, bCreateDefaultToolbar, Sequence);

	// The tween slider is Epic's (TweeningUtilsEditor registers its commands when it loads).
	FModuleManager::Get().LoadModuleChecked(TEXT("TweeningUtilsEditor"));
	Tween = MakeUnique<FAnimBenchTween>(*this, GetToolkitCommands());

	ExtendToolbar();
	RegenerateMenusAndToolbars();

	// The Sequencer needs the toolkit host (for the edit mode manager), so it is created once the host exists.
	CreateSequencer();
	SetupAllCharacters();

	// Onion skin and trajectories, drawn by the viewport.
	ViewAids = MakeUnique<FAnimBenchViewAids>(*this);
	PreviewAttachments = MakeUnique<FAnimBenchPreviewAttachments>(*this);
	if (ViewportWidget.IsValid())
	{
		ViewportWidget->GetAnimBenchViewportClient()->ExtraDraw = [this](const FSceneView* View, FPrimitiveDrawInterface* PDI)
		{
			if (ViewAids)
			{
				ViewAids->Draw(View, PDI);
			}
		};
		ViewportWidget->GetAnimBenchViewportClient()->GetPreviewMesh = [this]() { return GetPreviewMeshComponent(); };
		ViewportWidget->GetAnimBenchViewportClient()->OnGizmoDragEnded = [this]() { OnGizmoDragEnded(); };
	}

	if (UTransBuffer* TransBuffer = GEditor ? Cast<UTransBuffer>(GEditor->Trans) : nullptr)
	{
		BeforeUndoRedoHandle = TransBuffer->OnBeforeRedoUndo().AddSP(this, &FAnimBenchToolkit::OnBeforeUndoRedo);
	}
}

void FAnimBenchToolkit::CreateEditorModeManager()
{
	// An asset editor mode manager that knows about our preview scene, so edit modes see the preview world instead of a level.
	const TSharedRef<FAssetEditorModeManager> ModeManager = MakeShared<FAssetEditorModeManager>();
	ModeManager->SetPreviewScene(PreviewScene.Get());
	EditorModeManager = ModeManager;
}

void FAnimBenchToolkit::CreateDetailsView()
{
	FPropertyEditorModule& PropertyModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");

	FDetailsViewArgs Args;
	Args.bHideSelectionTip = true;
	Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;

	DetailsView = PropertyModule.CreateDetailView(Args);

	// The character rows go through this toolkit, so changing the mesh or the rig rebuilds the track in one undoable step.
	const TWeakPtr<FAnimBenchToolkit> WeakToolkit = StaticCastSharedRef<FAnimBenchToolkit>(AsShared());
	DetailsView->RegisterInstancedCustomPropertyLayout(UAnimBenchSequence::StaticClass(), FOnGetDetailCustomizationInstance::CreateLambda([WeakToolkit]()
	{
		return MakeShared<FAnimBenchSequenceDetails>(WeakToolkit);
	}));
	DetailsView->SetObject(Sequence);
}

void FAnimBenchToolkit::CreateSequencer()
{
	// The default outliner width leaves no room for track names next to the lock/mute columns. Widen it, unless the user has already resized it.
	const TCHAR* const SequencerSettingsName = TEXT("AnimBenchSequenceEditor");
	if (USequencerSettings* SequencerSettings = USequencerSettingsContainer::GetOrCreate<USequencerSettings>(SequencerSettingsName))
	{
		const float DefaultOutlinerWidth = 250.0f;
		if (FMath::IsNearlyEqual(SequencerSettings->GetTreeViewWidth(), DefaultOutlinerWidth))
		{
			SequencerSettings->SetTreeViewWidth(380.0f);
		}

		// The playback range is the export range, so it has to stay what the user set. With this on (Sequencer's default) the range
		// follows the keys instead: keys on frames 0 to 30 shrink a 60 frame range to 30, a stray key far out makes a huge export.
		SequencerSettings->SetKeepPlayRangeInSectionBounds(false);
	}

	FSequencerInitParams Params;
	Params.RootSequence = Sequence;
	Params.bEditWithinLevelEditor = false;
	Params.ToolkitHost = GetToolkitHost();
	Params.PlaybackContext.Bind(this, &FAnimBenchToolkit::GetPlaybackContext);
	Params.HostCapabilities.bSupportsCurveEditor = true;
	Params.HostCapabilities.bSupportsSidebar = true;
	Params.ViewParams.UniqueName = SequencerSettingsName;
	Params.ViewParams.ScrubberStyle = ESequencerScrubberStyle::FrameBlock;

	ISequencerModule& SequencerModule = FModuleManager::LoadModuleChecked<ISequencerModule>("Sequencer");
	Sequencer = SequencerModule.CreateSequencer(Params);
	Sequencer->SetPlaybackStatus(EMovieScenePlayerStatus::Stopped);

	// Moving a control in the viewport keys it right away.
	Sequencer->SetAutoChangeMode(EAutoChangeMode::AutoKey);

	if (TimelineBox.IsValid())
	{
		TimelineBox->SetContent(Sequencer->GetSequencerWidget());
	}
}

void FAnimBenchToolkit::SetupCharacter()
{
	if (!Sequence || !Sequencer.IsValid())
	{
		return;
	}

	AActor* Character = RoleCharacter();
	if (!Character)
	{
		Character = SpawnPreviewCharacter();
	}
	if (!Character)
	{
		return;
	}

	UMovieScene* MovieScene = Sequence->GetMovieScene();
	if (!RoleBinding().IsValid() || !MovieScene->FindPossessable(RoleBinding()))
	{
		Sequence->Modify();
		const FString Name = Sequence->IsPaired() ? Sequence->GetRoleName(ActiveRole).ToString() : FString(TEXT("Character"));
		RoleBinding() = MovieScene->AddPossessable(Name, Character->GetClass());
	}

	// Rebind the live character to the saved binding and let Sequencer re-resolve it.
	Sequence->SetPreviewCharacter(ActiveRole, Character);
	Sequencer->GetEvaluationState()->ClearObjectCaches(*Sequencer);

	const TArray<UMovieSceneTrack*> RigTracks = MovieScene->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding());
	if (RigTracks.IsEmpty())
	{
		AddControlRigTrack();
	}
	else
	{
		EnsureRigTrackIsValid(Cast<UMovieSceneControlRigParameterTrack>(RigTracks[0]));
		// Picks up helper patterns changed in Project Settings, and a Show Helper Controls set from Python while the tab was closed.
		for (UMovieSceneTrack* Track : MovieScene->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding()))
		{
			ApplyHelperControlMask(Cast<UMovieSceneControlRigParameterTrack>(Track));
		}
	}

	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	ActivateControlRigEditMode();
	if (ActiveRole == 0)
	{
		ApplyStartCamera();
	}
}

void FAnimBenchToolkit::SetupAllCharacters()
{
	for (int32 Role = 0; Sequence && Role < Sequence->GetNumRoles(); ++Role)
	{
		TGuardValue<int32> Guard(ActiveRole, Role);
		SetupCharacter();
	}
	if (Sequence && Sequence->IsPaired())
	{
		NameRoleBindings();
		FrameCharacter();
	}
}

AActor* FAnimBenchToolkit::SpawnPreviewCharacter()
{
	USkeletalMesh* Mesh = RoleMesh().LoadSynchronous();
	if (!Mesh)
	{
		// The viewport says so too (GetViewportMessage). No mesh yet is the normal state of a new asset; a mesh that does not load is not.
		if (RoleMesh().IsNull())
		{
			UE_LOG(LogAnimBench, Log, TEXT("%s has no Preview Mesh yet. Pick one in the Details panel."), *GetNameSafe(Sequence));
		}
		else
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: the Preview Mesh %s could not be loaded. Pick another one in the Details panel."), *GetNameSafe(Sequence), *RoleMesh().ToString());
		}
		return nullptr;
	}

	UWorld* World = PreviewScene->GetWorld();
	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ASkeletalMeshActor* Character = World->SpawnActor<AAnimBenchPreviewCharacter>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (!Character)
	{
		return nullptr;
	}

	USkeletalMeshComponent* MeshComponent = Character->GetSkeletalMeshComponent();
	MeshComponent->SetSkeletalMeshAsset(Mesh);
	MeshComponent->SetUpdateAnimationInEditor(true);
	MeshComponent->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	RoleCharacterSlot() = Character;
	return Character;
}

USkeletalMeshComponent* FAnimBenchToolkit::GetPreviewMeshComponent() const
{
	const ASkeletalMeshActor* Character = Cast<ASkeletalMeshActor>(RoleCharacter());
	return Character ? Character->GetSkeletalMeshComponent() : nullptr;
}

FText FAnimBenchToolkit::GetViewportMessage() const
{
	// The first character's: the second one is only added once there is a first.
	if (GetRoleMeshComponent(0) || !Sequence)
	{
		return FText::GetEmpty();
	}
	if (Sequence->PreviewMesh.IsNull())
	{
		return LOCTEXT("NoMesh", "No character yet.\nPick a Preview Mesh in the Details panel to start.");
	}
	return FText::Format(LOCTEXT("MeshMissing", "The Preview Mesh could not be loaded:\n{0}\nPick another one in the Details panel."),
		FText::FromString(Sequence->PreviewMesh.ToString()));
}

//------------------------------------------------------------------------------------------------
// Control Rig track
//------------------------------------------------------------------------------------------------

void FAnimBenchToolkit::AddControlRigTrack(bool bAskIfRigDoesNotFit, bool bSkipFitCheck)
{
	using namespace AnimBenchToolkitPrivate;

	USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	if (!MeshComponent || !Sequence->GetMovieScene())
	{
		return;
	}

	if (RoleRig().IsValid())
	{
		// Forced: without it nothing is loaded while the editor is busy loading in the background (it returns nothing instead).
		const FControlRigAssetStrongReference Rig = RoleRig().LoadStrongReference(/*bForceLoad*/ true);
		const FText RigName = AnimBenchRigs::GetRigDisplayName(RoleRig());
		const FText MeshName = FText::FromString(GetNameSafe(MeshComponent->GetSkeletalMeshAsset()));

		FText WhyNot;
		ERigBuildResult Result = ERigBuildResult::Failed;
		bool bUserChoseFK = false;
		if (!Rig.IsValid())
		{
			WhyNot = FText::Format(LOCTEXT("RigNotLoaded", "{0} could not be loaded."), FText::FromString(RoleRig().ToSoftObjectPath().ToString()));
		}
		else if (Rig.IsRigModule())
		{
			WhyNot = LOCTEXT("RigModule", "It is a rig module (a part for building modular rigs), not a rig to pose with.");
		}
		else if (!SupportsBackwardsSolve(Rig))
		{
			WhyNot = LOCTEXT("NoBackwardsSolve", "It has no Backwards Solve event, so it cannot be used as a layer.");
		}
		else
		{
			Result = BuildRigTrack(Rig, *MeshComponent, /*bCheckFit*/ !bSkipFitCheck, WhyNot);
			if (Result == ERigBuildResult::DoesNotFit && bAskIfRigDoesNotFit)
			{
				const FText Question = FText::Format(
					LOCTEXT("UseRigAnyway", "{0} may not fit {1}. {2}\n\nUse it anyway? Its controls for bones the mesh does not have will do nothing.\n\nChoose No to use the basic FK rig, which works on any skeleton."),
					RigName, MeshName, WhyNot);
				if (FMessageDialog::Open(EAppMsgType::YesNo, Question, LOCTEXT("UseRigAnywayTitle", "Control Rig does not fit")) == EAppReturnType::Yes)
				{
					Result = BuildRigTrack(Rig, *MeshComponent, /*bCheckFit*/ false, WhyNot);
				}
				else
				{
					bUserChoseFK = true;
				}
			}
		}

		if (Result == ERigBuildResult::Built)
		{
			return;
		}

		if (!bUserChoseFK)
		{
			// The rig cannot be used here. The FK rig works on any skeleton, so use that and say so.
			const FText Message = FText::Format(LOCTEXT("RigFallback", "{0} cannot be used for {1}. {2} The basic FK rig is used instead."), RigName, MeshName, WhyNot);
			UE_LOG(LogAnimBench, Warning, TEXT("%s"), *Message.ToString());
			ShowToast(Message, false);
		}

		// Empty means the FK rig, so the Details panel shows what is really used.
		Sequence->Modify();
		RoleRig() = FControlRigAssetSoftReference();
	}

	FText Ignored;
	BuildRigTrack(FControlRigAssetStrongReference(TSubclassOf<UControlRig>(UFKControlRig::StaticClass())), *MeshComponent, /*bCheckFit*/ false, Ignored);
}

FAnimBenchToolkit::ERigBuildResult FAnimBenchToolkit::BuildRigTrack(const FControlRigAssetStrongReference& Rig, USkeletalMeshComponent& MeshComponent, bool bCheckFit, FText& OutWhyNot)
{
	using namespace AnimBenchToolkitPrivate;

	UMovieScene* MovieScene = Sequence->GetMovieScene();
	USkeletalMesh* Mesh = MeshComponent.GetSkeletalMeshAsset();

	UMovieSceneControlRigParameterTrack* Track = Cast<UMovieSceneControlRigParameterTrack>(MovieScene->AddTrack(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding()));
	if (!Track)
	{
		OutWhyNot = LOCTEXT("RigTrackFailed", "The track could not be created.");
		return ERigBuildResult::Failed;
	}

	const FString RigName = GetRigName(Rig);
	UControlRig* ControlRig = Rig.CreateInstance(Track, FName(*RigName), RF_Transactional);
	if (!ControlRig)
	{
		MovieScene->RemoveTrack(*Track);
		OutWhyNot = LOCTEXT("RigInstanceFailed", "The rig could not be created.");
		return ERigBuildResult::Failed;
	}

	ControlRig->Modify();
	if (UFKControlRig* FKRig = Cast<UFKControlRig>(ControlRig))
	{
		FKRig->SetApplyMode(EControlRigFKRigExecuteMode::Additive);
	}
	else
	{
		ControlRig->SetIsAdditive(true);
	}

	// The bound mesh must be known before the rig initializes, so nodes that import the skeleton can find it.
	ControlRig->SetObjectBinding(MakeShared<FControlRigObjectBinding>());
	ControlRig->GetObjectBinding()->BindToObject(&MeshComponent);
	ControlRig->GetDataSourceRegistry()->RegisterDataSource(UControlRig::OwnerComponent, &MeshComponent);
	ControlRig->Initialize();
	ControlRig->Evaluate_AnyThread();

	if (bCheckFit && Mesh && !RigFitsMesh(*ControlRig, *Mesh, OutWhyNot))
	{
		ControlRig->GetObjectBinding()->UnbindFromObject();
		MovieScene->RemoveTrack(*Track);
		return ERigBuildResult::DoesNotFit;
	}

	Track->Modify();
	UMovieSceneSection* Section = Track->CreateControlRigSection(0, ControlRig, true);
	Section->Modify();
	Track->SetTrackName(FName(*RigName));
	Track->SetDisplayName(FText::FromString(RigName + TEXT(" (Layered)")));
	Track->SetColorTint(UMovieSceneControlRigParameterTrack::LayeredRigTrackColor);
	ApplyHelperControlMask(Track);

	Sequence->Modify();
	RoleRigSkeleton() = Mesh ? Mesh->GetSkeleton() : nullptr;

	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
	Sequencer->ObjectImplicitlyAdded(ControlRig);
	Sequence->MarkPackageDirty();
	return ERigBuildResult::Built;
}

void FAnimBenchToolkit::RemoveRigTracks()
{
	UMovieScene* MovieScene = Sequence->GetMovieScene();
	FControlRigEditMode* EditMode = static_cast<FControlRigEditMode*>(GetEditorModeManager().GetActiveMode(FControlRigEditMode::ModeName));

	for (UMovieSceneTrack* Track : MovieScene->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding()))
	{
		UControlRig* ControlRig = Cast<UMovieSceneControlRigParameterTrack>(Track)->GetControlRig();
		if (ControlRig && EditMode)
		{
			EditMode->RemoveControlRig(ControlRig);
		}
		if (ControlRig && ControlRig->GetObjectBinding().IsValid())
		{
			ControlRig->GetObjectBinding()->UnbindFromObject();
		}
		MovieScene->RemoveTrack(*Track);
	}

	Sequence->Modify();
	RoleRigSkeleton() = nullptr;
}

void FAnimBenchToolkit::RebuildRigTrack(bool bAskIfRigDoesNotFit, bool bSkipFitCheck)
{
	RemoveRigTracks();
	Sequencer->GetEvaluationState()->ClearObjectCaches(*Sequencer);
	AddControlRigTrack(bAskIfRigDoesNotFit, bSkipFitCheck);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	ActivateControlRigEditMode();
	// A new rig has no keys, so a placed character without clips needs its placement keyed again.
	ApplyRolePlacement();
}

bool FAnimBenchToolkit::HasRigTrack() const
{
	return !Sequence->GetMovieScene()->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding()).IsEmpty();
}

bool FAnimBenchToolkit::RigTrackHasKeys() const
{
	for (const UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding()))
	{
		for (const UMovieSceneSection* Section : Track->GetAllSections())
		{
			if (Section && AnimBenchToolkitPrivate::SectionHasKeys(Section))
			{
				return true;
			}
		}
	}
	return false;
}

FControlRigAssetSoftReference FAnimBenchToolkit::GetCurrentRig() const
{
	for (const UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding()))
	{
		const UControlRig* ControlRig = Cast<UMovieSceneControlRigParameterTrack>(Track)->GetControlRig();
		if (ControlRig && !Cast<UFKControlRig>(ControlRig))
		{
			return FControlRigAssetSoftReference(ControlRig->GetAssetReference().Get());
		}
		return FControlRigAssetSoftReference();
	}
	return FControlRigAssetSoftReference();
}

void FAnimBenchToolkit::EnsureRigTrackIsValid(UMovieSceneControlRigParameterTrack* Track)
{
	using namespace AnimBenchToolkitPrivate;

	UControlRig* ControlRig = Track ? Track->GetControlRig() : nullptr;
	if (!ControlRig)
	{
		return;
	}

	USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	const USkeleton* RecordedSkeleton = RoleRigSkeleton().LoadSynchronous();
	const bool bFits = !RecordedSkeleton || !Mesh || RecordedSkeleton == Mesh->GetSkeleton();
	const bool bLayered = IsLayeredRig(ControlRig);

	if (bFits && bLayered)
	{
		if (!RecordedSkeleton && Mesh)
		{
			RoleRigSkeleton() = Mesh->GetSkeleton(); // an asset from before this was recorded: assume the rig was made for this mesh
		}
		return;
	}

	// Without keys there is nothing to lose, so build the track again for this mesh, as a layer.
	if (!RigTrackHasKeys())
	{
		RemoveRigTracks();
		AddControlRigTrack();
		ApplyRolePlacement();
		return;
	}

	const FText Message = !bFits
		? LOCTEXT("RigWrongSkeleton", "This asset's Control Rig track was built for a different skeleton than the Preview Mesh uses, and it has keys, so it was left alone. Delete the Control Rig track and reopen the asset to get a rig for this mesh (its keys are lost).")
		: LOCTEXT("RigNotLayered", "This asset's Control Rig track is not a layer, so an animation cannot be added under it. Delete the Control Rig track and reopen the asset to get a layered one (its keys are lost).");
	UE_LOG(LogAnimBench, Warning, TEXT("%s: %s"), *GetNameSafe(Sequence), *Message.ToString());
	ShowToast(Message, false);
}

bool FAnimBenchToolkit::ApplyHelperControlMask(UMovieSceneControlRigParameterTrack* Track)
{
	UFKControlRig* FKRig = Track ? Cast<UFKControlRig>(Track->GetControlRig()) : nullptr;
	URigHierarchy* Hierarchy = FKRig ? FKRig->GetHierarchy() : nullptr;
	if (!Hierarchy)
	{
		return false; // rigs made for a character have their own, designed controls
	}

	const UAnimBenchSettings* Settings = GetDefault<UAnimBenchSettings>();

	// Bones the mesh skins: a bone no vertex is weighted to (weapon, prop and attach bones) is a helper too, whatever its name.
	TSet<FName> SkinnedBones;
	if (Settings->bHideUnskinnedBones)
	{
		const USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
		const USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
		const FSkeletalMeshRenderData* RenderData = Mesh ? Mesh->GetResourceForRendering() : nullptr;
		if (RenderData && !RenderData->LODRenderData.IsEmpty())
		{
			const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
			for (const FSkelMeshRenderSection& RenderSection : RenderData->LODRenderData[0].RenderSections)
			{
				for (const FBoneIndexType BoneIndex : RenderSection.BoneMap)
				{
					if (RefSkeleton.IsValidIndex(BoneIndex))
					{
						SkinnedBones.Add(RefSkeleton.GetBoneName(BoneIndex));
					}
				}
			}
		}
	}
	int32 NumByName = 0;
	const auto IsHelper = [Settings, &SkinnedBones](const FName& BoneName)
	{
		// No skinning data at all (the mesh is not ready) must not hide every bone.
		return Settings->IsHelperBone(BoneName) || (!SkinnedBones.IsEmpty() && !SkinnedBones.Contains(BoneName));
	};

	TArray<FName> HelperControls;
	for (const FRigBoneElement* Bone : Hierarchy->GetBones())
	{
		if (!IsHelper(Bone->GetFName()))
		{
			continue;
		}
		bool bOnlyHelpersBelow = true;
		for (const FRigElementKey& Child : Hierarchy->GetChildren(Bone->GetKey(), /*bRecursive*/ true))
		{
			if (Child.Type == ERigElementType::Bone && !IsHelper(Child.Name))
			{
				bOnlyHelpersBelow = false;
				break;
			}
		}
		if (bOnlyHelpersBelow)
		{
			HelperControls.Add(UFKControlRig::GetControlName(Bone->GetFName(), ERigElementType::Bone));
			NumByName += Settings->IsHelperBone(Bone->GetFName()) ? 1 : 0;
			UE_LOG(LogAnimBench, Verbose, TEXT("Helper bone %s (%s)"), *Bone->GetFName().ToString(), Settings->IsHelperBone(Bone->GetFName()) ? TEXT("name") : TEXT("not skinned"));
		}
	}

	// Controls that are not helpers are left as they are, so masks set in Sequencer by hand are kept.
	const bool bShow = RoleShowHelpers();
	bool bChanged = false;
	for (UMovieSceneSection* BaseSection : Track->GetAllSections())
	{
		UMovieSceneControlRigParameterSection* Section = Cast<UMovieSceneControlRigParameterSection>(BaseSection);
		if (!Section)
		{
			continue;
		}
		const bool bNeedsChange = HelperControls.ContainsByPredicate([Section, bShow](const FName& Control) { return Section->GetControlNameMask(Control) != bShow; });
		if (!bNeedsChange)
		{
			continue;
		}
		Section->Modify();
		for (const FName& Control : HelperControls)
		{
			Section->SetControlNameMask(Control, bShow, /*bReconstructChannel*/ false);
		}
		Section->ReconstructChannelProxy();
		bChanged = true;
	}

	if (bChanged)
	{
		UE_LOG(LogAnimBench, Log, TEXT("%s: %d helper controls of the basic FK rig %s: %d by name, %d not skinned by the mesh (Project Settings > AnimBench > Basic FK Rig)."),
			*GetNameSafe(Sequence), HelperControls.Num(), bShow ? TEXT("shown") : TEXT("hidden"), NumByName, HelperControls.Num() - NumByName);
	}
	if (bChanged && !bShow)
	{
		for (const FName& Control : HelperControls)
		{
			if (FKRig->IsControlSelected(Control))
			{
				FKRig->SelectControl(Control, false); // a hidden control cannot stay selected
			}
		}
	}
	SyncFKControlsActiveWithMask(Track);
	return bChanged;
}

void FAnimBenchToolkit::SyncFKControlsActiveWithMask(UMovieSceneControlRigParameterTrack* Track)
{
	UFKControlRig* FKRig = Track ? Cast<UFKControlRig>(Track->GetControlRig()) : nullptr;
	URigHierarchy* Hierarchy = FKRig ? FKRig->GetHierarchy() : nullptr;
	const UMovieSceneControlRigParameterSection* Section = Track ? Cast<UMovieSceneControlRigParameterSection>(Track->GetSectionToKey()) : nullptr;
	if (!Hierarchy || !Section)
	{
		return;
	}

	TArray<FFKBoneCheckInfo> Checks;
	for (const FRigControlElement* Control : Hierarchy->GetControls())
	{
		FFKBoneCheckInfo& Check = Checks.AddDefaulted_GetRef();
		Check.BoneName = Control->GetFName();
		Check.BoneID = Hierarchy->GetIndex(Control->GetKey());
		Check.bActive = Section->GetControlNameMask(Control->GetFName());
	}
	FKRig->SetControlActive(Checks);
}

void FAnimBenchToolkit::SetShowHelperControls(bool bShow)
{
	if (!Sequence || RoleShowHelpers() == bShow)
	{
		return;
	}
	const FScopedTransaction Transaction(bShow ? LOCTEXT("ShowHelpers", "Show Helper Controls") : LOCTEXT("HideHelpers", "Hide Helper Controls"));
	Sequence->Modify();
	RoleShowHelpers() = bShow;
	for (UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding()))
	{
		ApplyHelperControlMask(Cast<UMovieSceneControlRigParameterTrack>(Track));
	}
	if (Sequencer.IsValid())
	{
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	}
}

TArray<UMovieSceneSection*> FAnimBenchToolkit::FindAnimationClipsNotFor(const USkeleton* Skeleton) const
{
	TArray<UMovieSceneSection*> Clips;
	for (UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneSkeletalAnimationTrack::StaticClass(), RoleBinding()))
	{
		for (UMovieSceneSection* Section : Track->GetAllSections())
		{
			const UMovieSceneSkeletalAnimationSection* Clip = Cast<UMovieSceneSkeletalAnimationSection>(Section);
			const UAnimSequenceBase* Animation = Clip ? Clip->Params.Animation.Get() : nullptr;
			if (!Animation)
			{
				continue;
			}
			const USkeleton* AnimSkeleton = Animation->GetSkeleton();
			const bool bPlays = Skeleton && AnimSkeleton && (AnimSkeleton == Skeleton || Skeleton->IsCompatibleForEditor(AnimSkeleton));
			if (!bPlays)
			{
				Clips.Add(Section);
			}
		}
	}
	return Clips;
}

void FAnimBenchToolkit::RemoveAnimationClips(const TArray<UMovieSceneSection*>& Clips)
{
	UMovieScene* MovieScene = Sequence->GetMovieScene();
	for (UMovieSceneSection* Clip : Clips)
	{
		UMovieSceneTrack* Track = Clip ? Clip->GetTypedOuter<UMovieSceneTrack>() : nullptr;
		if (!Track)
		{
			continue;
		}
		Track->Modify();
		Track->RemoveSection(*Clip);
		if (Track->GetAllSections().IsEmpty())
		{
			MovieScene->RemoveTrack(*Track);
		}
	}
}

bool FAnimBenchToolkit::ChangePreviewMesh(USkeletalMesh* NewMesh, bool bInteractive)
{
	if (!NewMesh)
	{
		return false;
	}

	USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	if (!MeshComponent)
	{
		// No character yet (a new asset without a mesh): build the whole thing.
		const FScopedTransaction Transaction(LOCTEXT("SetMeshTransaction", "Set Preview Mesh"));
		Sequence->Modify();
		RoleMesh() = NewMesh;
		SetupCharacter();
		ApplyRolePlacement();
		return (RoleCharacter() != nullptr);
	}

	const USkeletalMesh* OldMesh = MeshComponent->GetSkeletalMeshAsset();
	if (OldMesh == NewMesh)
	{
		return true;
	}

	const bool bSameSkeleton = OldMesh && OldMesh->GetSkeleton() == NewMesh->GetSkeleton();
	const TArray<UMovieSceneSection*> OldClips = bSameSkeleton ? TArray<UMovieSceneSection*>() : FindAnimationClipsNotFor(NewMesh->GetSkeleton());

	if (!bSameSkeleton && bInteractive)
	{
		TArray<FText> Lost;
		if (RigTrackHasKeys())
		{
			Lost.Add(LOCTEXT("LostRigKeys", "the keys on the Control Rig track"));
		}
		if (!OldClips.IsEmpty())
		{
			Lost.Add(FText::Format(LOCTEXT("LostClips", "{0} {0}|plural(one=animation clip,other=animation clips) made for the old skeleton"), OldClips.Num()));
		}
		if (!Lost.IsEmpty())
		{
			const FText Question = FText::Format(
				LOCTEXT("ChangeSkeletonQuestion", "{0} uses a different skeleton. The Control Rig track is rebuilt for it, so this is removed: {1}.\n\nYou can undo this. Switch anyway?"),
				FText::FromString(NewMesh->GetName()), FText::Join(LOCTEXT("And", " and "), Lost));
			if (FMessageDialog::Open(EAppMsgType::YesNo, Question, LOCTEXT("ChangeSkeletonTitle", "Change character")) != EAppReturnType::Yes)
			{
				return false;
			}
		}
	}

	const FScopedTransaction Transaction(LOCTEXT("ChangeMeshTransaction", "Change Preview Mesh"));
	Sequence->Modify();
	RoleMesh() = NewMesh;
	MeshComponent->SetSkeletalMeshAsset(NewMesh);

	if (!bSameSkeleton)
	{
		RemoveAnimationClips(OldClips);
		RebuildRigTrack(/*bAskIfRigDoesNotFit*/ bInteractive);
	}
	FrameCharacter();
	return true;
}

bool FAnimBenchToolkit::ChangeControlRig(const FControlRigAssetSoftReference& NewRig, bool bInteractive, bool bUseEvenIfItDoesNotFit)
{
	if (!(RoleCharacter() != nullptr))
	{
		// No character yet: remember the rig; it is built with the character.
		const FScopedTransaction Transaction(LOCTEXT("SetRigTransaction", "Set Control Rig"));
		Sequence->Modify();
		RoleRig() = NewRig;
		SetupCharacter();
		ApplyRolePlacement();
		return true;
	}

	if (HasRigTrack() && NewRig == GetCurrentRig())
	{
		return true;
	}

	if (bInteractive && RigTrackHasKeys())
	{
		const FText Question = LOCTEXT("ChangeRigQuestion", "A different Control Rig replaces the current Control Rig track, and its keys are removed.\n\nYou can undo this. Switch anyway?");
		if (FMessageDialog::Open(EAppMsgType::YesNo, Question, LOCTEXT("ChangeRigTitle", "Change Control Rig")) != EAppReturnType::Yes)
		{
			return false;
		}
	}

	const FScopedTransaction Transaction(LOCTEXT("ChangeRigTransaction", "Change Control Rig"));
	Sequence->Modify();
	RoleRig() = NewRig;
	RebuildRigTrack(/*bAskIfRigDoesNotFit*/ bInteractive, /*bSkipFitCheck*/ bUseEvenIfItDoesNotFit);
	return true;
}

UObject* FAnimBenchToolkit::CreateControlRigForCharacter()
{
	const USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh || !Mesh->GetSkeleton())
	{
		AnimBenchDialogs::Notify(LOCTEXT("CreateRigNoMesh", "Set a Preview Mesh first: the Control Rig is made for its skeleton."), false);
		return nullptr;
	}

	const FString ObjectPath = AnimBenchRigBuilder::AskForRigObjectPath(*Mesh->GetSkeleton());
	if (ObjectPath.IsEmpty())
	{
		return nullptr; // cancelled
	}

	// Rebuilding the rig this sequence already uses: the track picks up the new controls when the rig compiles, keeping keys on controls
	// whose names did not change.
	FAnimBenchRigBuildReport Report;
	FText Error;
	UObject* Rig = AnimBenchRigBuilder::CreateControlRig(*Mesh, ObjectPath, Report, Error);
	if (!Rig)
	{
		AnimBenchDialogs::Notify(Error, false);
		return nullptr;
	}

	const FControlRigAssetSoftReference Reference = AnimBenchRigBuilder::MakeRigReference(Rig);
	const bool bAlreadyUsed = HasRigTrack() && Reference == GetCurrentRig();
	const bool bUsed = bAlreadyUsed || ChangeControlRig(Reference, /*bInteractive*/ true);
	AnimBenchDialogs::Notify(bUsed
		? FText::Format(LOCTEXT("CreateRigDone", "{0} The character now uses it. Save it with File > Save All."), Report.Describe(Rig))
		: FText::Format(LOCTEXT("CreateRigNotUsed", "{0} The character still uses its old rig; pick the new one in Details > Control Rig. Save it with File > Save All."), Report.Describe(Rig)),
		true);
	return Rig;
}

//------------------------------------------------------------------------------------------------
// Undo
//------------------------------------------------------------------------------------------------

bool FAnimBenchToolkit::MatchesContext(const FTransactionContext& InContext, const TArray<TPair<UObject*, FTransactionObjectEvent>>& TransactionObjectContexts) const
{
	const UPackage* Package = Sequence ? Sequence->GetOutermost() : nullptr;
	for (const TPair<UObject*, FTransactionObjectEvent>& Entry : TransactionObjectContexts)
	{
		if (Entry.Key && Entry.Key->GetOutermost() == Package)
		{
			return true;
		}
	}
	return false;
}

void FAnimBenchToolkit::PostUndo(bool bSuccess)
{
	RestorePoseIfSectionsWereRemoved();
	SyncCharacterWithAsset();
}

void FAnimBenchToolkit::PostRedo(bool bSuccess)
{
	RestorePoseIfSectionsWereRemoved();
	SyncCharacterWithAsset();
}

TArray<UMovieSceneSection*> FAnimBenchToolkit::GetAllSections() const
{
	const UMovieScene* MovieScene = Sequence ? Sequence->GetMovieScene() : nullptr;
	return MovieScene ? MovieScene->GetAllSections() : TArray<UMovieSceneSection*>();
}

void FAnimBenchToolkit::OnBeforeUndoRedo(const FTransactionContext& Context)
{
	SectionsBeforeUndo.Reset();
	for (UMovieSceneSection* Section : GetAllSections())
	{
		SectionsBeforeUndo.Add(Section);
	}
}

void FAnimBenchToolkit::RestorePoseIfSectionsWereRemoved()
{
	const TArray<UMovieSceneSection*> Sections = GetAllSections();
	bool bRemoved = false;
	for (const TWeakObjectPtr<UMovieSceneSection>& Before : SectionsBeforeUndo)
	{
		if (!Before.IsValid() || !Sections.Contains(Before.Get()))
		{
			bRemoved = true;
			break;
		}
	}
	SectionsBeforeUndo.Reset();

	if (bRemoved && Sequencer.IsValid())
	{
		// What Sequencer does when it deletes a track: put back the pose from before Sequencer animated the character. The next
		// evaluation applies what is left.
		Sequencer->RestorePreAnimatedState();
	}
}

void FAnimBenchToolkit::SyncCharacterWithAsset()
{
	if (!Sequence || !Sequencer.IsValid())
	{
		return;
	}

	// The preview characters are not part of the asset, so undo does not touch them. Match them to the asset: a role can have come or
	// gone (Add Second Character undone or redone), and each role's mesh and rig tracks can have changed.
	FControlRigEditMode* EditMode = static_cast<FControlRigEditMode*>(GetEditorModeManager().GetActiveMode(FControlRigEditMode::ModeName));
	const int32 NumRoles = Sequence->GetNumRoles();
	const bool bRolesChanged = PreviewCharacters.Num() > NumRoles;
	for (int32 Role = NumRoles; Role < PreviewCharacters.Num(); ++Role)
	{
		if (AActor* Character = PreviewCharacters[Role].Get())
		{
			Character->Destroy();
		}
		Sequence->SetPreviewCharacter(Role, nullptr);
	}
	if (bRolesChanged)
	{
		PreviewCharacters.SetNum(NumRoles);
	}
	ActiveRole = FMath::Clamp(ActiveRole, 0, NumRoles - 1);

	// Every role's rigs first: a rig the edit mode holds that no track has any more stops driving its character.
	TArray<UControlRig*> TrackRigs;
	for (int32 Role = 0; Role < NumRoles; ++Role)
	{
		for (UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), Sequence->RoleBindingId(Role)))
		{
			if (UControlRig* ControlRig = Cast<UMovieSceneControlRigParameterTrack>(Track)->GetControlRig())
			{
				TrackRigs.Add(ControlRig);
			}
		}
	}
	if (EditMode)
	{
		for (UControlRig* ControlRig : EditMode->GetControlRigsArray(false))
		{
			if (!TrackRigs.Contains(ControlRig))
			{
				EditMode->RemoveControlRig(ControlRig);
				if (ControlRig->GetObjectBinding().IsValid())
				{
					ControlRig->GetObjectBinding()->UnbindFromObject();
				}
			}
		}
	}

	bool bNewCharacter = false;
	for (int32 Role = 0; Role < NumRoles; ++Role)
	{
		TGuardValue<int32> Guard(ActiveRole, Role);
		USkeletalMesh* Mesh = RoleMesh().LoadSynchronous();
		if (!Mesh)
		{
			// Back to before there was a character.
			if (AActor* Character = RoleCharacter())
			{
				Sequence->SetPreviewCharacter(Role, nullptr);
				Character->Destroy();
			}
			RoleCharacterSlot().Reset();
			continue;
		}

		USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
		if (!MeshComponent)
		{
			SetupCharacter();
			bNewCharacter = true;
			continue;
		}
		if (MeshComponent->GetSkeletalMeshAsset() != Mesh)
		{
			MeshComponent->SetSkeletalMeshAsset(Mesh);
		}

		// A rig whose track came back is bound to its character again.
		for (UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding()))
		{
			UControlRig* ControlRig = Cast<UMovieSceneControlRigParameterTrack>(Track)->GetControlRig();
			if (!ControlRig)
			{
				continue;
			}
			if (!ControlRig->GetObjectBinding().IsValid())
			{
				ControlRig->SetObjectBinding(MakeShared<FControlRigObjectBinding>());
			}
			if (ControlRig->GetObjectBinding()->GetBoundObject() != MeshComponent)
			{
				ControlRig->GetObjectBinding()->BindToObject(MeshComponent);
				ControlRig->GetDataSourceRegistry()->RegisterDataSource(UControlRig::OwnerComponent, MeshComponent);
				ControlRig->Initialize();
			}
			// Undo can change a section's control mask (Show Helper Controls); the FK rig's active flags are not part of the asset.
			SyncFKControlsActiveWithMask(Cast<UMovieSceneControlRigParameterTrack>(Track));
		}
		Sequence->SetPreviewCharacter(Role, RoleCharacter());
	}

	Sequencer->GetEvaluationState()->ClearObjectCaches(*Sequencer);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	ActivateControlRigEditMode();
	ListenToRigSelection();
	if ((bRolesChanged || bNewCharacter) && DetailsView.IsValid())
	{
		DetailsView->ForceRefresh();
	}
}

//------------------------------------------------------------------------------------------------
// Edit mode, camera
//------------------------------------------------------------------------------------------------

void FAnimBenchToolkit::ActivateControlRigEditMode()
{
	FEditorModeTools& Modes = GetEditorModeManager();
	if (!Modes.IsModeActive(FControlRigEditMode::ModeName))
	{
		Modes.ActivateMode(FControlRigEditMode::ModeName);
	}

	FControlRigEditMode* EditMode = static_cast<FControlRigEditMode*>(Modes.GetActiveMode(FControlRigEditMode::ModeName));
	if (!EditMode)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("The Control Rig edit mode could not be activated."));
		return;
	}
	if (!EditMode->GetToolkit().IsValid())
	{
		EditMode->Enter();
	}

	// Every character's rig: both characters of a pair are posed in one viewport.
	UMovieScene* MovieScene = Sequence->GetMovieScene();
	for (int32 Role = 0; Role < Sequence->GetNumRoles(); ++Role)
	{
		for (UMovieSceneTrack* Track : MovieScene->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), Sequence->RoleBindingId(Role)))
		{
			if (UControlRig* ControlRig = Cast<UMovieSceneControlRigParameterTrack>(Track)->GetControlRig())
			{
				EditMode->AddControlRigObject(ControlRig, Sequencer);
			}
		}
	}
	ListenToRigSelection();
}

void FAnimBenchToolkit::FrameCharacter()
{
	// Frames both characters of a pair.
	FBox Box(ForceInit);
	for (const TWeakObjectPtr<AActor>& Character : PreviewCharacters)
	{
		if (Character.IsValid())
		{
			// The mesh's bounds follow the pose (a placed character's root is moved, its actor is not).
			if (const USkeletalMeshComponent* Mesh = Cast<ASkeletalMeshActor>(Character.Get()) ? Cast<ASkeletalMeshActor>(Character.Get())->GetSkeletalMeshComponent() : nullptr)
			{
				Box += Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
			}
			else
			{
				Box += Character->GetComponentsBoundingBox(true);
			}
		}
	}
	if (Box.IsValid && ViewportWidget.IsValid())
	{
		ViewportWidget->GetAnimBenchViewportClient()->FrameBounds(FBoxSphereBounds(Box));
	}
}

void FAnimBenchToolkit::ApplyStartCamera()
{
	const TSharedPtr<FAnimBenchViewportClient> Client = ViewportWidget.IsValid() ? ViewportWidget->GetAnimBenchViewportClient() : nullptr;
	if (!Client || !Sequence || !Sequence->PreviewCamera.bSaved)
	{
		FrameCharacter();
		return;
	}
	const FAnimBenchPreviewCamera& Camera = Sequence->PreviewCamera;
	Client->SetViewportType(LVT_Perspective);
	Client->SetViewLocation(Camera.Location);
	Client->SetViewRotation(Camera.Rotation);
	Client->SetLookAtLocation(Camera.LookAt);
	Client->ViewFOV = Camera.FieldOfView;
	Client->Invalidate();
}

void FAnimBenchToolkit::ApplyFloorHeight()
{
	if (PreviewScene.IsValid() && Sequence)
	{
		// The scene's floor offset is the distance below the origin.
		PreviewScene->SetFloorOffset(-Sequence->PreviewFloorHeight);
	}
}

float FAnimBenchToolkit::GetFloorHeight() const
{
	return PreviewScene.IsValid() ? -PreviewScene->GetFloorOffset() : (Sequence ? Sequence->PreviewFloorHeight : 0.0f);
}

void FAnimBenchToolkit::SetFloorHeight(float Height)
{
	if (!Sequence)
	{
		return;
	}
	// A view setting, like the camera: not an undo step (the spin box would make one per pixel dragged).
	if (Sequence->PreviewFloorHeight != Height)
	{
		Sequence->PreviewFloorHeight = Height;
		Sequence->MarkPackageDirty();
	}
	ApplyFloorHeight();
	if (ViewportWidget.IsValid())
	{
		ViewportWidget->GetAnimBenchViewportClient()->Invalidate();
	}
}

bool FAnimBenchToolkit::CanSavePreviewCamera() const
{
	const TSharedPtr<FAnimBenchViewportClient> Client = ViewportWidget.IsValid() ? ViewportWidget->GetAnimBenchViewportClient() : nullptr;
	return Client && Client->IsPerspective() && Sequence;
}

bool FAnimBenchToolkit::SavePreviewCamera()
{
	if (!CanSavePreviewCamera())
	{
		return false;
	}
	const TSharedPtr<FAnimBenchViewportClient> Client = ViewportWidget->GetAnimBenchViewportClient();
	FAnimBenchPreviewCamera& Camera = Sequence->PreviewCamera;
	Camera.bSaved = true;
	Camera.Location = Client->GetViewLocation();
	Camera.Rotation = Client->GetViewRotation();
	Camera.LookAt = Client->GetLookAtLocation();
	Camera.FieldOfView = Client->ViewFOV;
	Sequence->MarkPackageDirty();
	return true;
}

void FAnimBenchToolkit::ClearPreviewCamera()
{
	if (Sequence && Sequence->PreviewCamera.bSaved)
	{
		Sequence->PreviewCamera = FAnimBenchPreviewCamera();
		Sequence->MarkPackageDirty();
	}
}

bool FAnimBenchToolkit::HasPreviewCamera() const
{
	return Sequence && Sequence->PreviewCamera.bSaved;
}

bool FAnimBenchToolkit::GetViewportCamera(FVector& OutLocation, FRotator& OutRotation) const
{
	const TSharedPtr<FAnimBenchViewportClient> Client = ViewportWidget.IsValid() ? ViewportWidget->GetAnimBenchViewportClient() : nullptr;
	if (!Client)
	{
		return false;
	}
	OutLocation = Client->GetViewLocation();
	OutRotation = Client->GetViewRotation();
	return true;
}

void FAnimBenchToolkit::SetViewportCamera(const FVector& Location, const FRotator& Rotation)
{
	if (const TSharedPtr<FAnimBenchViewportClient> Client = ViewportWidget.IsValid() ? ViewportWidget->GetAnimBenchViewportClient() : nullptr)
	{
		Client->SetViewLocation(Location);
		Client->SetViewRotation(Rotation);
		Client->Invalidate();
	}
}

bool FAnimBenchToolkit::IsReferencePoseShown() const
{
	return ViewAids && ViewAids->IsReferencePoseShown();
}

UObject* FAnimBenchToolkit::GetPlaybackContext() const
{
	return PreviewScene.IsValid() ? PreviewScene->GetWorld() : nullptr;
}

//------------------------------------------------------------------------------------------------
// Export
//------------------------------------------------------------------------------------------------

bool FAnimBenchToolkit::ExportToAnimSequence(UAnimSequence* Target, FText& OutError, UAnimMontage** OutMontage, FText* OutWarning)
{
	if (OutMontage)
	{
		*OutMontage = nullptr;
	}
	const FAnimBenchExportSettings& Settings = Sequence->ExportSettings;
	USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	if (!Target || !Sequencer.IsValid() || !Mesh)
	{
		OutError = LOCTEXT("ExportNoCharacter", "There is no character to export. Set a Preview Mesh first.");
		return false;
	}
	if (Target->GetSkeleton() != Mesh->GetSkeleton())
	{
		OutError = FText::Format(LOCTEXT("ExportWrongSkeleton", "{0} uses a different skeleton than the preview character."), FText::FromString(Target->GetName()));
		return false;
	}

	if (!BakeInto(*Target, OutError))
	{
		return false;
	}

	ApplyExportSettings(*Target);
	WriteNotifiesAndSyncMarkers(*Target);
	Target->MarkPackageDirty();

	if (Settings.bExportMontage)
	{
		FText Warning;
		UAnimMontage* Montage = ExportMontage(*Target, Mesh, Warning);
		if (OutMontage)
		{
			*OutMontage = Montage;
		}
		if (!Warning.IsEmpty())
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s"), *Warning.ToString());
			if (OutWarning)
			{
				*OutWarning = Warning;
			}
		}
	}
	return true;
}

bool FAnimBenchToolkit::BakeInto(UAnimSequence& Target, FText& OutError)
{
	const FAnimBenchExportSettings& Settings = Sequence->ExportSettings;
	USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	if (!Sequencer.IsValid() || !MeshComponent || !MeshComponent->GetSkeletalMeshAsset())
	{
		OutError = LOCTEXT("ExportNoCharacter", "There is no character to export. Set a Preview Mesh first.");
		return false;
	}

	// Sequencer may not have noticed edits that were made outside its UI, so rebuild before baking.
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::Unknown);
	const FFrameTime SavedTime = Sequencer->GetGlobalTime().Time;

	UAnimSeqExportOption* Options = NewObject<UAnimSeqExportOption>(GetTransientPackage());
	Options->bSetRetargetSourceAsset = true; // so the animation retargets correctly when it is used on other characters
	Options->bTransactRecording = false;
	Options->bExportAttributeCurves = Settings.bExportCurves;
	Options->bExportMaterialCurves = Settings.bExportCurves;
	Options->bExportMorphTargets = Settings.bExportMorphTargets;

	FAnimExportSequenceParameters Params;
	Params.MovieSceneSequence = Sequence;
	Params.RootMovieSceneSequence = Sequence;
	Params.Player = Sequencer.Get();
	Params.RootToLocalTransform = Sequencer->GetFocusedMovieSceneSequenceTransformUnwarped();
	Params.bForceUseOfMovieScenePlaybackRange = false;

	// An animation clip with Force Root Lock on plays with its root pinned. To keep its root travel in the export, lift the lock for
	// the bake only, in memory: the flag is put back right after, and the animation asset is not marked as changed.
	TArray<UAnimSequence*> UnlockedClips;
	if (Settings.bKeepRootTravelFromClips)
	{
		for (const UMovieSceneSection* Clip : GetAllAnimationClips())
		{
			const UMovieSceneSkeletalAnimationSection* AnimClip = Cast<UMovieSceneSkeletalAnimationSection>(Clip);
			UAnimSequence* Animation = AnimClip ? Cast<UAnimSequence>(AnimClip->Params.Animation) : nullptr;
			if (Animation && Animation != &Target && Animation->bForceRootLock && !UnlockedClips.Contains(Animation))
			{
				Animation->bForceRootLock = false;
				UnlockedClips.Add(Animation);
			}
		}
	}

	Sequencer->ForceEvaluate();
	const bool bSuccess = MovieSceneToolHelpers::ExportToAnimSequence(&Target, Options, Params, MeshComponent);

	for (UAnimSequence* Animation : UnlockedClips)
	{
		Animation->bForceRootLock = true;
	}
	if (!UnlockedClips.IsEmpty())
	{
		UE_LOG(LogAnimBench, Log, TEXT("%s: kept the root travel of %d animation clip(s) with Force Root Lock on (Export > Keep Root Travel From Clips)."), *GetNameSafe(Sequence), UnlockedClips.Num());
	}

	// Baking walks the whole timeline; put the playhead back where the user left it.
	Sequencer->SetGlobalTime(SavedTime);
	Sequencer->ForceEvaluate();

	if (!bSuccess)
	{
		OutError = LOCTEXT("ExportFailed", "The export did not produce any animation data. See the Output Log for details.");
		return false;
	}
	return true;
}

UAnimSequence* FAnimBenchToolkit::BakeToTransientAnimation(FText& OutError)
{
	USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh || !Mesh->GetSkeleton())
	{
		OutError = LOCTEXT("ExportNoCharacter", "There is no character to export. Set a Preview Mesh first.");
		return nullptr;
	}

	// An animation in memory only: never saved, gone at the next garbage collection.
	UAnimSequence* Animation = NewObject<UAnimSequence>(GetTransientPackage(), NAME_None, RF_Transient);
	Animation->SetSkeleton(Mesh->GetSkeleton());
	Animation->SetPreviewMesh(Mesh, /*bMarkAsDirty*/ false);
	if (!BakeInto(*Animation, OutError))
	{
		return nullptr;
	}
	return Animation;
}

void FAnimBenchToolkit::ApplyExportSettings(UAnimSequence& Target)
{
	const FAnimBenchExportSettings& Settings = Sequence->ExportSettings;

	Target.bEnableRootMotion = Sequence->GetRoleEnableRootMotion(ActiveRole);
	Target.RootMotionRootLock = Settings.RootMotionRootLock;
	Target.bForceRootLock = Settings.bForceRootLock;
	Target.bLoop = Settings.bLoop;

	Target.AdditiveAnimType = Settings.AdditiveAnimType;
	if (Settings.AdditiveAnimType != AAT_None)
	{
		Target.RefPoseType = Settings.BasePoseType;
		Target.RefPoseSeq = Settings.BasePoseAnimation.LoadSynchronous();
		Target.RefFrameIndex = Settings.BasePoseFrame;
		const bool bNeedsAnimation = Settings.BasePoseType == ABPT_AnimScaled || Settings.BasePoseType == ABPT_AnimFrame;
		if (bNeedsAnimation && !Target.RefPoseSeq)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: the additive base pose type needs a Base Pose Animation; set it in the Export settings."), *GetNameSafe(Sequence));
		}
	}

	// Lets the animation rebuild what depends on these settings (root motion and additive data are compressed with the animation).
	Target.PostEditChange();
}

UAnimMontage* FAnimBenchToolkit::ExportMontage(UAnimSequence& Animation, USkeletalMesh* Mesh, FText& OutWarning)
{
	const FAnimBenchExportSettings& Settings = Sequence->ExportSettings;

	const FString Folder = FPackageName::GetLongPackagePath(Animation.GetOutermost()->GetName());
	// Epic's naming convention: AS_Punch plays in AM_Punch.
	const FString Name = TEXT("AM_") + AnimBenchToolkitPrivate::WithoutNamingPrefix(Animation.GetName());
	const FString ObjectPath = FString::Printf(TEXT("%s/%s.%s"), *Folder, *Name, *Name);

	UAnimMontage* Montage = nullptr;
	if (UObject* Existing = LoadObject<UObject>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		Montage = Cast<UAnimMontage>(Existing);
		if (!Montage)
		{
			OutWarning = FText::Format(LOCTEXT("MontageNameTaken", "No Montage was exported: {0} already exists and is not a Montage."), FText::FromString(ObjectPath));
			return nullptr;
		}
		if (Montage->GetSkeleton() != Animation.GetSkeleton())
		{
			OutWarning = FText::Format(LOCTEXT("MontageOtherSkeleton", "No Montage was exported: {0} is for a different skeleton."), FText::FromString(Name));
			return nullptr;
		}
	}
	else
	{
		UAnimMontageFactory* Factory = NewObject<UAnimMontageFactory>();
		Factory->SourceAnimation = &Animation;
		Factory->PreviewSkeletalMesh = Mesh;
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		Montage = Cast<UAnimMontage>(AssetTools.CreateAsset(Name, Folder, UAnimMontage::StaticClass(), Factory));
		if (!Montage)
		{
			OutWarning = FText::Format(LOCTEXT("MontageCreateFailed", "Could not create the Montage {0}."), FText::FromString(Name));
			return nullptr;
		}
	}

	Montage->Modify();

	// AnimBench owns the first slot track: its slot and the one segment that plays the exported animation.
	if (Montage->SlotAnimTracks.IsEmpty())
	{
		Montage->SlotAnimTracks.AddDefaulted();
	}
	FSlotAnimationTrack& Track = Montage->SlotAnimTracks[0];
	Track.SlotName = Settings.MontageSlot.IsNone() ? FAnimSlotGroup::DefaultSlotName : Settings.MontageSlot;
	Track.AnimTrack.AnimSegments.Reset();
	FAnimSegment Segment;
	Segment.SetAnimReference(&Animation, /*bInitialize*/ true);
	Track.AnimTrack.AnimSegments.Add(Segment);

	const float Length = Animation.GetPlayLength();
	Montage->SetCompositeLength(Length); // the frame rate is brought up to date by PostEditChange below

	WriteMontageSections(*Montage, Length);

	Montage->BlendIn.SetBlendTime(Settings.BlendInTime);
	Montage->BlendOut.SetBlendTime(Settings.BlendOutTime);
	Montage->bEnableAutoBlendOut = Settings.bEnableAutoBlendOut;
	if (Mesh)
	{
		Montage->SetPreviewMesh(Mesh);
	}

	Montage->PostEditChange();
	Montage->MarkPackageDirty();
	return Montage;
}

double FAnimBenchToolkit::SecondsIntoExport(FFrameNumber Frame) const
{
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	const FFrameNumber ExportStart = MovieScene->GetPlaybackRange().GetLowerBoundValue();
	return MovieScene->GetTickResolution().AsSeconds(FFrameTime(Frame - ExportStart));
}

namespace AnimBenchToolkitPrivate
{
	const FName AnimBenchNotifyTrack(TEXT("AnimBench"));
	const FName MontageSectionsKey(TEXT("AnimBench.MontageSections"));
	const FName MontageLinksKey(TEXT("AnimBench.MontageLinks"));

	/** The sections of one kind of timing track on the character. */
	template <typename TrackType, typename SectionType>
	TArray<const SectionType*> GetTimingSections(const UAnimBenchSequence& Sequence, const FGuid& BindingId)
	{
		TArray<const SectionType*> Result;
		for (const UMovieSceneTrack* Track : Sequence.GetMovieScene()->FindTracks(TrackType::StaticClass(), BindingId))
		{
			for (const UMovieSceneSection* Section : Track->GetAllSections())
			{
				if (const SectionType* Typed = Cast<SectionType>(Section); Typed && Section->IsActive())
				{
					Result.Add(Typed);
				}
			}
		}
		return Result;
	}
}

void FAnimBenchToolkit::WriteNotifiesAndSyncMarkers(UAnimSequence& Target)
{
	using namespace AnimBenchToolkitPrivate;

	const TArray<const UAnimBenchNotifySection*> Notifies = GetTimingSections<UAnimBenchNotifyTrack, UAnimBenchNotifySection>(*Sequence, RoleBinding());
	const TArray<const UAnimBenchMarkerSection*> SyncMarkers = GetTimingSections<UAnimBenchSyncMarkerTrack, UAnimBenchMarkerSection>(*Sequence, RoleBinding());

	const bool bHasTrack = Target.AnimNotifyTracks.ContainsByPredicate([](const FAnimNotifyTrack& Track) { return Track.TrackName == AnimBenchNotifyTrack; });
	if (bHasTrack)
	{
		// What AnimBench wrote last time; the engine keeps notifies and sync markers when the motion is re-recorded.
		UAnimationBlueprintLibrary::RemoveAnimationNotifyEventsByTrack(&Target, AnimBenchNotifyTrack);
		UAnimationBlueprintLibrary::RemoveAnimationSyncMarkersByTrack(&Target, AnimBenchNotifyTrack);
	}
	if (Notifies.IsEmpty() && SyncMarkers.IsEmpty())
	{
		if (bHasTrack)
		{
			UAnimationBlueprintLibrary::RemoveAnimationNotifyTrack(&Target, AnimBenchNotifyTrack);
		}
		return;
	}
	if (!bHasTrack)
	{
		UAnimationBlueprintLibrary::AddAnimationNotifyTrack(&Target, AnimBenchNotifyTrack, FLinearColor(0.92f, 0.55f, 0.16f));
	}
	const int32 TrackIndex = Target.AnimNotifyTracks.IndexOfByPredicate([](const FAnimNotifyTrack& Track) { return Track.TrackName == AnimBenchNotifyTrack; });

	const float Length = Target.GetPlayLength();
	int32 Outside = 0;
	for (const UAnimBenchNotifySection* Section : Notifies)
	{
		const float Time = static_cast<float>(SecondsIntoExport(Section->GetInclusiveStartFrame()));
		if (Time < 0.0f || Time > Length)
		{
			++Outside;
			continue;
		}

		FAnimNotifyEvent& Event = Target.Notifies.AddDefaulted_GetRef();
		Event.Link(&Target, Time);
		Event.TriggerTimeOffset = GetTriggerTimeOffsetForType(Target.CalculateOffsetForNotify(Time));
		Event.TrackIndex = TrackIndex;
		Event.Guid = FGuid::NewGuid();
		if (Section->NotifyState)
		{
			Event.NotifyStateClass = DuplicateObject<UAnimNotifyState>(Section->NotifyState, &Target);
			Event.NotifyName = FName(*Event.NotifyStateClass->GetNotifyName());
			const float End = FMath::Min(static_cast<float>(SecondsIntoExport(Section->GetExclusiveEndFrame())), Length);
			Event.SetDuration(FMath::Max(End - Time, 0.0f));
			Event.EndLink.Link(&Target, Event.EndLink.GetTime());
		}
		else if (Section->Notify)
		{
			Event.Notify = DuplicateObject<UAnimNotify>(Section->Notify, &Target);
			Event.NotifyName = FName(*Event.Notify->GetNotifyName());
		}
		else
		{
			Event.NotifyName = Section->NotifyName;
			if (USkeleton* Skeleton = Target.GetSkeleton(); Skeleton && !Section->NotifyName.IsNone() && !Skeleton->AnimationNotifies.Contains(Section->NotifyName))
			{
				Skeleton->AddNewAnimationNotify(Section->NotifyName); // so it shows up with the skeleton's other named notifies
			}
		}
	}

	for (const UAnimBenchMarkerSection* Section : SyncMarkers)
	{
		const float Time = static_cast<float>(SecondsIntoExport(Section->GetInclusiveStartFrame()));
		if (Section->MarkerName.IsNone() || Time < 0.0f || Time > Length)
		{
			Outside += Section->MarkerName.IsNone() ? 0 : 1;
			continue;
		}
		UAnimationBlueprintLibrary::AddAnimationSyncMarker(&Target, Section->MarkerName, Time, AnimBenchNotifyTrack);
	}

	Target.RefreshCacheData();
	if (Outside > 0)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("%s: %d %s outside the playback range and %s not exported."), *GetNameSafe(Sequence), Outside,
			Outside == 1 ? TEXT("notify or sync marker is") : TEXT("notifies or sync markers are"), Outside == 1 ? TEXT("was") : TEXT("were"));
	}
}

void FAnimBenchToolkit::WriteMontageSections(UAnimMontage& Montage, float Length)
{
	using namespace AnimBenchToolkitPrivate;
	static const FName DefaultSection(TEXT("Default"));
	FMetaData& MetaData = Montage.GetOutermost()->GetMetaData();

	// What AnimBench wrote on the last export.
	TSet<FName> PreviouslyOwned;
	{
		TArray<FString> Names;
		MetaData.GetValue(&Montage, MontageSectionsKey).ParseIntoArray(Names, TEXT(","));
		for (const FString& Name : Names)
		{
			PreviouslyOwned.Add(FName(*Name));
		}
	}
	TMap<FName, FName> PreviousLinks;
	{
		TArray<FString> Pairs;
		MetaData.GetValue(&Montage, MontageLinksKey).ParseIntoArray(Pairs, TEXT(";"));
		for (const FString& Pair : Pairs)
		{
			FString From, To;
			if (Pair.Split(TEXT(">"), &From, &To))
			{
				PreviousLinks.Add(FName(*From), To.IsEmpty() ? NAME_None : FName(*To));
			}
		}
	}

	// What the Montage Sections track asks for now.
	struct FWanted { FName Name; float Time; };
	TArray<FWanted> Wanted;
	TSet<FName> WantedNames;
	for (const UAnimBenchMarkerSection* Section : GetTimingSections<UAnimBenchMontageSectionTrack, UAnimBenchMarkerSection>(*Sequence, RoleBinding()))
	{
		const float Time = static_cast<float>(SecondsIntoExport(Section->GetInclusiveStartFrame()));
		if (Section->MarkerName.IsNone() || Time < 0.0f || Time > Length || WantedNames.Contains(Section->MarkerName))
		{
			UE_LOG(LogAnimBench, Warning, TEXT("%s: montage section '%s' was not exported (no name, a repeated name, or outside the playback range)."),
				*GetNameSafe(Sequence), *Section->MarkerName.ToString());
			continue;
		}
		Wanted.Add({ Section->MarkerName, Time });
		WantedNames.Add(Section->MarkerName);
	}

	// AnimBench's old sections that are no longer on the track go, and so does any section past the end.
	Montage.CompositeSections.RemoveAll([&](const FCompositeSection& Section)
	{
		return (PreviouslyOwned.Contains(Section.SectionName) && !WantedNames.Contains(Section.SectionName)) || Section.GetTime() > Length;
	});
	for (const FWanted& Want : Wanted)
	{
		const int32 Index = Montage.GetSectionIndex(Want.Name);
		if (Index == INDEX_NONE)
		{
			FCompositeSection Section;
			Section.SectionName = Want.Name;
			Section.Link(&Montage, Want.Time);
			Montage.CompositeSections.Add(Section);
		}
		else
		{
			Montage.CompositeSections[Index].Link(&Montage, Want.Time);
		}
	}

	// A montage plays from its first section, which has to start at 0. A section of AnimBench's at 0 replaces the automatic "Default".
	const bool bOwnSectionAtStart = Wanted.ContainsByPredicate([](const FWanted& Want) { return Want.Time <= UE_KINDA_SMALL_NUMBER; });
	if (bOwnSectionAtStart && !WantedNames.Contains(DefaultSection))
	{
		Montage.CompositeSections.RemoveAll([](const FCompositeSection& Section) { return Section.SectionName == DefaultSection && Section.GetTime() <= UE_KINDA_SMALL_NUMBER; });
	}
	const bool bAnySectionAtStart = Montage.CompositeSections.ContainsByPredicate([](const FCompositeSection& Section) { return Section.GetTime() <= UE_KINDA_SMALL_NUMBER; });
	if (!bAnySectionAtStart)
	{
		const int32 DefaultIndex = Montage.GetSectionIndex(DefaultSection);
		if (DefaultIndex == INDEX_NONE)
		{
			FCompositeSection Section;
			Section.SectionName = DefaultSection;
			Section.Link(&Montage, 0.0f);
			Montage.CompositeSections.Add(Section);
		}
		else
		{
			Montage.CompositeSections[DefaultIndex].Link(&Montage, 0.0f);
		}
	}

	Montage.CompositeSections.Sort([](const FCompositeSection& A, const FCompositeSection& B) { return A.GetTime() < B.GetTime(); });

	// A section without a "next section" ends the montage, so AnimBench chains its sections (and the automatic Default) in time order.
	// A link changed in the montage editor since the last export is kept; one pointing at a section that is gone is repaired.
	TMap<FName, FName> NewLinks;
	for (int32 Index = 0; Index < Montage.CompositeSections.Num(); ++Index)
	{
		FCompositeSection& Section = Montage.CompositeSections[Index];
		const FName TimeNext = Montage.CompositeSections.IsValidIndex(Index + 1) ? Montage.CompositeSections[Index + 1].SectionName : NAME_None;
		const bool bManaged = WantedNames.Contains(Section.SectionName) || Section.SectionName == DefaultSection;
		const FName* WrittenBefore = PreviousLinks.Find(Section.SectionName);
		const bool bChangedByHand = WrittenBefore && *WrittenBefore != Section.NextSectionName;
		const bool bTargetGone = !Section.NextSectionName.IsNone() && Montage.GetSectionIndex(Section.NextSectionName) == INDEX_NONE;
		if (bTargetGone || (bManaged && !bChangedByHand))
		{
			Section.NextSectionName = TimeNext;
		}
		if (bManaged && (!bChangedByHand || bTargetGone))
		{
			NewLinks.Add(Section.SectionName, Section.NextSectionName);
		}
	}

	MetaData.SetValue(&Montage, MontageSectionsKey, *FString::JoinBy(Wanted, TEXT(","), [](const FWanted& Want) { return Want.Name.ToString(); }));
	MetaData.SetValue(&Montage, MontageLinksKey, *FString::JoinBy(NewLinks, TEXT(";"), [](const TPair<FName, FName>& Link)
	{
		return Link.Key.ToString() + TEXT(">") + (Link.Value.IsNone() ? FString() : Link.Value.ToString());
	}));
}

TArray<FAnimBenchCheckResult> FAnimBenchToolkit::CheckExport()
{
	// Every character of a pair is exported, so every one is checked; their lines are labelled with the role.
	TArray<FAnimBenchCheckResult> Results;
	for (int32 Role = 0; Sequence && Role < Sequence->GetNumRoles(); ++Role)
	{
		Results.Append(WithRole(Role, [this]() { return CheckExportForRole(); }));
	}
	AnimBenchChecks::Sort(Results);
	return Results;
}

TArray<UMovieSceneSection*> FAnimBenchToolkit::GetRoleRigSections() const
{
	TArray<UMovieSceneSection*> Sections;
	for (UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding()))
	{
		Sections.Append(Track->GetAllSections());
	}
	return Sections;
}

TArray<FAnimBenchCheckResult> FAnimBenchToolkit::CheckExportForRole()
{
	using namespace AnimBenchToolkitPrivate;
	TArray<FAnimBenchCheckResult> Results;
	const FString Label = Sequence->IsPaired() ? FString::Printf(TEXT("%s [%s]"), *Sequence->GetPathName(), *Sequence->GetRoleName(ActiveRole).ToString()) : Sequence->GetPathName();
	const FAnimBenchExportSettings& Settings = Sequence->ExportSettings;
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	const USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	const USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	const USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
	if (!Skeleton || !Sequencer.IsValid() || !MovieScene) // the character is missing: nothing else can be checked
	{
		AnimBenchChecks::Add(Results, Label, TEXT("NothingToExport"), TEXT("There is no character to export: set a Preview Mesh."));
		return Results;
	}

	// Timeline frames (display rate), the frames the results report.
	const FFrameRate TickRate = MovieScene->GetTickResolution();
	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	const auto ToFrame = [TickRate, DisplayRate](FFrameNumber Tick) { return FFrameRate::TransformTime(FFrameTime(Tick), TickRate, DisplayRate).RoundToFrame().Value; };
	const TRange<FFrameNumber> Range = MovieScene->GetPlaybackRange();
	const FFrameNumber Start = Range.GetLowerBoundValue();
	const FFrameNumber End = Range.GetUpperBoundValue();
	if (ToFrame(End) <= ToFrame(Start))
	{
		AnimBenchChecks::Add(Results, Label, TEXT("NothingToExport"), TEXT("The playback range has no frames: set its Start and End in Details > Playback."));
		return Results;
	}

	// Animation clips made for another skeleton.
	for (const UMovieSceneSection* Clip : GetAllAnimationClips())
	{
		const UMovieSceneSkeletalAnimationSection* AnimClip = Cast<UMovieSceneSkeletalAnimationSection>(Clip);
		const UAnimSequenceBase* Animation = AnimClip ? AnimClip->Params.Animation.Get() : nullptr;
		if (Animation && Animation->GetSkeleton() && !Skeleton->IsCompatibleForEditor(Animation->GetSkeleton()))
		{
			AnimBenchChecks::Add(Results, Label, TEXT("WrongSkeleton"), FString::Printf(TEXT("The animation clip %s is for skeleton %s, not %s. Remove it, or use a clip made for this character."),
				*Animation->GetName(), *Animation->GetSkeleton()->GetName(), *Skeleton->GetName()), ToFrame(Clip->GetInclusiveStartFrame()));
		}
	}

	// Export settings: additive base pose, montage slot.
	if (Settings.AdditiveAnimType != AAT_None)
	{
		AnimBenchChecks::CheckAdditiveBase(Label, Skeleton, Settings.AdditiveAnimType, Settings.BasePoseType, Settings.BasePoseAnimation.LoadSynchronous(),
			Settings.BasePoseFrame, Results);
	}
	if (Settings.bExportMontage)
	{
		const FName Slot = Settings.MontageSlot.IsNone() ? FAnimSlotGroup::DefaultSlotName : Settings.MontageSlot;
		if (!Skeleton->ContainsSlotName(Slot))
		{
			AnimBenchChecks::Add(Results, Label, TEXT("MontageSlot"), FString::Printf(
				TEXT("Export > Montage Slot is '%s', which skeleton %s does not have, so the montage would not play. Pick another slot, or add it in the Skeleton editor (Anim Slot Manager)."),
				*Slot.ToString(), *Skeleton->GetName()));
		}
	}

	// The timing tracks.
	const TArray<const UAnimBenchNotifySection*> Notifies = GetTimingSections<UAnimBenchNotifyTrack, UAnimBenchNotifySection>(*Sequence, RoleBinding());
	const TArray<const UAnimBenchMarkerSection*> SyncMarkers = GetTimingSections<UAnimBenchSyncMarkerTrack, UAnimBenchMarkerSection>(*Sequence, RoleBinding());
	const TArray<const UAnimBenchMarkerSection*> MontageSections = Settings.bExportMontage
		? GetTimingSections<UAnimBenchMontageSectionTrack, UAnimBenchMarkerSection>(*Sequence, RoleBinding()) : TArray<const UAnimBenchMarkerSection*>();

	for (const UAnimBenchNotifySection* Notify : Notifies)
	{
		if (!Notify->Notify && !Notify->NotifyState && Notify->NotifyName.IsNone())
		{
			AnimBenchChecks::Add(Results, Label, TEXT("MissingNotifyClass"),
				TEXT("A notify on the Notifies track has no class (it was probably a Blueprint that was deleted), so it would do nothing. Give it a class or a name in Details, or delete it."),
				ToFrame(Notify->GetInclusiveStartFrame()));
		}
	}

	TSet<FName> SectionNames;
	TMap<int32, FName> SectionFrames;
	for (const UAnimBenchMarkerSection* Section : MontageSections)
	{
		const int32 Frame = ToFrame(Section->GetInclusiveStartFrame());
		if (Section->MarkerName.IsNone())
		{
			AnimBenchChecks::Add(Results, Label, TEXT("MontageSections"), TEXT("A montage section has no name."), Frame);
			continue;
		}
		if (SectionNames.Contains(Section->MarkerName))
		{
			AnimBenchChecks::Add(Results, Label, TEXT("MontageSections"), FString::Printf(TEXT("Two montage sections are called '%s'."), *Section->MarkerName.ToString()), Frame);
		}
		SectionNames.Add(Section->MarkerName);
		if (const FName* Other = SectionFrames.Find(Frame))
		{
			AnimBenchChecks::Add(Results, Label, TEXT("MontageSections"), FString::Printf(TEXT("Montage sections '%s' and '%s' are on the same frame."), *Other->ToString(), *Section->MarkerName.ToString()), Frame);
		}
		SectionFrames.Add(Frame, Section->MarkerName);
	}

	// Things outside the playback range are not exported.
	{
		int32 Outside = 0;
		int32 FirstFrame = INDEX_NONE;
		const auto Count = [&](const UMovieSceneSection* Section)
		{
			const FFrameNumber At = Section->GetInclusiveStartFrame();
			if (At < Start || At > End)
			{
				++Outside;
				FirstFrame = FirstFrame == INDEX_NONE ? ToFrame(At) : FMath::Min(FirstFrame, ToFrame(At));
			}
		};
		for (const UAnimBenchNotifySection* Section : Notifies) { Count(Section); }
		for (const UAnimBenchMarkerSection* Section : SyncMarkers) { Count(Section); }
		for (const UAnimBenchMarkerSection* Section : MontageSections) { Count(Section); }
		if (Outside > 0)
		{
			AnimBenchChecks::Add(Results, Label, TEXT("PastTheEnd"), Outside == 1
				? FString(TEXT("A notify, sync marker or montage section is outside the playback range, so it is not exported. Move it in, or widen the range."))
				: FString::Printf(TEXT("%d notifies, sync markers or montage sections are outside the playback range, so they are not exported. Move them in, or widen the range."), Outside),
				FirstFrame);
		}
	}
	{
		int32 Outside = 0;
		int32 FirstFrame = INDEX_NONE;
		for (const UMovieSceneSection* Section : GetRoleRigSections())
		{
			const UMovieSceneControlRigParameterSection* RigSection = Cast<UMovieSceneControlRigParameterSection>(Section);
			if (!RigSection)
			{
				continue;
			}
			for (const FMovieSceneFloatChannel* Channel : RigSection->GetChannelProxy().GetChannels<FMovieSceneFloatChannel>())
			{
				for (const FFrameNumber& Time : Channel->GetTimes())
				{
					if (Time < Start || Time > End)
					{
						++Outside;
						FirstFrame = FirstFrame == INDEX_NONE ? ToFrame(Time) : FMath::Min(FirstFrame, ToFrame(Time));
					}
				}
			}
		}
		if (Outside > 0)
		{
			AnimBenchChecks::Add(Results, Label, TEXT("KeysOutsideRange"), FString::Printf(
				TEXT("%d rig %s outside the playback range (%d to %d), so %s not exported. Widen the range (Details > Playback > Fit to Keys) or delete %s."),
				Outside, Outside == 1 ? TEXT("key is") : TEXT("keys are"), ToFrame(Start), ToFrame(End), Outside == 1 ? TEXT("it is") : TEXT("they are"),
				Outside == 1 ? TEXT("it") : TEXT("them")), FirstFrame);
		}
	}

	// Stretched bones: location keys on a bone's FK control move the bone along (or away from) its parent, changing its length. The
	// control's bone is its name without the rig's suffix (Basic FK rig "_CONTROL", Create Control Rig "_ctrl", CR_Mannequin_Body "_fk_ctrl").
	{
		const UAnimBenchSettings* Thresholds = GetDefault<UAnimBenchSettings>();
		const FReferenceSkeleton& RefSkeleton = Skeleton->GetReferenceSkeleton();
		struct FStretch { FName Bone; double Percent; FFrameNumber At; };
		TArray<FStretch> Stretched;
		for (UMovieSceneSection* Section : GetRoleRigSections())
		{
			UMovieSceneControlRigParameterSection* RigSection = Cast<UMovieSceneControlRigParameterSection>(Section);
			if (!RigSection)
			{
				continue;
			}
			for (const FTransformParameterNameAndCurves& Curves : RigSection->GetTransformParameterNamesAndCurves())
			{
				FString BoneName = Curves.ParameterName.ToString();
				for (const TCHAR* Suffix : { TEXT("_fk_ctrl"), TEXT("_CONTROL"), TEXT("_ctrl") })
				{
					if (BoneName.RemoveFromEnd(Suffix))
					{
						break;
					}
				}
				const int32 Index = RefSkeleton.FindBoneIndex(FName(*BoneName));
				const int32 Parent = Index > 0 ? RefSkeleton.GetParentIndex(Index) : INDEX_NONE;
				if (Index <= 0 || Parent <= 0 || Thresholds->IsHelperBone(FName(*BoneName)))
				{
					continue;
				}
				const double RefLength = RefSkeleton.GetRefBonePose()[Index].GetLocation().Size();
				if (RefLength < 0.5)
				{
					continue;
				}
				double SquaredSum = 0.0;
				FFrameNumber At;
				double Largest = 0.0;
				for (const FMovieSceneFloatChannel& Axis : Curves.Translation)
				{
					double AxisMax = 0.0;
					const TArrayView<const FFrameNumber> Times = Axis.GetTimes();
					const TArrayView<const FMovieSceneFloatValue> Values = Axis.GetValues();
					for (int32 Key = 0; Key < Values.Num(); ++Key)
					{
						if (FMath::Abs(Values[Key].Value) > AxisMax)
						{
							AxisMax = FMath::Abs(Values[Key].Value);
							if (AxisMax > Largest)
							{
								Largest = AxisMax;
								At = Times[Key];
							}
						}
					}
					SquaredSum += AxisMax * AxisMax;
				}
				const double Percent = FMath::Sqrt(SquaredSum) / RefLength * 100.0;
				if (Percent > Thresholds->StretchedBonePercent)
				{
					Stretched.Add({ FName(*BoneName), Percent, At });
				}
			}
		}
		if (!Stretched.IsEmpty())
		{
			Stretched.Sort([](const FStretch& A, const FStretch& B) { return A.Percent > B.Percent; });
			TArray<FString> Parts;
			for (int32 Index = 0; Index < FMath::Min(Stretched.Num(), 5); ++Index)
			{
				Parts.Add(FString::Printf(TEXT("%s %.0f%%"), *Stretched[Index].Bone.ToString(), Stretched[Index].Percent));
			}
			AnimBenchChecks::Add(Results, Label, TEXT("StretchedBones"), FString::Printf(
				TEXT("%d bone(s) have location keys on their FK control that stretch them (by this much of their length): %s%s. Usually a slip with the move tool; key the control's location back to 0."),
				Stretched.Num(), *FString::Join(Parts, TEXT(", ")), Stretched.Num() > 5 ? TEXT(", ...") : TEXT("")), ToFrame(Stretched[0].At));
		}
	}

	// The motion itself, on the animation baked in memory the way Export bakes it.
	if (Settings.AdditiveAnimType == AAT_None)
	{
		FText Error;
		if (const UAnimSequence* Baked = BakeToTransientAnimation(Error))
		{
			FAnimBenchMotionSettings Motion;
			Motion.bLoop = Settings.bLoop;
			Motion.bEnableRootMotion = Sequence->GetRoleEnableRootMotion(ActiveRole);
			Motion.bForceRootLock = Settings.bForceRootLock;
			Motion.bHasSyncMarkers = !SyncMarkers.IsEmpty();
			Motion.FrameOffset = ToFrame(Start);
			Motion.bCheckStretch = false; // the rig's keys were checked above; the animation underneath is not the animator's doing
			AnimBenchChecks::CheckMotion(*Baked, Label, Motion, Results);
		}
	}

	AnimBenchChecks::Sort(Results);
	return Results;
}

bool FAnimBenchToolkit::ConfirmExportChecks()
{
	const TArray<FAnimBenchCheckResult> Results = CheckExport();
	for (const FAnimBenchCheckResult& Result : Results)
	{
		UE_LOG(LogAnimBench, Log, TEXT("Export check: %s"), *AnimBenchChecks::ToLine(Result));
	}
	if (Results.IsEmpty())
	{
		return true;
	}

	const TWeakPtr<FAnimBenchToolkit> WeakThis = StaticCastSharedRef<FAnimBenchToolkit>(AsShared());
	const auto GoToFrame = [WeakThis](const FAnimBenchCheckResult& Result)
	{
		if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakThis.Pin(); Pinned && Result.Frame >= 0)
		{
			Pinned->SetCurrentFrame(Result.Frame);
		}
	};
	if (AnimBenchChecks::HasErrors(Results))
	{
		AnimBenchDialogs::ShowCheckResults(LOCTEXT("ExportStoppedTitle", "Export stopped"),
			LOCTEXT("ExportStoppedIntro", "Nothing was exported: fix the errors below, then export again. Double-click a line to go to its frame. (Project Settings > AnimBench > Export Checks sets what counts as an error.)"),
			Results, FText::GetEmpty(), GoToFrame);
		return false;
	}
	return AnimBenchDialogs::ShowCheckResults(LOCTEXT("ExportWarningsTitle", "Export: check these first"),
		LOCTEXT("ExportWarningsIntro", "These are probably mistakes, but may be what you meant. Double-click a line to go to its frame."),
		Results, LOCTEXT("ExportAnyway", "Export Anyway"), GoToFrame);
}

void FAnimBenchToolkit::CheckWithoutExporting()
{
	const TArray<FAnimBenchCheckResult> Results = CheckExport();
	if (Results.IsEmpty())
	{
		AnimBenchToolkitPrivate::ShowToast(LOCTEXT("CheckClean", "No problems found: the animation is ready to export."), true);
		return;
	}
	const TWeakPtr<FAnimBenchToolkit> WeakThis = StaticCastSharedRef<FAnimBenchToolkit>(AsShared());
	AnimBenchDialogs::ShowCheckResults(
		FText::Format(LOCTEXT("CheckTitle", "{0}: {1} problem(s)"), FText::FromString(Sequence->GetName()), Results.Num()),
		AnimBenchChecks::HasErrors(Results)
			? LOCTEXT("CheckIntroErrors", "Export would stop on the errors and ask about the warnings. Double-click a line to go to its frame.")
			: LOCTEXT("CheckIntroWarnings", "Export would ask about these warnings. Double-click a line to go to its frame."),
		Results, FText::GetEmpty(), [WeakThis](const FAnimBenchCheckResult& Result)
		{
			if (const TSharedPtr<FAnimBenchToolkit> Pinned = WeakThis.Pin(); Pinned && Result.Frame >= 0)
			{
				Pinned->SetCurrentFrame(Result.Frame);
			}
		});
}

TSharedRef<SWidget> FAnimBenchToolkit::MakeExportMenu()
{
	FMenuBuilder MenuBuilder(/*bShouldCloseWindowAfterMenuSelection*/ true, GetToolkitCommands());
	MenuBuilder.AddMenuEntry(
		LOCTEXT("CheckWithoutExporting", "Check Without Exporting"),
		LOCTEXT("CheckWithoutExportingTooltip", "Runs the checks Export runs first (wrong skeleton, montage slot, missing notify classes, loop seam, root motion, keys outside the range...) and lists what they find."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Check"),
		FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchToolkit::CheckWithoutExporting)));
	return MenuBuilder.MakeWidget();
}

UAnimSequence* FAnimBenchToolkit::FindOrCreateExportTarget(const FString& PackageName)
{
	const USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	const FString AssetName = FPackageName::GetLongPackageAssetName(PackageName);
	const FString ObjectPath = PackageName + TEXT(".") + AssetName;
	UAnimSequence* Target = LoadObject<UAnimSequence>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Target && Mesh && Mesh->GetSkeleton())
	{
		UAnimSequenceFactory* Factory = NewObject<UAnimSequenceFactory>();
		Factory->TargetSkeleton = Mesh->GetSkeleton();
		Factory->PreviewSkeletalMesh = Mesh;

		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		Target = Cast<UAnimSequence>(AssetTools.CreateAsset(AssetName, FPackageName::GetLongPackagePath(PackageName), UAnimSequence::StaticClass(), Factory));
	}
	return Target;
}

FString FAnimBenchToolkit::GetRoleExportName(const FString& BaseName) const
{
	return Sequence && Sequence->IsPaired() ? BaseName + TEXT("_") + Sequence->GetRoleName(ActiveRole).ToString() : BaseName;
}

void FAnimBenchToolkit::Export()
{
	for (int32 Role = 0; Sequence && Role < Sequence->GetNumRoles(); ++Role)
	{
		const USkeletalMeshComponent* MeshComponent = GetRoleMeshComponent(Role);
		const USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
		if (!Mesh || !Mesh->GetSkeleton())
		{
			AnimBenchToolkitPrivate::ShowToast(Sequence->IsPaired()
				? FText::Format(LOCTEXT("ExportNoRoleMesh", "{0} has no character to export. Set its Preview Mesh first."), FText::FromName(Sequence->GetRoleName(Role)))
				: LOCTEXT("ExportNoMesh", "There is no character to export. Set a Preview Mesh first."), false);
			return;
		}
	}

	if (GetDefault<UAnimBenchSettings>()->bCheckBeforeExport && !ConfirmExportChecks())
	{
		return;
	}

	const FString SequencePackage = Sequence->GetOutermost()->GetName();
	FSaveAssetDialogConfig Config;
	// Next to the AnimBench Sequence, named after it with Epic's AS_ prefix. Exporting again to the same name overwrites it (the dialog
	// warns first). A pair exports one animation per character, named after the chosen name and the role: AS_Takedown_Attacker.
	Config.DialogTitleOverride = Sequence->IsPaired()
		? LOCTEXT("ExportPairDialogTitle", "Export Paired Animations (one per character: <Name>_<Role>)")
		: LOCTEXT("ExportDialogTitle", "Export to Animation Sequence");
	Config.DefaultPath = FPackageName::GetLongPackagePath(SequencePackage);
	Config.DefaultAssetName = TEXT("AS_") + AnimBenchToolkitPrivate::WithoutNamingPrefix(FPackageName::GetShortName(SequencePackage));
	Config.AssetClassNames.Add(UAnimSequence::StaticClass()->GetClassPathName());
	Config.ExistingAssetPolicy = ESaveAssetDialogExistingAssetPolicy::AllowButWarn;

	FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
	const FString ObjectPath = ContentBrowser.Get().CreateModalSaveAssetDialog(Config);
	if (ObjectPath.IsEmpty())
	{
		return; // cancelled
	}
	ExportAll(FPackageName::ObjectPathToPackageName(ObjectPath), /*bReport*/ true);
}

TArray<UAnimSequence*> FAnimBenchToolkit::ExportAll(const FString& PackageName, bool bReport, FText* OutError)
{
	TArray<UAnimSequence*> Exported;
	for (int32 Role = 0; Sequence && Role < Sequence->GetNumRoles(); ++Role)
	{
		TGuardValue<int32> Guard(ActiveRole, Role);
		const FString RolePackage = GetRoleExportName(PackageName);
		UAnimSequence* Target = FindOrCreateExportTarget(RolePackage);
		FText Error;
		FText Warning;
		UAnimMontage* Montage = nullptr;
		if (!Target)
		{
			Error = FText::Format(LOCTEXT("ExportCreateFailed", "Could not create {0}."), FText::FromString(FPackageName::GetShortName(RolePackage)));
		}
		const bool bSuccess = Target && ExportToAnimSequence(Target, Error, &Montage, &Warning);
		if (bReport)
		{
			ReportExportResult(bSuccess, Error, Target, Montage, Warning);
		}
		if (!bSuccess)
		{
			if (OutError)
			{
				*OutError = Error;
			}
			break;
		}
		Exported.Add(Target);
	}
	return Exported;
}

void FAnimBenchToolkit::ReportExportResult(bool bSuccess, const FText& Message, UAnimSequence* Asset, UAnimMontage* Montage, const FText& Warning)
{
	if (!bSuccess)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("Export failed: %s"), *Message.ToString());
		AnimBenchToolkitPrivate::ShowToast(Message, false);
		return;
	}

	UE_LOG(LogAnimBench, Log, TEXT("Exported %s to %s%s"), *GetNameSafe(Sequence), *GetPathNameSafe(Asset),
		Montage ? *FString::Printf(TEXT(" and %s"), *GetPathNameSafe(Montage)) : TEXT(""));
	TArray<TWeakObjectPtr<UObject>> WeakAssets = { Asset };
	if (Montage)
	{
		WeakAssets.Add(Montage);
	}
	const FText Done = Montage
		? FText::Format(LOCTEXT("ExportDoneMontage", "Exported to {0} and {1}. Save them to keep the changes."), FText::FromString(Asset->GetName()), FText::FromString(Montage->GetName()))
		: FText::Format(LOCTEXT("ExportDone", "Exported to {0}. Save it to keep the changes."), FText::FromString(Asset->GetName()));
	AnimBenchToolkitPrivate::ShowToast(
		Done,
		true,
		FSimpleDelegate::CreateLambda([WeakAssets]()
		{
			TArray<UObject*> Objects;
			for (const TWeakObjectPtr<UObject>& Weak : WeakAssets)
			{
				if (UObject* Object = Weak.Get())
				{
					Objects.Add(Object);
				}
			}
			GEditor->SyncBrowserToObjects(Objects);
		}),
		LOCTEXT("ShowInBrowser", "Show in Content Browser"));

	if (!Warning.IsEmpty())
	{
		AnimBenchToolkitPrivate::ShowToast(Warning, false);
	}
}

//------------------------------------------------------------------------------------------------
// Toolbar
//------------------------------------------------------------------------------------------------

void FAnimBenchToolkit::ExtendToolbar()
{
	const TSharedRef<FExtender> Extender = MakeShared<FExtender>();
	Extender->AddToolBarExtension(
		"Asset",
		EExtensionHook::After,
		GetToolkitCommands(),
		FToolBarExtensionDelegate::CreateLambda([this](FToolBarBuilder& ToolbarBuilder)
		{
			// Grouped by kind, a separator between groups: output | source animation | timing | posing and keying | in-betweens | view.
			// (The Asset section before this one already ends with a separator.)
			ToolbarBuilder.AddToolBarButton(
				FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchToolkit::Export)),
				NAME_None,
				LOCTEXT("Export", "Export"),
				LOCTEXT("ExportTooltip", "Bake the animation (the layered rig and any animation under it) into an Animation Sequence asset. Choosing an existing asset replaces its contents."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Save"));
			ToolbarBuilder.AddComboButton(
				FUIAction(),
				FOnGetContent::CreateSP(this, &FAnimBenchToolkit::MakeExportMenu),
				FText::GetEmpty(),
				LOCTEXT("ExportMenuTooltip", "Check Without Exporting: the checks Export runs first."),
				FSlateIcon(),
				/*bInSimpleComboBox*/ true);

			ToolbarBuilder.AddSeparator();
			ToolbarBuilder.AddComboButton(
				FUIAction(),
				FOnGetContent::CreateSP(this, &FAnimBenchToolkit::MakeBaseAnimationMenu),
				LOCTEXT("BaseAnimation", "Base Animation"),
				LOCTEXT("BaseAnimationTooltip", "Pick an animation to build on. It goes under the Control Rig at frame 0, replacing the animation clips that are there, and the playback range is set to its length."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.AnimSequence"));
			ToolbarBuilder.AddComboButton(
				FUIAction(),
				FOnGetContent::CreateSP(this, &FAnimBenchToolkit::MakeLayersMenu),
				LOCTEXT("LayersMenu", "Layers"),
				LOCTEXT("LayersMenuTooltip", "Layers of rig keys on top of Base: turn them on and off, pick the one new keys go to, make variations of the animation, and export each layer."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Layers"));

			ToolbarBuilder.AddSeparator();
			ToolbarBuilder.AddComboButton(
				FUIAction(),
				FOnGetContent::CreateSP(this, &FAnimBenchToolkit::MakeTimingMenu),
				LOCTEXT("TimingMenu", "Timing"),
				LOCTEXT("TimingMenuTooltip", "Foot sync markers, footstep notifies and move speed for this animation."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "AnimNotifyEditor.AnimSyncMarker"));

			ToolbarBuilder.AddSeparator();
			// Paired animations: which character the tools act on.
			ToolbarBuilder.AddComboButton(
				FUIAction(FExecuteAction(), FCanExecuteAction(), FIsActionChecked(), FIsActionButtonVisible::CreateSPLambda(this, [this]()
				{
					return Sequence && Sequence->IsPaired();
				})),
				FOnGetContent::CreateSP(this, &FAnimBenchToolkit::MakeRoleMenu),
				TAttribute<FText>::CreateSPLambda(this, [this]()
				{
					return Sequence ? FText::FromName(Sequence->GetRoleName(ActiveRole)) : FText::GetEmpty();
				}),
				LOCTEXT("RoleMenuTooltip", "The character the tools act on (Base Animation, Key Pose, Pose, the tween slider, the Pose Library). Selecting a control picks its character too."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.SkeletalMesh"));
			const FIsActionButtonVisible IsPaired = FIsActionButtonVisible::CreateSPLambda(this, [this]() { return Sequence && Sequence->IsPaired(); });
			ToolbarBuilder.AddToolBarButton(
				FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { MatchSelectedToOtherCharacter(/*bOverSelectionRange*/ false); }),
					FCanExecuteAction(), FIsActionChecked(), IsPaired),
				NAME_None,
				LOCTEXT("MatchButton", "Match"),
				LOCTEXT("MatchTooltip", "Match to Other Character: key the selected control so it lands on the other character's selected control, at the playhead (a hand on a shoulder). Select the control to reach first, then Ctrl+click the control to move. On the Basic FK rig the two bones above it bend to reach; on other rigs, pick an IK control for a hand or foot."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Snap"));
			ToolbarBuilder.AddComboButton(
				FUIAction(FExecuteAction(), FCanExecuteAction(), FIsActionChecked(), IsPaired),
				FOnGetContent::CreateSP(this, &FAnimBenchToolkit::MakeMatchMenu),
				FText::GetEmpty(),
				LOCTEXT("MatchMenuTooltip", "Match Rotation Too, and Keep Matched Over the Selection Range."),
				FSlateIcon(),
				/*bInSimpleComboBox*/ true);
			ToolbarBuilder.AddToolBarButton(
				FUIAction(FExecuteAction::CreateSPLambda(this, [this]()
				{
					// The selected controls when there are any, otherwise all of them.
					UMovieSceneControlRigParameterSection* Section = nullptr;
					UControlRig* ControlRig = GetRigAndSection(Section);
					const bool bAnySelected = ControlRig && !ControlRig->GetHierarchy()->GetSelectedKeys(ERigElementType::Control).IsEmpty();
					KeyPose(bAnySelected);
				})),
				NAME_None,
				TAttribute<FText>::CreateSPLambda(this, [this]()
				{
					// Says what a click keys: "Key Selected (8)" while controls are selected, "Key Pose" (every control) otherwise.
					UMovieSceneControlRigParameterSection* Section = nullptr;
					UControlRig* ControlRig = GetRigAndSection(Section);
					const int32 Selected = ControlRig && !ControlRig->GetHierarchy()->GetSelectedKeys(ERigElementType::Control).IsEmpty()
						? GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ true).Num() : 0;
					return Selected > 0 ? FText::Format(LOCTEXT("KeySelectedButton", "Key Selected ({0})"), Selected) : LOCTEXT("KeyPoseButton", "Key Pose");
				}),
				LOCTEXT("KeyPoseTooltip", "Key the Control Rig at the playhead with the pose it has now: the selected controls, or every control when none is selected."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "Sequencer.SetKeyAll"));

			ToolbarBuilder.AddComboButton(
				FUIAction(),
				FOnGetContent::CreateSP(this, &FAnimBenchToolkit::MakePoseMenu),
				LOCTEXT("PoseMenu", "Pose"),
				LOCTEXT("PoseMenuTooltip", "Copy, paste and mirror poses."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "GenericCommands.Copy"));

			// Tween tool picker, slider and overshoot toggle.
			if (Tween)
			{
				ToolbarBuilder.AddSeparator();
				Tween->AddToToolbar(ToolbarBuilder);
			}

			ToolbarBuilder.AddSeparator();
			ToolbarBuilder.AddToolBarButton(
				FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchToolkit::FrameCharacter)),
				NAME_None,
				LOCTEXT("FrameCharacter", "Frame Character"),
				LOCTEXT("FrameCharacterTooltip", "Point the camera at the character (both characters of a paired animation)."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Search"));

			ToolbarBuilder.AddComboButton(
				FUIAction(),
				FOnGetContent::CreateSP(this, &FAnimBenchToolkit::MakeOnionSkinMenu),
				LOCTEXT("OnionSkinMenu", "Onion Skin"),
				LOCTEXT("OnionSkinMenuTooltip", "Onion skin (see-through copies of the character on frames around the playhead) and trajectories (the paths of the selected controls)."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "Persona.ToggleReferencePose"));
		}));
	AddToolbarExtender(Extender);
}

//------------------------------------------------------------------------------------------------
// Timing menu: foot tools on the animation being made
//------------------------------------------------------------------------------------------------

namespace AnimBenchTimingPrivate
{
	const FName LeftFootMarker(TEXT("LeftFootDown"));
	const FName RightFootMarker(TEXT("RightFootDown"));

	/** The first row of Track where Range does not overlap another section. */
	int32 FreeRow(const UMovieSceneTrack& Track, const TRange<FFrameNumber>& Range)
	{
		int32 Row = 0;
		while (Track.GetAllSections().ContainsByPredicate([Row, &Range](const UMovieSceneSection* Existing)
		{
			return Existing->GetRowIndex() == Row && Existing->GetRange().Overlaps(Range);
		}))
		{
			++Row;
		}
		return Row;
	}

	/** Anim notify classes that can be placed (not abstract or deprecated), for the footstep notify picker. */
	class FNotifyClassFilter : public IClassViewerFilter
	{
	public:
		virtual bool IsClassAllowed(const FClassViewerInitializationOptions& InInitOptions, const UClass* InClass, TSharedRef<FClassViewerFilterFuncs> InFilterFuncs) override
		{
			return InClass && InClass->IsChildOf(UAnimNotify::StaticClass()) && !InClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists);
		}

		virtual bool IsUnloadedClassAllowed(const FClassViewerInitializationOptions& InInitOptions, const TSharedRef<const IUnloadedBlueprintData> InUnloadedClassData,
			TSharedRef<FClassViewerFilterFuncs> InFilterFuncs) override
		{
			return InUnloadedClassData->IsChildOf(UAnimNotify::StaticClass()) && !InUnloadedClassData->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated);
		}
	};
}

bool FAnimBenchToolkit::ResolveFootBones(const FName LeftFoot, const FName RightFoot, const bool bAsk, FAnimBenchFootBones& OutBones) const
{
	const USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	const USkeleton* Skeleton = MeshComponent && MeshComponent->GetSkeletalMeshAsset() ? MeshComponent->GetSkeletalMeshAsset()->GetSkeleton() : nullptr;
	if (!Skeleton)
	{
		return false;
	}

	if (!LeftFoot.IsNone() && !RightFoot.IsNone())
	{
		AnimBenchDialogs::GetFootBones(Skeleton, OutBones, /*bAsk*/ false); // for the facing, when the settings have one
		OutBones.LeftFoot = LeftFoot;
		OutBones.RightFoot = RightFoot;
		return true;
	}

	return AnimBenchDialogs::GetFootBones(Skeleton, OutBones, bAsk);
}

UMovieSceneTrack* FAnimBenchToolkit::FindOrAddCharacterTrack(const TSubclassOf<UMovieSceneTrack> TrackClass)
{
	UMovieScene* MovieScene = Sequence ? Sequence->GetMovieScene() : nullptr;
	if (!MovieScene || !RoleBinding().IsValid())
	{
		return nullptr;
	}

	if (UMovieSceneTrack* Track = MovieScene->FindTrack(TrackClass, RoleBinding()))
	{
		return Track;
	}

	MovieScene->Modify();
	UMovieSceneTrack* Track = MovieScene->AddTrack(TrackClass, RoleBinding());
	if (Track && Sequencer.IsValid())
	{
		Sequencer->OnAddTrack(Track, RoleBinding());
	}
	return Track;
}

int32 FAnimBenchToolkit::AddFootSyncMarkers(FText& OutMessage, const bool bAsk, const FName LeftFoot, const FName RightFoot)
{
	using namespace AnimBenchTimingPrivate;

	FAnimBenchFootBones Bones;
	if (!ResolveFootBones(LeftFoot, RightFoot, bAsk, Bones))
	{
		OutMessage = LOCTEXT("FootNoBones", "Foot sync markers need the character's foot bones: none were picked (Project Settings > AnimBench > Foot Tools).");
		return -1;
	}

	FText Error;
	const UAnimSequence* Baked = BakeToTransientAnimation(Error);
	if (!Baked)
	{
		OutMessage = Error;
		return -1;
	}

	FAnimBenchFootAnalysis Analysis;
	FString AnalysisError;
	if (!AnimBenchAnalyzeFeet(*Baked, Bones.LeftFoot, Bones.RightFoot, Analysis, AnalysisError))
	{
		OutMessage = FText::FromString(AnalysisError);
		return -1;
	}

	if (Analysis.LeftPlants.IsEmpty() && Analysis.RightPlants.IsEmpty())
	{
		OutMessage = LOCTEXT("FootNoPlants", "No foot plants found: the feet barely move up and down. Foot sync markers are for walks, jogs, runs and strafes.");
		return 0;
	}

	UMovieScene* MovieScene = Sequence->GetMovieScene();
	const FFrameRate TickResolution = MovieScene->GetTickResolution();
	const FFrameNumber Start = MovieScene->GetPlaybackRange().GetLowerBoundValue();
	const FFrameNumber OneFrame = FMath::Max(FFrameNumber(1), FFrameRate::TransformTime(FFrameTime(1), MovieScene->GetDisplayRate(), TickResolution).FloorToFrame());

	const FScopedTransaction Transaction(LOCTEXT("AddFootSyncMarkers", "Add Foot Sync Markers"));
	UMovieSceneTrack* Track = FindOrAddCharacterTrack(UAnimBenchSyncMarkerTrack::StaticClass());
	if (!Track)
	{
		OutMessage = LOCTEXT("FootNoCharacter", "There is no character yet. Set a Preview Mesh first.");
		return -1;
	}

	Track->Modify();
	for (UMovieSceneSection* Section : TArray<UMovieSceneSection*>(Track->GetAllSections()))
	{
		const UAnimBenchMarkerSection* Marker = Cast<UAnimBenchMarkerSection>(Section);
		if (Marker && (Marker->MarkerName == LeftFootMarker || Marker->MarkerName == RightFootMarker))
		{
			Track->RemoveSection(*Section);
		}
	}

	auto AddMarkers = [&](const TArray<float>& Times, const FName Name)
	{
		for (const float Time : Times)
		{
			const FFrameNumber Frame = Start + TickResolution.AsFrameTime(Time).RoundToFrame();
			const TRange<FFrameNumber> Range(Frame, Frame + OneFrame);
			UAnimBenchMarkerSection* Marker = Cast<UAnimBenchMarkerSection>(Track->CreateNewSection());
			Marker->MarkerName = Name;
			Marker->SetRange(Range);
			Marker->SetRowIndex(FreeRow(*Track, Range));
			Track->AddSection(*Marker);
		}
	};
	AddMarkers(Analysis.LeftPlants, LeftFootMarker);
	AddMarkers(Analysis.RightPlants, RightFootMarker);

	if (Sequencer.IsValid())
	{
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
	}

	const int32 Count = Analysis.LeftPlants.Num() + Analysis.RightPlants.Num();
	OutMessage = FText::Format(LOCTEXT("FootMarkersAdded", "Added {0} foot sync markers ({1} LeftFootDown, {2} RightFootDown) on the Sync Markers track."),
		Count, Analysis.LeftPlants.Num(), Analysis.RightPlants.Num());
	return Count;
}

int32 FAnimBenchToolkit::AddFootstepNotifies(const TSubclassOf<UAnimNotify> NotifyClass, FText& OutMessage, const bool bAsk)
{
	using namespace AnimBenchTimingPrivate;

	if (!NotifyClass || NotifyClass->HasAnyClassFlags(CLASS_Abstract))
	{
		OutMessage = LOCTEXT("FootstepNoClass", "Pick a notify class for the footsteps.");
		return -1;
	}

	UMovieScene* MovieScene = Sequence ? Sequence->GetMovieScene() : nullptr;
	if (!MovieScene || !RoleBinding().IsValid())
	{
		OutMessage = LOCTEXT("FootNoCharacter", "There is no character yet. Set a Preview Mesh first.");
		return -1;
	}

	auto FindMarkerFrames = [this, MovieScene]()
	{
		TArray<FFrameNumber> Frames;
		if (const UMovieSceneTrack* Track = MovieScene->FindTrack(UAnimBenchSyncMarkerTrack::StaticClass(), RoleBinding()))
		{
			for (const UMovieSceneSection* Section : Track->GetAllSections())
			{
				const UAnimBenchMarkerSection* Marker = Cast<UAnimBenchMarkerSection>(Section);
				if (Marker && (Marker->MarkerName == LeftFootMarker || Marker->MarkerName == RightFootMarker))
				{
					Frames.Add(Marker->GetInclusiveStartFrame());
				}
			}
		}
		Frames.Sort();
		return Frames;
	};

	// One undo step, including the foot markers when they have to be added first.
	const FScopedTransaction Transaction(LOCTEXT("AddFootstepNotifies", "Add Footstep Notifies"));
	TArray<FFrameNumber> Frames = FindMarkerFrames();
	if (Frames.IsEmpty())
	{
		FText MarkerMessage;
		if (AddFootSyncMarkers(MarkerMessage, bAsk) <= 0)
		{
			OutMessage = MarkerMessage;
			return -1;
		}
		Frames = FindMarkerFrames();
	}

	UMovieSceneTrack* Track = FindOrAddCharacterTrack(UAnimBenchNotifyTrack::StaticClass());
	if (!Track)
	{
		OutMessage = LOCTEXT("FootNoCharacter", "There is no character yet. Set a Preview Mesh first.");
		return -1;
	}

	// Footsteps of this class added before are replaced, so running it again does not double them.
	Track->Modify();
	for (UMovieSceneSection* Section : TArray<UMovieSceneSection*>(Track->GetAllSections()))
	{
		const UAnimBenchNotifySection* Notify = Cast<UAnimBenchNotifySection>(Section);
		if (Notify && Notify->Notify && Notify->Notify->GetClass() == NotifyClass)
		{
			Track->RemoveSection(*Section);
		}
	}

	const FFrameNumber OneFrame = FMath::Max(FFrameNumber(1), FFrameRate::TransformTime(FFrameTime(1), MovieScene->GetDisplayRate(), MovieScene->GetTickResolution()).FloorToFrame());
	for (const FFrameNumber Frame : Frames)
	{
		const TRange<FFrameNumber> Range(Frame, Frame + OneFrame);
		UAnimBenchNotifySection* Section = Cast<UAnimBenchNotifySection>(Track->CreateNewSection());
		Section->Notify = NewObject<UAnimNotify>(Section, NotifyClass, NAME_None, RF_Transactional);
		Section->SetRange(Range);
		Section->SetRowIndex(FreeRow(*Track, Range));
		Track->AddSection(*Section);
	}

	if (Sequencer.IsValid())
	{
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
	}

	OutMessage = FText::Format(LOCTEXT("FootstepsAdded", "Added {0} {1} notifies on the Notifies track, one at each foot sync marker."), Frames.Num(),
		NotifyClass->GetDisplayNameText());
	return Frames.Num();
}

bool FAnimBenchToolkit::MeasureMoveSpeed(FVector2D& OutVelocity, float& OutSpeed, float& OutDirection, FText& OutMessage, const bool bAsk)
{
	OutVelocity = FVector2D::ZeroVector;
	OutSpeed = 0.f;
	OutDirection = 0.f;

	FAnimBenchFootBones Bones;
	if (!ResolveFootBones(NAME_None, NAME_None, bAsk, Bones))
	{
		OutMessage = LOCTEXT("SpeedNoBones", "Measuring the speed needs the character's foot bones: none were picked (Project Settings > AnimBench > Foot Tools).");
		return false;
	}

	FText Error;
	const UAnimSequence* Baked = BakeToTransientAnimation(Error);
	if (!Baked)
	{
		OutMessage = Error;
		return false;
	}

	FAnimBenchFootAnalysis Analysis;
	FString AnalysisError;
	if (!AnimBenchAnalyzeFeet(*Baked, Bones.LeftFoot, Bones.RightFoot, Analysis, AnalysisError))
	{
		OutMessage = FText::FromString(AnalysisError);
		return false;
	}

	if (!Analysis.bTravels)
	{
		OutMessage = LOCTEXT("SpeedNone", "The animation does not travel: the root does not move and the feet do not step.");
		return false;
	}

	OutVelocity = Analysis.Velocity;
	OutSpeed = Analysis.GetSpeed();
	OutDirection = Analysis.GetDirection(Bones.ForwardYaw);
	OutMessage = FText::Format(LOCTEXT("SpeedResult", "Travels {0} cm/s, {1} ({2} degrees), measured from {3}."),
		FText::AsNumber(FMath::RoundToInt32(OutSpeed)), FText::FromString(AnimBenchDescribeDirection(OutDirection)), FText::AsNumber(FMath::RoundToInt32(OutDirection)),
		Analysis.bFromRoot ? LOCTEXT("SpeedFromRoot", "the root motion") : LOCTEXT("SpeedFromFeet", "the planted feet (in place)"));
	return true;
}

TArray<FString> FAnimBenchToolkit::GetShownPreviewAttachments() const
{
	return PreviewAttachments ? PreviewAttachments->GetShownNames() : TArray<FString>();
}

void FAnimBenchToolkit::OpenSkeletonEditor() const
{
	const USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	USkeleton* Skeleton = MeshComponent && MeshComponent->GetSkeletalMeshAsset() ? MeshComponent->GetSkeletalMeshAsset()->GetSkeleton() : nullptr;
	if (Skeleton && GEditor)
	{
		GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Skeleton);
	}
}

TSharedRef<SWidget> FAnimBenchToolkit::MakeTimingMenu()
{
	FMenuBuilder MenuBuilder(/*bShouldCloseWindowAfterMenuSelection*/ true, GetToolkitCommands());
	MenuBuilder.BeginSection("Feet", LOCTEXT("TimingFeetSection", "Feet (walks, jogs, runs, strafes)"));

	MenuBuilder.AddMenuEntry(
		LOCTEXT("AddFootSyncMarkers", "Add Foot Sync Markers"),
		LOCTEXT("AddFootSyncMarkersTooltip", "Finds where the feet plant in the animation (the clips plus your keys) and puts LeftFootDown and RightFootDown markers on the Sync Markers track, replacing the ones added before. They are exported with the animation."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "AnimNotifyEditor.AnimSyncMarker"),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]()
		{
			FText Message;
			const int32 Count = AddFootSyncMarkers(Message);
			AnimBenchDialogs::Notify(Message, Count > 0);
		})));

	MenuBuilder.AddSubMenu(
		LOCTEXT("AddFootstepNotifies", "Add Footstep Notifies at Markers"),
		LOCTEXT("AddFootstepNotifiesTooltip", "Pick a notify class (for example your footstep Blueprint): a notify goes on the Notifies track at each foot sync marker. The markers are added first when there are none. Notifies of that class added before are replaced."),
		FNewMenuDelegate::CreateSPLambda(this, [this](FMenuBuilder& SubMenu)
		{
			FClassViewerInitializationOptions Options;
			Options.Mode = EClassViewerMode::ClassPicker;
			Options.DisplayMode = EClassViewerDisplayMode::ListView;
			Options.bShowNoneOption = false;
			Options.ClassFilters.Add(MakeShared<AnimBenchTimingPrivate::FNotifyClassFilter>());
			SubMenu.AddWidget(
				SNew(SBox)
				.WidthOverride(320)
				.HeightOverride(360)
				[
					FModuleManager::LoadModuleChecked<FClassViewerModule>("ClassViewer").CreateClassViewer(Options,
						FOnClassPicked::CreateSPLambda(this, [this](UClass* PickedClass)
						{
							FSlateApplication::Get().DismissAllMenus();
							FText Message;
							const int32 Count = AddFootstepNotifies(PickedClass, Message);
							AnimBenchDialogs::Notify(Message, Count > 0);
						}))
				],
				FText::GetEmpty(), /*bNoIndent*/ true);
		}),
		false,
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "AnimNotifyEditor.AnimNotify"));

	MenuBuilder.AddMenuEntry(
		LOCTEXT("MeasureMoveSpeed", "Measure Move Speed"),
		LOCTEXT("MeasureMoveSpeedTooltip", "How fast and which way the animation travels: from the root motion when it has some, otherwise from the planted feet. Use it to place the animation on a blend space."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Info"),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]()
		{
			FVector2D Velocity;
			float Speed = 0.f;
			float Direction = 0.f;
			FText Message;
			const bool bOk = MeasureMoveSpeed(Velocity, Speed, Direction, Message);
			AnimBenchDialogs::Notify(Message, bOk);
		})));

	MenuBuilder.EndSection();
	return MenuBuilder.MakeWidget();
}

void FAnimBenchToolkit::SetCurrentFrame(int32 Frame)
{
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	if (Sequencer.IsValid() && MovieScene)
	{
		Sequencer->SetLocalTime(FFrameRate::TransformTime(FFrameTime(Frame), MovieScene->GetDisplayRate(), MovieScene->GetTickResolution()), ESnapTimeMode::STM_None);
	}
}

int32 FAnimBenchToolkit::GetCurrentFrame() const
{
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	if (!Sequencer.IsValid() || !MovieScene)
	{
		return 0;
	}
	return FFrameRate::TransformTime(Sequencer->GetLocalTime().Time, MovieScene->GetTickResolution(), MovieScene->GetDisplayRate()).RoundToFrame().Value;
}

void FAnimBenchToolkit::GetViewAidCounts(int32& OutGhosts, int32& OutTrajectoryPoints) const
{
	OutGhosts = ViewAids ? ViewAids->GetNumVisibleGhosts() : 0;
	OutTrajectoryPoints = ViewAids ? ViewAids->GetNumTrajectoryPoints() : 0;
}

TSharedRef<SWidget> FAnimBenchToolkit::MakeOnionSkinMenu()
{
	FMenuBuilder MenuBuilder(/*bShouldCloseWindowAfterMenuSelection*/ false, nullptr);
	const auto Changed = [this]()
	{
		GetMutableDefault<UAnimBenchViewSettings>()->SaveConfig();
		if (ViewAids)
		{
			ViewAids->MarkDirty();
		}
	};
	const auto MakeCountBox = [Changed](int32 UAnimBenchViewSettings::* Member, int32 Min, int32 Max, const FText& Tooltip) -> TSharedRef<SWidget>
	{
		return SNew(SBox)
			.WidthOverride(70.0f)
			[
				SNew(SSpinBox<int32>)
				.MinValue(Min)
				.MaxValue(Max)
				.ToolTipText(Tooltip)
				.Value_Lambda([Member]() { return GetDefault<UAnimBenchViewSettings>()->*Member; })
				.OnValueChanged_Lambda([Member, Changed](int32 Value)
				{
					GetMutableDefault<UAnimBenchViewSettings>()->*Member = Value;
					Changed();
				})
			];
	};

	MenuBuilder.BeginSection("OnionSkin", LOCTEXT("OnionSkinSection", "Onion skin"));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("ShowOnionSkin", "Show Onion Skin"),
		LOCTEXT("ShowOnionSkinTooltip", "Show see-through copies of the character on frames before (blue) and after (green) the playhead."),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([Changed]()
			{
				UAnimBenchViewSettings* Settings = GetMutableDefault<UAnimBenchViewSettings>();
				Settings->bShowOnionSkin = !Settings->bShowOnionSkin;
				Changed();
			}),
			FCanExecuteAction(),
			FIsActionChecked::CreateLambda([]() { return GetDefault<UAnimBenchViewSettings>()->bShowOnionSkin; })),
		NAME_None,
		EUserInterfaceActionType::ToggleButton);
	MenuBuilder.AddWidget(MakeCountBox(&UAnimBenchViewSettings::GhostsBefore, 0, 10, LOCTEXT("BeforeTooltip", "How many ghosts before the playhead.")), LOCTEXT("GhostsBefore", "Ghosts Before"));
	MenuBuilder.AddWidget(MakeCountBox(&UAnimBenchViewSettings::GhostsAfter, 0, 10, LOCTEXT("AfterTooltip", "How many ghosts after the playhead.")), LOCTEXT("GhostsAfter", "Ghosts After"));
	MenuBuilder.AddWidget(MakeCountBox(&UAnimBenchViewSettings::GhostStep, 1, 60, LOCTEXT("StepTooltip", "Frames between ghosts.")), LOCTEXT("GhostStep", "Frames Between"));
	MenuBuilder.EndSection();

	MenuBuilder.BeginSection("Trajectories", LOCTEXT("TrajectoriesSection", "Trajectories"));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("ShowTrajectories", "Show Trajectories"),
		LOCTEXT("ShowTrajectoriesTooltip", "Draw the path of each selected control across the playback range, with a dot on every frame. The white dot is the playhead."),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([Changed]()
			{
				UAnimBenchViewSettings* Settings = GetMutableDefault<UAnimBenchViewSettings>();
				Settings->bShowTrajectories = !Settings->bShowTrajectories;
				Changed();
			}),
			FCanExecuteAction(),
			FIsActionChecked::CreateLambda([]() { return GetDefault<UAnimBenchViewSettings>()->bShowTrajectories; })),
		NAME_None,
		EUserInterfaceActionType::ToggleButton);
	MenuBuilder.EndSection();
	return MenuBuilder.MakeWidget();
}

TSharedRef<SWidget> FAnimBenchToolkit::MakeRoleMenu()
{
	FMenuBuilder MenuBuilder(/*bShouldCloseWindowAfterMenuSelection*/ true, nullptr);
	MenuBuilder.BeginSection("Roles", LOCTEXT("RolesSection", "The tools act on"));
	for (int32 Role = 0; Sequence && Role < Sequence->GetNumRoles(); ++Role)
	{
		MenuBuilder.AddMenuEntry(
			FText::FromName(Sequence->GetRoleName(Role)),
			FText::FromString(Sequence->RoleMesh(Role).GetAssetName()),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateSPLambda(this, [this, Role]() { SetActiveRole(Role); }),
				FCanExecuteAction(),
				FIsActionChecked::CreateSPLambda(this, [this, Role]() { return ActiveRole == Role; })),
			NAME_None,
			EUserInterfaceActionType::RadioButton);
	}
	MenuBuilder.EndSection();
	return MenuBuilder.MakeWidget();
}

TSharedRef<SWidget> FAnimBenchToolkit::MakePoseMenu()
{
	FMenuBuilder MenuBuilder(/*bShouldCloseWindowAfterMenuSelection*/ true, nullptr);
	const auto AnySelected = [this]()
	{
		UMovieSceneControlRigParameterSection* Section = nullptr;
		const UControlRig* ControlRig = GetRigAndSection(Section);
		return ControlRig && !ControlRig->GetHierarchy()->GetSelectedKeys(ERigElementType::Control).IsEmpty();
	};

	MenuBuilder.BeginSection("Pose", LOCTEXT("PoseSection", "Pose at the playhead"));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("CopyPose", "Copy Pose"),
		LOCTEXT("CopyPoseTooltip", "Copy the pose of the selected controls, or of every control when none is selected."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "GenericCommands.Copy"),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, AnySelected]() { CopyPose(AnySelected()); })));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("PastePoseEntry", "Paste Pose"),
		LOCTEXT("PastePoseTooltip", "Paste the copied pose at the playhead and key it."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "GenericCommands.Paste"),
		FUIAction(
			FExecuteAction::CreateSPLambda(this, [this]() { PastePose(/*bMirrored*/ false); }),
			FCanExecuteAction::CreateSP(this, &FAnimBenchToolkit::HasCopiedPose)));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("PastePoseMirroredEntry", "Paste Pose Mirrored"),
		LOCTEXT("PastePoseMirroredTooltip", "Paste the copied pose onto the other side and key it: a left arm's pose goes onto the right arm, and the other way round."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "GenericCommands.Paste"),
		FUIAction(
			FExecuteAction::CreateSPLambda(this, [this]() { PastePose(/*bMirrored*/ true); }),
			FCanExecuteAction::CreateSP(this, &FAnimBenchToolkit::HasCopiedPose)));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("MirrorPoseEntry", "Mirror Pose"),
		LOCTEXT("MirrorPoseTooltip", "Mirror the whole pose at the playhead (left onto right and right onto left) and key it. Left and right are matched by name, with the rules in Project Settings > Engine > Animation > Mirroring (_l and _r, Left and Right, and similar by default)."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Refresh"),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { MirrorPose(); })));
	MenuBuilder.EndSection();

	MenuBuilder.BeginSection("AutoPose", LOCTEXT("AutoPoseSection", "Auto Pose"));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("AutoPoseEntry", "Auto Pose"),
		LOCTEXT("AutoPoseTooltip", "Places the rest of the body to suit the hands and feet: the hips, spine, clavicles, neck and head move so a hand reaches its IK control, the weight stays over the feet and the head follows the reach. Selected controls stay as they are. Keyed on the Auto-pose layer at the playhead, only for this pose: turn the layer off to compare, delete it to reject. A hand reaches only while its arm is on IK."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Adjust"),
		FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchToolkit::AutoPoseFromMenu)));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("AutoPoseAfterDragEntry", "Auto Pose After Dragging"),
		LOCTEXT("AutoPoseAfterDragTooltip", "Each time you finish dragging a hand or foot IK control in the viewport, Auto Pose places the rest of the body to suit it (the selected controls stay). Its own undo step: Ctrl+Z once takes the body back, twice the drag too. Dragging any other control does nothing more. Kept per user."),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateSPLambda(this, [this]() { SetAutoPoseAfterDrag(!IsAutoPoseAfterDragOn()); }),
			FCanExecuteAction(),
			FIsActionChecked::CreateSP(this, &FAnimBenchToolkit::IsAutoPoseAfterDragOn)),
		NAME_None,
		EUserInterfaceActionType::ToggleButton);
	MenuBuilder.EndSection();
	return MenuBuilder.MakeWidget();
}

TSharedRef<SWidget> FAnimBenchToolkit::MakeBaseAnimationMenu()
{
	FMenuBuilder MenuBuilder(/*bShouldCloseWindowAfterMenuSelection*/ true, nullptr);
	MenuBuilder.BeginSection("BaseAnimation", LOCTEXT("BaseAnimationSection", "Build on an animation"));

	if (RoleMesh().IsNull())
	{
		MenuBuilder.AddWidget(SNew(STextBlock).Text(LOCTEXT("BaseAnimationNoMesh", "Pick a Preview Mesh first.")), FText::GetEmpty());
	}
	else
	{
		MenuBuilder.AddWidget(MakeAnimationPicker([this](UAnimSequenceBase* Animation)
		{
			FText Error;
			if (!SetBaseAnimation(Animation, Error))
			{
				FNotificationInfo Info(Error);
				Info.ExpireDuration = 6.f;
				FSlateNotificationManager::Get().AddNotification(Info);
			}
		}, TEXT("AnimBenchBaseAnimationPicker")), FText::GetEmpty(), /*bNoIndent*/ true);
	}
	MenuBuilder.EndSection();

	if (!RoleMesh().IsNull())
	{
		MenuBuilder.AddSeparator();
		MenuBuilder.AddSubMenu(
			LOCTEXT("MatchAnimationEntry", "Match Selected to Animation"),
			LOCTEXT("MatchAnimationTooltip", "Key the selected controls so they land where another animation puts them (the feet and knees of another idle, for example). The animation under the rig and the other controls stay as they are. Pick the frames, then the animation."),
			FNewMenuDelegate::CreateSP(this, &FAnimBenchToolkit::FillMatchAnimationMenu),
			/*bInOpenSubMenuOnClick*/ false,
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Snap"),
			/*bInShouldCloseWindowAfterMenuSelection*/ false); // stays open while the frames are picked
	}

	const UMovieSceneSkeletalAnimationTrack* Track = Sequence->GetMovieScene()->FindTrack<UMovieSceneSkeletalAnimationTrack>(RoleBinding());
	if (Track && !Track->GetAllSections().IsEmpty())
	{
		MenuBuilder.AddSeparator();
		MenuBuilder.AddMenuEntry(
			LOCTEXT("KeyPoseAndRemoveClipsEntry", "Key Pose and Remove Clips"),
			LOCTEXT("KeyPoseAndRemoveClipsTooltip", "Key the animation's pose at the playhead onto the Control Rig, then remove the animation clips. The character keeps the pose, now as rig keys you can edit. Keys on this frame stay on top of it; keys on other frames don't change it. Use it to start from a pose taken from an animation, or to take poses from several animations onto different frames."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Sequencer.KeyTriangle20"),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this]()
			{
				FText Error;
				if (!KeyPoseAndRemoveClips(Error))
				{
					AnimBenchToolkitPrivate::ShowToast(Error, false);
				}
			})));
		MenuBuilder.AddMenuEntry(
			LOCTEXT("BakeClipsEntry", "Bake Clips to Rig Keys"),
			LOCTEXT("BakeClipsTooltip", "Key the pose on every frame of the playback range onto the Control Rig, then remove the animation clips. The animation becomes rig keys you can edit one by one. Keys the rig already had are replaced on those frames."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Sequencer.SetKeyAll"),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this]()
			{
				FText Error;
				if (!BakeClipsToRigKeys(Error))
				{
					AnimBenchToolkitPrivate::ShowToast(Error, false);
				}
			})));
		MenuBuilder.AddMenuEntry(
			LOCTEXT("RemoveClips", "Remove Animation Clips"),
			LOCTEXT("RemoveClipsTooltip", "Remove every animation clip under the Control Rig. The keys on the rig stay."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Delete"),
			FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchToolkit::RemoveAllAnimationClips)));
	}
	return MenuBuilder.MakeWidget();
}

TSharedRef<SWidget> FAnimBenchToolkit::MakeAnimationPicker(TFunction<void(UAnimSequenceBase*)> OnPicked, const FString& SettingsName)
{
	// The animations the character can use (its skeleton, no Montages or mesh-space additives).
	const auto Pick = [OnPicked](const FAssetData& Asset)
	{
		FSlateApplication::Get().DismissAllMenus();
		OnPicked(Cast<UAnimSequenceBase>(Asset.GetAsset()));
	};
	FAssetPickerConfig Config;
	Config.OnAssetSelected = FOnAssetSelected::CreateSPLambda(this, Pick);
	Config.OnAssetEnterPressed = FOnAssetEnterPressed::CreateSPLambda(this, [Pick](const TArray<FAssetData>& Assets)
	{
		if (!Assets.IsEmpty())
		{
			Pick(Assets[0]);
		}
	});
	Config.OnShouldFilterAsset = FOnShouldFilterAsset::CreateSPLambda(this, [this](const FAssetData& Asset)
	{
		return !Sequence->CanUseAsBaseAnimation(Asset, ActiveRole);
	});
	Config.Filter.ClassPaths.Add(UAnimSequenceBase::StaticClass()->GetClassPathName());
	Config.Filter.bRecursiveClasses = true;
	Config.bAllowNullSelection = false;
	Config.bAddFilterUI = true;
	Config.bShowTypeInColumnView = false;
	Config.InitialAssetViewType = EAssetViewType::List;
	Config.SaveSettingsName = SettingsName;
	Config.bFocusSearchBoxWhenOpened = true;

	const USequencerSettings* Settings = Sequencer.IsValid() ? Sequencer->GetSequencerSettings() : nullptr;
	FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
	return SNew(SBox)
		.WidthOverride(Settings ? Settings->GetAssetBrowserWidth() : 500.f)
		.HeightOverride(Settings ? Settings->GetAssetBrowserHeight() : 400.f)
		[
			ContentBrowser.Get().CreateAssetPicker(Config)
		];
}

void FAnimBenchToolkit::FillMatchAnimationMenu(FMenuBuilder& MenuBuilder)
{
	// Picking the animation closes the menus (MakeAnimationPicker).
	MenuBuilder.BeginSection("MatchFrames", LOCTEXT("MatchAnimationFramesSection", "Frames"));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("MatchAnimationRange", "Playback Range"),
		LOCTEXT("MatchAnimationRangeTooltip", "Key every frame of the playback range: the controls follow the other animation's motion. Frame N takes its frame N; a shorter animation loops."),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { bMatchAnimationWholeRange = true; }), FCanExecuteAction(),
			FIsActionChecked::CreateSPLambda(this, [this]() { return bMatchAnimationWholeRange; })),
		NAME_None, EUserInterfaceActionType::RadioButton);
	MenuBuilder.AddMenuEntry(
		LOCTEXT("MatchAnimationFrame", "This Frame"),
		LOCTEXT("MatchAnimationFrameTooltip", "Key the playhead's frame only, with the other animation's pose at the same time."),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { bMatchAnimationWholeRange = false; }), FCanExecuteAction(),
			FIsActionChecked::CreateSPLambda(this, [this]() { return !bMatchAnimationWholeRange; })),
		NAME_None, EUserInterfaceActionType::RadioButton);
	MenuBuilder.EndSection();

	MenuBuilder.BeginSection("MatchAnimation", LOCTEXT("MatchAnimationPickSection", "Match the selected controls to"));
	MenuBuilder.AddWidget(MakeAnimationPicker([this](UAnimSequenceBase* Animation)
	{
		FText Error;
		const int32 Keyed = MatchSelectedToAnimation(Animation, bMatchAnimationWholeRange, Error);
		if (Keyed == 0)
		{
			AnimBenchToolkitPrivate::ShowToast(Error, false);
			return;
		}
		AnimBenchToolkitPrivate::ShowToast(FText::Format(LOCTEXT("MatchAnimationDone", "{0} {0}|plural(one=control,other=controls) matched to {1}."),
			Keyed, FText::FromString(Animation->GetName())), true);
	}, TEXT("AnimBenchMatchAnimationPicker")), FText::GetEmpty(), /*bNoIndent*/ true);
	MenuBuilder.EndSection();
}

TArray<UMovieSceneSection*> FAnimBenchToolkit::GetAllAnimationClips() const
{
	TArray<UMovieSceneSection*> Clips;
	for (UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneSkeletalAnimationTrack::StaticClass(), RoleBinding()))
	{
		Clips.Append(Track->GetAllSections());
	}
	return Clips;
}

UControlRig* FAnimBenchToolkit::GetRigAndSection(UMovieSceneControlRigParameterSection*& OutSection) const
{
	OutSection = nullptr;
	// The tabs (the Pose Library) are made before the character has a binding.
	if (!Sequence || !Sequence->GetMovieScene() || !RoleBinding().IsValid())
	{
		return nullptr;
	}
	for (UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), RoleBinding()))
	{
		UMovieSceneControlRigParameterTrack* RigTrack = Cast<UMovieSceneControlRigParameterTrack>(Track);
		if (UControlRig* ControlRig = RigTrack->GetControlRig())
		{
			OutSection = Cast<UMovieSceneControlRigParameterSection>(RigTrack->GetSectionToKey());
			if (!OutSection && !RigTrack->GetAllSections().IsEmpty())
			{
				OutSection = Cast<UMovieSceneControlRigParameterSection>(RigTrack->GetAllSections()[0]);
			}
			return ControlRig;
		}
	}
	return nullptr;
}

TArray<FName> FAnimBenchToolkit::GetKeyableControls(UControlRig& ControlRig, const UMovieSceneControlRigParameterSection* Section, bool bOnlySelected) const
{
	URigHierarchy* Hierarchy = ControlRig.GetHierarchy();
	const TArray<FRigElementKey> Selected = bOnlySelected ? Hierarchy->GetSelectedKeys(ERigElementType::Control) : TArray<FRigElementKey>();

	TArray<FName> Controls;
	Hierarchy->ForEach<FRigControlElement>([&](FRigControlElement* Control) -> bool
	{
		const bool bKeyable = Control->Settings.IsAnimatable()
			&& (!Section || Section->GetControlNameMask(Control->GetFName()))
			&& (!bOnlySelected || Selected.Contains(Control->GetKey()));
		if (bKeyable)
		{
			Controls.Add(Control->GetFName());
		}
		return true;
	});
	return Controls;
}

void FAnimBenchToolkit::EvaluateCharacterNow()
{
	if (Sequencer.IsValid())
	{
		Sequencer->ForceEvaluate();
	}
	if (USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent())
	{
		// Without a tick function the animation (and the Control Rig in it) is evaluated right here, on this thread.
		MeshComponent->TickAnimation(0.f, false);
		MeshComponent->RefreshBoneTransforms();
	}
}

TMap<FName, FTransform> FAnimBenchToolkit::CaptureRigOutput(UControlRig& ControlRig, const TArray<FName>& Controls) const
{
	TMap<FName, FTransform> Output;
	URigHierarchy* Hierarchy = ControlRig.GetHierarchy();
	const bool bFKRig = ControlRig.IsA<UFKControlRig>();
	for (const FName& Name : Controls)
	{
		// Looked up each time: the rig may rebuild its hierarchy when the timeline changes, which moves the elements.
		FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		if (!Control)
		{
			continue;
		}
		if (!bFKRig)
		{
			// A layered rig: where a transform control ends up in the rig (its global transform), or a channel's final value (the
			// animation's value from the backwards solve, with the key added to it).
			Output.Add(Name, AnimBenchToolkitPrivate::IsTransformControl(*Control)
				? Hierarchy->GetGlobalTransform(Hierarchy->GetIndex(Control->GetKey()))
				: Hierarchy->GetControlValue(Control, ERigControlValueType::Current).GetAsTransform(Control->Settings.ControlType, Control->Settings.PrimaryAxis));
			continue;
		}

		// The FK rig adds its keys to the bone (or curve) of the same name.
		const bool bCurve = Control->Settings.ControlType == ERigControlType::Float;
		const ERigElementType TargetType = bCurve ? ERigElementType::Curve : ERigElementType::Bone;
		const FRigElementKey Target(UFKControlRig::GetControlTargetName(Name, TargetType), TargetType);
		const int32 TargetIndex = Hierarchy->GetIndex(Target);
		if (TargetIndex == INDEX_NONE)
		{
			continue;
		}
		Output.Add(Name, bCurve ? FTransform(FVector(Hierarchy->GetCurveValue(Target), 0.0, 0.0)) : Hierarchy->GetLocalTransform(TargetIndex));
	}
	return Output;
}

int32 FAnimBenchToolkit::KeyPose(bool bOnlySelected)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig)
	{
		return 0;
	}
	const TArray<FName> Controls = GetKeyableControls(*ControlRig, Section, bOnlySelected);
	if (Controls.IsEmpty())
	{
		return 0;
	}

	const FScopedTransaction Transaction(LOCTEXT("KeyPose", "Key Pose"));
	KeyControlsNow(*ControlRig, Section, Controls);
	return Controls.Num();
}

void FAnimBenchToolkit::KeyControlsNow(UControlRig& ControlRig, UMovieSceneControlRigParameterSection* Section, const TArray<FName>& Controls)
{
	if (Section)
	{
		Section->Modify();
	}
	const FRigControlModifiedContext Context(EControlRigSetKey::Always);
	for (const FName& Name : Controls)
	{
		// Setting a control to its own value with "always key" keys it at the playhead, the same way a gizmo drag does.
		ControlRig.SetControlValueImpl(Name, ControlRig.GetControlValue(Name), /*bNotify*/ true, Context, /*bSetupUndo*/ false);
	}
	if (Sequencer.IsValid())
	{
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
	}
}

bool FAnimBenchToolkit::KeyPoseAndRemoveClips(FText& OutError)
{
	if (!Sequencer.IsValid())
	{
		return false;
	}
	// A key on another frame holds (or blends) into this one, and when a base animation was set under it, it was keyed to undo that
	// animation there (Keep Keyed Poses). Measured with it, the pose would be the old key's, not the clip's: the second of two poses
	// taken from two animations would come out as the first. Keys on this very frame are the user's edits to this pose and stay in.
	const FFrameNumber Frame = Sequencer->GetLocalTime().Time.RoundToFrame();
	UMovieSceneControlRigParameterSection* Section = nullptr;
	GetRigAndSection(Section);
	const bool bClipsOnly = Section && !HasRigKeyAt(Section, Frame);
	return KeyClipsOntoRig({ Frame }, LOCTEXT("KeyPoseAndRemoveClips", "Key Pose and Remove Clips"), OutError, bClipsOnly);
}

bool FAnimBenchToolkit::HasRigKeyAt(const UMovieSceneControlRigParameterSection* Section, FFrameNumber Frame)
{
	if (!Section)
	{
		return false;
	}
	for (const FMovieSceneFloatChannel* Channel : Section->GetChannelProxy().GetChannels<FMovieSceneFloatChannel>())
	{
		if (Channel && Channel != &Section->Weight && Channel->GetTimes().Contains(Frame))
		{
			return true;
		}
	}
	return false;
}

bool FAnimBenchToolkit::BakeClipsToRigKeys(FText& OutError)
{
	if (!Sequencer.IsValid())
	{
		return false;
	}
	return KeyClipsOntoRig(GetPlaybackRangeFrames(), LOCTEXT("BakeClipsToRigKeys", "Bake Clips to Rig Keys"), OutError);
}

TArray<FFrameNumber> FAnimBenchToolkit::GetPlaybackRangeFrames() const
{
	int32 StartFrame = 0, EndFrame = 0;
	Sequence->GetPlaybackFrames(StartFrame, EndFrame);
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	TArray<FFrameNumber> Frames;
	for (int32 Frame = StartFrame; Frame <= EndFrame; ++Frame)
	{
		Frames.Add(FFrameRate::TransformTime(FFrameTime(Frame), MovieScene->GetDisplayRate(), MovieScene->GetTickResolution()).RoundToFrame());
	}
	return Frames;
}

FAnimBenchToolkit::FMutedRigKeys FAnimBenchToolkit::MuteRigKeys(UMovieSceneControlRigParameterSection* Section)
{
	// With no keys a layered rig gives the pose underneath exactly (the FK rig too), so the float keys are set aside while that pose is
	// measured; the section must be marked changed to be read again. (The section's Weight does not do this: a layered rig ignores it.)
	FMutedRigKeys Muted;
	if (!Section)
	{
		return Muted;
	}
	for (FMovieSceneFloatChannel* Channel : Section->GetChannelProxy().GetChannels<FMovieSceneFloatChannel>())
	{
		if (Channel && Channel != &Section->Weight && Channel->GetNumKeys() > 0)
		{
			Muted.Channels.Add(Channel);
			Muted.Saved.Add(*Channel);
			Channel->GetData().Reset();
		}
	}
	Section->MarkAsChanged();
	return Muted;
}

void FAnimBenchToolkit::RestoreRigKeys(UMovieSceneControlRigParameterSection* Section, FMutedRigKeys& Muted)
{
	for (int32 Index = 0; Index < Muted.Channels.Num(); ++Index)
	{
		*Muted.Channels[Index] = MoveTemp(Muted.Saved[Index]);
	}
	if (Section && !Muted.Channels.IsEmpty())
	{
		Section->MarkAsChanged();
	}
	Muted = FMutedRigKeys();
}

bool FAnimBenchToolkit::KeyClipsOntoRig(const TArray<FFrameNumber>& Frames, const FText& TransactionText, FText& OutError, bool bClipsOnly)
{
	const TArray<UMovieSceneSection*> Clips = GetAllAnimationClips();
	if (Clips.IsEmpty())
	{
		OutError = LOCTEXT("KeepPoseNoClips", "There is no animation clip to take the pose from.");
		return false;
	}
	const FScopedBaseKeyLayer BaseKeys(*this); // the clips' pose goes into Base, under any layers
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig || !Sequencer.IsValid() || Frames.IsEmpty())
	{
		OutError = LOCTEXT("KeepPoseNoRig", "The character has no Control Rig to key the pose on.");
		return false;
	}

	// Booleans and enums are not added to the animation, so there is nothing to carry over for them.
	TArray<FName> Controls = GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false);
	Controls.RemoveAll([ControlRig](const FName& Name)
	{
		const FRigControlElement* Control = ControlRig->GetHierarchy()->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		return !Control || !Control->CanTreatAsAdditive();
	});

	// One undo step. A placed character (the second of a pair) does this in its own space, then is placed again by its keys (see
	// ApplyRolePlacement).
	const FScopedTransaction Transaction(TransactionText);
	const bool bPlaced = IsRolePlaced();
	if (bPlaced)
	{
		ApplyRolePlacement(FTransform::Identity, /*bPlaced*/ false);
	}

	// With the clips gone the pose underneath changes, so each frame is keyed again to give what it gave with them (KeyRigOutput).
	// Keys the rig already has on other frames keep their pose the same way.
	const FFrameTime SavedTime = Sequencer->GetLocalTime().Time;
	TArray<FKeyedPose> KeyedPoses = CaptureKeyedPoses();
	KeyedPoses.RemoveAll([&Frames](const FKeyedPose& Pose) { return Frames.Contains(Pose.Frame); });
	// A 43 frame walk takes about ten seconds on the FK rig, so long bakes show a progress bar.
	FScopedSlowTask Progress(Frames.Num() * 2.0f, TransactionText);
	Progress.MakeDialogDelayed(1.0f);

	// The clips' pose alone: the rig's keys are set aside while it is measured, and put back before anything is recorded for undo.
	FMutedRigKeys Muted = bClipsOnly ? MuteRigKeys(Section) : FMutedRigKeys();

	// What the rig produces on each frame with the clips.
	TArray<TMap<FName, FTransform>> Before;
	Before.Reserve(Frames.Num());
	for (const FFrameNumber& Frame : Frames)
	{
		Progress.EnterProgressFrame();
		Sequencer->SetLocalTimeDirectly(FFrameTime(Frame), /*bEvaluate*/ false);
		EvaluateCharacterNow();
		Before.Add(CaptureRigOutput(*ControlRig, Controls));
	}

	RestoreRigKeys(Section, Muted);

	Sequence->GetMovieScene()->Modify();
	RemoveAnimationClips(Clips);
	Sequencer->RestorePreAnimatedState();
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemRemoved);
	if (Section)
	{
		Section->Modify();
	}
	KeepKeyedPoses(KeyedPoses);

	for (int32 FrameIndex = 0; FrameIndex < Frames.Num(); ++FrameIndex)
	{
		Progress.EnterProgressFrame();

		// What is already keyed (on earlier frames too) is part of "After".
		Sequencer->SetLocalTimeDirectly(FFrameTime(Frames[FrameIndex]), /*bEvaluate*/ false);
		EvaluateCharacterNow();
		KeyRigOutput(*ControlRig, Controls, Before[FrameIndex]);
	}
	if (bPlaced)
	{
		ApplyRolePlacement(FTransform::Identity, /*bPlaced*/ true);
	}

	Sequencer->SetLocalTimeDirectly(SavedTime);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
	return true;
}

void FAnimBenchToolkit::KeyRigOutput(UControlRig& ControlRig, const TArray<FName>& Controls, const TMap<FName, FTransform>& Targets)
{
	// The rig adds each key to what comes from underneath: Output = Key * Underneath. The key that gives Target with today's
	// underneath is Target * Output^-1 * Key, for each FK control and each layered rig's channel. A layered rig's transform controls
	// are put where they were instead (their global transforms), the way a gizmo drag sets them: the rig solves again after each one,
	// so its children start from the right place. Each control is set with "always key", the way a gizmo drag keys it.
	const bool bFKRig = ControlRig.IsA<UFKControlRig>();
	const FRigControlModifiedContext Context(EControlRigSetKey::Always);
	URigHierarchy* Hierarchy = ControlRig.GetHierarchy();
	const TMap<FName, FTransform> Output = CaptureRigOutput(ControlRig, Controls);

	TArray<FName> PlacedControls;
	for (const FName& Name : Controls)
	{
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		const FTransform* Target = Targets.Find(Name);
		const FTransform* Current = Output.Find(Name);
		if (!Control || !Target || !Current)
		{
			continue;
		}
		if (!bFKRig && AnimBenchToolkitPrivate::IsTransformControl(*Control))
		{
			PlacedControls.Add(Name);
			continue;
		}
		const ERigControlType Type = Control->Settings.ControlType;
		const ERigControlAxis Axis = Control->Settings.PrimaryAxis;
		const FTransform Key = ControlRig.GetControlValue(Name).GetAsTransform(Type, Axis);
		FTransform NewKey = (*Target) * Current->Inverse() * Key;
		NewKey.NormalizeRotation();

		FRigControlValue Value;
		Value.SetFromTransform(NewKey, Type, Axis);
		ControlRig.SetControlValueImpl(Name, Value, /*bNotify*/ true, Context, /*bSetupUndo*/ false, /*bPrintPythonCommands*/ false, /*bFixEulerFlips*/ true);
	}

	// Placing a control moves the controls under it, and the rig does not list its controls parents first, so go over them again
	// until none has moved (a key at the same frame is replaced, not added). The rig solves after each one.
	for (int32 Pass = 0; Pass < 4 && !PlacedControls.IsEmpty(); ++Pass)
	{
		bool bMovedAny = false;
		for (const FName& Name : PlacedControls)
		{
			const FTransform* Target = Targets.Find(Name);
			const FTransform Current = Hierarchy->GetGlobalTransform(Hierarchy->GetIndex(FRigElementKey(Name, ERigElementType::Control)));
			if (!Target || (Pass > 0 && Current.Equals(*Target, 0.01)))
			{
				continue;
			}
			ControlRig.SetControlGlobalTransform(Name, *Target, /*bNotify*/ true, Context, /*bSetupUndo*/ false, /*bPrintPythonCommands*/ false, /*bFixEulerFlips*/ true);
			bMovedAny = true;
		}
		if (!bMovedAny)
		{
			break;
		}
	}
}

//------------------------------------------------------------------------------------------------
// Reading and keying single controls (scripts and agent tools, issue #32)
//------------------------------------------------------------------------------------------------

namespace AnimBenchToolkitPrivate
{
	/** Controls whose value is one number (FAnimBenchControlValue::Number) rather than a transform. */
	bool IsNumberControl(const FRigControlElement& Control)
	{
		switch (Control.Settings.ControlType)
		{
			case ERigControlType::Float:
			case ERigControlType::ScaleFloat:
			case ERigControlType::Integer:
			case ERigControlType::Bool:
				return true;
			default:
				return false;
		}
	}

	FRigControlValue NumberToValue(const FRigControlElement& Control, float Number)
	{
		switch (Control.Settings.ControlType)
		{
			case ERigControlType::Bool:
				return FRigControlValue::Make<bool>(Number > 0.5f);
			case ERigControlType::Integer:
				return FRigControlValue::Make<int32>(FMath::RoundToInt(Number));
			default:
				return FRigControlValue::Make<float>(Number);
		}
	}

	float ValueToNumber(const FRigControlElement& Control, const FRigControlValue& Value)
	{
		switch (Control.Settings.ControlType)
		{
			case ERigControlType::Bool:
				return Value.Get<bool>() ? 1.f : 0.f;
			case ERigControlType::Integer:
				return static_cast<float>(Value.Get<int32>());
			default:
				return Value.Get<float>();
		}
	}

	/** The section's channels that hold a control's keys. */
	TArray<FMovieSceneChannel*> GetControlChannels(UMovieSceneControlRigParameterSection& Section, const FRigControlElement& Control)
	{
		TArray<FMovieSceneChannel*> Channels;
		const FChannelMapInfo* Info = Section.ControlChannelMap.Find(Control.GetFName());
		if (!Info)
		{
			return Channels;
		}
		FMovieSceneChannelProxy& Proxy = Section.GetChannelProxy();
		auto AddChannels = [&Channels, Info](auto TypedChannels, int32 Count)
		{
			for (int32 Index = Info->ChannelIndex; Index < Info->ChannelIndex + Count; ++Index)
			{
				if (TypedChannels.IsValidIndex(Index) && TypedChannels[Index])
				{
					Channels.Add(TypedChannels[Index]);
				}
			}
		};
		switch (Control.Settings.ControlType)
		{
			case ERigControlType::Bool:
				AddChannels(Proxy.GetChannels<FMovieSceneBoolChannel>(), 1);
				break;
			case ERigControlType::Integer:
				if (Control.Settings.ControlEnum)
				{
					AddChannels(Proxy.GetChannels<FMovieSceneByteChannel>(), 1);
				}
				else
				{
					AddChannels(Proxy.GetChannels<FMovieSceneIntegerChannel>(), 1);
				}
				break;
			default:
				AddChannels(Proxy.GetChannels<FMovieSceneFloatChannel>(), NumFloatChannels(Control.Settings.ControlType));
				break;
		}
		return Channels;
	}
}

TArray<FAnimBenchControlInfo> FAnimBenchToolkit::GetControlInfos() const
{
	TArray<FAnimBenchControlInfo> Infos;
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig)
	{
		return Infos;
	}
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	const TArray<FName> Keyable = GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false);
	Hierarchy->ForEach<FRigControlElement>([&](FRigControlElement* Control) -> bool
	{
		FAnimBenchControlInfo& Info = Infos.AddDefaulted_GetRef();
		Info.Name = Control->GetFName();
		Info.Parent = Hierarchy->GetFirstParent(Control->GetKey()).Name;
		Info.Type = StaticEnum<ERigControlType>()->GetNameStringByValue(static_cast<int64>(Control->Settings.ControlType));
		Info.bKeyable = Keyable.Contains(Info.Name);
		Info.bVisible = Control->Settings.IsVisible();
		Info.bSelected = Hierarchy->IsSelected(Control->GetKey());
		return true;
	});
	return Infos;
}

bool FAnimBenchToolkit::GetControlValues(const TArray<FName>& Controls, int32 Frame, TArray<FAnimBenchControlValue>& OutValues, FText& OutError)
{
	OutValues.Reset();
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig || !Sequencer.IsValid())
	{
		OutError = LOCTEXT("ValuesNoRig", "The character has no Control Rig.");
		return false;
	}
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	const TArray<FName> Names = Controls.IsEmpty() ? GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false) : Controls;
	for (const FName& Name : Names)
	{
		if (!Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control)))
		{
			OutError = FText::Format(LOCTEXT("ValuesUnknownControl", "{0} is not a control of {1}."), FText::FromName(Name), FText::FromString(ControlRig->GetName()));
			return false;
		}
	}

	// Read at Frame, then put the playhead back where it was.
	const FFrameTime SavedTime = Sequencer->GetLocalTime().Time;
	const bool bMove = Frame >= 0 && Frame != GetCurrentFrame();
	if (bMove)
	{
		const UMovieScene* MovieScene = Sequence->GetMovieScene();
		Sequencer->SetLocalTimeDirectly(FFrameRate::TransformTime(FFrameTime(Frame), MovieScene->GetDisplayRate(), MovieScene->GetTickResolution()), /*bEvaluate*/ false);
	}
	EvaluateCharacterNow();

	const bool bFKRig = ControlRig->IsA<UFKControlRig>();
	const TMap<FName, FTransform> Output = CaptureRigOutput(*ControlRig, Names);
	for (const FName& Name : Names)
	{
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		FAnimBenchControlValue& Value = OutValues.AddDefaulted_GetRef();
		Value.Control = Name;
		Value.Type = StaticEnum<ERigControlType>()->GetNameStringByValue(static_cast<int64>(Control->Settings.ControlType));
		const FTransform* Captured = Output.Find(Name);
		if (!AnimBenchToolkitPrivate::IsNumberControl(*Control))
		{
			Value.Transform = Captured ? *Captured : FTransform::Identity;
		}
		else if (bFKRig)
		{
			Value.Number = Captured ? static_cast<float>(Captured->GetLocation().X) : 0.f; // a curve's value
		}
		else
		{
			Value.Number = AnimBenchToolkitPrivate::ValueToNumber(*Control, Hierarchy->GetControlValue(const_cast<FRigControlElement*>(Control), ERigControlValueType::Current));
		}
	}

	if (bMove)
	{
		Sequencer->SetLocalTimeDirectly(SavedTime, /*bEvaluate*/ false);
		EvaluateCharacterNow();
	}
	return true;
}

int32 FAnimBenchToolkit::SetControlValues(const TArray<FAnimBenchControlValue>& Values, int32 Frame, FText& OutError)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig || !Sequencer.IsValid())
	{
		OutError = LOCTEXT("SetValuesNoRig", "The character has no Control Rig.");
		return 0;
	}
	if (Values.IsEmpty())
	{
		OutError = LOCTEXT("SetValuesNone", "No values were given.");
		return 0;
	}

	// Check everything first, so a bad name keys nothing.
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	const TArray<FName> Keyable = GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false);
	for (const FAnimBenchControlValue& Value : Values)
	{
		if (!Hierarchy->Find<FRigControlElement>(FRigElementKey(Value.Control, ERigElementType::Control)))
		{
			OutError = FText::Format(LOCTEXT("SetValuesUnknown", "{0} is not a control of {1}."), FText::FromName(Value.Control), FText::FromString(ControlRig->GetName()));
			return 0;
		}
		if (!Keyable.Contains(Value.Control))
		{
			OutError = FText::Format(LOCTEXT("SetValuesNotKeyable", "{0} cannot be keyed (it is not animatable, or not part of the rig's track)."), FText::FromName(Value.Control));
			return 0;
		}
	}

	const FScopedTransaction Transaction(LOCTEXT("SetControlValues", "Key Controls"));
	if (Section)
	{
		Section->Modify();
	}
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	const int32 KeyFrame = Frame >= 0 ? Frame : GetCurrentFrame();
	Sequencer->SetLocalTimeDirectly(FFrameRate::TransformTime(FFrameTime(KeyFrame), MovieScene->GetDisplayRate(), MovieScene->GetTickResolution()), /*bEvaluate*/ false);
	EvaluateCharacterNow();

	// Booleans and integers are not added to what is underneath: their key is their value. They go first, since a switch changes
	// what the other controls give.
	const bool bFKRig = ControlRig->IsA<UFKControlRig>();
	const FRigControlModifiedContext Context(EControlRigSetKey::Always);
	TArray<FName> Controls;
	TMap<FName, FTransform> Targets;
	bool bSetDirectly = false;
	for (const FAnimBenchControlValue& Value : Values)
	{
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Value.Control, ERigElementType::Control));
		const ERigControlType Type = Control->Settings.ControlType;
		if (Type == ERigControlType::Bool || Type == ERigControlType::Integer)
		{
			ControlRig->SetControlValueImpl(Value.Control, AnimBenchToolkitPrivate::NumberToValue(*Control, Value.Number), /*bNotify*/ true, Context, /*bSetupUndo*/ false);
			bSetDirectly = true;
			continue;
		}
		Controls.AddUnique(Value.Control);
		if (!AnimBenchToolkitPrivate::IsNumberControl(*Control))
		{
			Targets.Add(Value.Control, Value.Transform);
		}
		else if (bFKRig)
		{
			Targets.Add(Value.Control, FTransform(FVector(Value.Number, 0.0, 0.0))); // how CaptureRigOutput gives a curve
		}
		else
		{
			Targets.Add(Value.Control, AnimBenchToolkitPrivate::NumberToValue(*Control, Value.Number).GetAsTransform(Type, Control->Settings.PrimaryAxis));
		}
	}
	if (bSetDirectly && !Controls.IsEmpty())
	{
		EvaluateCharacterNow();
	}
	if (!Controls.IsEmpty())
	{
		KeyRigOutput(*ControlRig, Controls, Targets);
	}
	if (Section)
	{
		Section->MarkAsChanged();
	}
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
	return Values.Num();
}

int32 FAnimBenchToolkit::SelectControls(const TArray<FName>& Controls, bool bAdd)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig)
	{
		return 0;
	}
	if (!bAdd)
	{
		ControlRig->ClearControlSelection();
	}
	int32 Found = 0;
	for (const FName& Name : Controls)
	{
		if (ControlRig->GetHierarchy()->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control)))
		{
			ControlRig->SelectControl(Name, true);
			++Found;
		}
	}
	return Found;
}

TArray<int32> FAnimBenchToolkit::GetKeyedFrames(const TArray<FName>& Controls) const
{
	TArray<int32> Frames;
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig || !Section)
	{
		return Frames;
	}
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	const TArray<FName> Names = Controls.IsEmpty() ? GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false) : Controls;
	TSet<int32> Found;
	for (const FName& Name : Names)
	{
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		if (!Control)
		{
			continue;
		}
		for (FMovieSceneChannel* Channel : AnimBenchToolkitPrivate::GetControlChannels(*Section, *Control))
		{
			TArray<FFrameNumber> Times;
			Channel->GetKeys(TRange<FFrameNumber>::All(), &Times, nullptr);
			for (const FFrameNumber& Time : Times)
			{
				Found.Add(FFrameRate::TransformTime(FFrameTime(Time), MovieScene->GetTickResolution(), MovieScene->GetDisplayRate()).RoundToFrame().Value);
			}
		}
	}
	Frames = Found.Array();
	Frames.Sort();
	return Frames;
}

bool FAnimBenchToolkit::GetBoneTransforms(const TArray<FName>& Bones, int32 Frame, bool bReferencePose, TArray<FAnimBenchBoneTransform>& OutBones, FText& OutError)
{
	OutBones.Reset();
	USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
	const USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh || !Sequencer.IsValid())
	{
		OutError = LOCTEXT("BonesNoCharacter", "The character has no mesh yet.");
		return false;
	}
	const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
	TArray<int32> Indices;
	if (Bones.IsEmpty())
	{
		for (int32 Index = 0; Index < RefSkeleton.GetNum(); ++Index)
		{
			Indices.Add(Index);
		}
	}
	for (const FName& Bone : Bones)
	{
		const int32 Index = RefSkeleton.FindBoneIndex(Bone);
		if (Index == INDEX_NONE)
		{
			OutError = FText::Format(LOCTEXT("BonesUnknown", "{0} is not a bone of {1}."), FText::FromName(Bone), FText::FromString(Mesh->GetName()));
			return false;
		}
		Indices.Add(Index);
	}

	if (bReferencePose)
	{
		// The mesh's own pose, before any animation: parents come before their children in a reference skeleton.
		const TArray<FTransform>& Local = RefSkeleton.GetRefBonePose();
		TArray<FTransform> ComponentSpace;
		ComponentSpace.SetNum(Local.Num());
		for (int32 Index = 0; Index < Local.Num(); ++Index)
		{
			const int32 ParentIndex = RefSkeleton.GetParentIndex(Index);
			ComponentSpace[Index] = ParentIndex != INDEX_NONE ? Local[Index] * ComponentSpace[ParentIndex] : Local[Index];
		}
		for (const int32 Index : Indices)
		{
			FAnimBenchBoneTransform& Out = OutBones.AddDefaulted_GetRef();
			Out.Name = RefSkeleton.GetBoneName(Index);
			const int32 ParentIndex = RefSkeleton.GetParentIndex(Index);
			Out.Parent = ParentIndex != INDEX_NONE ? RefSkeleton.GetBoneName(ParentIndex) : NAME_None;
			Out.Transform = ComponentSpace[Index];
		}
		return true;
	}

	const FFrameTime SavedTime = Sequencer->GetLocalTime().Time;
	const bool bMove = Frame >= 0 && Frame != GetCurrentFrame();
	if (bMove)
	{
		const UMovieScene* MovieScene = Sequence->GetMovieScene();
		Sequencer->SetLocalTimeDirectly(FFrameRate::TransformTime(FFrameTime(Frame), MovieScene->GetDisplayRate(), MovieScene->GetTickResolution()), /*bEvaluate*/ false);
	}
	EvaluateCharacterNow();
	for (const int32 Index : Indices)
	{
		FAnimBenchBoneTransform& Out = OutBones.AddDefaulted_GetRef();
		Out.Name = RefSkeleton.GetBoneName(Index);
		const int32 ParentIndex = RefSkeleton.GetParentIndex(Index);
		Out.Parent = ParentIndex != INDEX_NONE ? RefSkeleton.GetBoneName(ParentIndex) : NAME_None;
		Out.Transform = MeshComponent->GetSocketTransform(Out.Name, RTS_Component);
	}
	if (bMove)
	{
		Sequencer->SetLocalTimeDirectly(SavedTime, /*bEvaluate*/ false);
		EvaluateCharacterNow();
	}
	return true;
}

int32 FAnimBenchToolkit::RemoveKeys(const TArray<int32>& Frames, const TArray<FName>& Controls)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig || !Section || Frames.IsEmpty())
	{
		return 0;
	}
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	const TArray<FName> Names = Controls.IsEmpty() ? GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false) : Controls;

	FScopedTransaction Transaction(LOCTEXT("RemoveKeys", "Remove Keys"));
	Section->Modify();
	int32 Removed = 0;
	for (const int32 Frame : Frames)
	{
		// Half a frame either side, so a key a few ticks off the frame counts as on it.
		const FFrameNumber From = FFrameRate::TransformTime(FFrameTime(Frame) - FFrameTime(0, 0.5f), MovieScene->GetDisplayRate(), MovieScene->GetTickResolution()).CeilToFrame();
		const FFrameNumber To = FFrameRate::TransformTime(FFrameTime(Frame) + FFrameTime(0, 0.5f), MovieScene->GetDisplayRate(), MovieScene->GetTickResolution()).CeilToFrame();
		const TRange<FFrameNumber> Range(From, To);
		for (const FName& Name : Names)
		{
			const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
			if (!Control)
			{
				continue;
			}
			for (FMovieSceneChannel* Channel : AnimBenchToolkitPrivate::GetControlChannels(*Section, *Control))
			{
				TArray<FKeyHandle> Handles;
				Channel->GetKeys(Range, nullptr, &Handles);
				if (!Handles.IsEmpty())
				{
					Channel->DeleteKeys(Handles);
					Removed += Handles.Num();
				}
			}
		}
	}
	if (Removed == 0)
	{
		Transaction.Cancel();
		return 0;
	}
	Section->MarkAsChanged();
	if (Sequencer.IsValid())
	{
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
	}
	return Removed;
}

int32 FAnimBenchToolkit::MatchSelectedToAnimation(UAnimSequenceBase* Animation, bool bWholeRange, FText& OutError, const TArray<FName>& OnlyControls)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	UMovieScene* MovieScene = Sequence ? Sequence->GetMovieScene() : nullptr;
	const FGuid Binding = RoleBinding();
	if (!ControlRig || !Section || !Sequencer.IsValid() || !MovieScene || !Binding.IsValid() || !MovieScene->FindBinding(Binding))
	{
		OutError = LOCTEXT("MatchAnimNoRig", "The character has no Control Rig to key.");
		return 0;
	}
	if (!Animation || !Sequence->CanUseAsBaseAnimation(FAssetData(Animation), ActiveRole))
	{
		OutError = FText::Format(LOCTEXT("MatchAnimDoesNotFit", "{0} cannot be used: it is not made for the Preview Mesh's skeleton, or it is a Montage or a mesh-space additive animation."),
			FText::FromString(Animation ? Animation->GetName() : FString(TEXT("No animation"))));
		return 0;
	}

	// Booleans and enums are not added to the animation, so there is nothing to match for them.
	TArray<FName> Controls = GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ OnlyControls.IsEmpty());
	Controls.RemoveAll([ControlRig, &OnlyControls](const FName& Name)
	{
		const FRigControlElement* Control = ControlRig->GetHierarchy()->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		return !Control || !Control->CanTreatAsAdditive() || (!OnlyControls.IsEmpty() && !OnlyControls.Contains(Name));
	});
	if (Controls.IsEmpty())
	{
		OutError = OnlyControls.IsEmpty()
			? LOCTEXT("MatchAnimNothingSelected", "Select the controls to match first (for example the feet and the knees).")
			: LOCTEXT("MatchAnimNoSuchControls", "None of the named controls can be keyed on this Control Rig.");
		return 0;
	}
	const TArray<FFrameNumber> Frames = bWholeRange ? GetPlaybackRangeFrames() : TArray<FFrameNumber>{ Sequencer->GetLocalTime().Time.RoundToFrame() };
	if (Frames.IsEmpty())
	{
		OutError = LOCTEXT("MatchAnimNoFrames", "The playback range has no frames.");
		return 0;
	}

	const FText TransactionText = LOCTEXT("MatchSelectedToAnimation", "Match Selected to Animation");
	const FScopedTransaction Transaction(TransactionText);
	const FFrameTime SavedTime = Sequencer->GetLocalTime().Time;
	// A placed character (the second of a pair) does this in its own space, then is placed again by its keys (see ApplyRolePlacement).
	const bool bPlaced = IsRolePlaced();
	if (bPlaced)
	{
		ApplyRolePlacement(FTransform::Identity, /*bPlaced*/ false);
	}
	FScopedSlowTask Progress(Frames.Num() * 2.0f, TransactionText);
	Progress.MakeDialogDelayed(1.0f);

	// 1. Where the animation puts the controls: for a moment it is the only clip under the rig, starting on frame 0 like a base
	// animation and stretched over the range (a clip longer than its animation loops it), with the rig's keys set aside. Everything is
	// put back before the keys are made; each object is Modify'd before it changes, so Undo restores it.
	MovieScene->Modify();
	UMovieSceneSkeletalAnimationTrack* Track = MovieScene->FindTrack<UMovieSceneSkeletalAnimationTrack>(Binding);
	const bool bNewTrack = Track == nullptr;
	if (bNewTrack)
	{
		Track = MovieScene->AddTrack<UMovieSceneSkeletalAnimationTrack>(Binding);
	}
	Track->Modify();
	TArray<UMovieSceneSection*> Deactivated;
	for (UMovieSceneSection* Clip : GetAllAnimationClips())
	{
		if (Clip->IsActive())
		{
			Clip->SetIsActive(false);
			Deactivated.Add(Clip);
		}
	}
	UMovieSceneSection* TempClip = Track->AddNewAnimationOnRow(FFrameNumber(0), Animation, Track->GetMaxRowIndex() + 1);
	if (TempClip && TempClip->HasEndFrame() && TempClip->GetExclusiveEndFrame() <= Frames.Last())
	{
		TempClip->SetEndFrame(TRangeBound<FFrameNumber>::Exclusive(Frames.Last() + 1));
	}
	Sequence->ApplyClipPlacement(ActiveRole, /*bPlaced*/ false); // the same offset as the character's own clips in this space
	Track->SetRootMotionsDirty();
	FMutedRigKeys MutedKeys = MuteRigKeys(Section);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);

	TArray<TMap<FName, FTransform>> Targets;
	Targets.Reserve(Frames.Num());
	for (const FFrameNumber& Frame : Frames)
	{
		Progress.EnterProgressFrame();
		Sequencer->SetLocalTimeDirectly(FFrameTime(Frame), /*bEvaluate*/ false);
		EvaluateCharacterNow();
		Targets.Add(CaptureRigOutput(*ControlRig, Controls));
	}

	RestoreRigKeys(Section, MutedKeys);
	if (TempClip)
	{
		Track->RemoveSection(*TempClip);
	}
	for (UMovieSceneSection* Clip : Deactivated)
	{
		Clip->SetIsActive(true);
	}
	if (bNewTrack)
	{
		MovieScene->RemoveTrack(*Track);
	}
	else
	{
		Track->SetRootMotionsDirty();
	}
	Sequencer->RestorePreAnimatedState();
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemRemoved);

	// 2. Key the selected controls there, over what is under them now (the character's own clips and keys).
	Section->Modify();
	for (int32 Index = 0; Index < Frames.Num(); ++Index)
	{
		Progress.EnterProgressFrame();
		Sequencer->SetLocalTimeDirectly(FFrameTime(Frames[Index]), /*bEvaluate*/ false);
		EvaluateCharacterNow();
		KeyRigOutput(*ControlRig, Controls, Targets[Index]);
	}
	if (bPlaced)
	{
		ApplyRolePlacement(FTransform::Identity, /*bPlaced*/ true);
	}

	Sequencer->SetLocalTimeDirectly(SavedTime);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
	return Controls.Num();
}

TArray<FAnimBenchToolkit::FKeyedPose> FAnimBenchToolkit::CaptureKeyedPoses()
{
	TArray<FKeyedPose> Poses;
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig || !Section || !Sequencer.IsValid())
	{
		return Poses;
	}

	// For each frame that has keys: the controls keyed on it. Booleans and integers have no float channels and are not added to
	// what is underneath, so there is nothing to keep for them.
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	const TArrayView<FMovieSceneFloatChannel*> FloatChannels = Section->GetChannelProxy().GetChannels<FMovieSceneFloatChannel>();
	TMap<FFrameNumber, TArray<FName>> ControlsByFrame;
	for (const FName& Name : GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false))
	{
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		const FChannelMapInfo* Info = Section->ControlChannelMap.Find(Name);
		if (!Control || !Info || !Control->CanTreatAsAdditive())
		{
			continue;
		}
		const int32 Count = AnimBenchToolkitPrivate::NumFloatChannels(Control->Settings.ControlType);
		for (int32 Index = Info->ChannelIndex; Index < Info->ChannelIndex + Count; ++Index)
		{
			if (FloatChannels.IsValidIndex(Index) && FloatChannels[Index])
			{
				for (const FFrameNumber& Time : FloatChannels[Index]->GetTimes())
				{
					ControlsByFrame.FindOrAdd(Time).AddUnique(Name);
				}
			}
		}
	}
	if (ControlsByFrame.IsEmpty())
	{
		return Poses;
	}
	ControlsByFrame.KeySort(TLess<FFrameNumber>());

	// What the rig produces on each of those frames now.
	FScopedSlowTask Progress(static_cast<float>(ControlsByFrame.Num()), LOCTEXT("CapturingKeyedPoses", "Keeping the keyed poses"));
	Progress.MakeDialogDelayed(1.0f);
	for (TPair<FFrameNumber, TArray<FName>>& Pair : ControlsByFrame)
	{
		Progress.EnterProgressFrame();
		Sequencer->SetLocalTimeDirectly(FFrameTime(Pair.Key), /*bEvaluate*/ false);
		EvaluateCharacterNow();
		FKeyedPose& Pose = Poses.AddDefaulted_GetRef();
		Pose.Frame = Pair.Key;
		Pose.Output = CaptureRigOutput(*ControlRig, Pair.Value);
		Pose.Controls = MoveTemp(Pair.Value);
	}
	return Poses;
}

void FAnimBenchToolkit::KeepKeyedPoses(const TArray<FKeyedPose>& Poses)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig || !Sequencer.IsValid() || Poses.IsEmpty())
	{
		return;
	}
	if (Section)
	{
		Section->Modify();
	}
	FScopedSlowTask Progress(static_cast<float>(Poses.Num()), LOCTEXT("KeepingKeyedPoses", "Keeping the keyed poses"));
	Progress.MakeDialogDelayed(1.0f);
	for (const FKeyedPose& Pose : Poses)
	{
		Progress.EnterProgressFrame();
		// Frames are done in order, so keys set on earlier frames are already part of what the rig gives here.
		Sequencer->SetLocalTimeDirectly(FFrameTime(Pose.Frame), /*bEvaluate*/ false);
		EvaluateCharacterNow();
		KeyRigOutput(*ControlRig, Pose.Controls, Pose.Output);
	}
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
}

int32 FAnimBenchToolkit::CopyPose(bool bOnlySelected)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig)
	{
		return 0;
	}
	if (ControlRig->IsA<UFKControlRig>())
	{
		FKPoseClipboard = CaptureFKPose(bOnlySelected);
		return FKPoseClipboard.Num();
	}
	if (!PoseClipboard)
	{
		PoseClipboard = NewObject<UControlRigPoseAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	}
	PoseClipboard->SavePose(ControlRig, /*bUseAll*/ !bOnlySelected);
	return PoseClipboard->Pose.CopyOfControls.Num();
}

bool FAnimBenchToolkit::HasCopiedPose() const
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	const UControlRig* ControlRig = GetRigAndSection(Section);
	if (ControlRig && ControlRig->IsA<UFKControlRig>())
	{
		return !FKPoseClipboard.IsEmpty();
	}
	return PoseClipboard && !PoseClipboard->Pose.CopyOfControls.IsEmpty();
}

bool FAnimBenchToolkit::PastePose(bool bMirrored)
{
	if (!HasCopiedPose())
	{
		return false;
	}
	const FText Text = bMirrored ? LOCTEXT("PastePoseMirrored", "Paste Pose Mirrored") : LOCTEXT("PastePose", "Paste Pose");
	UMovieSceneControlRigParameterSection* Section = nullptr;
	const UControlRig* ControlRig = GetRigAndSection(Section);
	if (ControlRig && ControlRig->IsA<UFKControlRig>())
	{
		return PasteFKPose(FKPoseClipboard, bMirrored, Text);
	}
	return PasteFromPose(*PoseClipboard, bMirrored, Text);
}

bool FAnimBenchToolkit::BlendPose(EAnimBenchTweenTool Tool, float Amount)
{
	return Tween && Tween->BlendOnce(Tool, Amount);
}

bool FAnimBenchToolkit::MirrorPose()
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig)
	{
		return false;
	}
	// A pose of its own, so the clipboard keeps what the user copied.
	if (ControlRig->IsA<UFKControlRig>())
	{
		return PasteFKPose(CaptureFKPose(/*bOnlySelected*/ false), /*bMirrored*/ true, LOCTEXT("MirrorPose", "Mirror Pose"));
	}
	UControlRigPoseAsset* WholePose = NewObject<UControlRigPoseAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	WholePose->SavePose(ControlRig, /*bUseAll*/ true);
	return PasteFromPose(*WholePose, /*bMirrored*/ true, LOCTEXT("MirrorPose", "Mirror Pose"));
}

//------------------------------------------------------------------------------------------------
// Pose Library
//------------------------------------------------------------------------------------------------

bool FAnimBenchToolkit::UsesFKRig() const
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	const UControlRig* ControlRig = GetRigAndSection(Section);
	return ControlRig && ControlRig->IsA<UFKControlRig>();
}

bool FAnimBenchToolkit::HasSelectedControls() const
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	const UControlRig* ControlRig = GetRigAndSection(Section);
	return ControlRig && !ControlRig->GetHierarchy()->GetSelectedKeys(ERigElementType::Control).IsEmpty();
}

UClass* FAnimBenchToolkit::GetLibraryPoseClass() const
{
	return UsesFKRig() ? UAnimBenchFKPose::StaticClass() : UControlRigPoseAsset::StaticClass();
}

FString FAnimBenchToolkit::GetLibraryPosePackage(const FString& Name, const FString& Category, FText& OutError)
{
	const FString AssetName = ObjectTools::SanitizeObjectName(Name.TrimStartAndEnd());
	if (AssetName.IsEmpty())
	{
		OutError = LOCTEXT("PoseNoName", "Give the pose a name.");
		return FString();
	}

	// The category is a sub-folder (or a path of them, such as Combat/Hits) of the library folder.
	FString Folder = GetDefault<UAnimBenchSettings>()->GetPoseLibraryFolder();
	TArray<FString> Parts;
	Category.Replace(TEXT("\\"), TEXT("/")).ParseIntoArray(Parts, TEXT("/"), /*InCullEmpty*/ true);
	for (const FString& Part : Parts)
	{
		const FString Clean = ObjectTools::SanitizeObjectName(Part.TrimStartAndEnd());
		if (!Clean.IsEmpty())
		{
			Folder += TEXT("/") + Clean;
		}
	}

	const FString PackageName = Folder + TEXT("/") + AssetName;
	FText Reason;
	if (!FPackageName::IsValidLongPackageName(PackageName, /*bIncludeReadOnlyRoots*/ false, &Reason))
	{
		OutError = FText::Format(LOCTEXT("PoseBadPath", "{0} cannot be used as a pose asset: {1}"), FText::FromString(PackageName), Reason);
		return FString();
	}
	return PackageName;
}

UObject* FAnimBenchToolkit::SavePoseToLibrary(const FString& Name, const FString& Category, bool bOnlySelected, bool bReplace, FText& OutError)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig)
	{
		OutError = LOCTEXT("PoseNoRig", "The character has no Control Rig to take a pose from.");
		return nullptr;
	}
	FString PackageName = GetLibraryPosePackage(Name, Category, OutError);
	if (PackageName.IsEmpty())
	{
		return nullptr;
	}
	if (bOnlySelected && ControlRig->GetHierarchy()->GetSelectedKeys(ERigElementType::Control).IsEmpty())
	{
		OutError = LOCTEXT("PoseNoSelection", "No controls are selected. Select the controls to save, or save every control.");
		return nullptr;
	}

	// The pose at the playhead, before anything changes.
	EvaluateCharacterNow();
	const bool bFKRig = ControlRig->IsA<UFKControlRig>();
	TMap<FName, FTransform> BonePoses;
	if (bFKRig)
	{
		BonePoses = CaptureFKPose(bOnlySelected);
		if (BonePoses.IsEmpty())
		{
			OutError = LOCTEXT("PoseNothing", "There is no pose to save: no control can be keyed.");
			return nullptr;
		}
	}

	UClass* PoseClass = GetLibraryPoseClass();
	IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	TArray<FAssetData> Existing;
	AssetRegistry.GetAssetsByPackageName(*PackageName, Existing);
	UObject* Pose = nullptr;
	if (!Existing.IsEmpty())
	{
		if (bReplace)
		{
			Pose = Existing[0].GetAsset();
			if (!Pose || !Pose->IsA(PoseClass))
			{
				OutError = FText::Format(LOCTEXT("PoseWrongKind", "{0} is not a pose for this character's rig, so it cannot be replaced. Choose another name."), FText::FromString(PackageName));
				return nullptr;
			}
			Pose->Modify();
		}
		else
		{
			FString UniqueAssetName;
			FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get().CreateUniqueAssetName(PackageName, FString(), PackageName, UniqueAssetName);
		}
	}
	if (!Pose)
	{
		UPackage* Package = CreatePackage(*PackageName);
		Pose = NewObject<UObject>(Package, PoseClass, *FPackageName::GetLongPackageAssetName(PackageName), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Pose);
	}

	if (UAnimBenchFKPose* FKPose = Cast<UAnimBenchFKPose>(Pose))
	{
		FKPose->BonePoses = MoveTemp(BonePoses);
		const USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
		FKPose->SourceMesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	}
	else if (UControlRigPoseAsset* RigPose = Cast<UControlRigPoseAsset>(Pose))
	{
		RigPose->SavePose(ControlRig, /*bUseAll*/ !bOnlySelected);
	}
	Pose->MarkPackageDirty();
	CapturePoseThumbnail(Pose);
	return Pose;
}

void FAnimBenchToolkit::CapturePoseThumbnail(UObject* Asset)
{
	const TSharedPtr<FAnimBenchViewportClient> Client = ViewportWidget.IsValid() ? ViewportWidget->GetAnimBenchViewportClient() : nullptr;
	FViewport* Viewport = Client.IsValid() ? Client->Viewport : nullptr;
	if (!Asset || !Viewport)
	{
		return;
	}
	// Game view leaves out the controls, the gizmo, the grid and the onion skin, so the picture shows the character only.
	const bool bWasGameView = Client->IsInGameView();
	Client->SetGameView(true);
	Viewport->Draw();
	TArray<FColor> Pixels;
	const bool bRead = Viewport->ReadPixels(Pixels);
	Client->SetGameView(bWasGameView);
	Viewport->Draw();

	const FIntPoint Size = Viewport->GetSizeXY();
	if (!bRead || Pixels.Num() != Size.X * Size.Y)
	{
		return;
	}

	// The middle of the viewport, made square and scaled down, as Epic's Capture Thumbnail does. Unlike Epic's, the thumbnail is not
	// marked dirty: the Content Browser ignores a dirty cached thumbnail, so a new, unsaved pose would show its class icon until saved.
	const int32 CropSize = FMath::Min(Size.X, Size.Y);
	const int32 ScaledSize = FMath::Min(ThumbnailTools::DefaultThumbnailSize, CropSize);
	TArray<FColor> Cropped;
	Cropped.SetNumUninitialized(CropSize * CropSize);
	const int32 Top = (Size.Y - CropSize) / 2;
	const int32 Left = (Size.X - CropSize) / 2;
	for (int32 Row = 0; Row < CropSize; ++Row)
	{
		FMemory::Memcpy(&Cropped[Row * CropSize], &Pixels[(Top + Row) * Size.X + Left], CropSize * sizeof(FColor));
	}
	TArray<FColor> Scaled;
	if (ScaledSize < CropSize)
	{
		FImageUtils::ImageResize(CropSize, CropSize, Cropped, ScaledSize, ScaledSize, Scaled, /*bLinearSpace*/ true);
	}
	else
	{
		Scaled = MoveTemp(Cropped);
	}

	FObjectThumbnail Thumbnail;
	Thumbnail.SetImageSize(ScaledSize, ScaledSize);
	TArray<uint8>& Bytes = Thumbnail.AccessImageData();
	Bytes.SetNumUninitialized(ScaledSize * ScaledSize * sizeof(FColor));
	FMemory::Memcpy(Bytes.GetData(), Scaled.GetData(), Bytes.Num());

	UPackage* Package = Asset->GetPackage();
	if (FObjectThumbnail* Cached = ThumbnailTools::CacheThumbnail(Asset->GetFullName(), &Thumbnail, Package))
	{
		// A custom thumbnail, saved with the asset.
		Cached->SetCreatedAfterCustomThumbsEnabled();
	}
	Package->MarkPackageDirty();
}

bool FAnimBenchToolkit::ApplyLibraryPose(UObject* Pose, bool bMirrored, FText& OutMessage)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig || !Pose)
	{
		OutMessage = LOCTEXT("ApplyNoRig", "The character has no Control Rig to pose.");
		return false;
	}
	const FText Text = bMirrored ? LOCTEXT("PasteLibraryPoseMirrored", "Paste Library Pose Mirrored") : LOCTEXT("PasteLibraryPose", "Paste Library Pose");
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	const bool bFKRig = ControlRig->IsA<UFKControlRig>();

	int32 Missing = 0;
	bool bPasted = false;
	if (const UAnimBenchFKPose* FKPose = Cast<UAnimBenchFKPose>(Pose))
	{
		if (!bFKRig)
		{
			OutMessage = LOCTEXT("FKPoseOnRig", "This pose was saved from the Basic FK rig (bone poses). This character uses another Control Rig, which takes Control Rig Pose assets.");
			return false;
		}
		for (const TPair<FName, FTransform>& Pair : FKPose->BonePoses)
		{
			Missing += Hierarchy->GetIndex(FRigElementKey(Pair.Key, ERigElementType::Bone)) == INDEX_NONE ? 1 : 0;
		}
		bPasted = PasteFKPose(FKPose->BonePoses, bMirrored, Text);
	}
	else if (UControlRigPoseAsset* RigPose = Cast<UControlRigPoseAsset>(Pose))
	{
		if (bFKRig)
		{
			OutMessage = LOCTEXT("RigPoseOnFK", "This pose was saved from a Control Rig such as CR_Mannequin_Body. This character uses the Basic FK rig, which takes AnimBench FK Pose assets.");
			return false;
		}
		for (const FName& Control : RigPose->GetControlNames())
		{
			Missing += Hierarchy->Find<FRigControlElement>(FRigElementKey(Control, ERigElementType::Control)) ? 0 : 1;
		}
		bPasted = PasteFromPose(*RigPose, bMirrored, Text);
	}
	else
	{
		OutMessage = FText::Format(LOCTEXT("NotAPose", "{0} is not a pose."), FText::FromString(Pose->GetName()));
		return false;
	}

	if (bPasted && Missing > 0)
	{
		OutMessage = FText::Format(LOCTEXT("PoseMissing", "{0} of the pose's controls are not on this character and were skipped."), Missing);
	}
	return bPasted;
}

bool FAnimBenchToolkit::CopyLibraryPose(UObject* Pose, FText& OutError)
{
	const bool bFKRig = UsesFKRig();
	if (const UAnimBenchFKPose* FKPose = Cast<UAnimBenchFKPose>(Pose); FKPose && bFKRig)
	{
		FKPoseClipboard = FKPose->BonePoses;
	}
	else if (const UControlRigPoseAsset* RigPose = Cast<UControlRigPoseAsset>(Pose); RigPose && !bFKRig)
	{
		if (!PoseClipboard)
		{
			PoseClipboard = NewObject<UControlRigPoseAsset>(GetTransientPackage(), NAME_None, RF_Transient);
		}
		PoseClipboard->Pose = RigPose->Pose;
	}
	else
	{
		OutError = LOCTEXT("CopyWrongKind", "This pose was saved from another kind of rig and cannot be used with this character.");
		return false;
	}
	if (Tween)
	{
		Tween->SelectTool(EAnimBenchTweenTool::BlendToCopiedPose);
	}
	return true;
}

bool FAnimBenchToolkit::SelectLibraryPoseControls(UObject* Pose)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	URigHierarchy* Hierarchy = ControlRig ? ControlRig->GetHierarchy() : nullptr;
	URigHierarchyController* Controller = Hierarchy ? Hierarchy->GetController(/*bCreateIfNeeded*/ true) : nullptr;
	if (!Controller)
	{
		return false;
	}
	TArray<FRigElementKey> Keys;
	if (const UAnimBenchFKPose* FKPose = Cast<UAnimBenchFKPose>(Pose))
	{
		for (const TPair<FName, FTransform>& Pair : FKPose->BonePoses)
		{
			const FRigElementKey Key(UFKControlRig::GetControlName(Pair.Key, ERigElementType::Bone), ERigElementType::Control);
			if (Hierarchy->Find<FRigControlElement>(Key))
			{
				Keys.Add(Key);
			}
		}
	}
	else if (const UControlRigPoseAsset* RigPose = Cast<UControlRigPoseAsset>(Pose))
	{
		for (const FName& Control : RigPose->GetControlNames())
		{
			const FRigElementKey Key(Control, ERigElementType::Control);
			if (Hierarchy->Find<FRigControlElement>(Key))
			{
				Keys.Add(Key);
			}
		}
	}
	if (Keys.IsEmpty())
	{
		return false;
	}
	Controller->SetSelection(Keys, /*bPrintPythonCommand*/ false, /*bSetupUndo*/ false);
	return true;
}

TMap<FName, FTransform> FAnimBenchToolkit::CaptureFKPose(bool bOnlySelected)
{
	TMap<FName, FTransform> Pose;
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig)
	{
		return Pose;
	}
	EvaluateCharacterNow();
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	for (const FName& Control : GetKeyableControls(*ControlRig, Section, bOnlySelected))
	{
		const FName Bone = UFKControlRig::GetControlTargetName(Control, ERigElementType::Bone);
		const int32 BoneIndex = Hierarchy->GetIndex(FRigElementKey(Bone, ERigElementType::Bone));
		if (BoneIndex != INDEX_NONE)
		{
			Pose.Add(Bone, Hierarchy->GetLocalTransform(BoneIndex));
		}
	}
	return Pose;
}

bool FAnimBenchToolkit::PasteFKPose(const TMap<FName, FTransform>& Pose, bool bMirrored, const FText& TransactionText)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	URigHierarchy* Hierarchy = ControlRig ? ControlRig->GetHierarchy() : nullptr;
	URigHierarchyController* Controller = Hierarchy ? Hierarchy->GetController(/*bCreateIfNeeded*/ true) : nullptr;
	if (!Controller || !Section || Pose.IsEmpty() || !Sequencer.IsValid())
	{
		return false;
	}
	EvaluateCharacterNow();

	TEnumAsByte<EAxis::Type> MirrorAxis = EAxis::X;
	if (const UControlRigPoseMirrorSettings* MirrorSettings = GetDefault<UControlRigPoseMirrorSettings>())
	{
		MirrorAxis = MirrorSettings->MirrorAxis;
	}
	const auto Reflect = [MirrorAxis](const FQuat& Q)
	{
		// A rotation mirrored across the plane facing MirrorAxis: the axis component along it stays, the other two flip.
		return MirrorAxis == EAxis::X ? FQuat(Q.X, -Q.Y, -Q.Z, Q.W) : MirrorAxis == EAxis::Y ? FQuat(-Q.X, Q.Y, -Q.Z, Q.W) : FQuat(-Q.X, -Q.Y, Q.Z, Q.W);
	};
	const auto ReflectVector = [MirrorAxis](FVector V)
	{
		V[MirrorAxis == EAxis::X ? 0 : MirrorAxis == EAxis::Y ? 1 : 2] *= -1.0;
		return V;
	};
	const auto RefLocal = [Hierarchy](const FName& Bone)
	{
		return Hierarchy->GetInitialLocalTransform(FRigElementKey(Bone, ERigElementType::Bone));
	};
	const auto RefParentRotation = [Hierarchy](const FName& Bone)
	{
		return Hierarchy->GetParentTransform(FRigElementKey(Bone, ERigElementType::Bone), /*bInitial*/ true).GetRotation();
	};

	// Mirroring through the reference pose: the source bone's change from its reference pose, in the mesh's axes, is reflected across
	// the mirror plane and applied to the target bone's reference pose. That works whatever axes the skeleton's bones use, as long as
	// the reference pose is symmetric.
	const auto MirroredLocal = [&](const FName& Target, const FName& Source, const FTransform& SourceLocal)
	{
		const FQuat SourceParent = RefParentRotation(Source);
		const FQuat TargetParent = RefParentRotation(Target);
		const FTransform SourceRef = RefLocal(Source);
		const FTransform TargetRef = RefLocal(Target);
		const FQuat Change = SourceParent * (SourceLocal.GetRotation() * SourceRef.GetRotation().Inverse()) * SourceParent.Inverse();
		const FQuat Rotation = (TargetParent.Inverse() * Reflect(Change) * TargetParent * TargetRef.GetRotation()).GetNormalized();
		const FVector Offset = ReflectVector(SourceParent.RotateVector(SourceLocal.GetTranslation() - SourceRef.GetTranslation()));
		return FTransform(Rotation, TargetRef.GetTranslation() + TargetParent.UnrotateVector(Offset), SourceLocal.GetScale3D());
	};

	// The bone pose each control should give.
	TMap<FName, FTransform> Targets;
	for (const FName& Control : GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false))
	{
		const FName Bone = UFKControlRig::GetControlTargetName(Control, ERigElementType::Bone);
		FName Source = Bone;
		if (bMirrored)
		{
			const FName MirrorName = UMirrorDataTable::GetSettingsMirrorName(Bone);
			Source = MirrorName.IsNone() ? Bone : MirrorName;
		}
		if (const FTransform* SourceLocal = Pose.Find(Source))
		{
			Targets.Add(Control, bMirrored ? MirroredLocal(Bone, Source, *SourceLocal) : *SourceLocal);
		}
	}
	if (Targets.IsEmpty())
	{
		return false;
	}

	const FScopedTransaction Transaction(TransactionText);
	ControlRig->Modify();
	Section->Modify();

	// The FK rig adds each control's value to the bone underneath: Bone = Value * Underneath, so the value that gives the target is
	// Target * Current^-1 * Value.
	const FRigControlModifiedContext Context(EControlRigSetKey::Never);
	TArray<FRigElementKey> TargetKeys;
	for (const TPair<FName, FTransform>& Pair : Targets)
	{
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Pair.Key, ERigElementType::Control));
		const int32 BoneIndex = Hierarchy->GetIndex(FRigElementKey(UFKControlRig::GetControlTargetName(Pair.Key, ERigElementType::Bone), ERigElementType::Bone));
		if (!Control || BoneIndex == INDEX_NONE)
		{
			continue;
		}
		const FTransform Current = Hierarchy->GetLocalTransform(BoneIndex);
		const FTransform Value = ControlRig->GetControlValue(Pair.Key).GetAsTransform(Control->Settings.ControlType, Control->Settings.PrimaryAxis);
		FTransform NewValue = Pair.Value * Current.Inverse() * Value;
		NewValue.NormalizeRotation();
		FRigControlValue RigValue;
		RigValue.SetFromTransform(NewValue, Control->Settings.ControlType, Control->Settings.PrimaryAxis);
		ControlRig->SetControlValueImpl(Pair.Key, RigValue, /*bNotify*/ false, Context, /*bSetupUndo*/ false, /*bPrintPythonCommands*/ false, /*bFixEulerFlips*/ true);
		TargetKeys.Add(Control->GetKey());
	}
	ControlRig->Evaluate_AnyThread();

	// Key only the pasted controls: select them for the record, then give the user their selection back.
	const TArray<FRigElementKey> UserSelection = Hierarchy->GetSelectedKeys(ERigElementType::Control);
	Controller->SetSelection(TargetKeys, /*bPrintPythonCommand*/ false, /*bSetupUndo*/ false);
	Section->RecordControlRigKey(Sequencer->GetLocalTime().Time.RoundToFrame(), /*bSetDefault*/ false, Sequencer->GetSequencerSettings()->GetKeyInterpolation(), /*bOntoSelectedControls*/ true);
	Controller->SetSelection(UserSelection, /*bPrintPythonCommand*/ false, /*bSetupUndo*/ false);

	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
	return true;
}

bool FAnimBenchToolkit::PasteFromPose(UControlRigPoseAsset& Pose, bool bMirrored, const FText& TransactionText)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	URigHierarchy* Hierarchy = ControlRig ? ControlRig->GetHierarchy() : nullptr;
	URigHierarchyController* Controller = Hierarchy ? Hierarchy->GetController(/*bCreateIfNeeded*/ true) : nullptr;
	if (!Controller)
	{
		return false;
	}

	const FScopedTransaction Transaction(TransactionText);
	ControlRig->Modify();
	if (Section)
	{
		Section->Modify();
	}

	// Epic's pose paste only sets the selected controls. Select every keyable control for the paste (controls the pose has no value
	// for are skipped), then give the user their selection back.
	const TArray<FRigElementKey> UserSelection = Hierarchy->GetSelectedKeys(ERigElementType::Control);
	TArray<FRigElementKey> AllControls;
	for (const FName& Name : GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false))
	{
		AllControls.Add(FRigElementKey(Name, ERigElementType::Control));
	}
	Controller->SetSelection(AllControls, /*bPrintPythonCommand*/ false, /*bSetupUndo*/ false);
	Pose.PastePose(ControlRig, /*bDoKey*/ true, bMirrored);
	Controller->SetSelection(UserSelection, /*bPrintPythonCommand*/ false, /*bSetupUndo*/ false);

	if (Sequencer.IsValid())
	{
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
	}
	return true;
}

void FAnimBenchToolkit::SetPlaybackFrames(int32 Start, int32 End)
{
	int32 OldStart = 0, OldEnd = 0;
	Sequence->GetPlaybackFrames(OldStart, OldEnd);
	if (Start == OldStart && FMath::Max(End, Start + 1) == OldEnd)
	{
		return;
	}
	const FScopedTransaction Transaction(LOCTEXT("SetPlaybackRange", "Set Playback Range"));
	Sequence->SetPlaybackFrames(Start, End);
	if (Sequencer.IsValid())
	{
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
	}
}

bool FAnimBenchToolkit::FitPlaybackRange(bool bToClips)
{
	FScopedTransaction Transaction(bToClips ? LOCTEXT("FitRangeToClips", "Fit Playback Range to Clips") : LOCTEXT("FitRangeToKeys", "Fit Playback Range to Keys"));
	const bool bFitted = bToClips ? Sequence->FitPlaybackRangeToClips() : Sequence->FitPlaybackRangeToKeys();
	if (!bFitted)
	{
		Transaction.Cancel();
		AnimBenchToolkitPrivate::ShowToast(bToClips ? LOCTEXT("NoClipsToFit", "There are no animation clips to fit the playback range to.") : LOCTEXT("NoKeysToFit", "There are no keys to fit the playback range to."), false);
		return false;
	}
	if (Sequencer.IsValid())
	{
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
	}
	return true;
}

bool FAnimBenchToolkit::IsLoopingPlayback() const
{
	const USequencerSettings* Settings = Sequencer.IsValid() ? Sequencer->GetSequencerSettings() : nullptr;
	return Settings && Settings->GetLoopMode() != ESequencerLoopMode::SLM_NoLoop;
}

void FAnimBenchToolkit::SetLoopingPlayback(bool bLoop)
{
	if (USequencerSettings* Settings = Sequencer.IsValid() ? Sequencer->GetSequencerSettings() : nullptr)
	{
		Settings->SetLoopMode(bLoop ? ESequencerLoopMode::SLM_Loop : ESequencerLoopMode::SLM_NoLoop);
	}
}

bool FAnimBenchToolkit::IsRolePlaced() const
{
	return Sequence && ActiveRole > 0 && Sequence->IsValidRole(ActiveRole);
}

void FAnimBenchToolkit::RemoveAllAnimationClips()
{
	const TArray<UMovieSceneSection*> Clips = GetAllAnimationClips();
	if (Clips.IsEmpty())
	{
		return;
	}

	const FFrameTime SavedTime = Sequencer.IsValid() ? Sequencer->GetLocalTime().Time : FFrameTime(0);
	const FScopedTransaction Transaction(LOCTEXT("RemoveClipsTransaction", "Remove Animation Clips"));
	const FScopedBaseKeyLayer BaseKeys(*this); // Base's keyed poses are the ones kept

	// A placed character (the second of a pair) does this in its own space, then is placed again by its keys (see ApplyRolePlacement).
	const bool bPlaced = IsRolePlaced();
	if (bPlaced)
	{
		ApplyRolePlacement(FTransform::Identity, /*bPlaced*/ false);
	}

	// Keyed poses stay as they look; frames without keys follow the rest pose.
	const TArray<FKeyedPose> KeyedPoses = CaptureKeyedPoses();
	Sequence->GetMovieScene()->Modify();
	RemoveAnimationClips(Clips);
	if (Sequencer.IsValid())
	{
		// Sequencer only puts the pose underneath back when it deletes a track itself, so do it here (as after an undo).
		Sequencer->RestorePreAnimatedState();
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemRemoved);
		KeepKeyedPoses(KeyedPoses);
		if (bPlaced)
		{
			ApplyRolePlacement(FTransform::Identity, /*bPlaced*/ true);
		}
		Sequencer->SetLocalTime(SavedTime, ESnapTimeMode::STM_None);
	}
}

bool FAnimBenchToolkit::SetBaseAnimation(UAnimSequenceBase* Animation, FText& OutError)
{
	const FFrameTime SavedTime = Sequencer.IsValid() ? Sequencer->GetLocalTime().Time : FFrameTime(0);
	const FGuid Binding = RoleBinding();
	const bool bCanUse = Animation && Sequence->CanUseAsBaseAnimation(FAssetData(Animation), ActiveRole) && Binding.IsValid()
		&& Sequence->GetMovieScene()->FindBinding(Binding);
	if (!bCanUse)
	{
		Sequence->SetBaseAnimation(Animation, OutError, ActiveRole); // says why
		return false;
	}

	const FScopedTransaction Transaction(LOCTEXT("SetBaseAnimation", "Set Base Animation"));
	const FScopedBaseKeyLayer BaseKeys(*this); // Base's keyed poses are the ones kept

	// A placed character (the second of a pair) does this in its own space: its placement leaves its keys (or its clips' offset) first
	// and comes back as the new clip's offset, so it is not applied twice (see ApplyRolePlacement).
	const bool bPlaced = IsRolePlaced();
	if (bPlaced)
	{
		ApplyRolePlacement(Sequence->GetRolePlacement(ActiveRole), /*bPlaced*/ false);
	}

	// Keys the rig already has keep the pose they show: without this they would add onto the new animation, so a key holding a whole
	// pose (from Key Pose and Remove Clips, or posed with no animation underneath) would apply that pose twice.
	const TArray<FKeyedPose> KeyedPoses = CaptureKeyedPoses();
	UMovieSceneSection* Clip = Sequence->SetBaseAnimation(Animation, OutError, ActiveRole);
	if (!Clip)
	{
		if (Sequencer.IsValid())
		{
			Sequencer->SetLocalTimeDirectly(SavedTime);
		}
		return false;
	}
	if (bPlaced)
	{
		Sequence->ApplyClipPlacement(ActiveRole, /*bPlaced*/ false);
	}

	if (Sequencer.IsValid())
	{
		Sequencer->RestorePreAnimatedState();
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
		KeepKeyedPoses(KeyedPoses);
		if (bPlaced)
		{
			Sequence->ApplyClipPlacement(ActiveRole, /*bPlaced*/ true);
			Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
		}

		const UMovieScene* MovieScene = Sequence->GetMovieScene();
		Sequencer->SetViewRange(TRange<double>(MovieScene->GetEditorData().ViewStart, MovieScene->GetEditorData().ViewEnd), EViewRangeInterpolation::Immediate);

		// The playhead stays on its frame, unless that is outside the new playback range (its last frame is exported too).
		const TRange<FFrameNumber> Range = MovieScene->GetPlaybackRange();
		FFrameTime Time = SavedTime;
		if (Range.GetLowerBound().IsClosed() && Range.GetUpperBound().IsClosed())
		{
			Time = FMath::Clamp(SavedTime, FFrameTime(UE::MovieScene::DiscreteInclusiveLower(Range)), FFrameTime(UE::MovieScene::DiscreteExclusiveUpper(Range)));
		}
		Sequencer->SetLocalTime(Time, ESnapTimeMode::STM_None);
		Sequencer->EmptySelection();
		Sequencer->SelectSection(Clip);
		Sequencer->ThrobSectionSelection();
	}
	return true;
}


//------------------------------------------------------------------------------------------------
// Tabs
//------------------------------------------------------------------------------------------------

FName FAnimBenchToolkit::GetToolkitFName() const
{
	return FName("AnimBenchEditor");
}

FText FAnimBenchToolkit::GetBaseToolkitName() const
{
	return LOCTEXT("ToolkitName", "AnimBench");
}

FString FAnimBenchToolkit::GetWorldCentricTabPrefix() const
{
	return TEXT("AnimBench ");
}

FLinearColor FAnimBenchToolkit::GetWorldCentricTabColorScale() const
{
	return FLinearColor(0.92f, 0.55f, 0.16f, 0.5f);
}

void FAnimBenchToolkit::RegisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	WorkspaceMenuCategory = InTabManager->AddLocalWorkspaceMenuCategory(LOCTEXT("WorkspaceMenu", "AnimBench"));
	const TSharedRef<FWorkspaceItem> Category = WorkspaceMenuCategory.ToSharedRef();

	FAssetEditorToolkit::RegisterTabSpawners(InTabManager);

	InTabManager->RegisterTabSpawner(ViewportTabId, FOnSpawnTab::CreateSP(this, &FAnimBenchToolkit::SpawnTab_Viewport))
		.SetDisplayName(LOCTEXT("ViewportTab", "Viewport"))
		.SetGroup(Category)
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Viewports"));

	InTabManager->RegisterTabSpawner(DetailsTabId, FOnSpawnTab::CreateSP(this, &FAnimBenchToolkit::SpawnTab_Details))
		.SetDisplayName(LOCTEXT("DetailsTab", "Details"))
		.SetGroup(Category)
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Details"));

	InTabManager->RegisterTabSpawner(TimelineTabId, FOnSpawnTab::CreateSP(this, &FAnimBenchToolkit::SpawnTab_Timeline))
		.SetDisplayName(LOCTEXT("TimelineTab", "Timeline"))
		.SetGroup(Category)
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Sequencer"));

	InTabManager->RegisterTabSpawner(PoseLibraryTabId, FOnSpawnTab::CreateSP(this, &FAnimBenchToolkit::SpawnTab_PoseLibrary))
		.SetDisplayName(LOCTEXT("PoseLibraryTab", "Pose Library"))
		.SetGroup(Category)
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "GenericCommands.Paste"));

	InTabManager->RegisterTabSpawner(ControlGroupsTabId, FOnSpawnTab::CreateSP(this, &FAnimBenchToolkit::SpawnTab_ControlGroups))
		.SetDisplayName(LOCTEXT("ControlGroupsTab", "Control Groups"))
		.SetTooltipText(LOCTEXT("ControlGroupsTabTooltip", "Named groups of the rig's controls: click a group to select its controls."))
		.SetGroup(Category)
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.SelectInViewport"));

	InTabManager->RegisterTabSpawner(PreviewSettingsTabId, FOnSpawnTab::CreateSP(this, &FAnimBenchToolkit::SpawnTab_PreviewSettings))
		.SetDisplayName(LOCTEXT("PreviewSettingsTab", "Preview Scene Settings"))
		.SetTooltipText(LOCTEXT("PreviewSettingsTabTooltip", "Lighting, background, floor and post processing of the viewport (Epic's preview scene profiles, shared with the other asset editors)."))
		.SetGroup(Category)
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "ViewportToolbar.PreviewSceneSettings"));

	// Sequencer's Curve Editor button opens its curves in a tab of this name, which the host has to provide (empty: Sequencer fills
	// it). Without it the button does nothing. Epic's Actor Sequence editor registers it the same way.
	InTabManager->RegisterTabSpawner(SequencerCurvesTabId, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
		{
			return SNew(SDockTab).Label(LOCTEXT("SequencerCurvesTabLabel", "Sequencer Curves"));
		}))
		.SetDisplayName(LOCTEXT("SequencerCurvesTab", "Sequencer Curves"))
		.SetMenuType(ETabSpawnerMenuType::Hidden)
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "GenericCurveEditor.TabIcon"));
}

void FAnimBenchToolkit::UnregisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	FAssetEditorToolkit::UnregisterTabSpawners(InTabManager);

	InTabManager->UnregisterTabSpawner(ViewportTabId);
	InTabManager->UnregisterTabSpawner(DetailsTabId);
	InTabManager->UnregisterTabSpawner(TimelineTabId);
	InTabManager->UnregisterTabSpawner(SequencerCurvesTabId);
	InTabManager->UnregisterTabSpawner(PoseLibraryTabId);
	InTabManager->UnregisterTabSpawner(ControlGroupsTabId);
	InTabManager->UnregisterTabSpawner(PreviewSettingsTabId);
}

TSharedRef<SDockTab> FAnimBenchToolkit::SpawnTab_PreviewSettings(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.Label(LOCTEXT("PreviewSettingsTabLabel", "Preview Scene Settings"))
		[
			SNew(SAdvancedPreviewDetailsTab, PreviewScene.ToSharedRef())
		];
}

TSharedRef<SDockTab> FAnimBenchToolkit::SpawnTab_PoseLibrary(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.Label(LOCTEXT("PoseLibraryTabLabel", "Pose Library"))
		[
			SNew(SAnimBenchPoseLibrary, StaticCastSharedRef<FAnimBenchToolkit>(AsShared()))
		];
}

TSharedRef<SDockTab> FAnimBenchToolkit::SpawnTab_ControlGroups(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.Label(LOCTEXT("ControlGroupsTabLabel", "Control Groups"))
		[
			SNew(SAnimBenchControlGroups, StaticCastSharedRef<FAnimBenchToolkit>(AsShared()))
		];
}

TSharedRef<SDockTab> FAnimBenchToolkit::SpawnTab_Viewport(const FSpawnTabArgs& Args)
{
	ViewportWidget = SNew(SAnimBenchViewport)
		.ModeTools(&GetEditorModeManager())
		.PreviewScene(PreviewScene)
		.Toolkit(StaticCastSharedRef<FAnimBenchToolkit>(AsShared()))
		.PreviewSettingsTabId(PreviewSettingsTabId)
		.Message_Raw(this, &FAnimBenchToolkit::GetViewportMessage);

	return SNew(SDockTab)
		.Label(LOCTEXT("ViewportTabLabel", "Viewport"))
		[
			ViewportWidget.ToSharedRef()
		];
}

TSharedRef<SDockTab> FAnimBenchToolkit::SpawnTab_Details(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.Label(LOCTEXT("DetailsTabLabel", "Details"))
		[
			DetailsView.ToSharedRef()
		];
}

TSharedRef<SDockTab> FAnimBenchToolkit::SpawnTab_Timeline(const FSpawnTabArgs& Args)
{
	SAssignNew(TimelineBox, SBox);

	if (Sequencer.IsValid())
	{
		TimelineBox->SetContent(Sequencer->GetSequencerWidget());
	}

	return SNew(SDockTab)
		.Label(LOCTEXT("TimelineTabLabel", "Timeline"))
		[
			TimelineBox.ToSharedRef()
		];
}

//------------------------------------------------------------------------------------------------
// Close
//------------------------------------------------------------------------------------------------

void FAnimBenchToolkit::OnClose()
{
	if (UTransBuffer* TransBuffer = GEditor ? Cast<UTransBuffer>(GEditor->Trans) : nullptr)
	{
		TransBuffer->OnBeforeRedoUndo().Remove(BeforeUndoRedoHandle);
	}
	BeforeUndoRedoHandle.Reset();

	// The tween slider, the onion skin and the trajectories use Sequencer and the preview scene, so they go first.
	Tween.Reset();
	ViewAids.Reset();
	PreviewAttachments.Reset();

	// Stop Sequencer first: it holds the Control Rig and the character.
	if (Sequencer.IsValid())
	{
		Sequencer->Close();
		Sequencer.Reset();
	}

	GetEditorModeManager().DeactivateAllModes();

	StopListeningToRigSelection();
	for (int32 Role = 0; Role < PreviewCharacters.Num(); ++Role)
	{
		if (Sequence)
		{
			Sequence->SetPreviewCharacter(Role, nullptr);
		}
		if (AActor* Character = PreviewCharacters[Role].Get())
		{
			Character->Destroy();
		}
	}
	PreviewCharacters.Reset();
}

#undef LOCTEXT_NAMESPACE
