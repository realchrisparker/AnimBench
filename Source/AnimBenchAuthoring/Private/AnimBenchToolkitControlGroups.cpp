// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

// The AnimBench tab's Control Groups (issue #42): named groups of the rig's controls, kept in one asset per rig.

#include "AnimBenchToolkit.h"

#include "AnimBenchControlGroups.h"
#include "AnimBenchRigList.h"

#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "ControlRig.h"
#include "Engine/SkeletalMesh.h"
#include "Rigs/FKControlRig.h"
#include "Rigs/RigHierarchy.h"
#include "Rigs/RigHierarchyController.h"
#include "ScopedTransaction.h"
#include "Sequencer/MovieSceneControlRigParameterSection.h"

#define LOCTEXT_NAMESPACE "AnimBenchControlGroups"

namespace AnimBenchControlGroupsPrivate
{
	/** The group's index, or INDEX_NONE (also when there is no asset). */
	int32 FindGroup(const UAnimBenchControlGroups* Groups, const FString& Name)
	{
		return Groups ? Groups->FindGroup(Name) : INDEX_NONE;
	}

	bool IsNameTaken(const UAnimBenchControlGroups& Groups, const FString& Name, int32 Except = INDEX_NONE)
	{
		const int32 Found = Groups.FindGroup(Name);
		return Found != INDEX_NONE && Found != Except;
	}
}

UAnimBenchControlGroups* FAnimBenchToolkit::GetControlGroups(bool bCreate, FText* OutError) const
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	const UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig)
	{
		if (OutError)
		{
			*OutError = LOCTEXT("NoRig", "The character has no Control Rig.");
		}
		return nullptr;
	}

	// The Basic FK rig's controls are the skeleton's bones, so its groups go with the skeleton.
	FSoftObjectPath Rig;
	FSoftObjectPath Skeleton;
	if (ControlRig->IsA<UFKControlRig>())
	{
		const USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
		const USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
		Skeleton = FSoftObjectPath(Mesh ? Mesh->GetSkeleton() : nullptr);
	}
	else
	{
		Rig = GetCurrentRig().ToSoftObjectPath();
	}
	if (!bCreate)
	{
		return AnimBenchControlGroups::FindGroupsAsset(Rig, Skeleton);
	}
	FText Error;
	UAnimBenchControlGroups* Groups = AnimBenchControlGroups::FindOrCreateGroupsAsset(Rig, Skeleton, Error);
	if (!Groups && OutError)
	{
		*OutError = Error;
	}
	return Groups;
}

FText FAnimBenchToolkit::GetControlGroupsOwnerName() const
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	const UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig)
	{
		return FText::GetEmpty();
	}
	if (ControlRig->IsA<UFKControlRig>())
	{
		const USkeletalMeshComponent* MeshComponent = GetPreviewMeshComponent();
		const USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
		return FText::Format(LOCTEXT("FKOwner", "Basic FK rig on {0}"), FText::FromString(GetNameSafe(Mesh ? Mesh->GetSkeleton() : nullptr)));
	}
	return AnimBenchRigs::GetRigDisplayName(GetCurrentRig());
}

TArray<FName> FAnimBenchToolkit::GetSelectedControls() const
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	const UControlRig* ControlRig = GetRigAndSection(Section);
	TArray<FName> Names;
	if (ControlRig)
	{
		for (const FRigElementKey& Key : ControlRig->GetHierarchy()->GetSelectedKeys(ERigElementType::Control))
		{
			Names.Add(Key.Name);
		}
	}
	return Names;
}

