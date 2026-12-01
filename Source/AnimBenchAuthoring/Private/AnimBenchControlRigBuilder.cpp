// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchControlRigBuilder.h"

#include "AnimBenchControlGroups.h"

#include "AnimBenchLog.h"
#include "AnimBenchSettings.h"

#include "Animation/Skeleton.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetToolsModule.h"
#include "ContentBrowserModule.h"
#include "ControlRig.h"
#include "ControlRigAssetFactory.h"
#include "ControlRigBlueprintFactory.h"
#include "ControlRigBlueprintLegacy.h"
#include "ControlRigEditorAsset.h"
#include "ControlRigGizmoLibrary.h"
#include "ControlRigRuntimeAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "IContentBrowserSingleton.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/ITransaction.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Misc/ScopedSlowTask.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "RigVMEditorAsset.h"
#include "RigVMFunctions/Math/RigVMFunction_MathFloat.h"
#include "RigVMFunctions/Math/RigVMFunction_MathQuaternion.h"
#include "RigVMFunctions/Math/RigVMFunction_MathTransform.h"
#include "RigVMFunctions/Math/RigVMFunction_MathVector.h"
#include "RigVMModel/Nodes/RigVMUnitNode.h"
#include "RigVMModel/RigVMController.h"
#include "RigVMModel/RigVMGraph.h"
#include "Rigs/RigHierarchy.h"
#include "Rigs/RigHierarchyController.h"
#include "Units/Execution/RigUnit_BeginExecution.h"
#include "Units/Execution/RigUnit_InverseExecution.h"
#include "Units/Highlevel/Hierarchy/RigUnit_TwoBoneIKSimple.h"
#include "Units/Hierarchy/RigUnit_GetControlTransform.h"
#include "Units/Hierarchy/RigUnit_GetTransform.h"
#include "Units/Hierarchy/RigUnit_SetTransform.h"

#define LOCTEXT_NAMESPACE "AnimBenchControlRigBuilder"

namespace AnimBenchRigBuilderPrivate
{
	enum class ESide : uint8 { Center, Left, Right };

	/** Which side of the body a bone is on, from its name: foo_l, foo.L, L_foo, LeftFoo, foo_left (and the same for right). */
	ESide GetSide(const FString& BoneName)
	{
		FString Name = BoneName.ToLower();
		int32 Colon = INDEX_NONE;
		if (Name.FindLastChar(TEXT(':'), Colon))
		{
			Name.RightChopInline(Colon + 1); // mixamorig:LeftArm
		}
		const auto Is = [&Name](const TCHAR* Letter, const TCHAR* Word)
		{
			const FString L(Letter);
			return Name.Contains(Word)
				|| Name.EndsWith(TEXT("_") + L) || Name.EndsWith(TEXT(".") + L) || Name.EndsWith(TEXT("-") + L) || Name.EndsWith(TEXT(" ") + L)
				|| Name.StartsWith(L + TEXT("_")) || Name.StartsWith(L + TEXT(".")) || Name.StartsWith(L + TEXT(" "))
				|| Name.Contains(TEXT("_") + L + TEXT("_"));
		};
		if (Is(TEXT("l"), TEXT("left")))
		{
			return ESide::Left;
		}
		if (Is(TEXT("r"), TEXT("right")))
		{
			return ESide::Right;
		}
		return ESide::Center;
	}

	FLinearColor GetSideColor(ESide Side, bool bIK)
	{
		switch (Side)
		{
		case ESide::Left:  return bIK ? FLinearColor(0.35f, 0.75f, 1.0f) : FLinearColor(0.0f, 0.35f, 1.0f);
		case ESide::Right: return bIK ? FLinearColor(1.0f, 0.45f, 0.35f) : FLinearColor(1.0f, 0.08f, 0.04f);
		default:           return bIK ? FLinearColor(1.0f, 0.95f, 0.45f) : FLinearColor(1.0f, 0.8f, 0.0f);
		}
	}

	struct FBone
	{
		FName Name;
		int32 Parent = INDEX_NONE;
		TArray<int32> Children;
		FTransform Global;
		bool bHelper = false;
		bool bKeep = false;
		int32 SubtreeSize = 1;
		FName Control;
	};

	struct FLimb
	{
		FString Name;      // arm_l, leg_r
		ESide Side = ESide::Center;
		bool bLeg = false;
		int32 A = INDEX_NONE; // upper arm / thigh
		int32 B = INDEX_NONE; // lower arm / calf
		int32 C = INDEX_NONE; // hand / foot
		FVector PoleWorld = FVector::ZeroVector;
		FVector PoleDirectionInB = FVector::ZeroVector; // which way the pole goes from the elbow or knee, in that bone's space
		double PoleDistance = 0.0;
		FQuat RestRotation = FQuat::Identity;           // the hand or foot's world rotation in the reference pose
		double LengthA = 0.0;
		double LengthB = 0.0;
		FName IKControl;
		FName PoleControl;
		FName SwitchControl;
	};

	FString VectorText(const FVector& V)
	{
		return FString::Printf(TEXT("(X=%.17g,Y=%.17g,Z=%.17g)"), V.X, V.Y, V.Z);
	}

	FString TransformText(const FTransform& T)
	{
		const FQuat Q = T.GetRotation();
		const FVector L = T.GetLocation();
		const FVector S = T.GetScale3D();
		return FString::Printf(TEXT("(Rotation=(X=%.17g,Y=%.17g,Z=%.17g,W=%.17g),Translation=(X=%.17g,Y=%.17g,Z=%.17g),Scale3D=(X=%.17g,Y=%.17g,Z=%.17g))"),
			Q.X, Q.Y, Q.Z, Q.W, L.X, L.Y, L.Z, S.X, S.Y, S.Z);
	}

	FString KeyText(FName Name, ERigElementType Type)
	{
		return FString::Printf(TEXT("(Type=%s,Name=\"%s\")"), Type == ERigElementType::Bone ? TEXT("Bone") : TEXT("Control"), *Name.ToString());
	}

	FString KeyArrayText(const TArray<FName>& Names, const TArray<ERigElementType>& Types)
	{
		TArray<FString> Parts;
		for (int32 Index = 0; Index < Names.Num(); ++Index)
		{
			Parts.Add(KeyText(Names[Index], Types[Index]));
		}
		return TEXT("(") + FString::Join(Parts, TEXT(",")) + TEXT(")");
	}

	/** Adds nodes and links to one graph, remembering the first thing that failed. */
	struct FGraph
	{
		URigVMController* Controller = nullptr;
		FString FirstError;

		URigVMUnitNode* Add(UScriptStruct* Struct, const FVector2D& Position, const FString& Title = FString())
		{
			URigVMUnitNode* Node = Controller->AddUnitNode(Struct, TEXT("Execute"), Position, FString(), /*bSetupUndoRedo*/ false);
			if (!Node)
			{
				Fail(FString::Printf(TEXT("could not add a %s node"), *Struct->GetName()));
			}
			else if (!Title.IsEmpty())
			{
				Controller->SetNodeTitle(Node, Title, false);
			}
			return Node;
		}

		void Set(const URigVMNode* Node, const FString& Pin, const FString& Value)
		{
			if (Node && !Controller->SetPinDefaultValue(Node->GetName() + TEXT(".") + Pin, Value, /*bResizeArrays*/ true, /*bSetupUndoRedo*/ false))
			{
				Fail(FString::Printf(TEXT("could not set %s.%s"), *Node->GetName(), *Pin));
			}
		}

		void Link(const URigVMNode* From, const FString& OutPin, const URigVMNode* To, const FString& InPin)
		{
			if (From && To && !Controller->AddLink(From->GetName() + TEXT(".") + OutPin, To->GetName() + TEXT(".") + InPin, /*bSetupUndoRedo*/ false))
			{
				Fail(FString::Printf(TEXT("could not link %s.%s to %s.%s"), *From->GetName(), *OutPin, *To->GetName(), *InPin));
			}
		}

