// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#include "AnimBenchToolkit.h"

#include "AnimBenchLog.h"
#include "AnimBenchPreviewScene.h"
#include "AnimBenchSequence.h"
#include "AnimBenchViewportClient.h"
#include "SAnimBenchViewport.h"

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
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Exporters/AnimSeqExportOption.h"
#include "Factories/AnimSequenceFactory.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "IAssetTools.h"
#include "IContentBrowserSingleton.h"
#include "ISequencer.h"
#include "ISequencerModule.h"
#include "IDetailsView.h"
#include "Misc/MessageDialog.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "MovieScene.h"
#include "MovieSceneToolHelpers.h"
#include "PropertyEditorModule.h"
#include "Rigs/FKControlRig.h"
#include "Rigs/RigHierarchy.h"
#include "Rigs/RigHierarchyElements.h"
#include "Sequencer/MovieSceneControlRigParameterSection.h"
#include "Sequencer/MovieSceneControlRigParameterTrack.h"
#include "SequencerSettings.h"
#include "Units/Execution/RigUnit_InverseExecution.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "AnimBenchToolkit"

const FName FAnimBenchToolkit::ViewportTabId(TEXT("AnimBench_Viewport"));
const FName FAnimBenchToolkit::DetailsTabId(TEXT("AnimBench_Details"));
const FName FAnimBenchToolkit::TimelineTabId(TEXT("AnimBench_Timeline"));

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
}

FAnimBenchToolkit::FAnimBenchToolkit()
{
}

FAnimBenchToolkit::~FAnimBenchToolkit()
{
}

void FAnimBenchToolkit::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(Sequence);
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
	CreateEditorModeManager();

	CreateDetailsView();

	// Viewport and details on top (viewport takes the remaining space), the timeline across the whole bottom.
	const TSharedRef<FTabManager::FLayout> Layout = FTabManager::NewLayout("AnimBench_Layout_v1")
		->AddArea
		(
			FTabManager::NewPrimaryArea()
			->SetOrientation(Orient_Vertical)
			->Split
			(
				FTabManager::NewSplitter()
				->SetOrientation(Orient_Horizontal)
				->SetSizeCoefficient(0.62f)
				->Split
				(
					FTabManager::NewStack()
					->SetSizeCoefficient(0.76f)
					->SetHideTabWell(true)
					->AddTab(ViewportTabId, ETabState::OpenedTab)
				)
				->Split
				(
					FTabManager::NewStack()
					->SetSizeCoefficient(0.24f)
					->AddTab(DetailsTabId, ETabState::OpenedTab)
				)
			)
			->Split
			(
				FTabManager::NewStack()
				->SetSizeCoefficient(0.38f)
				->SetHideTabWell(true)
				->AddTab(TimelineTabId, ETabState::OpenedTab)
			)
		);

	const bool bCreateDefaultStandaloneMenu = true;
	const bool bCreateDefaultToolbar = true;
	FAssetEditorToolkit::InitAssetEditor(Mode, InitToolkitHost, AnimBenchToolkitPrivate::AppIdentifier, Layout, bCreateDefaultStandaloneMenu, bCreateDefaultToolbar, Sequence);

	ExtendToolbar();
	RegenerateMenusAndToolbars();

	// The Sequencer needs the toolkit host (for the edit mode manager), so it is created once the host exists.
	CreateSequencer();
	SetupCharacter();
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
	DetailsView->SetObject(Sequence);
	DetailsView->OnFinishedChangingProperties().AddRaw(this, &FAnimBenchToolkit::OnDetailsPropertyChanged);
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

	AActor* Character = PreviewCharacter.Get();
	if (!Character)
	{
		Character = SpawnPreviewCharacter();
	}
	if (!Character)
	{
		return;
	}

	UMovieScene* MovieScene = Sequence->GetMovieScene();
	if (!Sequence->CharacterBindingId.IsValid() || !MovieScene->FindPossessable(Sequence->CharacterBindingId))
	{
		Sequence->Modify();
		Sequence->CharacterBindingId = MovieScene->AddPossessable(TEXT("Character"), Character->GetClass());
	}

	// Rebind the live character to the saved binding and let Sequencer re-resolve it.
	Sequence->SetPreviewCharacter(Character);
	Sequencer->GetEvaluationState()->ClearObjectCaches(*Sequencer);

	const TArray<UMovieSceneTrack*> RigTracks = MovieScene->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), Sequence->CharacterBindingId);
	if (RigTracks.IsEmpty())
	{
		AddControlRigTrack();
	}
	else
	{
		EnsureRigTrackIsValid(Cast<UMovieSceneControlRigParameterTrack>(RigTracks[0]));
	}

	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	ActivateControlRigEditMode();
	FrameCharacter();
}