int32 FAnimBenchToolkit::SelectControlGroup(const FString& Group, EGroupSelect Mode, bool bMirrored, int32* OutMissing)
{
	const UAnimBenchControlGroups* Groups = GetControlGroups(/*bCreate*/ false);
	const int32 Index = AnimBenchControlGroupsPrivate::FindGroup(Groups, Group);
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	URigHierarchy* Hierarchy = ControlRig ? ControlRig->GetHierarchy() : nullptr;
	URigHierarchyController* Controller = Hierarchy ? Hierarchy->GetController(/*bCreateIfNeeded*/ true) : nullptr;
	if (Index == INDEX_NONE || !Controller)
	{
		return -1;
	}

	// The group's controls this rig has (a group may name controls of an older version of the rig).
	TArray<FRigElementKey> Keys;
	int32 Missing = 0;
	for (const FName& Name : Groups->Groups[Index].Controls)
	{
		const FRigElementKey Key(bMirrored ? AnimBenchControlGroups::GetMirroredControlName(Name) : Name, ERigElementType::Control);
		if (Hierarchy->Find<FRigControlElement>(Key))
		{
			Keys.AddUnique(Key);
		}
		else
		{
			++Missing;
		}
	}
	if (OutMissing)
	{
		*OutMissing = Missing;
	}

	TArray<FRigElementKey> Selection;
	if (Mode == EGroupSelect::Replace)
	{
		Selection = Keys;
	}
	else
	{
		Selection = Hierarchy->GetSelectedKeys();
		for (const FRigElementKey& Key : Keys)
		{
			if (Mode == EGroupSelect::Add)
			{
				Selection.AddUnique(Key);
			}
			else
			{
				Selection.Remove(Key);
			}
		}
		if (Mode == EGroupSelect::Remove)
		{
			// Selecting a control also selects its animation channels (an IK control's Softness, Keep Aligned...): they go with it.
			Selection.RemoveAll([Hierarchy, &Keys](const FRigElementKey& Selected)
			{
				const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(Selected);
				return Control && Control->IsAnimationChannel() && Keys.Contains(Hierarchy->GetFirstParent(Selected));
			});
		}
	}
	Controller->SetSelection(Selection, /*bPrintPythonCommand*/ false, /*bSetupUndo*/ false);
	return Keys.Num();
}

bool FAnimBenchToolkit::CreateControlGroup(const FString& Name, const TArray<FName>& Controls, FText& OutError)
{
	const FString CleanName = Name.TrimStartAndEnd();
	if (CleanName.IsEmpty())
	{
		OutError = LOCTEXT("NoName", "Give the group a name.");
		return false;
	}
	const TArray<FName> Members = Controls.IsEmpty() ? GetSelectedControls() : Controls;
	if (Members.IsEmpty())
	{
		OutError = LOCTEXT("NothingSelected", "No controls are selected. Select the controls for the group first.");
		return false;
	}
	UAnimBenchControlGroups* Groups = GetControlGroups(/*bCreate*/ true, &OutError);
	if (!Groups)
	{
		return false;
	}
	if (AnimBenchControlGroupsPrivate::IsNameTaken(*Groups, CleanName))
	{
		OutError = FText::Format(LOCTEXT("NameTaken", "There is already a group called {0}."), FText::FromString(CleanName));
		return false;
	}

	const FScopedTransaction Transaction(LOCTEXT("NewGroup", "New Control Group"));
	Groups->Modify();
	FAnimBenchControlGroup& Group = Groups->Groups.AddDefaulted_GetRef();
	Group.Name = CleanName;
	Group.Color = AnimBenchControlGroups::GetGroupColor(Groups->Groups.Num() - 1);
	for (const FName& Member : Members)
	{
		Group.Controls.AddUnique(Member);
	}
	Groups->MarkPackageDirty();
	return true;
}

int32 FAnimBenchToolkit::ChangeControlGroupMembers(const FString& Group, bool bAdd)
{
	UAnimBenchControlGroups* Groups = GetControlGroups(/*bCreate*/ false);
	const int32 Index = AnimBenchControlGroupsPrivate::FindGroup(Groups, Group);
	if (Index == INDEX_NONE)
	{
		return -1;
	}
	TArray<FName>& Members = Groups->Groups[Index].Controls;
	TArray<FName> Changes;
	for (const FName& Control : GetSelectedControls())
	{
		if (Members.Contains(Control) != bAdd)
		{
			Changes.Add(Control);
		}
	}
	if (Changes.IsEmpty())
	{
		return 0;
	}

	const FScopedTransaction Transaction(bAdd ? LOCTEXT("AddToGroup", "Add Controls to Group") : LOCTEXT("RemoveFromGroup", "Remove Controls from Group"));
	Groups->Modify();
	for (const FName& Control : Changes)
	{
		if (bAdd)
		{
			Groups->Groups[Index].Controls.Add(Control);
		}
		else
		{
			Groups->Groups[Index].Controls.Remove(Control);
		}
	}
	Groups->MarkPackageDirty();
	return Changes.Num();
}