		void Exec(const URigVMNode* From, const URigVMNode* To)
		{
			Link(From, TEXT("ExecutePin"), To, TEXT("ExecutePin"));
		}

		void Fail(const FString& Error)
		{
			UE_LOG(LogAnimBench, Warning, TEXT("Create Control Rig: %s."), *Error);
			if (FirstError.IsEmpty())
			{
				FirstError = Error;
			}
		}
	};

	/** The ring shape of a control: its thin axis (the ring's normal) and radius after the library's own transform. */
	bool GetShapeExtent(const IControlRigEditorAssetInterface& Rig, FName ShapeName, FVector& OutNormal, double& OutRadius)
	{
		const FControlRigShapeDefinition* Shape = Rig.GetControlShapeByName(ShapeName);
		const UStaticMesh* Mesh = Shape ? Cast<UStaticMesh>(Shape->ShapeProxy.LoadSynchronous()) : nullptr;
		if (!Mesh)
		{
			return false;
		}
		const FVector Extent = Mesh->GetBoundingBox().GetExtent() * Shape->Transform.GetScale3D().GetAbs();
		int32 Thin = 0;
		for (int32 Axis = 1; Axis < 3; ++Axis)
		{
			if (Extent[Axis] < Extent[Thin])
			{
				Thin = Axis;
			}
		}
		FVector Normal = FVector::ZeroVector;
		Normal[Thin] = 1.0;
		OutNormal = Shape->Transform.GetRotation().RotateVector(Normal);
		OutRadius = FMath::Max(Extent[(Thin + 1) % 3], Extent[(Thin + 2) % 3]);
		return OutRadius > UE_KINDA_SMALL_NUMBER;
	}

	/**
	 * The control's shape transform: the shape turned so its ring goes round LocalDirection (in the bone's space), sized to Radius cm.
	 * BoneScale undoes the bone's own scale, which the control inherits through its offset.
	 */
	FTransform MakeShapeTransform(const IControlRigEditorAssetInterface& Rig, FName ShapeName, const FVector& LocalDirection, double Radius, double BoneScale)
	{
		FVector Normal(1.0, 0.0, 0.0);
		double ShapeRadius = 50.0;
		if (!GetShapeExtent(Rig, ShapeName, Normal, ShapeRadius))
		{
			UE_LOG(LogAnimBench, Verbose, TEXT("Create Control Rig: shape %s not found; its size is a guess."), *ShapeName.ToString());
		}
		const FQuat Rotation = LocalDirection.IsNearlyZero() ? FQuat::Identity : FQuat::FindBetweenNormals(Normal, LocalDirection.GetSafeNormal());
		const double Scale = Radius / (ShapeRadius * FMath::Max(BoneScale, UE_KINDA_SMALL_NUMBER));
		return FTransform(Rotation, FVector::ZeroVector, FVector(Scale));
	}

	/** Loads (or creates) the rig asset at ObjectPath. Returns the object that holds its graphs: the editor data, or the Blueprint itself. */
	UObject* FindOrCreateRigAsset(const FString& ObjectPath, UObject*& OutAsset, bool& bOutReplaced, FText& OutError)
	{
		const FString PackageName = FPackageName::ObjectPathToPackageName(ObjectPath);
		const FString AssetName = FPackageName::GetLongPackageAssetName(PackageName);
		const FString PackagePath = FPackageName::GetLongPackagePath(PackageName);

		OutAsset = LoadObject<UObject>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		bOutReplaced = OutAsset != nullptr;
		if (!OutAsset)
		{
			// Creating an asset is not undoable, and must not be recorded: the Control Rig factory modifies the new asset before its graph
			// data knows its owner, and an open transaction saving it then fails an engine check (RigVMClient.cpp, "Outer").
			if (GUndo)
			{
				UE_LOG(LogAnimBench, Log, TEXT("Create Control Rig: an undo transaction was open; the new asset is created outside it."));
			}
			TGuardValue<ITransaction*> NoUndo(GUndo, nullptr);

			IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
			UClass* RigClass = AnimBenchRigBuilder::GetRigAssetClass();
			UFactory* Factory = RigClass == UControlRigRuntimeAsset::StaticClass()
				? static_cast<UFactory*>(NewObject<UControlRigAssetFactory>())
				: static_cast<UFactory*>(NewObject<UControlRigBlueprintFactory>());
			OutAsset = AssetTools.CreateAsset(AssetName, PackagePath, RigClass, Factory);
		}
		if (!OutAsset)
		{
			OutError = FText::Format(LOCTEXT("CreateFailed", "Could not create {0}."), FText::FromString(AssetName));
			return nullptr;
		}

		if (UControlRigRuntimeAsset* Runtime = Cast<UControlRigRuntimeAsset>(OutAsset))
		{
			return Runtime->GetEditorOnlyData();
		}
		if (UControlRigBlueprint* Blueprint = Cast<UControlRigBlueprint>(OutAsset))
		{
			return Blueprint;
		}
		OutError = FText::Format(LOCTEXT("NotARig", "{0} already exists and is not a Control Rig. Pick another name."), FText::FromString(AssetName));
		OutAsset = nullptr;
		return nullptr;
	}
}

FText FAnimBenchRigBuildReport::Describe(const UObject* Rig) const
{
	TArray<FString> LimbNames;
	for (const FString& Limb : IKLimbs)
	{
		FString Name;
		Limb.Split(TEXT(" "), &Name, nullptr);
		LimbNames.Add(Name.IsEmpty() ? Limb : Name);
	}
	const FText IK = LimbNames.IsEmpty()
		? LOCTEXT("NoIK", "no arms or legs found for IK, so it is FK only")
		: FText::Format(LOCTEXT("IKOn", "IK on {0}"), FText::FromString(FString::Join(LimbNames, TEXT(", "))));
	const FText Description = FText::Format(LOCTEXT("Describe", "{0} {1}: {2} FK controls, {3}."),
		bReplaced ? LOCTEXT("Rebuilt", "Rebuilt") : LOCTEXT("Created", "Created"),
		FText::FromString(GetNameSafe(Rig)), NumFKControls, IK);
	return NumStarterGroups > 0
		? FText::Format(LOCTEXT("DescribeGroups", "{0} {1} Control Groups made."), Description, NumStarterGroups)
		: Description;
}

UClass* AnimBenchRigBuilder::GetRigAssetClass()
{
	const IConsoleVariable* Independent = IConsoleManager::Get().FindConsoleVariable(TEXT("RigVM.BlueprintIndependentAssets"));
	return (!Independent || Independent->GetBool()) ? UControlRigRuntimeAsset::StaticClass() : UControlRigBlueprint::StaticClass();
}

FString AnimBenchRigBuilder::GetDefaultRigObjectPath(const USkeleton& Skeleton)
{
	FString Name = Skeleton.GetName();
	for (const TCHAR* Prefix : { TEXT("SK_"), TEXT("SKEL_"), TEXT("Skel_") })
	{
		if (Name.StartsWith(Prefix, ESearchCase::CaseSensitive) && Name.Len() > FCString::Strlen(Prefix))
		{
			Name.RightChopInline(FCString::Strlen(Prefix));
			break;
		}
	}
	Name.RemoveFromEnd(TEXT("_Skeleton"));
	const FString Folder = FPackageName::GetLongPackagePath(Skeleton.GetOutermost()->GetName());
	const FString AssetName = TEXT("CR_") + Name;
	return Folder / AssetName + TEXT(".") + AssetName;
}