AActor* FAnimBenchToolkit::SpawnPreviewCharacter()
{
	USkeletalMesh* Mesh = Sequence->PreviewMesh.LoadSynchronous();
	if (!Mesh)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("%s has no Preview Mesh. Pick one in the Details panel."), *GetNameSafe(Sequence));
		return nullptr;
	}

	UWorld* World = PreviewScene->GetWorld();
	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags = RF_Transient;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ASkeletalMeshActor* Character = World->SpawnActor<ASkeletalMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (!Character)
	{
		return nullptr;
	}

	USkeletalMeshComponent* MeshComponent = Character->GetSkeletalMeshComponent();
	MeshComponent->SetSkeletalMeshAsset(Mesh);
	MeshComponent->SetUpdateAnimationInEditor(true);
	MeshComponent->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	PreviewCharacter = Character;
	return Character;
}

namespace AnimBenchToolkitPrivate
{
	/** A layered rig is solved backwards from the pose underneath it, so it needs a Backwards Solve event. The FK rig handles layering itself. */
	bool SupportsBackwardsSolve(UClass* RigClass)
	{
		return RigClass == UFKControlRig::StaticClass()
			|| FControlRigAssetStrongReference{TSubclassOf<UControlRig>(RigClass)}.GetSupportedEvents().Contains(FRigUnit_InverseExecution::EventName);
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

void FAnimBenchToolkit::AddControlRigTrack()
{
	using namespace AnimBenchToolkitPrivate;

	AActor* Character = PreviewCharacter.Get();
	USkeletalMeshComponent* MeshComponent = Character ? Cast<ASkeletalMeshActor>(Character)->GetSkeletalMeshComponent() : nullptr;
	if (!MeshComponent || !Sequence->GetMovieScene())
	{
		return;
	}

	UClass* const FKClass = UFKControlRig::StaticClass();
	UClass* RigClass = Sequence->ControlRigClass.LoadSynchronous();
	if (!RigClass)
	{
		RigClass = FKClass;
	}

	bool bBuilt = false;
	if (RigClass != FKClass)
	{
		FText WhyNot;
		if (!SupportsBackwardsSolve(RigClass))
		{
			WhyNot = LOCTEXT("NoBackwardsSolve", "It has no Backwards Solve event, so it cannot be used as a layer.");
		}
		else
		{
			bBuilt = BuildRigTrack(RigClass, *MeshComponent, WhyNot);
		}

		if (!bBuilt)
		{
			// The rig cannot be used here. The FK rig works on any skeleton, so use that and say so.
			FString RigName = RigClass->GetName();
			RigName.RemoveFromEnd(TEXT("_C"));
			const FText Message = FText::Format(
				LOCTEXT("RigFallback", "{0} cannot be used for {1}. {2} The basic FK rig is used instead."),
				FText::FromString(RigName), FText::FromString(GetNameSafe(MeshComponent->GetSkeletalMeshAsset())), WhyNot);
			UE_LOG(LogAnimBench, Warning, TEXT("%s"), *Message.ToString());
			ShowToast(Message, false);

			Sequence->Modify();
			Sequence->ControlRigClass = nullptr;
			if (DetailsView.IsValid())
			{
				DetailsView->ForceRefresh();
			}
		}
	}

	if (!bBuilt)
	{
		FText Ignored;
		BuildRigTrack(FKClass, *MeshComponent, Ignored);
	}
}

bool FAnimBenchToolkit::BuildRigTrack(UClass* RigClass, USkeletalMeshComponent& MeshComponent, FText& OutWhyNot)
{
	using namespace AnimBenchToolkitPrivate;

	UMovieScene* MovieScene = Sequence->GetMovieScene();
	USkeletalMesh* Mesh = MeshComponent.GetSkeletalMeshAsset();

	UMovieSceneControlRigParameterTrack* Track = Cast<UMovieSceneControlRigParameterTrack>(MovieScene->AddTrack(UMovieSceneControlRigParameterTrack::StaticClass(), Sequence->CharacterBindingId));
	if (!Track)
	{
		OutWhyNot = LOCTEXT("RigTrackFailed", "The track could not be created.");
		return false;
	}

	FString RigName = RigClass->GetName();
	RigName.RemoveFromEnd(TEXT("_C"));

	const FControlRigAssetStrongReference Source{TSubclassOf<UControlRig>(RigClass)};
	UControlRig* ControlRig = Source.CreateInstance(Track, FName(*RigName), RF_Transactional);
	if (!ControlRig)
	{
		MovieScene->RemoveTrack(*Track);
		OutWhyNot = LOCTEXT("RigInstanceFailed", "The rig could not be created.");
		return false;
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

	if (Mesh && !RigFitsMesh(*ControlRig, *Mesh, OutWhyNot))
	{
		ControlRig->GetObjectBinding()->UnbindFromObject();
		MovieScene->RemoveTrack(*Track);
		return false;
	}

	Track->Modify();
	UMovieSceneSection* Section = Track->CreateControlRigSection(0, ControlRig, true);
	Section->Modify();
	Track->SetTrackName(FName(*RigName));
	Track->SetDisplayName(FText::FromString(RigName + TEXT(" (Layered)")));
	Track->SetColorTint(UMovieSceneControlRigParameterTrack::LayeredRigTrackColor);

	Sequence->Modify();
	Sequence->RigSkeleton = Mesh ? Mesh->GetSkeleton() : nullptr;

	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
	Sequencer->ObjectImplicitlyAdded(ControlRig);
	Sequence->MarkPackageDirty();
	return true;
}

void FAnimBenchToolkit::RemoveRigTracks()
{
	UMovieScene* MovieScene = Sequence->GetMovieScene();
	FControlRigEditMode* EditMode = static_cast<FControlRigEditMode*>(GetEditorModeManager().GetActiveMode(FControlRigEditMode::ModeName));

	for (UMovieSceneTrack* Track : MovieScene->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), Sequence->CharacterBindingId))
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
	Sequence->RigSkeleton = nullptr;
}

void FAnimBenchToolkit::RebuildRigTrack()
{
	RemoveRigTracks();
	Sequencer->GetEvaluationState()->ClearObjectCaches(*Sequencer);
	AddControlRigTrack();
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);
	ActivateControlRigEditMode();
}