bool FAnimBenchToolkit::RenameControlGroup(const FString& Group, const FString& NewName, FText& OutError)
{
	UAnimBenchControlGroups* Groups = GetControlGroups(/*bCreate*/ false);
	const int32 Index = AnimBenchControlGroupsPrivate::FindGroup(Groups, Group);
	const FString CleanName = NewName.TrimStartAndEnd();
	if (Index == INDEX_NONE)
	{
		OutError = FText::Format(LOCTEXT("NoGroup", "There is no group called {0}."), FText::FromString(Group));
		return false;
	}
	if (CleanName.IsEmpty())
	{
		OutError = LOCTEXT("NoName", "Give the group a name.");
		return false;
	}
	if (AnimBenchControlGroupsPrivate::IsNameTaken(*Groups, CleanName, Index))
	{
		OutError = FText::Format(LOCTEXT("NameTaken", "There is already a group called {0}."), FText::FromString(CleanName));
		return false;
	}
	if (Groups->Groups[Index].Name.Equals(CleanName, ESearchCase::CaseSensitive))
	{
		return true;
	}
	const FScopedTransaction Transaction(LOCTEXT("RenameGroup", "Rename Control Group"));
	Groups->Modify();
	Groups->Groups[Index].Name = CleanName;
	Groups->MarkPackageDirty();
	return true;
}

bool FAnimBenchToolkit::SetControlGroupColor(const FString& Group, const FLinearColor& Color)
{
	UAnimBenchControlGroups* Groups = GetControlGroups(/*bCreate*/ false);
	const int32 Index = AnimBenchControlGroupsPrivate::FindGroup(Groups, Group);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("GroupColor", "Control Group Color"));
	Groups->Modify();
	Groups->Groups[Index].Color = Color;
	Groups->MarkPackageDirty();
	return true;
}

bool FAnimBenchToolkit::DeleteControlGroup(const FString& Group)
{
	UAnimBenchControlGroups* Groups = GetControlGroups(/*bCreate*/ false);
	const int32 Index = AnimBenchControlGroupsPrivate::FindGroup(Groups, Group);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	const FScopedTransaction Transaction(LOCTEXT("DeleteGroup", "Delete Control Group"));
	Groups->Modify();
	Groups->Groups.RemoveAt(Index);
	Groups->MarkPackageDirty();
	return true;
}

bool FAnimBenchToolkit::CreateMirroredControlGroup(const FString& Group, FText& OutMessage)
{
	UAnimBenchControlGroups* Groups = GetControlGroups(/*bCreate*/ false);
	const int32 Index = AnimBenchControlGroupsPrivate::FindGroup(Groups, Group);
	if (Index == INDEX_NONE)
	{
		OutMessage = FText::Format(LOCTEXT("NoGroup", "There is no group called {0}."), FText::FromString(Group));
		return false;
	}
	const FAnimBenchControlGroup& Source = Groups->Groups[Index];

	// The name is mirrored with the same rules as the controls (Left Arm -> Right Arm, Fist_L -> Fist_R).
	FString Name = AnimBenchControlGroups::GetMirroredControlName(FName(*Source.Name)).ToString();
	if (Name.Equals(Source.Name, ESearchCase::IgnoreCase))
	{
		Name = FText::Format(LOCTEXT("MirroredName", "{0} Mirrored"), FText::FromString(Source.Name)).ToString();
	}
	if (AnimBenchControlGroupsPrivate::IsNameTaken(*Groups, Name))
	{
		OutMessage = FText::Format(LOCTEXT("NameTaken", "There is already a group called {0}."), FText::FromString(Name));
		return false;
	}
	TArray<FName> Controls;
	bool bAnyMirrored = false;
	for (const FName& Control : Source.Controls)
	{
		const FName Mirrored = AnimBenchControlGroups::GetMirroredControlName(Control);
		bAnyMirrored |= Mirrored != Control;
		Controls.AddUnique(Mirrored);
	}
	if (!bAnyMirrored)
	{
		OutMessage = FText::Format(LOCTEXT("NothingToMirror", "{0} has no left or right controls to mirror."), FText::FromString(Source.Name));
		return false;
	}

	const FScopedTransaction Transaction(LOCTEXT("MirrorGroup", "Create Mirrored Control Group"));
	Groups->Modify();
	FAnimBenchControlGroup& NewGroup = Groups->Groups.AddDefaulted_GetRef();
	NewGroup.Name = Name;
	NewGroup.Color = AnimBenchControlGroups::GetGroupColor(Groups->Groups.Num() - 1);
	NewGroup.Controls = MoveTemp(Controls);
	Groups->MarkPackageDirty();
	OutMessage = FText::Format(LOCTEXT("Mirrored", "Made {0}."), FText::FromString(Name));
	return true;
}