FString AnimBenchRigBuilder::AskForRigObjectPath(const USkeleton& Skeleton)
{
	const FString Default = GetDefaultRigObjectPath(Skeleton);
	FSaveAssetDialogConfig Config;
	Config.DialogTitleOverride = FText::Format(LOCTEXT("SaveTitle", "Create Control Rig for {0}"), FText::FromString(Skeleton.GetName()));
	Config.DefaultPath = FPackageName::GetLongPackagePath(FPackageName::ObjectPathToPackageName(Default));
	Config.DefaultAssetName = FPackageName::ObjectPathToObjectName(Default);
	Config.AssetClassNames.Add(GetRigAssetClass()->GetClassPathName());
	Config.ExistingAssetPolicy = ESaveAssetDialogExistingAssetPolicy::AllowButWarn;

	FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
	return ContentBrowser.Get().CreateModalSaveAssetDialog(Config);
}

USkeletalMesh* AnimBenchRigBuilder::FindMeshForSkeleton(USkeleton* Skeleton)
{
	if (!Skeleton)
	{
		return nullptr;
	}
	if (USkeletalMesh* Preview = Skeleton->GetPreviewMesh(/*bFindIfNotSet*/ true))
	{
		return Preview;
	}
	TArray<FAssetData> Meshes;
	FARFilter Filter;
	Filter.ClassPaths.Add(USkeletalMesh::StaticClass()->GetClassPathName());
	Filter.TagsAndValues.Add(TEXT("Skeleton"), FAssetData(Skeleton).GetExportTextName());
	IAssetRegistry::GetChecked().GetAssets(Filter, Meshes);
	return Meshes.IsEmpty() ? nullptr : Cast<USkeletalMesh>(Meshes[0].GetAsset());
}

FControlRigAssetSoftReference AnimBenchRigBuilder::MakeRigReference(UObject* RigAsset)
{
	FControlRigAssetSoftReference Reference;
	if (UControlRigRuntimeAsset* Runtime = Cast<UControlRigRuntimeAsset>(RigAsset))
	{
		Reference.Set(TSoftObjectPtr<UControlRigRuntimeAsset>(Runtime));
	}
	else if (const UControlRigBlueprint* Blueprint = Cast<UControlRigBlueprint>(RigAsset))
	{
		Reference.Set(TSoftClassPtr<UControlRig>(Blueprint->GeneratedClass.Get()));
	}
	return Reference;
}