bool FAnimBenchToolkit::RigTrackHasKeys() const
{
	for (const UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), Sequence->CharacterBindingId))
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

UClass* FAnimBenchToolkit::GetCurrentRigClass() const
{
	for (const UMovieSceneTrack* Track : Sequence->GetMovieScene()->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), Sequence->CharacterBindingId))
	{
		const UControlRig* ControlRig = Cast<UMovieSceneControlRigParameterTrack>(Track)->GetControlRig();
		return (ControlRig && !Cast<UFKControlRig>(ControlRig)) ? ControlRig->GetClass() : nullptr;
	}
	return nullptr;
}

void FAnimBenchToolkit::EnsureRigTrackIsValid(UMovieSceneControlRigParameterTrack* Track)
{
	using namespace AnimBenchToolkitPrivate;

	UControlRig* ControlRig = Track ? Track->GetControlRig() : nullptr;
	if (!ControlRig)
	{
		return;
	}

	AActor* Character = PreviewCharacter.Get();
	USkeletalMesh* Mesh = Character ? Cast<ASkeletalMeshActor>(Character)->GetSkeletalMeshComponent()->GetSkeletalMeshAsset() : nullptr;
	const USkeleton* RecordedSkeleton = Sequence->RigSkeleton.LoadSynchronous();
	const bool bFits = !RecordedSkeleton || !Mesh || RecordedSkeleton == Mesh->GetSkeleton();
	const bool bLayered = IsLayeredRig(ControlRig);

	if (bFits && bLayered)
	{
		if (!RecordedSkeleton && Mesh)
		{
			Sequence->RigSkeleton = Mesh->GetSkeleton(); // an asset from before this was recorded: assume the rig was made for this mesh
		}
		return;
	}

	// Without keys there is nothing to lose, so build the track again for this mesh, as a layer.
	if (!RigTrackHasKeys())
	{
		RemoveRigTracks();
		AddControlRigTrack();
		return;
	}

	const FText Message = !bFits
		? LOCTEXT("RigWrongSkeleton", "This asset's Control Rig track was built for a different skeleton than the Preview Mesh uses, and it has keys, so it was left alone. Delete the Control Rig track and reopen the asset to get a rig for this mesh (its keys are lost).")
		: LOCTEXT("RigNotLayered", "This asset's Control Rig track is not a layer, so an animation cannot be added under it. Delete the Control Rig track and reopen the asset to get a layered one (its keys are lost).");
	UE_LOG(LogAnimBench, Warning, TEXT("%s: %s"), *GetNameSafe(Sequence), *Message.ToString());
	ShowToast(Message, false);
}