int32 FAnimBenchToolkit::KeyControlGroup(const FString& Group)
{
	const UAnimBenchControlGroups* Groups = GetControlGroups(/*bCreate*/ false);
	const int32 Index = AnimBenchControlGroupsPrivate::FindGroup(Groups, Group);
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (Index == INDEX_NONE || !ControlRig)
	{
		return 0;
	}
	TArray<FName> Controls = GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false);
	Controls.RemoveAll([&Members = Groups->Groups[Index].Controls](const FName& Control) { return !Members.Contains(Control); });
	if (Controls.IsEmpty())
	{
		return 0;
	}
	const FScopedTransaction Transaction(LOCTEXT("KeyGroup", "Key Control Group"));
	KeyControlsNow(*ControlRig, Section, Controls);
	return Controls.Num();
}

int32 FAnimBenchToolkit::CreateStarterControlGroups(FText& OutMessage)
{
	UMovieSceneControlRigParameterSection* Section = nullptr;
	UControlRig* ControlRig = GetRigAndSection(Section);
	if (!ControlRig)
	{
		OutMessage = LOCTEXT("NoRig", "The character has no Control Rig.");
		return -1;
	}
	// The controls that can be keyed (the Basic FK rig's hidden helper-bone controls are left out). The Basic FK rig's float controls
	// drive curves (morph targets and the like), not body parts.
	const bool bFKRig = ControlRig->IsA<UFKControlRig>();
	TArray<AnimBenchControlGroups::FControlInfo> Controls;
	for (const FName& Name : GetKeyableControls(*ControlRig, Section, /*bOnlySelected*/ false))
	{
		const FRigControlElement* Control = ControlRig->GetHierarchy()->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		Controls.Add({ Name, bFKRig && Control && Control->Settings.ControlType == ERigControlType::Float });
	}
	if (AnimBenchControlGroups::MakeStarterGroups(Controls).IsEmpty())
	{
		OutMessage = LOCTEXT("NoBodyParts", "No arms, legs, spine or head were found in the rig's control names, so there are no starter groups to make. Make groups from the selection with New Group.");
		return 0;
	}

	UAnimBenchControlGroups* Groups = GetControlGroups(/*bCreate*/ true, &OutMessage);
	if (!Groups)
	{
		return -1;
	}
	FScopedTransaction Transaction(LOCTEXT("StarterGroups", "Create Starter Control Groups"));
	Groups->Modify();
	TArray<FString> Skipped;
	const int32 Added = AnimBenchControlGroups::AddStarterGroups(*Groups, Controls, &Skipped);
	if (Added == 0)
	{
		Transaction.Cancel();
		OutMessage = LOCTEXT("AllThere", "The starter groups are all there already.");
		return 0;
	}
	OutMessage = Skipped.IsEmpty()
		? FText::Format(LOCTEXT("StarterMade", "Made {0} starter groups in {1}."), Added, FText::FromString(Groups->GetPathName()))
		: FText::Format(LOCTEXT("StarterMadeSome", "Made {0} starter groups; {1} were there already and were left as they are."), Added, FText::FromString(FString::Join(Skipped, TEXT(", "))));
	return Added;
}

#undef LOCTEXT_NAMESPACE