UObject* AnimBenchRigBuilder::CreateControlRig(USkeletalMesh& Mesh, const FString& ObjectPath, FAnimBenchRigBuildReport& OutReport, FText& OutError)
{
	using namespace AnimBenchRigBuilderPrivate;
	OutReport = FAnimBenchRigBuildReport();

	const FReferenceSkeleton& RefSkeleton = Mesh.GetRefSkeleton();
	const int32 NumBones = RefSkeleton.GetNum();
	if (NumBones == 0)
	{
		OutError = LOCTEXT("NoBones", "The mesh has no bones.");
		return nullptr;
	}

	FScopedSlowTask Progress(6.0f, LOCTEXT("Progress", "Creating Control Rig..."));
	Progress.MakeDialog();

	// ---- The skeleton: reference pose, which bones are helpers, and the character's size ----
	Progress.EnterProgressFrame(1.0f, LOCTEXT("ProgressBones", "Reading the skeleton..."));

	TArray<FBone> Bones;
	Bones.SetNum(NumBones);
	const TArray<FTransform>& RefPose = RefSkeleton.GetRefBonePose();
	double MinZ = TNumericLimits<double>::Max();
	double MaxZ = TNumericLimits<double>::Lowest();
	for (int32 Index = 0; Index < NumBones; ++Index)
	{
		FBone& Bone = Bones[Index];
		Bone.Name = RefSkeleton.GetBoneName(Index);
		Bone.Parent = RefSkeleton.GetParentIndex(Index);
		Bone.Global = Bone.Parent == INDEX_NONE ? RefPose[Index] : RefPose[Index] * Bones[Bone.Parent].Global;
		if (Bone.Parent != INDEX_NONE)
		{
			Bones[Bone.Parent].Children.Add(Index);
		}
		MinZ = FMath::Min(MinZ, Bone.Global.GetLocation().Z);
		MaxZ = FMath::Max(MaxZ, Bone.Global.GetLocation().Z);
	}
	const double Height = FMath::Max(MaxZ - MinZ, 50.0);

	// Helper bones, the same way the Basic FK rig hides them: by name, or not skinned by the mesh; and only when nothing below them is
	// a bone to pose.
	const UAnimBenchSettings* Settings = GetDefault<UAnimBenchSettings>();
	TSet<FName> Skinned;
	if (Settings->bHideUnskinnedBones)
	{
		if (const FSkeletalMeshRenderData* RenderData = Mesh.GetResourceForRendering(); RenderData && !RenderData->LODRenderData.IsEmpty())
		{
			for (const FSkelMeshRenderSection& Section : RenderData->LODRenderData[0].RenderSections)
			{
				for (const FBoneIndexType BoneIndex : Section.BoneMap)
				{
					if (RefSkeleton.IsValidIndex(BoneIndex))
					{
						Skinned.Add(RefSkeleton.GetBoneName(BoneIndex));
					}
				}
			}
		}
	}
	for (int32 Index = NumBones - 1; Index >= 0; --Index) // children come after their parents, so this sees children first
	{
		FBone& Bone = Bones[Index];
		const bool bHelperByItself = Settings->IsHelperBone(Bone.Name) || (!Skinned.IsEmpty() && !Skinned.Contains(Bone.Name));
		bool bKeptBelow = false;
		for (const int32 Child : Bone.Children)
		{
			bKeptBelow |= Bones[Child].bKeep;
			Bone.SubtreeSize += Bones[Child].SubtreeSize;
		}
		Bone.bHelper = bHelperByItself && !bKeptBelow;
		Bone.bKeep = !Bone.bHelper;
	}

	// ---- The asset ----
	Progress.EnterProgressFrame(1.0f, LOCTEXT("ProgressAsset", "Creating the asset..."));
	UObject* RigAsset = nullptr;
	UObject* EditorObject = FindOrCreateRigAsset(ObjectPath, RigAsset, OutReport.bReplaced, OutError);
	IControlRigEditorAssetInterface* Rig = Cast<IControlRigEditorAssetInterface>(EditorObject);
	IRigVMEditorAssetInterface* VMAsset = Cast<IRigVMEditorAssetInterface>(EditorObject);
	if (!Rig || !VMAsset)
	{
		if (OutError.IsEmpty())
		{
			OutError = LOCTEXT("NoEditorData", "The Control Rig's editor data could not be found.");
		}
		return nullptr;
	}
	RigAsset->Modify();
	VMAsset->IncrementVMRecompileBracket();
	ON_SCOPE_EXIT { VMAsset->DecrementVMRecompileBracket(); };

	URigHierarchy* Hierarchy = Rig->GetHierarchy();
	URigHierarchyController* HierarchyController = Rig->GetHierarchyController();
	URigVMGraph* Model = VMAsset->GetDefaultModel();
	URigVMController* Controller = Model ? VMAsset->GetOrCreateController(Model) : nullptr;
	if (!Hierarchy || !HierarchyController || !Controller)
	{
		OutError = LOCTEXT("NoHierarchy", "The Control Rig's hierarchy or graph could not be edited.");
		return nullptr;
	}

	// A rebuilt rig starts empty: its controls (and other non-bone elements) and the main graph go; the bones are imported again.
	if (OutReport.bReplaced)
	{
		TArray<FRigElementKey> Keys = Hierarchy->GetAllKeys(/*bTraverse*/ true);
		for (int32 Index = Keys.Num() - 1; Index >= 0; --Index)
		{
			if (Keys[Index].Type != ERigElementType::Bone && Keys[Index].Type != ERigElementType::Curve && Hierarchy->Contains(Keys[Index]))
			{
				HierarchyController->RemoveElement(Keys[Index], false);
			}
		}
		TArray<URigVMNode*> Nodes = Model->GetNodes();
		Controller->RemoveNodes(Nodes, false);
	}

	// ---- Hierarchy: bones, then the controls ----
	Progress.EnterProgressFrame(1.0f, LOCTEXT("ProgressControls", "Adding controls..."));
	HierarchyController->ImportBones(RefSkeleton, NAME_None, /*bReplaceExistingBones*/ true, /*bRemoveObsoleteBones*/ true, false, false);
	HierarchyController->ImportCurvesFromSkeletalMesh(&Mesh, NAME_None, false, false);
	// Remember the skeleton the bones and curves came from, as Epic's own "create from skeleton" does (the Control Rig editor refreshes
	// the hierarchy from it). The properties are not public, so they are set by name; a missing one is simply skipped.
	for (const TCHAR* PropertyName : { TEXT("SourceHierarchyImport"), TEXT("SourceCurveImport") })
	{
		if (const FSoftObjectProperty* Property = FindFProperty<FSoftObjectProperty>(RigAsset->GetClass(), PropertyName))
		{
			Property->SetPropertyValue_InContainer(RigAsset, FSoftObjectPtr(Mesh.GetSkeleton()));
		}
	}
	Rig->SetPreviewMesh(&Mesh, /*bMarkAsDirty*/ true);

	static const FName CircleShape(TEXT("Circle_Thick"));
	static const FName BoxShape(TEXT("Box_Thick"));
	static const FName DiamondShape(TEXT("Diamond_Thick"));

	// The direction a bone points: towards its children, weighted by how much hangs below each (so a pelvis points up its spine, a hand
	// along its fingers). Its length is the distance to the biggest child; a bone without children is given half its parent's.
	TArray<FVector> Direction;
	TArray<double> Length;
	Direction.SetNumZeroed(NumBones);
	Length.SetNumZeroed(NumBones);
	for (int32 Index = 0; Index < NumBones; ++Index)
	{
		const FBone& Bone = Bones[Index];
		FVector Sum = FVector::ZeroVector;
		int32 Biggest = INDEX_NONE;
		for (const int32 Child : Bone.Children)
		{
			if (!Bones[Child].bKeep)
			{
				continue;
			}
			const FVector ToChild = Bones[Child].Global.GetLocation() - Bone.Global.GetLocation();
			Sum += ToChild.GetSafeNormal() * Bones[Child].SubtreeSize;
			if (Biggest == INDEX_NONE || Bones[Child].SubtreeSize > Bones[Biggest].SubtreeSize)
			{
				Biggest = Child;
			}
		}
		Direction[Index] = Sum.GetSafeNormal();
		Length[Index] = Biggest != INDEX_NONE ? (Bones[Biggest].Global.GetLocation() - Bone.Global.GetLocation()).Size() : 0.0;
	}
	for (int32 Index = 0; Index < NumBones; ++Index)
	{
		if (Length[Index] < UE_KINDA_SMALL_NUMBER)
		{
			const int32 Parent = Bones[Index].Parent;
			Length[Index] = Parent != INDEX_NONE ? Length[Parent] * 0.5 : Height * 0.1;
			if (Direction[Index].IsNearlyZero() && Parent != INDEX_NONE)
			{
				Direction[Index] = (Bones[Index].Global.GetLocation() - Bones[Parent].Global.GetLocation()).GetSafeNormal();
			}
		}
	}

	TArray<FName> FKControls;
	TArray<FName> FKBones;
	FName RootControl;
	for (int32 Index = 0; Index < NumBones; ++Index)
	{
		FBone& Bone = Bones[Index];
		if (!Bone.bKeep)
		{
			continue;
		}

		int32 ParentWithControl = Bone.Parent;
		while (ParentWithControl != INDEX_NONE && Bones[ParentWithControl].Control.IsNone())
		{
			ParentWithControl = Bones[ParentWithControl].Parent;
		}
		const FRigElementKey ParentKey = ParentWithControl != INDEX_NONE ? FRigElementKey(Bones[ParentWithControl].Control, ERigElementType::Control) : FRigElementKey();
		const FTransform ParentGlobal = ParentWithControl != INDEX_NONE ? Bones[ParentWithControl].Global : FTransform::Identity;

		const FString Lower = Bone.Name.ToString().ToLower();
		const ESide Side = GetSide(Bone.Name.ToString());
		const bool bIsRoot = ParentWithControl == INDEX_NONE;
		const bool bIsPelvis = !bIsRoot && Side == ESide::Center && (Lower.Contains(TEXT("pelvis")) || Lower.Contains(TEXT("hips")) || Lower.EndsWith(TEXT("hip")));
		const bool bIsBody = Side == ESide::Center && (Lower.Contains(TEXT("spine")) || Lower.Contains(TEXT("chest")) || Lower.Contains(TEXT("neck")) || Lower.Contains(TEXT("head")));

		// Ring sizes, in cm: the root a big circle on the ground, the body around the torso, limbs around the limb, fingers small.
		double Radius = FMath::Clamp(Length[Index] * 0.22, Height * 0.012, Height * 0.05);
		FVector RingAxisWorld = Direction[Index];
		FName ShapeName = CircleShape;
		if (bIsRoot)
		{
			Radius = Height * 0.3;
			RingAxisWorld = FVector::UpVector;
		}
		else if (bIsPelvis)
		{
			Radius = Height * 0.055;
			ShapeName = BoxShape;
			RingAxisWorld = FVector::UpVector;
		}
		else if (bIsBody)
		{
			Radius = Lower.Contains(TEXT("head")) ? Height * 0.07 : Lower.Contains(TEXT("neck")) ? Height * 0.05 : Height * 0.11;
		}
		const FVector RingAxisLocal = Bone.Global.GetRotation().UnrotateVector(RingAxisWorld);

		FRigControlSettings ControlSettings;
		ControlSettings.ControlType = ERigControlType::EulerTransform;
		ControlSettings.AnimationType = ERigControlAnimationType::AnimationControl;
		ControlSettings.DisplayName = Bone.Name;
		ControlSettings.ShapeName = ShapeName;
		ControlSettings.ShapeColor = GetSideColor(Side, false);
		ControlSettings.bShapeVisible = true;

		const FName ControlName(*(Bone.Name.ToString() + TEXT("_ctrl")));
		const FTransform Offset = Bone.Global.GetRelativeTransform(ParentGlobal);
		const FTransform Shape = MakeShapeTransform(*Rig, ShapeName, RingAxisLocal, Radius, Bone.Global.GetScale3D().GetAbsMax());
		const FRigElementKey Key = HierarchyController->AddControl(ControlName, ParentKey, ControlSettings, FRigControlValue::Make(FEulerTransform::Identity), Offset, Shape, false, false);
		if (!Key.IsValid())
		{
			OutError = FText::Format(LOCTEXT("AddControlFailed", "Could not add the control for {0}."), FText::FromName(Bone.Name));
			return nullptr;
		}
		Bone.Control = Key.Name;
		FKControls.Add(Key.Name);
		FKBones.Add(Bone.Name);
		if (bIsRoot && RootControl.IsNone())
		{
			RootControl = Key.Name;
		}
	}
	OutReport.NumFKControls = FKControls.Num();

	// ---- Limbs for IK: a hand or foot (topmost of its kind), then the two posable bones above it ----
	TArray<FLimb> Limbs;
	{
		const auto PosableParent = [&Bones](int32 Index)
		{
			int32 Parent = Bones[Index].Parent;
			while (Parent != INDEX_NONE)
			{
				const FString Lower = Bones[Parent].Name.ToString().ToLower();
				if (Bones[Parent].bKeep && !Lower.Contains(TEXT("twist")) && !Lower.Contains(TEXT("roll")))
				{
					break;
				}
				Parent = Bones[Parent].Parent;
			}
			return Parent;
		};

		// Which way the character faces: from the feet to the toes, else Unreal's usual +Y.
		FVector Forward(0.0, 1.0, 0.0);
		for (int32 Index = 0; Index < NumBones; ++Index)
		{
			const FString Lower = Bones[Index].Name.ToString().ToLower();
			if (Bones[Index].bKeep && Lower.Contains(TEXT("foot")) && !Bones[Index].Children.IsEmpty())
			{
				FVector ToToe = Bones[Bones[Index].Children[0]].Global.GetLocation() - Bones[Index].Global.GetLocation();
				ToToe.Z = 0.0;
				if (ToToe.Size() > Height * 0.02)
				{
					Forward = ToToe.GetSafeNormal();
					break;
				}
			}
		}

		TMap<FString, int32> NameCounts;
		for (int32 C = 0; C < NumBones; ++C)
		{
			const FBone& End = Bones[C];
			const FString Lower = End.Name.ToString().ToLower();
			const bool bHand = Lower.Contains(TEXT("hand"));
			const bool bFoot = Lower.Contains(TEXT("foot"));
			const ESide Side = GetSide(End.Name.ToString());
			if (!End.bKeep || (!bHand && !bFoot) || Side == ESide::Center || End.Parent == INDEX_NONE)
			{
				continue;
			}
			const FString ParentLower = Bones[End.Parent].Name.ToString().ToLower();
			if (ParentLower.Contains(bHand ? TEXT("hand") : TEXT("foot")))
			{
				continue; // LeftHandIndex1 is a finger, not a hand
			}
			const int32 B = PosableParent(C);
			const int32 A = B != INDEX_NONE ? PosableParent(B) : INDEX_NONE;
			if (A == INDEX_NONE)
			{
				continue;
			}

			FLimb Limb;
			Limb.bLeg = bFoot;
			Limb.Side = Side;
			Limb.A = A;
			Limb.B = B;
			Limb.C = C;
			const FVector PA = Bones[A].Global.GetLocation();
			const FVector PB = Bones[B].Global.GetLocation();
			const FVector PC = Bones[C].Global.GetLocation();
			Limb.LengthA = (PB - PA).Size();
			Limb.LengthB = (PC - PB).Size();
			if (Limb.LengthA < Height * 0.04 || Limb.LengthB < Height * 0.04)
			{
				continue;
			}

			// The pole: out from the elbow or knee the way the limb bends, in the reference pose. A limb that is perfectly straight there
			// bends forward (knees) or back (elbows). The Backwards Solve places it the same way on every frame (see PolePosition below).
			const FVector AToC = (PC - PA).GetSafeNormal();
			const FVector Bend = (PB - PA) - FVector::DotProduct(PB - PA, AToC) * AToC;
			const FVector RestDirection = Bend.Size() > Limb.LengthA * 1e-4 ? Bend.GetSafeNormal() : (bFoot ? Forward : -Forward);
			Limb.PoleDirectionInB = Bones[B].Global.GetRotation().UnrotateVector(RestDirection);
			Limb.PoleDistance = (Limb.LengthA + Limb.LengthB) * 0.5;
			Limb.PoleWorld = PB + (Bend + RestDirection * Limb.LengthA * 0.05).GetSafeNormal() * Limb.PoleDistance;

			FString Name = FString(bFoot ? TEXT("leg") : TEXT("arm")) + (Side == ESide::Left ? TEXT("_l") : TEXT("_r"));
			const int32 Count = NameCounts.FindOrAdd(Name)++;
			if (Count > 0)
			{
				Name += FString::Printf(TEXT("_%d"), Count + 1);
			}
			Limb.Name = Name;
			Limbs.Add(MoveTemp(Limb));
		}
	}

	// IK, pole and switch controls, under the root's control so root motion carries them. The IK target and pole are lined up with the
	// world (the root), not with the hand or foot bone, so their Location Z is up and their rotations turn about world axes; the hand or foot
	// keeps its own rest orientation under the target (see RestRotation in the graphs).
	const FRigElementKey IKParent = RootControl.IsNone() ? FRigElementKey() : FRigElementKey(RootControl, ERigElementType::Control);
	const FTransform IKParentGlobal = RootControl.IsNone() ? FTransform::Identity : Hierarchy->GetGlobalTransform(IKParent, /*bInitial*/ true);
	for (FLimb& Limb : Limbs)
	{
		const FBone& End = Bones[Limb.C];
		Limb.RestRotation = End.Global.GetRotation();

		FRigControlSettings IKSettings;
		IKSettings.ControlType = ERigControlType::EulerTransform;
		IKSettings.AnimationType = ERigControlAnimationType::AnimationControl;
		IKSettings.DisplayName = FName(*(Limb.Name + TEXT(" IK target")));
		IKSettings.ShapeName = BoxShape;
		IKSettings.ShapeColor = GetSideColor(Limb.Side, true);
		const FTransform IKShape = MakeShapeTransform(*Rig, BoxShape, FVector::ZeroVector, Height * (Limb.bLeg ? 0.05 : 0.04), 1.0);
		Limb.IKControl = HierarchyController->AddControl(FName(*(End.Name.ToString() + TEXT("_ik_ctrl"))), IKParent, IKSettings,
			FRigControlValue::Make(FEulerTransform::Identity), FTransform(End.Global.GetLocation()).GetRelativeTransform(IKParentGlobal), IKShape, false, false).Name;

		FRigControlSettings PoleSettings;
		PoleSettings.ControlType = ERigControlType::Position;
		PoleSettings.AnimationType = ERigControlAnimationType::AnimationControl;
		PoleSettings.DisplayName = FName(*(Limb.Name + TEXT(" pole")));
		PoleSettings.ShapeName = DiamondShape;
		PoleSettings.ShapeColor = GetSideColor(Limb.Side, true);
		const FTransform PoleShape = MakeShapeTransform(*Rig, DiamondShape, FVector::ZeroVector, Height * 0.02, 1.0);
		Limb.PoleControl = HierarchyController->AddControl(FName(*(Bones[Limb.B].Name.ToString() + TEXT("_pole_ctrl"))), IKParent, PoleSettings,
			FRigControlValue::Make(FVector3f::ZeroVector), FTransform(Limb.PoleWorld).GetRelativeTransform(IKParentGlobal), PoleShape, false, false).Name;

		// The switch is 0 until keyed, because AnimBench's layer adds keys to a control's value: legs start on IK and their switch turns
		// FK on (leg_l_fk), arms start on FK and theirs turns IK on (arm_l_ik). A key of 1 always means "switch"; values in between blend.
		FRigControlSettings SwitchSettings;
		SwitchSettings.ControlType = ERigControlType::Float;
		SwitchSettings.AnimationType = ERigControlAnimationType::AnimationControl;
		SwitchSettings.DisplayName = FName(*(Limb.Name + (Limb.bLeg ? TEXT(" FK (1 = FK)") : TEXT(" IK (1 = IK)"))));
		SwitchSettings.bShapeVisible = false;
		SwitchSettings.SetupLimitArrayForType(/*bLimitTranslation*/ true, true, true);
		SwitchSettings.MinimumValue = FRigControlValue::Make(0.0f);
		SwitchSettings.MaximumValue = FRigControlValue::Make(1.0f);
		Limb.SwitchControl = HierarchyController->AddControl(FName(*(Limb.Name + (Limb.bLeg ? TEXT("_fk") : TEXT("_ik")))), IKParent, SwitchSettings,
			FRigControlValue::Make(0.0f), FTransform::Identity, FTransform::Identity, false, false).Name;

		if (Limb.IKControl.IsNone() || Limb.PoleControl.IsNone() || Limb.SwitchControl.IsNone())
		{
			OutError = FText::Format(LOCTEXT("AddIKFailed", "Could not add the IK controls for {0}."), FText::FromString(Limb.Name));
			return nullptr;
		}
		OutReport.IKLimbs.Add(FString::Printf(TEXT("%s (%s > %s > %s)"), *Limb.Name, *Bones[Limb.A].Name.ToString(), *Bones[Limb.B].Name.ToString(), *End.Name.ToString()));
	}

	// ---- Graph ----
	Progress.EnterProgressFrame(1.0f, LOCTEXT("ProgressGraph", "Building the graph..."));
	FGraph Graph;
	Graph.Controller = Controller;

	URigVMNode* Forward = nullptr;
	for (URigVMNode* Node : Model->GetNodes())
	{
		const URigVMUnitNode* Unit = Cast<URigVMUnitNode>(Node);
		if (Unit && Unit->GetScriptStruct() == FRigUnit_BeginExecution::StaticStruct())
		{
			Forward = Node;
			Controller->SetNodePosition(Node, FVector2D(0.0, 0.0), false);
			break;
		}
	}
	if (!Forward)
	{
		Forward = Graph.Add(FRigUnit_BeginExecution::StaticStruct(), FVector2D(0.0, 0.0));
	}

	const FString Global = TEXT("GlobalSpace");
	TArray<ERigElementType> ControlTypes;
	TArray<ERigElementType> BoneTypes;
	ControlTypes.Init(ERigElementType::Control, FKControls.Num());
	BoneTypes.Init(ERigElementType::Bone, FKBones.Num());

	// Forward Solve: every FK bone takes its control's transform (parents first), then each limb's IK, weighted by its switch.
	URigVMNode* ReadControls = Graph.Add(FRigUnit_GetTransformItemArray::StaticStruct(), FVector2D(250.0, 200.0), TEXT("FK Controls"));
	Graph.Set(ReadControls, TEXT("Items"), KeyArrayText(FKControls, ControlTypes));
	Graph.Set(ReadControls, TEXT("Space"), Global);
	URigVMNode* SetBones = Graph.Add(FRigUnit_SetTransformItemArray::StaticStruct(), FVector2D(700.0, 0.0), TEXT("FK Bones"));
	Graph.Set(SetBones, TEXT("Items"), KeyArrayText(FKBones, BoneTypes));
	Graph.Set(SetBones, TEXT("Space"), Global);
	Graph.Link(ReadControls, TEXT("Transforms"), SetBones, TEXT("Transforms"));
	Graph.Exec(Forward, SetBones);

	// Small helpers for the limb graphs: read an item's global transform, and a math node fed from two pins.
	const auto GetItem = [&Graph, &Global](FName Name, ERigElementType Type, const FVector2D& At, const FString& Title)
	{
		URigVMNode* Node = Graph.Add(FRigUnit_GetTransform::StaticStruct(), At, Title);
		Graph.Set(Node, TEXT("Item"), KeyText(Name, Type));
		Graph.Set(Node, TEXT("Space"), Global);
		return Node;
	};
	const auto Math = [&Graph](UScriptStruct* Struct, const FVector2D& At, const URigVMNode* NodeA, const FString& PinA, const URigVMNode* NodeB, const FString& PinB)
	{
		URigVMNode* Node = Graph.Add(Struct, At);
		Graph.Link(NodeA, PinA, Node, TEXT("A"));
		Graph.Link(NodeB, PinB, Node, TEXT("B"));
		return Node;
	};
	const FString Position = TEXT("Transform.Translation");
	const FString Rotation = TEXT("Transform.Rotation");

	// Each limb's IK works on the pose the FK pass made (the animation underneath plus the FK keys). The two-bone solver finds where the
	// elbow or knee goes for the IK target and pole; the upper bone then turns by the smallest rotation that takes the elbow there, the lower
	// bone by the smallest one that takes the hand or foot to the target, and the hand or foot takes the target's rotation. With no IK keys
	// the target and pole sit where the Backwards Solve put them, the solved elbow is where it already is, and nothing turns: the
	// animation comes through exactly, whatever the joint does. The switch weights all three.
	URigVMNode* LastForward = SetBones;
	double Column = 1200.0;
	for (const FLimb& Limb : Limbs)
	{
		const FName NameA = Bones[Limb.A].Name;
		const FName NameB = Bones[Limb.B].Name;
		const FName NameC = Bones[Limb.C].Name;

		URigVMNode* GetA = GetItem(NameA, ERigElementType::Bone, FVector2D(Column, 300.0), Limb.Name + TEXT(": ") + NameA.ToString());
		URigVMNode* GetB = GetItem(NameB, ERigElementType::Bone, FVector2D(Column, 450.0), Limb.Name + TEXT(": ") + NameB.ToString());
		URigVMNode* GetC = GetItem(NameC, ERigElementType::Bone, FVector2D(Column, 600.0), Limb.Name + TEXT(": ") + NameC.ToString());
		URigVMNode* GetTarget = GetItem(Limb.IKControl, ERigElementType::Control, FVector2D(Column, 750.0), Limb.Name + TEXT(": IK target"));
		URigVMNode* GetPole = GetItem(Limb.PoleControl, ERigElementType::Control, FVector2D(Column, 900.0), Limb.Name + TEXT(": pole"));
		URigVMNode* GetSwitch = Graph.Add(FRigUnit_GetControlFloat::StaticStruct(), FVector2D(Column, 1050.0), Limb.Name + TEXT(": switch"));
		Graph.Set(GetSwitch, TEXT("Control"), Limb.SwitchControl.ToString());

		// How much IK: an arm's switch as it is (1 = IK), a leg's the other way round (1 = FK).
		URigVMNode* Weight = GetSwitch;
		FString WeightPin = TEXT("FloatValue");
		if (Limb.bLeg)
		{
			Weight = Graph.Add(FRigVMFunction_MathFloatSub::StaticStruct(), FVector2D(Column + 250.0, 1050.0));
			Graph.Set(Weight, TEXT("A"), TEXT("1.0"));
			Graph.Link(GetSwitch, TEXT("FloatValue"), Weight, TEXT("B"));
			WeightPin = TEXT("Result");
		}

		URigVMNode* LengthA = Math(FRigVMFunction_MathVectorDistance::StaticStruct(), FVector2D(Column + 300.0, 350.0), GetA, Position, GetB, Position);
		URigVMNode* LengthB = Math(FRigVMFunction_MathVectorDistance::StaticStruct(), FVector2D(Column + 300.0, 500.0), GetB, Position, GetC, Position);
		URigVMNode* Solve = Graph.Add(FRigUnit_TwoBoneIKSimpleVectors::StaticStruct(), FVector2D(Column + 550.0, 600.0), Limb.Name + TEXT(": solve"));
		Graph.Link(GetA, Position, Solve, TEXT("Root"));
		Graph.Link(GetPole, Position, Solve, TEXT("PoleVector"));
		Graph.Link(GetTarget, Position, Solve, TEXT("Effector"));
		Graph.Link(LengthA, TEXT("Result"), Solve, TEXT("BoneALength"));
		Graph.Link(LengthB, TEXT("Result"), Solve, TEXT("BoneBLength"));

		// Upper bone: from where the elbow is to where it should be.
		URigVMNode* ElbowNow = Math(FRigVMFunction_MathVectorSub::StaticStruct(), FVector2D(Column + 850.0, 300.0), GetB, Position, GetA, Position);
		URigVMNode* ElbowWanted = Math(FRigVMFunction_MathVectorSub::StaticStruct(), FVector2D(Column + 850.0, 450.0), Solve, TEXT("Elbow"), GetA, Position);
		URigVMNode* TurnA = Math(FRigVMFunction_MathQuaternionFromTwoVectors::StaticStruct(), FVector2D(Column + 1050.0, 350.0), ElbowNow, TEXT("Result"), ElbowWanted, TEXT("Result"));
		URigVMNode* RotationA = Math(FRigVMFunction_MathQuaternionMul::StaticStruct(), FVector2D(Column + 1250.0, 350.0), TurnA, TEXT("Result"), GetA, Rotation);
		URigVMNode* SetA = Graph.Add(FRigUnit_SetRotation::StaticStruct(), FVector2D(Column + 1450.0, 0.0), Limb.Name + TEXT(": turn ") + NameA.ToString());
		Graph.Set(SetA, TEXT("Item"), KeyText(NameA, ERigElementType::Bone));
		Graph.Set(SetA, TEXT("Space"), Global);
		Graph.Link(RotationA, TEXT("Result"), SetA, TEXT("Value"));
		Graph.Link(Weight, WeightPin, SetA, TEXT("Weight"));

		// Lower bone, read again after the upper one turned: from where the hand or foot is to the target.
		URigVMNode* GetB2 = GetItem(NameB, ERigElementType::Bone, FVector2D(Column + 1450.0, 450.0), Limb.Name + TEXT(": ") + NameB.ToString() + TEXT(" (turned)"));
		URigVMNode* GetC2 = GetItem(NameC, ERigElementType::Bone, FVector2D(Column + 1450.0, 600.0), Limb.Name + TEXT(": ") + NameC.ToString() + TEXT(" (turned)"));
		URigVMNode* EndNow = Math(FRigVMFunction_MathVectorSub::StaticStruct(), FVector2D(Column + 1750.0, 450.0), GetC2, Position, GetB2, Position);
		URigVMNode* EndWanted = Math(FRigVMFunction_MathVectorSub::StaticStruct(), FVector2D(Column + 1750.0, 600.0), GetTarget, Position, GetB2, Position);
		URigVMNode* TurnB = Math(FRigVMFunction_MathQuaternionFromTwoVectors::StaticStruct(), FVector2D(Column + 1950.0, 500.0), EndNow, TEXT("Result"), EndWanted, TEXT("Result"));
		URigVMNode* RotationB = Math(FRigVMFunction_MathQuaternionMul::StaticStruct(), FVector2D(Column + 2150.0, 500.0), TurnB, TEXT("Result"), GetB2, Rotation);
		URigVMNode* SetB = Graph.Add(FRigUnit_SetRotation::StaticStruct(), FVector2D(Column + 2350.0, 0.0), Limb.Name + TEXT(": turn ") + NameB.ToString());
		Graph.Set(SetB, TEXT("Item"), KeyText(NameB, ERigElementType::Bone));
		Graph.Set(SetB, TEXT("Space"), Global);
		Graph.Link(RotationB, TEXT("Result"), SetB, TEXT("Value"));
		Graph.Link(Weight, WeightPin, SetB, TEXT("Weight"));

		// Hand or foot: its rest orientation turned by the target (which is lined up with the world).
		URigVMNode* EndRotation = Graph.Add(FRigVMFunction_MathTransformMul::StaticStruct(), FVector2D(Column + 2450.0, 600.0));
		Graph.Set(EndRotation, TEXT("A"), TransformText(FTransform(Limb.RestRotation)));
		Graph.Link(GetTarget, TEXT("Transform"), EndRotation, TEXT("B"));
		URigVMNode* SetC = Graph.Add(FRigUnit_SetRotation::StaticStruct(), FVector2D(Column + 2700.0, 0.0), Limb.Name + TEXT(": turn ") + NameC.ToString());
		Graph.Set(SetC, TEXT("Item"), KeyText(NameC, ERigElementType::Bone));
		Graph.Set(SetC, TEXT("Space"), Global);
		Graph.Link(EndRotation, TEXT("Result.Rotation"), SetC, TEXT("Value"));
		Graph.Link(Weight, WeightPin, SetC, TEXT("Weight"));

		Graph.Exec(LastForward, SetA);
		Graph.Exec(SetA, SetB);
		Graph.Exec(SetB, SetC);
		LastForward = SetC;
		Column += 3100.0;
	}

	// Backwards Solve: every FK control takes its bone's transform (parents first); each IK target sits on its hand or foot, and each pole
	// out from its elbow or knee (see below). The switches keep their values.
	URigVMNode* Backward = Graph.Add(FRigUnit_InverseExecution::StaticStruct(), FVector2D(0.0, 1400.0));

	URigVMNode* ReadBones = Graph.Add(FRigUnit_GetTransformItemArray::StaticStruct(), FVector2D(250.0, 1600.0), TEXT("Bones"));
	Graph.Set(ReadBones, TEXT("Items"), KeyArrayText(FKBones, BoneTypes));
	Graph.Set(ReadBones, TEXT("Space"), Global);
	URigVMNode* SetControls = Graph.Add(FRigUnit_SetTransformItemArray::StaticStruct(), FVector2D(700.0, 1400.0), TEXT("Controls from bones"));
	Graph.Set(SetControls, TEXT("Items"), KeyArrayText(FKControls, ControlTypes));
	Graph.Set(SetControls, TEXT("Space"), Global);
	Graph.Link(ReadBones, TEXT("Transforms"), SetControls, TEXT("Transforms"));
	Graph.Exec(Backward, SetControls);

	// The pole, on every frame: out from the elbow or knee, in the plane the limb makes now (so the solver puts the joint back exactly
	// where it is) and on the side it bends to. A limb that is almost straight has no clear plane or side; its pole then follows the
	// bend direction stored in the elbow or knee bone's own space (Limb.PoleDirectionInB), brought into the plane.
	//   Bend    = (B - A) minus its part along C - A
	//   Stored  = B's rotation applied to PoleDirectionInB, minus its part along the plane's normal N = (B - A) x (C - A)
	//   Pole    = B + unit(Bend + Stored * 5% of the upper bone's length) * PoleDistance
	URigVMNode* LastBackward = SetControls;
	Column = 1200.0;
	for (const FLimb& Limb : Limbs)
	{
		const double Y = 1700.0;
		URigVMNode* GetA = GetItem(Bones[Limb.A].Name, ERigElementType::Bone, FVector2D(Column, Y), Limb.Name + TEXT(": ") + Bones[Limb.A].Name.ToString());
		URigVMNode* GetB = GetItem(Bones[Limb.B].Name, ERigElementType::Bone, FVector2D(Column, Y + 150.0), Limb.Name + TEXT(": ") + Bones[Limb.B].Name.ToString());
		URigVMNode* GetC = GetItem(Bones[Limb.C].Name, ERigElementType::Bone, FVector2D(Column, Y + 300.0), Limb.Name + TEXT(": ") + Bones[Limb.C].Name.ToString());

		// The IK target on the hand or foot, without the bone's rest orientation (the target is lined up with the world).
		URigVMNode* TargetFromEnd = Graph.Add(FRigVMFunction_MathTransformMul::StaticStruct(), FVector2D(Column + 300.0, Y - 300.0));
		Graph.Set(TargetFromEnd, TEXT("A"), TransformText(FTransform(Limb.RestRotation.Inverse())));
		Graph.Link(GetC, TEXT("Transform"), TargetFromEnd, TEXT("B"));
		URigVMNode* SetTarget = Graph.Add(FRigUnit_SetTransform::StaticStruct(), FVector2D(Column + 600.0, 1400.0), Limb.Name + TEXT(": IK target from bones"));
		Graph.Set(SetTarget, TEXT("Item"), KeyText(Limb.IKControl, ERigElementType::Control));
		Graph.Set(SetTarget, TEXT("Space"), Global);
		Graph.Link(TargetFromEnd, TEXT("Result"), SetTarget, TEXT("Value"));
		Graph.Exec(LastBackward, SetTarget);
		LastBackward = SetTarget;

		URigVMNode* AB = Math(FRigVMFunction_MathVectorSub::StaticStruct(), FVector2D(Column + 300.0, Y), GetB, Position, GetA, Position);
		URigVMNode* AC = Math(FRigVMFunction_MathVectorSub::StaticStruct(), FVector2D(Column + 300.0, Y + 150.0), GetC, Position, GetA, Position);
		URigVMNode* ACUnit = Graph.Add(FRigVMFunction_MathVectorUnit::StaticStruct(), FVector2D(Column + 500.0, Y + 150.0));
		Graph.Link(AC, TEXT("Result"), ACUnit, TEXT("Value"));
		URigVMNode* Along = Math(FRigVMFunction_MathVectorDot::StaticStruct(), FVector2D(Column + 700.0, Y), AB, TEXT("Result"), ACUnit, TEXT("Result"));
		URigVMNode* AlongVector = Graph.Add(FRigVMFunction_MathVectorScale::StaticStruct(), FVector2D(Column + 900.0, Y + 100.0));
		Graph.Link(ACUnit, TEXT("Result"), AlongVector, TEXT("Value"));
		Graph.Link(Along, TEXT("Result"), AlongVector, TEXT("Factor"));
		URigVMNode* Bend = Math(FRigVMFunction_MathVectorSub::StaticStruct(), FVector2D(Column + 1100.0, Y), AB, TEXT("Result"), AlongVector, TEXT("Result"));

		URigVMNode* Normal = Math(FRigVMFunction_MathVectorCross::StaticStruct(), FVector2D(Column + 500.0, Y + 300.0), AB, TEXT("Result"), AC, TEXT("Result"));
		URigVMNode* Stored = Graph.Add(FRigVMFunction_MathQuaternionRotateVector::StaticStruct(), FVector2D(Column + 300.0, Y + 450.0));
		Graph.Link(GetB, Rotation, Stored, TEXT("Transform"));
		Graph.Set(Stored, TEXT("Vector"), VectorText(Limb.PoleDirectionInB));
		URigVMNode* OffPlane = Math(FRigVMFunction_MathVectorDot::StaticStruct(), FVector2D(Column + 700.0, Y + 450.0), Stored, TEXT("Result"), Normal, TEXT("Result"));
		URigVMNode* NormalSquared = Math(FRigVMFunction_MathVectorDot::StaticStruct(), FVector2D(Column + 700.0, Y + 300.0), Normal, TEXT("Result"), Normal, TEXT("Result"));
		URigVMNode* Safe = Graph.Add(FRigVMFunction_MathFloatMax::StaticStruct(), FVector2D(Column + 900.0, Y + 300.0));
		Graph.Link(NormalSquared, TEXT("Result"), Safe, TEXT("A"));
		Graph.Set(Safe, TEXT("B"), TEXT("0.0001"));
		URigVMNode* Ratio = Math(FRigVMFunction_MathFloatDiv::StaticStruct(), FVector2D(Column + 1100.0, Y + 400.0), OffPlane, TEXT("Result"), Safe, TEXT("Result"));
		URigVMNode* Correction = Graph.Add(FRigVMFunction_MathVectorScale::StaticStruct(), FVector2D(Column + 1300.0, Y + 350.0));
		Graph.Link(Normal, TEXT("Result"), Correction, TEXT("Value"));
		Graph.Link(Ratio, TEXT("Result"), Correction, TEXT("Factor"));
		URigVMNode* InPlane = Math(FRigVMFunction_MathVectorSub::StaticStruct(), FVector2D(Column + 1500.0, Y + 400.0), Stored, TEXT("Result"), Correction, TEXT("Result"));
		URigVMNode* Small = Graph.Add(FRigVMFunction_MathVectorScale::StaticStruct(), FVector2D(Column + 1700.0, Y + 300.0));
		Graph.Link(InPlane, TEXT("Result"), Small, TEXT("Value"));
		Graph.Set(Small, TEXT("Factor"), FString::Printf(TEXT("%.9g"), Limb.LengthA * 0.05));

		URigVMNode* PoleDirection = Math(FRigVMFunction_MathVectorAdd::StaticStruct(), FVector2D(Column + 1900.0, Y + 100.0), Bend, TEXT("Result"), Small, TEXT("Result"));
		URigVMNode* DirectionUnit = Graph.Add(FRigVMFunction_MathVectorUnit::StaticStruct(), FVector2D(Column + 2100.0, Y + 100.0));
		Graph.Link(PoleDirection, TEXT("Result"), DirectionUnit, TEXT("Value"));
		URigVMNode* Offset = Graph.Add(FRigVMFunction_MathVectorScale::StaticStruct(), FVector2D(Column + 2300.0, Y + 100.0));
		Graph.Link(DirectionUnit, TEXT("Result"), Offset, TEXT("Value"));
		Graph.Set(Offset, TEXT("Factor"), FString::Printf(TEXT("%.9g"), Limb.PoleDistance));
		URigVMNode* Pole = Math(FRigVMFunction_MathVectorAdd::StaticStruct(), FVector2D(Column + 2500.0, Y + 100.0), GetB, Position, Offset, TEXT("Result"));

		URigVMNode* SetPole = Graph.Add(FRigUnit_SetTranslation::StaticStruct(), FVector2D(Column + 2700.0, 1400.0), Limb.Name + TEXT(": pole from bones"));
		Graph.Set(SetPole, TEXT("Item"), KeyText(Limb.PoleControl, ERigElementType::Control));
		Graph.Set(SetPole, TEXT("Space"), Global);
		Graph.Link(Pole, TEXT("Result"), SetPole, TEXT("Value"));
		Graph.Exec(LastBackward, SetPole);
		LastBackward = SetPole;
		Column += 3000.0;
	}

	if (!Graph.FirstError.IsEmpty())
	{
		OutError = FText::Format(LOCTEXT("GraphFailed", "The rig's graph could not be built: {0}. See the Output Log."), FText::FromString(Graph.FirstError));
		return nullptr;
	}

	// ---- Compile ----
	Progress.EnterProgressFrame(1.0f, LOCTEXT("ProgressCompile", "Compiling..."));
	if (UControlRigBlueprint* Blueprint = Cast<UControlRigBlueprint>(RigAsset))
	{
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
	}
	else
	{
		VMAsset->RecompileVM();
	}
	Rig->PropagateHierarchyFromBPToInstances();
	RigAsset->MarkPackageDirty();

	// The starter Control Groups (issue #42), so the new rig's arms, legs and fingers can be selected with one click.
	{
		TArray<AnimBenchControlGroups::FControlInfo> Controls;
		Hierarchy->ForEach<FRigControlElement>([&Controls](FRigControlElement* Control) -> bool
		{
			if (Control->Settings.IsAnimatable())
			{
				Controls.Add({ Control->GetFName(), false });
			}
			return true;
		});
		FText GroupsError;
		if (UAnimBenchControlGroups* Groups = AnimBenchControlGroups::FindOrCreateGroupsAsset(MakeRigReference(RigAsset).ToSoftObjectPath(), FSoftObjectPath(), GroupsError))
		{
			OutReport.NumStarterGroups = AnimBenchControlGroups::AddStarterGroups(*Groups, Controls);
		}
		else
		{
			UE_LOG(LogAnimBench, Warning, TEXT("Create Control Rig: no Control Groups were made: %s"), *GroupsError.ToString());
		}
	}

	Progress.EnterProgressFrame(1.0f);
	UE_LOG(LogAnimBench, Log, TEXT("%s"), *OutReport.Describe(RigAsset).ToString());
	for (const FString& Limb : OutReport.IKLimbs)
	{
		UE_LOG(LogAnimBench, Log, TEXT("  IK: %s"), *Limb);
	}
	return RigAsset;
}

#undef LOCTEXT_NAMESPACE