bool FAnimBenchToolkit::ChangePreviewMesh(USkeletalMesh* NewMesh, bool bAskBeforeDiscardingKeys)
{
	if (!NewMesh)
	{
		return false;
	}

	AActor* Character = PreviewCharacter.Get();
	if (!Character)
	{
		// No character yet (a new asset without a mesh): build the whole thing.
		Sequence->Modify();
		Sequence->PreviewMesh = NewMesh;
		SetupCharacter();
		return PreviewCharacter.IsValid();
	}

	USkeletalMeshComponent* MeshComponent = Cast<ASkeletalMeshActor>(Character)->GetSkeletalMeshComponent();
	const USkeletalMesh* OldMesh = MeshComponent->GetSkeletalMeshAsset();
	if (OldMesh == NewMesh)
	{
		return true;
	}

	const bool bSameSkeleton = OldMesh && OldMesh->GetSkeleton() == NewMesh->GetSkeleton();
	if (!bSameSkeleton && bAskBeforeDiscardingKeys && RigTrackHasKeys())
	{
		const FText Question = FText::Format(
			LOCTEXT("ChangeSkeletonQuestion", "{0} uses a different skeleton, so the current Control Rig and its keys cannot be used on it. Switching removes the Control Rig track and its keys. Switch anyway?"),
			FText::FromString(NewMesh->GetName()));
		if (FMessageDialog::Open(EAppMsgType::YesNo, Question, LOCTEXT("ChangeSkeletonTitle", "Change character")) != EAppReturnType::Yes)
		{
			return false;
		}
	}

	Sequence->Modify();
	Sequence->PreviewMesh = NewMesh;
	MeshComponent->SetSkeletalMeshAsset(NewMesh);

	if (!bSameSkeleton)
	{
		RebuildRigTrack();
	}
	FrameCharacter();
	return true;
}

bool FAnimBenchToolkit::ChangeControlRigClass(bool bAskBeforeDiscardingKeys)
{
	if (!PreviewCharacter.IsValid())
	{
		SetupCharacter();
		return PreviewCharacter.IsValid();
	}

	if (bAskBeforeDiscardingKeys && RigTrackHasKeys())
	{
		const FText Question = LOCTEXT("ChangeRigQuestion", "A different Control Rig replaces the current Control Rig track, and its keys are removed. Switch anyway?");
		if (FMessageDialog::Open(EAppMsgType::YesNo, Question, LOCTEXT("ChangeRigTitle", "Change Control Rig")) != EAppReturnType::Yes)
		{
			return false;
		}
	}

	RebuildRigTrack();
	return true;
}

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

	UMovieScene* MovieScene = Sequence->GetMovieScene();
	for (UMovieSceneTrack* Track : MovieScene->FindTracks(UMovieSceneControlRigParameterTrack::StaticClass(), Sequence->CharacterBindingId))
	{
		if (UControlRig* ControlRig = Cast<UMovieSceneControlRigParameterTrack>(Track)->GetControlRig())
		{
			EditMode->AddControlRigObject(ControlRig, Sequencer);
		}
	}
}

void FAnimBenchToolkit::FrameCharacter()
{
	AActor* Character = PreviewCharacter.Get();
	if (Character && ViewportWidget.IsValid())
	{
		FBox Box = Character->GetComponentsBoundingBox(true);
		if (Box.IsValid)
		{
			ViewportWidget->GetAnimBenchViewportClient()->FrameBounds(FBoxSphereBounds(Box));
		}
	}
}

void FAnimBenchToolkit::OnDetailsPropertyChanged(const FPropertyChangedEvent& PropertyChangedEvent)
{
	const FName PropertyName = PropertyChangedEvent.GetPropertyName();

	if (PropertyName == GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, PreviewMesh))
	{
		AActor* Character = PreviewCharacter.Get();
		USkeletalMesh* OldMesh = Character ? Cast<ASkeletalMeshActor>(Character)->GetSkeletalMeshComponent()->GetSkeletalMeshAsset() : nullptr;

		USkeletalMesh* NewMesh = Sequence->PreviewMesh.LoadSynchronous();
		if (!NewMesh || !ChangePreviewMesh(NewMesh, /*bAskBeforeDiscardingKeys*/ true))
		{
			// Cleared, or the user said no: put the old mesh back.
			Sequence->PreviewMesh = OldMesh;
			DetailsView->ForceRefresh();
		}
	}
	else if (PropertyName == GET_MEMBER_NAME_CHECKED(UAnimBenchSequence, ControlRigClass))
	{
		UClass* const PreviousRigClass = GetCurrentRigClass();
		if (!ChangeControlRigClass(/*bAskBeforeDiscardingKeys*/ true))
		{
			Sequence->ControlRigClass = PreviousRigClass;
			DetailsView->ForceRefresh();
		}
	}
}

UObject* FAnimBenchToolkit::GetPlaybackContext() const
{
	return PreviewScene.IsValid() ? PreviewScene->GetWorld() : nullptr;
}

//------------------------------------------------------------------------------------------------
// Export
//------------------------------------------------------------------------------------------------

bool FAnimBenchToolkit::ExportToAnimSequence(UAnimSequence* Target, FText& OutError)
{
	AActor* Character = PreviewCharacter.Get();
	USkeletalMeshComponent* MeshComponent = Character ? Cast<ASkeletalMeshActor>(Character)->GetSkeletalMeshComponent() : nullptr;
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

	// Sequencer may not have noticed edits that were made outside its UI, so rebuild before baking.
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::Unknown);
	const FFrameTime SavedTime = Sequencer->GetGlobalTime().Time;

	UAnimSeqExportOption* Options = NewObject<UAnimSeqExportOption>(GetTransientPackage());
	Options->bSetRetargetSourceAsset = true; // so the animation retargets correctly when it is used on other characters
	Options->bTransactRecording = false;

	FAnimExportSequenceParameters Params;
	Params.MovieSceneSequence = Sequence;
	Params.RootMovieSceneSequence = Sequence;
	Params.Player = Sequencer.Get();
	Params.RootToLocalTransform = Sequencer->GetFocusedMovieSceneSequenceTransformUnwarped();
	Params.bForceUseOfMovieScenePlaybackRange = false;

	Sequencer->ForceEvaluate();
	const bool bSuccess = MovieSceneToolHelpers::ExportToAnimSequence(Target, Options, Params, MeshComponent);

	// Baking walks the whole timeline; put the playhead back where the user left it.
	Sequencer->SetGlobalTime(SavedTime);
	Sequencer->ForceEvaluate();

	if (!bSuccess)
	{
		OutError = LOCTEXT("ExportFailed", "The export did not produce any animation data. See the Output Log for details.");
		return false;
	}

	Target->MarkPackageDirty();
	return true;
}

void FAnimBenchToolkit::Export()
{
	AActor* Character = PreviewCharacter.Get();
	USkeletalMesh* Mesh = Character ? Cast<ASkeletalMeshActor>(Character)->GetSkeletalMeshComponent()->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh || !Mesh->GetSkeleton())
	{
		AnimBenchToolkitPrivate::ShowToast(LOCTEXT("ExportNoMesh", "There is no character to export. Set a Preview Mesh first."), false);
		return;
	}

	const FString SequencePackage = Sequence->GetOutermost()->GetName();
	FSaveAssetDialogConfig Config;
	Config.DialogTitleOverride = LOCTEXT("ExportDialogTitle", "Export to Animation Sequence");
	// Next to the AnimBench Sequence, named after it. Exporting again to the same name overwrites it (the dialog warns first).
	Config.DefaultPath = FPackageName::GetLongPackagePath(SequencePackage);
	Config.DefaultAssetName = FPackageName::GetShortName(SequencePackage) + TEXT("_Anim");
	Config.AssetClassNames.Add(UAnimSequence::StaticClass()->GetClassPathName());
	Config.ExistingAssetPolicy = ESaveAssetDialogExistingAssetPolicy::AllowButWarn;

	FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
	const FString ObjectPath = ContentBrowser.Get().CreateModalSaveAssetDialog(Config);
	if (ObjectPath.IsEmpty())
	{
		return; // cancelled
	}

	const FString PackageName = FPackageName::ObjectPathToPackageName(ObjectPath);
	const FString AssetName = FPackageName::GetLongPackageAssetName(PackageName);

	UAnimSequence* Target = LoadObject<UAnimSequence>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Target)
	{
		UAnimSequenceFactory* Factory = NewObject<UAnimSequenceFactory>();
		Factory->TargetSkeleton = Mesh->GetSkeleton();
		Factory->PreviewSkeletalMesh = Mesh;

		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		Target = Cast<UAnimSequence>(AssetTools.CreateAsset(AssetName, FPackageName::GetLongPackagePath(PackageName), UAnimSequence::StaticClass(), Factory));
	}
	if (!Target)
	{
		AnimBenchToolkitPrivate::ShowToast(FText::Format(LOCTEXT("ExportCreateFailed", "Could not create {0}."), FText::FromString(AssetName)), false);
		return;
	}

	FText Error;
	const bool bSuccess = ExportToAnimSequence(Target, Error);
	ReportExportResult(bSuccess, Error, Target);
}

void FAnimBenchToolkit::ReportExportResult(bool bSuccess, const FText& Message, UAnimSequence* Asset)
{
	if (!bSuccess)
	{
		UE_LOG(LogAnimBench, Warning, TEXT("Export failed: %s"), *Message.ToString());
		AnimBenchToolkitPrivate::ShowToast(Message, false);
		return;
	}

	UE_LOG(LogAnimBench, Log, TEXT("Exported %s to %s"), *GetNameSafe(Sequence), *GetPathNameSafe(Asset));
	const TWeakObjectPtr<UAnimSequence> WeakAsset = Asset;
	AnimBenchToolkitPrivate::ShowToast(
		FText::Format(LOCTEXT("ExportDone", "Exported to {0}. Save it to keep the changes."), FText::FromString(Asset->GetName())),
		true,
		FSimpleDelegate::CreateLambda([WeakAsset]()
		{
			if (UAnimSequence* Anim = WeakAsset.Get())
			{
				GEditor->SyncBrowserToObjects(TArray<UObject*>{Anim});
			}
		}),
		LOCTEXT("ShowInBrowser", "Show in Content Browser"));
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
			ToolbarBuilder.AddToolBarButton(
				FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchToolkit::FrameCharacter)),
				NAME_None,
				LOCTEXT("FrameCharacter", "Frame Character"),
				LOCTEXT("FrameCharacterTooltip", "Point the camera at the character."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Search"));

			ToolbarBuilder.AddToolBarButton(
				FUIAction(FExecuteAction::CreateSP(this, &FAnimBenchToolkit::Export)),
				NAME_None,
				LOCTEXT("Export", "Export"),
				LOCTEXT("ExportTooltip", "Bake the animation (the layered rig and any animation under it) into an Animation Sequence asset. Choosing an existing asset replaces its contents."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Save"));
		}));
	AddToolbarExtender(Extender);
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
}

void FAnimBenchToolkit::UnregisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	FAssetEditorToolkit::UnregisterTabSpawners(InTabManager);

	InTabManager->UnregisterTabSpawner(ViewportTabId);
	InTabManager->UnregisterTabSpawner(DetailsTabId);
	InTabManager->UnregisterTabSpawner(TimelineTabId);
}

TSharedRef<SDockTab> FAnimBenchToolkit::SpawnTab_Viewport(const FSpawnTabArgs& Args)
{
	ViewportWidget = SNew(SAnimBenchViewport)
		.ModeTools(&GetEditorModeManager())
		.PreviewScene(PreviewScene);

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
	if (DetailsView.IsValid())
	{
		DetailsView->OnFinishedChangingProperties().RemoveAll(this);
	}

	// Stop Sequencer first: it holds the Control Rig and the character.
	if (Sequencer.IsValid())
	{
		Sequencer->Close();
		Sequencer.Reset();
	}

	GetEditorModeManager().DeactivateAllModes();

	if (Sequence)
	{
		Sequence->SetPreviewCharacter(nullptr);
	}

	if (AActor* Character = PreviewCharacter.Get())
	{
		Character->Destroy();
	}
	PreviewCharacter.Reset();
}

#undef LOCTEXT_NAMESPACE
