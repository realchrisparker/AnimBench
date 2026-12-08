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
#include "RigVMFunctions/Math/RigVMFunction_MathBool.h"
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
#include "Units/Execution/RigUnit_PrepareForExecution.h"
#include "Units/Highlevel/Hierarchy/RigUnit_TwoBoneIKSimple.h"
#include "Units/Hierarchy/RigUnit_GetControlTransform.h"
#include "Units/Hierarchy/RigUnit_GetTransform.h"
#include "Units/Hierarchy/RigUnit_ProjectTransformToNewParent.h"
#include "Units/Hierarchy/RigUnit_SetControlVisibility.h"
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

	/** An arm or leg: the three bones its FK and IK work on, and the ones that go with them. */
	struct FLimb
	{
		ESide Side = ESide::Center;
		bool bLeg = false;
		int32 Number = 1;            // 2 for a second left arm, and so on
		int32 A = INDEX_NONE;        // upper arm / thigh
		int32 B = INDEX_NONE;        // lower arm / calf
		int32 C = INDEX_NONE;        // hand / foot
		int32 Ball = INDEX_NONE;     // the toes' first bone, of a leg
		int32 Clavicle = INDEX_NONE; // of an arm
		FVector PoleDirection = FVector::ZeroVector; // which way the elbow or knee points in the reference pose
	};

	/** Which bone is what. Anything not found is INDEX_NONE or empty. */
	struct FBody
	{
		FVector Forward = FVector::RightVector; // +X, -X, +Y or -Y; Unreal's characters face +Y
		int32 Pelvis = INDEX_NONE;
		int32 Head = INDEX_NONE;
		TArray<int32> Spine; // from the pelvis up
		TArray<int32> Neck;
		TArray<FLimb> Limbs;
	};

	FBody FindBody(const TArray<FBone>& Bones, double Height)
	{
		FBody Body;
		const auto Lower = [&Bones](int32 Index) { return Bones[Index].Name.ToString().ToLower(); };
		const auto IsUnder = [&Bones](int32 Index, int32 Above)
		{
			while (Index != INDEX_NONE && Index != Above)
			{
				Index = Bones[Index].Parent;
			}
			return Index == Above;
		};
		const auto PosableParent = [&Bones, &Lower](int32 Index)
		{
			int32 Parent = Bones[Index].Parent;
			while (Parent != INDEX_NONE && (!Bones[Parent].bKeep || Lower(Parent).Contains(TEXT("twist")) || Lower(Parent).Contains(TEXT("roll"))))
			{
				Parent = Bones[Parent].Parent;
			}
			return Parent;
		};
		const auto ToToes = [&Bones, &Lower, Height](int32 Foot)
		{
			int32 Found = INDEX_NONE;
			for (const int32 Child : Bones[Foot].Children)
			{
				const bool bNamed = Lower(Child).Contains(TEXT("ball")) || Lower(Child).Contains(TEXT("toe"));
				const double Distance = (Bones[Child].Global.GetLocation() - Bones[Foot].Global.GetLocation()).Size2D();
				if (Bones[Child].bKeep && Distance > Height * 0.02 && (bNamed || Found == INDEX_NONE))
				{
					Found = Child;
					if (bNamed)
					{
						break;
					}
				}
			}
			return Found;
		};

		// Arms and legs: a hand or foot (the topmost bone of its kind), then the two posable bones above it.
		for (int32 C = 0; C < Bones.Num(); ++C)
		{
			const bool bHand = Lower(C).Contains(TEXT("hand"));
			const bool bFoot = Lower(C).Contains(TEXT("foot"));
			const ESide Side = GetSide(Bones[C].Name.ToString());
			if (!Bones[C].bKeep || (!bHand && !bFoot) || Side == ESide::Center || Bones[C].Parent == INDEX_NONE
				|| Lower(Bones[C].Parent).Contains(bHand ? TEXT("hand") : TEXT("foot"))) // LeftHandIndex1 is a finger, not a hand
			{
				continue;
			}
			FLimb Limb;
			Limb.bLeg = bFoot;
			Limb.Side = Side;
			Limb.C = C;
			Limb.B = PosableParent(C);
			Limb.A = Limb.B != INDEX_NONE ? PosableParent(Limb.B) : INDEX_NONE;
			if (Limb.A == INDEX_NONE || Bones[Limb.A].Parent == INDEX_NONE
				|| Body.Limbs.ContainsByPredicate([&Limb](const FLimb& Other) { return Other.A == Limb.A || Other.B == Limb.B; })
				|| (Bones[Limb.B].Global.GetLocation() - Bones[Limb.A].Global.GetLocation()).Size() < Height * 0.04
				|| (Bones[Limb.C].Global.GetLocation() - Bones[Limb.B].Global.GetLocation()).Size() < Height * 0.04)
			{
				continue;
			}
			Limb.Ball = bFoot ? ToToes(C) : INDEX_NONE;
			Body.Limbs.Add(Limb);
		}

		// Which way the character faces: from the feet to the toes.
		FVector Forward = FVector::ZeroVector;
		for (const FLimb& Limb : Body.Limbs)
		{
			if (Limb.Ball != INDEX_NONE)
			{
				Forward += (Bones[Limb.Ball].Global.GetLocation() - Bones[Limb.C].Global.GetLocation()).GetSafeNormal2D();
			}
		}
		if (!Forward.IsNearlyZero(0.1))
		{
			Body.Forward = FMath::Abs(Forward.X) > FMath::Abs(Forward.Y) ? FVector(FMath::Sign(Forward.X), 0.0, 0.0) : FVector(0.0, FMath::Sign(Forward.Y), 0.0);
		}

		// The pelvis: by name, else the bone both legs hang from.
		const auto HoldsLegs = [&Body, &IsUnder](int32 Index)
		{
			return !Body.Limbs.ContainsByPredicate([&IsUnder, Index](const FLimb& Limb) { return Limb.bLeg && (Limb.A == Index || !IsUnder(Limb.A, Index)); });
		};
		for (int32 Index = 0; Index < Bones.Num() && Body.Pelvis == INDEX_NONE; ++Index)
		{
			const bool bNamed = Lower(Index).Contains(TEXT("pelvis")) || Lower(Index).Contains(TEXT("hips")) || Lower(Index).EndsWith(TEXT("hip"));
			if (bNamed && Bones[Index].bKeep && GetSide(Bones[Index].Name.ToString()) == ESide::Center && HoldsLegs(Index))
			{
				Body.Pelvis = Index;
			}
		}
		if (const FLimb* Leg = Body.Limbs.FindByPredicate([](const FLimb& Limb) { return Limb.bLeg; }); Leg && Body.Pelvis == INDEX_NONE)
		{
			for (int32 Index = Bones[Leg->A].Parent; Index != INDEX_NONE && Body.Pelvis == INDEX_NONE; Index = Bones[Index].Parent)
			{
				Body.Pelvis = HoldsLegs(Index) ? Index : INDEX_NONE;
			}
		}
		if (Body.Pelvis == INDEX_NONE)
		{
			Body.Limbs.Empty(); // not a body: every bone gets a plain FK control
			return Body;
		}

		// The head, and the bones from the pelvis to it: spine, then neck. Without a head, up to the last spine bone.
		int32 Top = INDEX_NONE;
		for (int32 Index = Body.Pelvis + 1; Index < Bones.Num(); ++Index)
		{
			if (!Bones[Index].bKeep || GetSide(Bones[Index].Name.ToString()) != ESide::Center || !IsUnder(Index, Body.Pelvis))
			{
				continue;
			}
			if (Lower(Index).Contains(TEXT("head")) && (Body.Head == INDEX_NONE || (Lower(Index) == TEXT("head") && Lower(Body.Head) != TEXT("head"))))
			{
				Body.Head = Index;
			}
			if (Lower(Index).Contains(TEXT("spine")) || Lower(Index).Contains(TEXT("chest")))
			{
				Top = Index;
			}
		}
		for (int32 Index = Body.Head != INDEX_NONE ? Bones[Body.Head].Parent : Top; Index != INDEX_NONE && Index != Body.Pelvis; Index = Bones[Index].Parent)
		{
			const bool bNeck = Body.Head != INDEX_NONE && Body.Spine.IsEmpty() && Lower(Index).Contains(TEXT("neck"));
			(bNeck ? Body.Neck : Body.Spine).Insert(Index, 0);
		}

		// What is left for each limb: its clavicle, its number, and which way it bends (one that is as good as straight bends as knees and elbows do).
		const auto IsTrunk = [&Body](int32 Index) { return Index == Body.Pelvis || Index == Body.Head || Body.Spine.Contains(Index) || Body.Neck.Contains(Index); };
		Body.Limbs.RemoveAll([&IsTrunk, &IsUnder, &Body](const FLimb& Limb) { return IsTrunk(Limb.A) || IsTrunk(Limb.B) || IsTrunk(Limb.C) || !IsUnder(Limb.A, Body.Pelvis); });
		TArray<int32> Clavicles;
		for (int32 Index = 0; Index < Body.Limbs.Num(); ++Index)
		{
			FLimb& Limb = Body.Limbs[Index];
			for (int32 Before = 0; Before < Index; ++Before)
			{
				Limb.Number += Body.Limbs[Before].bLeg == Limb.bLeg && Body.Limbs[Before].Side == Limb.Side ? 1 : 0;
			}
			const int32 Above = PosableParent(Limb.A);
			if (!Limb.bLeg && Above != INDEX_NONE && !IsTrunk(Above) && !Clavicles.Contains(Above))
			{
				Limb.Clavicle = Above;
				Clavicles.Add(Above);
			}
			const FVector A = Bones[Limb.A].Global.GetLocation();
			const FVector AToB = Bones[Limb.B].Global.GetLocation() - A;
			const FVector Bend = AToB - AToB.ProjectOnTo(Bones[Limb.C].Global.GetLocation() - A);
			Limb.PoleDirection = Bend.Size() > AToB.Size() * 0.005 ? Bend.GetSafeNormal() : (Limb.bLeg ? Body.Forward : -Body.Forward);
		}
		return Body;
	}

	/** Where each bone points: towards its children, weighted by how much hangs below each; a bone without children goes on as its parent does. */
	TArray<FVector> GetBoneDirections(const TArray<FBone>& Bones)
	{
		TArray<FVector> Directions;
		for (const FBone& Bone : Bones)
		{
			FVector Sum = FVector::ZeroVector;
			for (const int32 Child : Bone.Children)
			{
				if (Bones[Child].bKeep)
				{
					Sum += (Bones[Child].Global.GetLocation() - Bone.Global.GetLocation()).GetSafeNormal() * Bones[Child].SubtreeSize;
				}
			}
			if (Sum.IsNearlyZero() && Bone.Parent != INDEX_NONE)
			{
				Sum = Bone.Global.GetLocation() - Bones[Bone.Parent].Global.GetLocation();
			}
			Directions.Add(Sum.GetSafeNormal());
		}
		return Directions;
	}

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
		return FString::Printf(TEXT("(Type=%s,Name=\"%s\")"), Type == ERigElementType::Bone ? TEXT("Bone") : Type == ERigElementType::Null ? TEXT("Null") : TEXT("Control"), *Name.ToString());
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
	 * The control's shape transform: the shape turned so its ring goes round LocalDirection (in the control's space), sized to Radius cm.
	 */
	FTransform MakeShapeTransform(const IControlRigEditorAssetInterface& Rig, FName ShapeName, const FVector& LocalDirection, double Radius)
	{
		FVector Normal(1.0, 0.0, 0.0);
		double ShapeRadius = 50.0;
		if (!GetShapeExtent(Rig, ShapeName, Normal, ShapeRadius))
		{
			UE_LOG(LogAnimBench, Verbose, TEXT("Create Control Rig: shape %s not found; its size is a guess."), *ShapeName.ToString());
		}
		const FQuat Rotation = LocalDirection.IsNearlyZero() ? FQuat::Identity : FQuat::FindBetweenNormals(Normal, LocalDirection.GetSafeNormal());
		const double Scale = Radius / ShapeRadius;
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

	/** A control's look: its shape in Unreal's default shape library, its color, and the shape's own transform (for a 163 cm tall skeleton). */
	struct FStyle
	{
		const TCHAR* Shape;
		FLinearColor Color;
		FVector Scale = FVector::OneVector;
		FVector Location = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
	};

	/** The colors of the Unreal mannequin's own rig (CR_Mannequin_Body). */
	namespace Colors
	{
		const FLinearColor Yellow(1.0f, 0.964687f, 0.0f);
		const FLinearColor Body(1.0f, 0.069961f, 0.0f);
		const FLinearColor Hips(1.0f, 0.499101f, 0.093138f);
		const FLinearColor Tangent(1.0f, 0.6778f, 0.416667f);
		const FLinearColor Spine1(1.0f, 0.21245f, 0.0f);
		const FLinearColor Spine2(1.0f, 0.413216f, 0.0f);
		const FLinearColor Spine3(1.0f, 0.777094f, 0.0f);
		const FLinearColor HeadIK(0.745f, 0.462246f, 0.0f);
		const FLinearColor Left(0.0f, 0.023085f, 0.411458f);
		const FLinearColor LeftPivot(0.083577f, 0.101973f, 0.6f);
		const FLinearColor Right(0.509804f, 0.0f, 0.0f);
		const FLinearColor RightBright(1.0f, 0.0f, 0.0f);
		const FLinearColor RightPivot(0.557292f, 0.142225f, 0.142225f);
	}

	/** How the bones of the mannequin's left side (and middle) are turned: which way each bone's X and Y point. */
	enum class EBoneKind : uint8 { Leg, Foot, Ball, Clavicle, Arm, Hand, Finger, Thumb };

	FQuat MakeRotation(const FVector& X, const FVector& Y)
	{
		const FVector AxisX = X.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		FVector AxisY = (Y - FVector::DotProduct(Y, AxisX) * AxisX).GetSafeNormal();
		if (AxisY.IsNearlyZero())
		{
			FVector Unused;
			AxisX.FindBestAxisVectors(AxisY, Unused);
		}
		return FQuat(FMatrix(AxisX, AxisY, FVector::CrossProduct(AxisX, AxisY), FVector::ZeroVector));
	}

	/** A rotation with the given axes of another: MakeRotation(its X, Y...) written as "which of From's axes". */
	FQuat Reaxis(const FQuat& From, const FVector& X, const FVector& Y)
	{
		return MakeRotation(From.RotateVector(X), From.RotateVector(Y));
	}

	/** Adds the rig's nulls and controls, remembering where each one is and which bone places it (for the Construction Event). */
	struct FLayout
	{
		struct FPlaced
		{
			FRigElementKey Key;
			int32 Bone = INDEX_NONE;
			bool bTurnsWithBone = true;
			FTransform Global;
		};

		URigHierarchyController* Controller = nullptr;
		URigHierarchy* Hierarchy = nullptr;
		double Size = 1.0; // the character's size compared to the mannequin
		TArray<FPlaced> Placed;
		TMap<FRigElementKey, FTransform> Globals;
		FString FirstError;

		FTransform ParentGlobal(const FRigElementKey& Parent) const
		{
			const FTransform* Found = Globals.Find(Parent);
			return Found ? *Found : FTransform::Identity;
		}

		FRigElementKey Remember(const FRigElementKey& Key, const FString& Name, const FTransform& Global, int32 Bone, bool bTurnsWithBone)
		{
			if (!Key.IsValid())
			{
				FirstError = FirstError.IsEmpty() ? Name : FirstError;
				return Key;
			}
			Globals.Add(Key, Global);
			if (Bone != INDEX_NONE)
			{
				Placed.Add({ Key, Bone, bTurnsWithBone, Global });
			}
			return Key;
		}

		FRigElementKey Null(const FString& Name, const FRigElementKey& Parent, const FTransform& Global, int32 Bone)
		{
			return Remember(Controller->AddNull(FName(*Name), Parent, Global.GetRelativeTransform(ParentGlobal(Parent)), /*bTransformInGlobal*/ false, false, false), Name, Global, Bone, true);
		}

		FRigElementKey Control(const FString& Name, const FRigElementKey& Parent, const FTransform& Global, int32 Bone, bool bTurnsWithBone, const FStyle& Style,
			const TArray<FRigElementKey>& Spaces = {})
		{
			const FTransform Shape(Style.Rotation, Style.Location * Size, Style.Scale * Size);
			return ControlWithShape(Name, Parent, Global, Bone, bTurnsWithBone, Style.Shape, Style.Color, Shape, Spaces);
		}

		FRigElementKey ControlWithShape(const FString& Name, const FRigElementKey& Parent, const FTransform& Global, int32 Bone, bool bTurnsWithBone, const TCHAR* ShapeName,
			const FLinearColor& Color, const FTransform& Shape, const TArray<FRigElementKey>& Spaces = {})
		{
			FRigControlSettings Settings;
			Settings.ControlType = ERigControlType::EulerTransform;
			Settings.AnimationType = ERigControlAnimationType::AnimationControl;
			Settings.ShapeName = ShapeName;
			Settings.ShapeColor = Color;
			Settings.bShapeVisible = true;
			for (const FRigElementKey& Space : Spaces)
			{
				if (Space.IsValid())
				{
					Settings.Customization.AvailableSpaces.Emplace(Space);
				}
			}
			return Remember(Controller->AddControl(FName(*Name), Parent, Settings, FRigControlValue::Make(FEulerTransform::Identity),
				Global.GetRelativeTransform(ParentGlobal(Parent)), Shape, false, false), Name, Global, Bone, bTurnsWithBone);
		}

		/** A switch or slider that shows with its parent control (an animation channel). */
		FName Channel(const FString& Name, const FRigElementKey& Parent, ERigControlType Type, float Value, const TCHAR* DisplayName, float Maximum = 1.0f)
		{
			FRigControlSettings Settings;
			Settings.ControlType = Type;
			Settings.AnimationType = ERigControlAnimationType::AnimationChannel;
			Settings.DisplayName = DisplayName;
			Settings.bGroupWithParentControl = true;
			FRigControlValue Initial = FRigControlValue::Make(Value > 0.5f);
			if (Type == ERigControlType::Float)
			{
				Settings.SetupLimitArrayForType(/*bLimitTranslation*/ true, true, true);
				Settings.MinimumValue = FRigControlValue::Make(0.0f);
				Settings.MaximumValue = FRigControlValue::Make(Maximum);
				Initial = FRigControlValue::Make(Value);
			}
			const FRigElementKey Key = Controller->AddControl(FName(*Name), Parent, Settings, Initial, FTransform::Identity, FTransform::Identity, false, false);
			if (!Key.IsValid() && FirstError.IsEmpty())
			{
				FirstError = Name;
			}
			return Key.Name;
		}
	};

	/** "This element keeps its place on that one": what the Project To New Parent loops of the graph go over. */
	struct FFollow
	{
		FRigElementKey Item;
		FRigElementKey Target;
	};

	/** The graph, with helpers for the parts the solves are made of. Nodes run in the order Then() and Loop() are called. */
	struct FSolve : FGraph
	{
		FString LastNode;
		FString LastPin;
		FVector2D Cursor = FVector2D::ZeroVector;

		void Begin(const URigVMNode* Event, const FVector2D& At)
		{
			LastNode = Event ? Event->GetName() : FString();
			LastPin = TEXT("ExecutePin");
			Cursor = At;
		}

		FVector2D At(double X, double Y) const { return Cursor + FVector2D(X, Y); }

		/** Starts the next block of nodes to the right, with a comment box around it. */
		void Block(const FString& Comment, double Width, double Height)
		{
			Controller->AddCommentNode(Comment, Cursor - FVector2D(40.0, 90.0), FVector2D(Width, Height), FLinearColor(0.08f, 0.08f, 0.1f), FString(), false);
		}

		void LinkPins(const FString& From, const FString& To)
		{
			if (!Controller->AddLink(From, To, /*bSetupUndoRedo*/ false))
			{
				Fail(FString::Printf(TEXT("could not link %s to %s"), *From, *To));
			}
		}

		URigVMNode* Then(URigVMNode* Node, const TCHAR* Pin = TEXT("ExecutePin"))
		{
			if (Node)
			{
				LinkPins(LastNode + TEXT(".") + LastPin, Node->GetName() + TEXT(".") + Pin);
				LastNode = Node->GetName();
				LastPin = Pin;
			}
			return Node;
		}

		URigVMNode* Array(ERigVMOpCode Code, UScriptStruct* Struct, const TCHAR* CPPType, const FVector2D& Position, const FString& Values)
		{
			URigVMNode* Node = Controller->AddArrayNode(Code, CPPType, Struct, Position, FString(), false, false);
			if (!Node)
			{
				Fail(TEXT("could not add an array node"));
				return nullptr;
			}
			if (!Values.IsEmpty())
			{
				Set(Node, TEXT("Array"), Values);
			}
			return Node;
		}

		static FString KeysText(const TArray<FRigElementKey>& Keys)
		{
			TArray<FString> Parts;
			for (const FRigElementKey& Key : Keys)
			{
				Parts.Add(KeyText(Key.Name, Key.Type));
			}
			return TEXT("(") + FString::Join(Parts, TEXT(",")) + TEXT(")");
		}

		URigVMNode* ForEach(const TArray<FRigElementKey>& Keys, const FVector2D& Position)
		{
			return Then(Array(ERigVMOpCode::ArrayIterator, FRigElementKey::StaticStruct(), TEXT("FRigElementKey"), Position, KeysText(Keys)), TEXT("ExecuteContext"));
		}

		/** Element Index of an array in step with a For Each node. */
		URigVMNode* Beside(const URigVMNode* Loop, UScriptStruct* Struct, const TCHAR* CPPType, const FVector2D& Position, const FString& Values)
		{
			URigVMNode* Node = Array(ERigVMOpCode::ArrayGetAtIndex, Struct, CPPType, Position, Values);
			Link(Loop, TEXT("Index"), Node, TEXT("Index"));
			return Node;
		}

		void EndLoop(const URigVMNode* Loop)
		{
			LastNode = Loop ? Loop->GetName() : FString();
			LastPin = TEXT("Completed");
		}

		URigVMNode* Get(const FRigElementKey& Key, const FVector2D& Position, const FString& Title = FString())
		{
			URigVMNode* Node = Add(FRigUnit_GetTransform::StaticStruct(), Position, Title.IsEmpty() ? Key.Name.ToString() : Title);
			Set(Node, TEXT("Item"), KeyText(Key.Name, Key.Type));
			Set(Node, TEXT("Space"), TEXT("GlobalSpace"));
			return Node;
		}

		/** Where Item is when it keeps the place on Target it has in the initial pose. */
		URigVMNode* Project(const FRigElementKey& Item, const FRigElementKey& Target, const FVector2D& Position)
		{
			URigVMNode* Node = Add(FRigUnit_ProjectTransformToNewParent::StaticStruct(), Position, Item.Name.ToString() + TEXT(" on ") + Target.Name.ToString());
			Set(Node, TEXT("Child"), KeyText(Item.Name, Item.Type));
			Set(Node, TEXT("OldParent"), KeyText(Target.Name, Target.Type));
			Set(Node, TEXT("NewParent"), KeyText(Target.Name, Target.Type));
			return Node;
		}

		/** Each item, in order, keeps its initial place on its target. */
		void Follow(const FString& Comment, const TArray<FFollow>& Pairs)
		{
			if (Pairs.IsEmpty())
			{
				return;
			}
			TArray<FRigElementKey> Items;
			TArray<FRigElementKey> Targets;
			for (const FFollow& Pair : Pairs)
			{
				Items.Add(Pair.Item);
				Targets.Add(Pair.Target);
			}
			Block(Comment, 1250.0, 560.0);
			URigVMNode* Loop = ForEach(Items, At(0.0, 0.0));
			URigVMNode* Target = Beside(Loop, FRigElementKey::StaticStruct(), TEXT("FRigElementKey"), At(300.0, 250.0), KeysText(Targets));
			URigVMNode* Place = Add(FRigUnit_ProjectTransformToNewParent::StaticStruct(), At(560.0, 180.0));
			Link(Loop, TEXT("Element"), Place, TEXT("Child"));
			Link(Target, TEXT("Element"), Place, TEXT("OldParent"));
			Link(Target, TEXT("Element"), Place, TEXT("NewParent"));
			URigVMNode* SetNode = Add(FRigUnit_SetTransform::StaticStruct(), At(900.0, 0.0));
			Link(Loop, TEXT("Element"), SetNode, TEXT("Item"));
			Link(Place, TEXT("Transform"), SetNode, TEXT("Value"));
			Then(SetNode);
			EndLoop(Loop);
			Cursor.X += 1350.0;
		}

		URigVMNode* Op(UScriptStruct* Struct, const FVector2D& Position, const URigVMNode* NodeA, const FString& PinA, const URigVMNode* NodeB, const FString& PinB)
		{
			URigVMNode* Node = Add(Struct, Position);
			Link(NodeA, PinA, Node, TEXT("A"));
			Link(NodeB, PinB, Node, TEXT("B"));
			return Node;
		}

		URigVMNode* Sub(const FVector2D& Position, const URigVMNode* NodeA, const FString& PinA, const URigVMNode* NodeB, const FString& PinB)
		{
			return Op(FRigVMFunction_MathVectorSub::StaticStruct(), Position, NodeA, PinA, NodeB, PinB);
		}

		URigVMNode* Plus(const FVector2D& Position, const URigVMNode* NodeA, const FString& PinA, const URigVMNode* NodeB, const FString& PinB)
		{
			return Op(FRigVMFunction_MathVectorAdd::StaticStruct(), Position, NodeA, PinA, NodeB, PinB);
		}

		URigVMNode* Scaled(const FVector2D& Position, const URigVMNode* Node, const FString& Pin, double Factor)
		{
			URigVMNode* Result = Add(FRigVMFunction_MathVectorScale::StaticStruct(), Position);
			Link(Node, Pin, Result, TEXT("Value"));
			Set(Result, TEXT("Factor"), FString::Printf(TEXT("%.9g"), Factor));
			return Result;
		}

		URigVMNode* ScaledBy(const FVector2D& Position, const URigVMNode* Node, const FString& Pin, const URigVMNode* Factor, const FString& FactorPin)
		{
			URigVMNode* Result = Add(FRigVMFunction_MathVectorScale::StaticStruct(), Position);
			Link(Node, Pin, Result, TEXT("Value"));
			Link(Factor, FactorPin, Result, TEXT("Factor"));
			return Result;
		}

		/** A float operation with one pin linked and the other one a number. */
		URigVMNode* OpNumber(UScriptStruct* Struct, const FVector2D& Position, const TCHAR* LinkedPin, const URigVMNode* Node, const FString& Pin, const TCHAR* NumberPin, double Number)
		{
			URigVMNode* Result = Add(Struct, Position);
			Link(Node, Pin, Result, LinkedPin);
			Set(Result, NumberPin, FString::Printf(TEXT("%.9g"), Number));
			return Result;
		}

		/** A bool channel's value, and the same as 0 or 1. */
		URigVMNode* Switch(FName Channel, const FVector2D& Position)
		{
			URigVMNode* Node = Add(FRigUnit_GetControlBool::StaticStruct(), Position, Channel.ToString());
			Set(Node, TEXT("Control"), Channel.ToString());
			return Node;
		}

		URigVMNode* SwitchWeight(FName Channel, const FVector2D& Position)
		{
			URigVMNode* Node = Add(FRigVMFunction_MathBoolToFloat::StaticStruct(), Position + FVector2D(220.0, 0.0));
			Link(Switch(Channel, Position), TEXT("BoolValue"), Node, TEXT("Value"));
			return Node;
		}

		URigVMNode* Slerp(const FVector2D& Position, const URigVMNode* NodeA, const FString& PinA, const URigVMNode* NodeB, const FString& PinB)
		{
			return Op(FRigVMFunction_MathQuaternionSlerp::StaticStruct(), Position, NodeA, PinA, NodeB, PinB);
		}

		URigVMNode* SetRotationOf(const FRigElementKey& Item, const FVector2D& Position, const URigVMNode* Value, const FString& Pin, const URigVMNode* Weight, const FString& WeightPin)
		{
			return SetPart(FRigUnit_SetRotation::StaticStruct(), Item, Position, Value, Pin, Weight, WeightPin);
		}

		URigVMNode* SetLocationOf(const FRigElementKey& Item, const FVector2D& Position, const URigVMNode* Value, const FString& Pin, const URigVMNode* Weight, const FString& WeightPin)
		{
			return SetPart(FRigUnit_SetTranslation::StaticStruct(), Item, Position, Value, Pin, Weight, WeightPin);
		}

		URigVMNode* SetTransformOf(const FRigElementKey& Item, const FVector2D& Position, const URigVMNode* Value, const FString& Pin, const URigVMNode* Weight = nullptr, const FString& WeightPin = FString())
		{
			return SetPart(FRigUnit_SetTransform::StaticStruct(), Item, Position, Value, Pin, Weight, WeightPin);
		}

		URigVMNode* SetPart(UScriptStruct* Struct, const FRigElementKey& Item, const FVector2D& Position, const URigVMNode* Value, const FString& Pin, const URigVMNode* Weight, const FString& WeightPin)
		{
			URigVMNode* Node = Add(Struct, Position, TEXT("Set ") + Item.Name.ToString());
			Set(Node, TEXT("Item"), KeyText(Item.Name, Item.Type));
			Set(Node, TEXT("Space"), TEXT("GlobalSpace"));
			if (Value)
			{
				Link(Value, Pin, Node, TEXT("Value"));
			}
			if (Weight)
			{
				Link(Weight, WeightPin, Node, TEXT("Weight"));
			}
			return Then(Node);
		}

		/**
		 * Places a null that takes its location from one element and its rotation from another. With a Local switch, Other is the rotation
		 * source for the switch's other position.
		 */
		void MixedSpace(const FRigElementKey& Space, const FRigElementKey& LocationFrom, const FRigElementKey& RotationFrom, FName LocalSwitch = NAME_None, const FRigElementKey& LocalAnchor = FRigElementKey())
		{
			Block(Space.Name.ToString(), 1300.0, 700.0);
			URigVMNode* Location = Project(Space, LocationFrom, At(0.0, 100.0));
			URigVMNode* RotationNode = Project(Space, RotationFrom, At(0.0, 300.0));
			FString RotationPin = TEXT("Transform.Rotation");
			if (!LocalSwitch.IsNone())
			{
				URigVMNode* Local = Get(LocalAnchor, At(300.0, 420.0));
				URigVMNode* Mix = Slerp(At(620.0, 300.0), RotationNode, RotationPin, Local, TEXT("Transform.Rotation"));
				Link(SwitchWeight(LocalSwitch, At(300.0, 550.0)), TEXT("Result"), Mix, TEXT("T"));
				RotationNode = Mix;
				RotationPin = TEXT("Result");
			}
			URigVMNode* Node = SetTransformOf(Space, At(900.0, 0.0), nullptr, FString());
			Link(Location, TEXT("Transform.Translation"), Node, TEXT("Value.Translation"));
			Link(Location, TEXT("Transform.Scale3D"), Node, TEXT("Value.Scale3D"));
			Link(RotationNode, RotationPin, Node, TEXT("Value.Rotation"));
			Cursor.X += 1400.0;
		}

		struct FHandle
		{
			URigVMNode* Moved = nullptr;             // how far the handle is from where the FK pose has it (pin Result)
			TFunction<double(double)> Influence;     // of a joint at 0..1 along the chain
		};

		/**
		 * The spine's and the neck's IK: the chain the FK controls posed is bent like a curve by its handles. Each joint moves by the
		 * handles' moves, weighted by where it is along the chain; without Stretch the segments keep their length. Handles that were not
		 * moved change nothing, so an animation underneath comes through exactly.
		 */
		void Curve(const FString& Name, const TArray<FRigElementKey>& Chain, const TArray<double>& Along, const TArray<FHandle>& Handles, const URigVMNode* StartMoved,
			const URigVMNode* EndTurn, FName StretchSwitch, const URigVMNode* Weight)
		{
			const FString Result = TEXT("Result");
			const double Top = 900.0;
			// All joints are read by one node, before the first one is set.
			URigVMNode* Joints = Add(FRigUnit_GetTransformItemArray::StaticStruct(), At(0.0, Top), Name + TEXT(" joints"));
			Set(Joints, TEXT("Items"), KeysText(Chain));
			Set(Joints, TEXT("Space"), TEXT("GlobalSpace"));
			URigVMNode* Stretch = SwitchWeight(StretchSwitch, At(0.0, Top + 200.0));

			TArray<URigVMNode*> Joint;
			for (int32 Index = 0; Index < Chain.Num(); ++Index)
			{
				URigVMNode* Node = Array(ERigVMOpCode::ArrayGetAtIndex, TBaseStructure<FTransform>::Get(), TEXT("FTransform"), At(300.0, Top + Index * 150.0), FString());
				Link(Joints, TEXT("Transforms"), Node, TEXT("Array"));
				Set(Node, TEXT("Index"), FString::FromInt(Index));
				Joint.Add(Node);
			}
			const FString JointLocation = TEXT("Element.Translation");
			const FString JointRotation = TEXT("Element.Rotation");

			struct FPin { URigVMNode* Node; FString Pin; };
			TArray<FPin> Final = { { Joint[0], JointLocation } };
			FPin Unstretched = Final[0];
			for (int32 Index = 1; Index < Chain.Num(); ++Index)
			{
				const double X = 600.0 + (Index - 1) * 1500.0;
				FPin Wanted = { Joint[Index], JointLocation };
				int32 Row = 0;
				for (const FHandle& Handle : Handles)
				{
					const double Influence = Handle.Influence(Along[Index]);
					if (FMath::Abs(Influence) > 1e-6)
					{
						URigVMNode* Part = Scaled(At(X + Row * 120.0, Top + 500.0 + Row * 120.0), Handle.Moved, Result, Influence);
						Wanted = { Plus(At(X + 200.0 + Row * 120.0, Top + 400.0 + Row * 120.0), Wanted.Node, Wanted.Pin, Part, Result), Result };
						++Row;
					}
				}
				FPin Previous = { Joint[Index - 1], JointLocation };
				if (Index == 1 && StartMoved)
				{
					Previous = { Sub(At(X, Top), Joint[0], JointLocation, StartMoved, Result), Result };
				}
				URigVMNode* SegmentLength = Op(FRigVMFunction_MathVectorDistance::StaticStruct(), At(X + 200.0, Top), Joint[Index], JointLocation, Previous.Node, Previous.Pin);
				URigVMNode* Towards = Sub(At(X + 800.0, Top + 200.0), Wanted.Node, Wanted.Pin, Unstretched.Node, Unstretched.Pin);
				URigVMNode* Unit = Add(FRigVMFunction_MathVectorUnit::StaticStruct(), At(X + 950.0, Top + 200.0));
				Link(Towards, Result, Unit, TEXT("Value"));
				URigVMNode* Segment = ScaledBy(At(X + 1100.0, Top + 200.0), Unit, Result, SegmentLength, Result);
				Unstretched = { Plus(At(X + 1250.0, Top + 200.0), Unstretched.Node, Unstretched.Pin, Segment, Result), Result };
				URigVMNode* Mix = Add(FRigVMFunction_MathVectorLerp::StaticStruct(), At(X + 1400.0, Top + 350.0));
				Link(Unstretched.Node, Unstretched.Pin, Mix, TEXT("A"));
				Link(Wanted.Node, Wanted.Pin, Mix, TEXT("B"));
				Link(Stretch, Result, Mix, TEXT("T"));
				Final.Add({ Mix, Result });
			}

			for (int32 Index = 0; Index < Chain.Num(); ++Index)
			{
				const double X = 600.0 + Index * 1500.0;
				FPin Turned = { Joint[Index], JointRotation };
				const bool bLast = Index == Chain.Num() - 1;
				URigVMNode* Twist = nullptr;
				if (Index > 0)
				{
					Twist = Add(FRigVMFunction_MathQuaternionSlerp::StaticStruct(), At(X, 250.0));
					Link(EndTurn, Result, Twist, TEXT("B"));
					Set(Twist, TEXT("T"), FString::Printf(TEXT("%.9g"), bLast ? 1.0 : Along[Index]));
					Turned = { Op(FRigVMFunction_MathQuaternionMul::StaticStruct(), At(X + 200.0, 250.0), Twist, Result, Turned.Node, Turned.Pin), Result };
				}
				if (!bLast)
				{
					FPin SegmentNow = { Sub(At(X, 450.0), Joint[Index + 1], JointLocation, Joint[Index], JointLocation), Result };
					if (Twist)
					{
						URigVMNode* Rotated = Add(FRigVMFunction_MathQuaternionRotateVector::StaticStruct(), At(X + 200.0, 450.0));
						Link(Twist, Result, Rotated, TEXT("Transform"));
						Link(SegmentNow.Node, SegmentNow.Pin, Rotated, TEXT("Vector"));
						SegmentNow = { Rotated, Result };
					}
					URigVMNode* SegmentWanted = Sub(At(X + 200.0, 620.0), Final[Index + 1].Node, Final[Index + 1].Pin, Final[Index].Node, Final[Index].Pin);
					URigVMNode* Swing = Op(FRigVMFunction_MathQuaternionFromTwoVectors::StaticStruct(), At(X + 420.0, 450.0), SegmentNow.Node, SegmentNow.Pin, SegmentWanted, Result);
					Turned = { Op(FRigVMFunction_MathQuaternionMul::StaticStruct(), At(X + 620.0, 250.0), Swing, Result, Turned.Node, Turned.Pin), Result };
				}
				if (Index > 0)
				{
					SetLocationOf(Chain[Index], At(X + 850.0, 0.0), Final[Index].Node, Final[Index].Pin, Weight, Result);
				}
				SetRotationOf(Chain[Index], At(X + 1150.0, 0.0), Turned.Node, Turned.Pin, Weight, Result);
			}
			Block(Name, 700.0 + Chain.Num() * 1500.0, Top + 1200.0);
			Cursor.X += 900.0 + Chain.Num() * 1500.0;
		}

		/** Shows or hides controls by a bool pin. */
		void Show(const TArray<FRigElementKey>& Controls, const URigVMNode* Visible, const FString& Pin)
		{
			if (Controls.IsEmpty())
			{
				return;
			}
			URigVMNode* Loop = ForEach(Controls, At(0.0, 0.0));
			URigVMNode* Node = Add(FRigUnit_SetControlVisibility::StaticStruct(), At(300.0, 0.0));
			Link(Loop, TEXT("Element"), Node, TEXT("Item"));
			Link(Visible, Pin, Node, TEXT("bVisible"));
			Then(Node);
			EndLoop(Loop);
			Cursor.X += 650.0;
		}
	};

	/** The controls, nulls and channels of one arm or leg. */
	struct FLimbRig
	{
		FLimb Limb;
		FRigElementKey Space;  // above the FK controls
		FRigElementKey Anchor; // arms: the space's rotation when the arm goes with the shoulder ("local")
		TArray<FRigElementKey> FKControls;
		TArray<FRigElementKey> IKControls;
		FRigElementKey IKControl;
		FRigElementKey Effector; // what the hand or foot is put on
		FRigElementKey Pole;
		FName Switch;
		FName Local;
		FName Stretch;
		FName Softness;
		// Legs with a ball bone: the pivots of the foot.
		FRigElementKey HeelControl, Heel, TipControl, Tip, BallIKControl, BallPivot, BallPivotControl, RollSpace, RollControl;
		FName RollBlend;
	};

	/**
	 * foot_roll_ctrl's Z rotation rolls a planted foot: one way back over the heel, the other way up over the ball (the first 40 degrees,
	 * times Blend) and then over the tip of the toes. heel, tip and foot_bk1 controls turn the foot about the same points by hand.
	 */
	void AddFootRoll(FSolve& Graph, const FLimbRig& Parts)
	{
		if (!Parts.RollControl.IsValid())
		{
			return;
		}
		const FString Result = TEXT("Result");
		Graph.Block(Parts.RollControl.Name.ToString(), 3150.0, 1000.0);
		URigVMNode* GetRoll = Graph.Get(Parts.RollControl, Graph.At(0.0, 250.0));
		Graph.Set(GetRoll, TEXT("Space"), TEXT("LocalSpace"));
		URigVMNode* Euler = Graph.Add(FRigVMFunction_MathQuaternionToEuler::StaticStruct(), Graph.At(300.0, 250.0));
		Graph.Link(GetRoll, TEXT("Transform.Rotation"), Euler, TEXT("Value"));
		URigVMNode* Blend = Graph.Add(FRigUnit_GetControlFloat::StaticStruct(), Graph.At(0.0, 600.0), Parts.RollBlend.ToString());
		Graph.Set(Blend, TEXT("Control"), Parts.RollBlend.ToString());
		URigVMNode* MinusBallLimit = Graph.OpNumber(FRigVMFunction_MathFloatMul::StaticStruct(), Graph.At(300.0, 600.0), TEXT("A"), Blend, TEXT("FloatValue"), TEXT("B"), -40.0);

		const auto Clamp = [&Graph, &Result](double X, double Y, const URigVMNode* Node, const TCHAR* Pin, double Minimum, double Maximum)
		{
			URigVMNode* Clamped = Graph.OpNumber(FRigVMFunction_MathFloatClamp::StaticStruct(), Graph.At(X, Y), TEXT("Value"), Node, Pin, TEXT("Minimum"), Minimum);
			Graph.Set(Clamped, TEXT("Maximum"), FString::Printf(TEXT("%.9g"), Maximum));
			return Clamped;
		};
		URigVMNode* HeelAngle = Clamp(600.0, 200.0, Euler, TEXT("Result.Z"), 0.0, 180.0);
		URigVMNode* BallAngle = Clamp(600.0, 600.0, Euler, TEXT("Result.Z"), -40.0, 0.0);
		Graph.Link(MinusBallLimit, Result, BallAngle, TEXT("Minimum"));
		URigVMNode* Rest = Graph.Op(FRigVMFunction_MathFloatSub::StaticStruct(), Graph.At(600.0, 400.0), Euler, TEXT("Result.Z"), MinusBallLimit, Result);
		URigVMNode* TipAngle = Clamp(800.0, 400.0, Rest, TEXT("Result"), -180.0, 0.0);

		// Each pivot null is its place turned about its own Z.
		const auto Turn = [&Graph, &Result](const FRigElementKey& Null, URigVMNode* Angle, URigVMNode* Place, double X)
		{
			URigVMNode* Quat = Graph.Add(FRigVMFunction_MathQuaternionFromEuler::StaticStruct(), Graph.At(X, 200.0));
			Graph.Link(Angle, Result, Quat, TEXT("Euler.Z"));
			URigVMNode* Turned = Graph.Add(FRigVMFunction_MathTransformMul::StaticStruct(), Graph.At(X + 200.0, 200.0));
			Graph.Link(Quat, Result, Turned, TEXT("A.Rotation"));
			Graph.Link(Place, TEXT("Transform"), Turned, TEXT("B"));
			Graph.SetTransformOf(Null, Graph.At(X + 420.0, 0.0), Turned, Result);
		};
		Turn(Parts.Heel, HeelAngle, Graph.Get(Parts.HeelControl, Graph.At(1000.0, 600.0)), 1000.0);
		Turn(Parts.Tip, TipAngle, Graph.Get(Parts.TipControl, Graph.At(1700.0, 600.0)), 1700.0);
		Turn(Parts.BallPivot, BallAngle, Graph.Project(Parts.BallPivot, Parts.Tip, Graph.At(2400.0, 600.0)), 2400.0);
		Graph.Cursor.X += 3250.0;

		// The roll control stays on the ankle but does not turn with the roll it makes.
		Graph.MixedSpace(Parts.RollSpace, Parts.BallPivotControl, Parts.IKControl);
	}

	/**
	 * An arm's or leg's IK, on the pose the FK pass made (the animation underneath plus the FK keys). The two-bone solver finds where the
	 * elbow or knee goes for the target and pole; the upper bone then turns by the smallest rotation that takes the elbow there, the lower
	 * bone by the smallest one that takes the hand or foot to the target, and the hand or foot takes the target's rotation. With no IK
	 * keys the elbow's place is where it already is, nothing turns, and the animation comes through exactly, whatever the joint does.
	 */
	void AddLimbIK(FSolve& Graph, const FLimbRig& Parts, const TArray<FBone>& Bones)
	{
		const FLimb& Limb = Parts.Limb;
		const FString Result = TEXT("Result");
		const FString Location = TEXT("Transform.Translation");
		const FString Rotation = TEXT("Transform.Rotation");
		const auto BoneKey = [&Bones](int32 Index) { return FRigElementKey(Bones[Index].Name, ERigElementType::Bone); };
		const FRigElementKey KeyA = BoneKey(Limb.A);
		const FRigElementKey KeyB = BoneKey(Limb.B);
		const FRigElementKey KeyC = BoneKey(Limb.C);
		const double RestA = (Bones[Limb.B].Global.GetLocation() - Bones[Limb.A].Global.GetLocation()).Size();
		const double RestB = (Bones[Limb.C].Global.GetLocation() - Bones[Limb.B].Global.GetLocation()).Size();
		const double PoleDistance = (RestA + RestB) * 0.5;

		Graph.Block(FString::Printf(TEXT("IK: %s, %s, %s"), *KeyA.Name.ToString(), *KeyB.Name.ToString(), *KeyC.Name.ToString()), 5650.0, 2000.0);
		URigVMNode* Weight = Graph.SwitchWeight(Parts.Switch, Graph.At(0.0, 0.0));
		URigVMNode* Stretch = Graph.SwitchWeight(Parts.Stretch, Graph.At(0.0, 120.0));
		URigVMNode* StretchWeight = Graph.Op(FRigVMFunction_MathFloatMul::StaticStruct(), Graph.At(500.0, 60.0), Weight, Result, Stretch, Result);
		URigVMNode* A = Graph.Get(KeyA, Graph.At(0.0, 300.0));
		URigVMNode* B = Graph.Get(KeyB, Graph.At(0.0, 450.0));
		URigVMNode* C = Graph.Get(KeyC, Graph.At(0.0, 600.0));
		URigVMNode* Target = Graph.Project(KeyC, Parts.Effector, Graph.At(0.0, 750.0));

		// The pole. The solver needs one exactly in the plane the limb makes now, on the side it bends to: out from the elbow or knee along
		//   Bend   = (B - A) minus its part along C - A,
		// and for a limb so straight that it has no clear plane, along the bend direction of the reference pose, stored in the elbow or
		// knee bone's space and brought into the plane (normal N = (B - A) x (C - A)). To that comes how far the pole control was moved
		// from its place on the elbow or knee.
		const double Y = 1000.0;
		URigVMNode* AB = Graph.Sub(Graph.At(300.0, Y), B, Location, A, Location);
		URigVMNode* AC = Graph.Sub(Graph.At(300.0, Y + 150.0), C, Location, A, Location);
		URigVMNode* ACUnit = Graph.Add(FRigVMFunction_MathVectorUnit::StaticStruct(), Graph.At(500.0, Y + 150.0));
		Graph.Link(AC, Result, ACUnit, TEXT("Value"));
		URigVMNode* Along = Graph.Op(FRigVMFunction_MathVectorDot::StaticStruct(), Graph.At(700.0, Y), AB, Result, ACUnit, Result);
		URigVMNode* Bend = Graph.Sub(Graph.At(1100.0, Y), AB, Result, Graph.ScaledBy(Graph.At(900.0, Y + 100.0), ACUnit, Result, Along, Result), Result);
		URigVMNode* Normal = Graph.Op(FRigVMFunction_MathVectorCross::StaticStruct(), Graph.At(500.0, Y + 300.0), AB, Result, AC, Result);
		URigVMNode* Stored = Graph.Add(FRigVMFunction_MathQuaternionRotateVector::StaticStruct(), Graph.At(300.0, Y + 450.0));
		Graph.Link(B, Rotation, Stored, TEXT("Transform"));
		Graph.Set(Stored, TEXT("Vector"), VectorText(Bones[Limb.B].Global.GetRotation().UnrotateVector(Limb.PoleDirection)));
		URigVMNode* OffPlane = Graph.Op(FRigVMFunction_MathVectorDot::StaticStruct(), Graph.At(700.0, Y + 450.0), Stored, Result, Normal, Result);
		URigVMNode* NormalSquared = Graph.Op(FRigVMFunction_MathVectorDot::StaticStruct(), Graph.At(700.0, Y + 300.0), Normal, Result, Normal, Result);
		URigVMNode* Safe = Graph.OpNumber(FRigVMFunction_MathFloatMax::StaticStruct(), Graph.At(900.0, Y + 300.0), TEXT("A"), NormalSquared, Result, TEXT("B"), 0.0001);
		URigVMNode* Ratio = Graph.Op(FRigVMFunction_MathFloatDiv::StaticStruct(), Graph.At(1100.0, Y + 400.0), OffPlane, Result, Safe, Result);
		URigVMNode* InPlane = Graph.Sub(Graph.At(1500.0, Y + 400.0), Stored, Result, Graph.ScaledBy(Graph.At(1300.0, Y + 350.0), Normal, Result, Ratio, Result), Result);
		URigVMNode* Direction = Graph.Plus(Graph.At(1900.0, Y + 100.0), Bend, Result, Graph.Scaled(Graph.At(1700.0, Y + 300.0), InPlane, Result, RestA * 0.05), Result);
		URigVMNode* DirectionUnit = Graph.Add(FRigVMFunction_MathVectorUnit::StaticStruct(), Graph.At(2100.0, Y + 100.0));
		Graph.Link(Direction, Result, DirectionUnit, TEXT("Value"));
		URigVMNode* PoleNow = Graph.Plus(Graph.At(2500.0, Y + 100.0), B, Location, Graph.Scaled(Graph.At(2300.0, Y + 100.0), DirectionUnit, Result, PoleDistance), Result);
		URigVMNode* PoleMoved = Graph.Sub(Graph.At(2300.0, Y + 500.0), Graph.Get(Parts.Pole, Graph.At(1900.0, Y + 500.0)), Location, Graph.Project(Parts.Pole, KeyB, Graph.At(1900.0, Y + 650.0)), Location);
		URigVMNode* Pole = Graph.Plus(Graph.At(2700.0, Y + 200.0), PoleNow, Result, PoleMoved, Result);

		// Softness eases the limb out before it is straight: past Limit = Length - Zone, the last part of the way is closed ever more slowly.
		//   Reach = min(Distance, Limit) + Zone * (1 - exp(-max(Distance - Limit, 0) / Zone)), with Zone = 2% of the limb * Softness
		// Stretch then makes the bones longer by Distance / Reach, so the hand or foot gets to the target after all.
		URigVMNode* LengthA = Graph.Op(FRigVMFunction_MathVectorDistance::StaticStruct(), Graph.At(300.0, 350.0), A, Location, B, Location);
		URigVMNode* LengthB = Graph.Op(FRigVMFunction_MathVectorDistance::StaticStruct(), Graph.At(300.0, 500.0), B, Location, C, Location);
		URigVMNode* Length = Graph.Op(FRigVMFunction_MathFloatAdd::StaticStruct(), Graph.At(500.0, 420.0), LengthA, Result, LengthB, Result);
		URigVMNode* ToTarget = Graph.Sub(Graph.At(300.0, 800.0), Target, Location, A, Location);
		URigVMNode* Distance = Graph.Op(FRigVMFunction_MathVectorDistance::StaticStruct(), Graph.At(500.0, 700.0), Target, Location, A, Location);
		URigVMNode* Softness = Graph.Add(FRigUnit_GetControlFloat::StaticStruct(), Graph.At(500.0, 250.0), Parts.Softness.ToString());
		Graph.Set(Softness, TEXT("Control"), Parts.Softness.ToString());
		URigVMNode* ZoneRatio = Graph.OpNumber(FRigVMFunction_MathFloatMul::StaticStruct(), Graph.At(750.0, 250.0), TEXT("A"), Softness, TEXT("FloatValue"), TEXT("B"), 0.02);
		URigVMNode* Zone = Graph.Op(FRigVMFunction_MathFloatMul::StaticStruct(), Graph.At(900.0, 300.0), ZoneRatio, Result, Length, Result);
		URigVMNode* SafeZone = Graph.OpNumber(FRigVMFunction_MathFloatMax::StaticStruct(), Graph.At(1050.0, 400.0), TEXT("A"), Zone, Result, TEXT("B"), 0.0001);
		URigVMNode* Limit = Graph.Op(FRigVMFunction_MathFloatSub::StaticStruct(), Graph.At(1050.0, 550.0), Length, Result, Zone, Result);
		URigVMNode* Past = Graph.Op(FRigVMFunction_MathFloatSub::StaticStruct(), Graph.At(1200.0, 700.0), Limit, Result, Distance, Result);
		URigVMNode* PastLimit = Graph.OpNumber(FRigVMFunction_MathFloatMin::StaticStruct(), Graph.At(1350.0, 700.0), TEXT("A"), Past, Result, TEXT("B"), 0.0);
		URigVMNode* Power = Graph.Op(FRigVMFunction_MathFloatDiv::StaticStruct(), Graph.At(1500.0, 600.0), PastLimit, Result, SafeZone, Result);
		URigVMNode* Exponential = Graph.Add(FRigVMFunction_MathFloatExponential::StaticStruct(), Graph.At(1650.0, 600.0));
		Graph.Link(Power, Result, Exponential, TEXT("Value"));
		URigVMNode* Eased = Graph.OpNumber(FRigVMFunction_MathFloatSub::StaticStruct(), Graph.At(1800.0, 600.0), TEXT("B"), Exponential, Result, TEXT("A"), 1.0);
		URigVMNode* InZone = Graph.Op(FRigVMFunction_MathFloatMul::StaticStruct(), Graph.At(1950.0, 500.0), Eased, Result, Zone, Result);
		URigVMNode* ToLimit = Graph.Op(FRigVMFunction_MathFloatMin::StaticStruct(), Graph.At(1950.0, 650.0), Distance, Result, Limit, Result);
		URigVMNode* Reach = Graph.Op(FRigVMFunction_MathFloatAdd::StaticStruct(), Graph.At(2100.0, 550.0), ToLimit, Result, InZone, Result);
		URigVMNode* SafeReach = Graph.OpNumber(FRigVMFunction_MathFloatMax::StaticStruct(), Graph.At(2250.0, 450.0), TEXT("A"), Reach, Result, TEXT("B"), 0.0001);
		URigVMNode* SafeDistance = Graph.OpNumber(FRigVMFunction_MathFloatMax::StaticStruct(), Graph.At(2250.0, 700.0), TEXT("A"), Distance, Result, TEXT("B"), 0.0001);

		const auto Lerp = [&Graph, &Result](UScriptStruct* Struct, double X, double AtY, const URigVMNode* From, const FString& FromPin, const URigVMNode* To, const FString& ToPin, const URigVMNode* T)
		{
			URigVMNode* Node = Graph.Op(Struct, Graph.At(X, AtY), From, FromPin, To, ToPin);
			Graph.Link(T, Result, Node, TEXT("T"));
			return Node;
		};
		// Softness 0 leaves the target as it is, to the last digit (a straight limb's elbow moves a lot for a tiny difference).
		URigVMNode* SoftAmount = Graph.OpNumber(FRigVMFunction_MathFloatMul::StaticStruct(), Graph.At(750.0, 100.0), TEXT("A"), Softness, TEXT("FloatValue"), TEXT("B"), 1000.0);
		URigVMNode* IsSoft = Graph.OpNumber(FRigVMFunction_MathFloatClamp::StaticStruct(), Graph.At(900.0, 100.0), TEXT("Value"), SoftAmount, Result, TEXT("Maximum"), 1.0);
		URigVMNode* Shorter = Graph.Op(FRigVMFunction_MathFloatDiv::StaticStruct(), Graph.At(2400.0, 650.0), Reach, Result, SafeDistance, Result);
		URigVMNode* SoftTarget = Graph.Plus(Graph.At(2700.0, 700.0), A, Location, Graph.ScaledBy(Graph.At(2550.0, 700.0), ToTarget, Result, Shorter, Result), Result);
		URigVMNode* Unstretched = Lerp(FRigVMFunction_MathVectorLerp::StaticStruct(), 2850.0, 700.0, Target, Location, SoftTarget, Result, IsSoft);
		URigVMNode* Effector = Lerp(FRigVMFunction_MathVectorLerp::StaticStruct(), 3000.0, 700.0, Unstretched, Result, Target, Location, Stretch);
		URigVMNode* Longer = Graph.Op(FRigVMFunction_MathFloatDiv::StaticStruct(), Graph.At(2400.0, 400.0), Distance, Result, SafeReach, Result);
		URigVMNode* Factor = Graph.Add(FRigVMFunction_MathFloatLerp::StaticStruct(), Graph.At(2550.0, 400.0));
		Graph.Set(Factor, TEXT("A"), TEXT("1.0"));
		Graph.Link(Longer, Result, Factor, TEXT("B"));
		Graph.Link(Stretch, Result, Factor, TEXT("T"));
		URigVMNode* FinalA = Graph.Op(FRigVMFunction_MathFloatMul::StaticStruct(), Graph.At(2850.0, 350.0), LengthA, Result, Factor, Result);
		URigVMNode* FinalB = Graph.Op(FRigVMFunction_MathFloatMul::StaticStruct(), Graph.At(2850.0, 500.0), LengthB, Result, Factor, Result);

		URigVMNode* Solve = Graph.Add(FRigUnit_TwoBoneIKSimpleVectors::StaticStruct(), Graph.At(3200.0, 600.0));
		Graph.Link(A, Location, Solve, TEXT("Root"));
		Graph.Link(Pole, Result, Solve, TEXT("PoleVector"));
		Graph.Link(Effector, Result, Solve, TEXT("Effector"));
		Graph.Link(FinalA, Result, Solve, TEXT("BoneALength"));
		Graph.Link(FinalB, Result, Solve, TEXT("BoneBLength"));

		// Upper bone: from where the elbow is to where it should be.
		URigVMNode* ElbowWanted = Graph.Sub(Graph.At(3500.0, 450.0), Solve, TEXT("Elbow"), A, Location);
		URigVMNode* TurnA = Graph.Op(FRigVMFunction_MathQuaternionFromTwoVectors::StaticStruct(), Graph.At(3650.0, 350.0), AB, Result, ElbowWanted, Result);
		URigVMNode* RotationA = Graph.Op(FRigVMFunction_MathQuaternionMul::StaticStruct(), Graph.At(3800.0, 250.0), TurnA, Result, A, Rotation);
		Graph.SetRotationOf(KeyA, Graph.At(3900.0, 0.0), RotationA, Result, Weight, Result);
		Graph.SetLocationOf(KeyB, Graph.At(4150.0, 0.0), Solve, TEXT("Elbow"), StretchWeight, Result);

		// Lower bone, read again after the upper one turned: from where the hand or foot is to the target.
		URigVMNode* TurnedB = Graph.Get(KeyB, Graph.At(4150.0, 350.0));
		URigVMNode* TurnedC = Graph.Get(KeyC, Graph.At(4150.0, 500.0));
		URigVMNode* EndNow = Graph.Sub(Graph.At(4400.0, 350.0), TurnedC, Location, TurnedB, Location);
		URigVMNode* EndWanted = Graph.Sub(Graph.At(4400.0, 500.0), Effector, Result, TurnedB, Location);
		URigVMNode* TurnB = Graph.Op(FRigVMFunction_MathQuaternionFromTwoVectors::StaticStruct(), Graph.At(4550.0, 400.0), EndNow, Result, EndWanted, Result);
		URigVMNode* RotationB = Graph.Op(FRigVMFunction_MathQuaternionMul::StaticStruct(), Graph.At(4700.0, 300.0), TurnB, Result, TurnedB, Rotation);
		Graph.SetRotationOf(KeyB, Graph.At(4750.0, 0.0), RotationB, Result, Weight, Result);
		Graph.SetLocationOf(KeyC, Graph.At(5000.0, 0.0), Effector, Result, StretchWeight, Result);
		Graph.SetRotationOf(KeyC, Graph.At(5250.0, 0.0), Target, Rotation, Weight, Result);
		Graph.Cursor.X += 5750.0;

		if (Parts.BallIKControl.IsValid())
		{
			const FRigElementKey Ball = BoneKey(Limb.Ball);
			Graph.Block(Ball.Name.ToString(), 900.0, 500.0);
			URigVMNode* Place = Graph.Project(Ball, Parts.BallIKControl, Graph.At(0.0, 200.0));
			Graph.SetRotationOf(Ball, Graph.At(500.0, 0.0), Place, Rotation, Graph.SwitchWeight(Parts.Switch, Graph.At(0.0, 50.0)), Result);
			Graph.Cursor.X += 1000.0;
		}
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

	const FBody Body = FindBody(Bones, Height);
	const auto Lower = [&Bones](int32 Index) { return Bones[Index].Name.ToString().ToLower(); };
	const auto BoneKey = [&Bones](int32 Index) { return FRigElementKey(Bones[Index].Name, ERigElementType::Bone); };

	FLayout Layout;
	Layout.Controller = HierarchyController;
	Layout.Hierarchy = Hierarchy;
	// The control sizes are the mannequin's, whose highest bone (the head) is at 162.6 cm; they scale with the character.
	{
		const double Reference = Body.Head != INDEX_NONE ? Bones[Body.Head].Global.GetLocation().Z - MinZ : Height;
		const double Ratio = FMath::Max(Reference, 10.0) / 162.575;
		Layout.Size = FMath::IsNearlyEqual(Ratio, 1.0, 0.05) ? 1.0 : Ratio;
	}
	const double Size = Layout.Size;

	// Everything below is worked out in "body space": the character turned to face +Y, and for the right side also mirrored, so that a
	// right arm is laid out exactly like a left one. ToWorld puts the result back; right side controls get an X scale of -1 from it, which
	// is what makes the same key do the mirrored thing on both sides (as on CR_Mannequin_Body).
	const FTransform Facing(FQuat(FVector::UpVector, FMath::Atan2(-Body.Forward.X, Body.Forward.Y)));
	const FTransform Mirror(FQuat::Identity, FVector::ZeroVector, FVector(-1.0, 1.0, 1.0));
	const auto MirrorX = [](const FVector& V, bool bRight) { return bRight ? FVector(-V.X, V.Y, V.Z) : V; };
	const auto At = [&Bones, &Facing, &MirrorX](int32 Index, bool bRight = false)
	{
		return MirrorX(Facing.GetRotation().UnrotateVector(Bones[Index].Global.GetLocation()), bRight);
	};
	const auto ToWorld = [&Facing, &Mirror](const FVector& Location, const FQuat& Rotation, bool bRight = false)
	{
		const FTransform Local(Rotation, Location);
		return (bRight ? Local * Mirror : Local) * Facing;
	};
	// A bone's own rotation in body space. The mannequin's right side bones have all three axes the other way round from the mirrored left ones.
	const auto OwnRotation = [&Bones, &Facing, &MirrorX](int32 Index, bool bRight)
	{
		const FQuat Rotation = Facing.GetRotation().Inverse() * Bones[Index].Global.GetRotation();
		if (!bRight)
		{
			return Rotation;
		}
		return MakeRotation(-MirrorX(Rotation.GetAxisX(), true), -MirrorX(Rotation.GetAxisY(), true));
	};
	// The rotation the mannequin's bone would have there, from where the bone points and a second direction.
	const auto MannequinRotation = [](EBoneKind Kind, const FVector& Direction, const FVector& Hint)
	{
		switch (Kind)
		{
		case EBoneKind::Leg:      return MakeRotation(-Direction, Hint);                                        // X up the leg, Y where the knee points
		case EBoneKind::Foot:     return MakeRotation(FVector::UpVector, FVector(Direction.X, Direction.Y, 0.0)); // X up, Y to the toes
		case EBoneKind::Ball:     return MakeRotation(FVector(Direction.X, Direction.Y, 0.0), -FVector::UpVector); // X to the toes, Y down
		case EBoneKind::Clavicle: return MakeRotation(Direction, FVector::CrossProduct(FVector::UpVector, Direction)); // X to the shoulder, Z up
		case EBoneKind::Arm:      return MakeRotation(Direction, -Hint);                                        // X down the arm, Y away from where the elbow points
		case EBoneKind::Thumb:    return MakeRotation(Direction, -Hint);                                        // Hint: the hand's Z
		default:                  return MakeRotation(Direction, FVector::CrossProduct(Hint, Direction));       // hand, finger: Hint is Z, away from the thumb
		}
	};

	// Skeletons whose bones are turned like the mannequin's (UE5, UE4, MetaHuman) get controls lined up with their bones. Others get the
	// rotations the mannequin's bones would have, so their controls look and turn the same.
	bool bMannequinAxes = !Body.Limbs.IsEmpty();
	for (const FLimb& Limb : Body.Limbs)
	{
		const bool bRight = Limb.Side == ESide::Right;
		const FVector Pole = MirrorX(Facing.GetRotation().UnrotateVector(Limb.PoleDirection), bRight);
		const FQuat Expected = MannequinRotation(Limb.bLeg ? EBoneKind::Leg : EBoneKind::Arm, At(Limb.B, bRight) - At(Limb.A, bRight), Pole);
		bMannequinAxes &= FMath::RadiansToDegrees(Expected.AngularDistance(OwnRotation(Limb.A, bRight))) < 40.0;
	}
	const auto BoneRotation = [bMannequinAxes, &OwnRotation, &MannequinRotation](int32 Index, bool bRight, EBoneKind Kind, const FVector& Direction, const FVector& Hint)
	{
		return bMannequinAxes ? OwnRotation(Index, bRight) : MannequinRotation(Kind, Direction, Hint);
	};

	static const FQuat RingAroundX(0.0, -UE_INV_SQRT_2, 0.0, UE_INV_SQRT_2);
	static const FQuat RingAroundY(-UE_INV_SQRT_2, 0.0, 0.0, UE_INV_SQRT_2);
	static const FQuat EighthTurn(0.0, 0.0, 0.38268343, 0.92387953);
	static const FQuat QuarterTurn(0.0, 0.0, UE_INV_SQRT_2, UE_INV_SQRT_2);

	TArray<FFollow> Backward1;       // Backwards Solve, before the arm and head spaces
	TArray<FFollow> Backward2;       // ...and after them
	TArray<FFollow> ForwardBody;     // Forward Solve, in the order they run
	TArray<FFollow> ForwardSpine;
	TArray<FFollow> ForwardChest;
	TArray<FFollow> ForwardLimbs;
	TArray<FFollow> ForwardExtras;
	TArray<FRigElementKey> Anchors;  // nulls the Backwards Solve fills in for the Forward Solve
	TArray<FRigElementKey> AlwaysShown;
	TArray<bool> bHasRole;
	bHasRole.Init(false, NumBones);

	const auto Drive = [&](int32 Bone, const FRigElementKey& Control, TArray<FFollow>& Forward, TArray<FFollow>& Backward)
	{
		Forward.Add({ BoneKey(Bone), Control });
		Backward.Add({ Control, BoneKey(Bone) });
		bHasRole[Bone] = true;
		++OutReport.NumFKControls;
	};

	// ---- The top: global_ctrl moves everything, root_ctrl the root bone, body_offset_ctrl the body over the root ----
	const FRigElementKey GlobalControl = Layout.Control(TEXT("global_ctrl"), FRigElementKey(), ToWorld(FVector::ZeroVector, FQuat::Identity), INDEX_NONE, false,
		{ TEXT("Hexagon_Thin"), Colors::Yellow, FVector(15.0) });
	AlwaysShown.Add(GlobalControl);
	const int32 RootBone = Body.Pelvis != 0 ? 0 : INDEX_NONE;
	const FTransform RootGlobal = ToWorld(RootBone != INDEX_NONE ? At(RootBone) : FVector::ZeroVector, FQuat::Identity);
	if (RootBone != INDEX_NONE)
	{
		const FRigElementKey RootControl = Layout.Control(TEXT("root_ctrl"), GlobalControl, RootGlobal, RootBone, false,
			{ TEXT("Arrow_Thin"), Colors::Yellow, FVector(5.0, 5.0, 10.0), FVector::ZeroVector, FQuat(0.0, 0.0, 1.0, 0.0) });
		Drive(RootBone, RootControl, ForwardBody, Backward1);
		AlwaysShown.Add(RootControl);
	}
	const FRigElementKey OffsetControl = Layout.Control(TEXT("body_offset_ctrl"), GlobalControl, RootGlobal, RootBone, false,
		{ TEXT("Square_Thick"), Colors::Yellow, FVector(7.5, 7.5, 10.0) });
	AlwaysShown.Add(OffsetControl);
	if (RootBone != INDEX_NONE)
	{
		Backward1.Add({ OffsetControl, BoneKey(RootBone) });
	}

	// ---- Body: body_ctrl moves hips and spine, hips_ctrl the pelvis, then the spine ----
	FRigElementKey BodyControl = OffsetControl;
	FRigElementKey HipsControl;
	FRigElementKey ChestParent = OffsetControl;
	int32 ChestBone = RootBone;
	const TArray<int32>& Spine = Body.Spine;
	// The last of five or more spine bones has no control of its own: it goes with the one below it (as on CR_Mannequin_Body).
	const int32 NumSpineControlled = Spine.Num() >= 5 ? Spine.Num() - 1 : Spine.Num();
	TArray<int32> SpineBones(Spine.GetData(), NumSpineControlled);
	TArray<FRigElementKey> SpineControls;
	struct { FRigElementKey Chest, HipsTangent, ChestTangent, HipsAnchor; FName Switch, Stretch; } SpineIK;
	if (Body.Pelvis != INDEX_NONE)
	{
		const bool bHipsOnSpine = SpineBones.Num() >= 2; // hips_ctrl sits where the spine starts; with fewer bones, on the pelvis
		const int32 HipsBone = bHipsOnSpine ? SpineBones[0] : Body.Pelvis;
		const FVector BodyAt = bHipsOnSpine ? (At(SpineBones[0]) + At(SpineBones[1])) * 0.5 : At(Body.Pelvis);
		BodyControl = Layout.Control(TEXT("body_ctrl"), OffsetControl, ToWorld(BodyAt, FQuat::Identity), HipsBone, false, { TEXT("Octagon_Thin"), Colors::Body, FVector(6.0, 6.0, 7.5) });
		HipsControl = Layout.Control(TEXT("hips_ctrl"), BodyControl, ToWorld(At(HipsBone), FQuat::Identity), HipsBone, false,
			{ TEXT("Circle_Thick"), Colors::Hips, FVector(5.0, 5.0, 10.0), FVector(0.0, 0.0, -2.0), EighthTurn });
		Backward1.Add({ BodyControl, BoneKey(HipsBone) });
		Drive(Body.Pelvis, HipsControl, ForwardBody, Backward1);
		AlwaysShown.Append({ BodyControl, HipsControl });
		ChestParent = HipsControl;
		ChestBone = Body.Pelvis;

		FRigElementKey Parent = BodyControl;
		if (bHipsOnSpine)
		{
			bHasRole[SpineBones[0]] = true; // aimed from hips_ctrl at the next control (see the Forward Solve)
		}
		for (int32 Index = bHipsOnSpine ? 1 : 0; Index < SpineBones.Num(); ++Index)
		{
			const int32 Number = bHipsOnSpine ? Index : Index + 1;
			const FStyle Style = Number == 1 ? FStyle{ TEXT("RoundedSquare_Thick"), Colors::Spine1, FVector(3.5, 3.5, 10.0) }
				: Number == 2 ? FStyle{ TEXT("RoundedSquare_Thin"), Colors::Spine2, FVector(3.0, 3.0, 10.0) }
				: FStyle{ TEXT("RoundedSquare_Thick"), Colors::Spine3, FVector(3.0, 3.0, 10.0) };
			Parent = Layout.Control(FString::Printf(TEXT("spine_%02d_ctrl"), Number), Parent, ToWorld(At(SpineBones[Index]), FQuat::Identity), SpineBones[Index], false, Style);
			SpineControls.Add(Parent);
			Drive(SpineBones[Index], Parent, ForwardSpine, Backward1);
			ChestParent = Parent;
			ChestBone = SpineBones[Index];
		}

		if (bHipsOnSpine)
		{
			// The spine's IK handles: hips, chest, and a tangent for each, where the handles of a curve through the spine's joints are.
			const FVector Start = At(SpineBones[0]);
			const FVector End = At(ChestBone);
			const auto Along = [&](double Ratio)
			{
				const double Place = Ratio * (SpineBones.Num() - 1);
				const int32 Below = FMath::Min(FMath::FloorToInt32(Place), SpineBones.Num() - 2);
				return FMath::Lerp(At(SpineBones[Below]), At(SpineBones[Below + 1]), Place - Below);
			};
			const FVector Third = Along(1.0 / 3.0);
			const FVector TwoThirds = Along(2.0 / 3.0);
			const FVector HipsTangentAt = (Third * 18.0 - TwoThirds * 9.0 - Start * 5.0 + End * 2.0) / 6.0;
			const FVector ChestTangentAt = (TwoThirds * 18.0 - Third * 9.0 - End * 5.0 + Start * 2.0) / 6.0;

			SpineIK.Switch = Layout.Channel(TEXT("spine_fk_ik_switch"), HipsControl, ERigControlType::Bool, 0.0f, TEXT("spine_fk_ik_switch"));
			SpineIK.HipsTangent = Layout.Control(TEXT("hips_tan_ctrl"), HipsControl, ToWorld(HipsTangentAt, FQuat::Identity), SpineBones[0], false, { TEXT("Circle_Thick"), Colors::Tangent, FVector(3.5) });
			SpineIK.Chest = Layout.Control(TEXT("chest_ctrl"), BodyControl, ToWorld(End, FQuat::Identity), ChestBone, false,
				{ TEXT("Circle_Thick"), Colors::Hips, FVector(4.0, 4.0, 6.0), FVector(0.0, 0.0, 2.0), EighthTurn });
			SpineIK.ChestTangent = Layout.Control(TEXT("chest_tan_ctrl"), SpineIK.Chest, ToWorld(ChestTangentAt, FQuat::Identity), ChestBone, false, { TEXT("Circle_Thick"), Colors::Tangent, FVector(3.5) });
			SpineIK.Stretch = Layout.Channel(TEXT("spine_stretch_switch"), SpineIK.Chest, ERigControlType::Bool, 0.0f, TEXT("spine_stretch_switch"));
			SpineIK.HipsAnchor = Layout.Null(TEXT("hips_anchor"), BodyControl, ToWorld(At(HipsBone), FQuat::Identity), HipsBone);
			Anchors.Add(SpineIK.HipsAnchor);
			Backward1.Add({ SpineIK.HipsAnchor, HipsControl });
			Backward1.Add({ SpineIK.Chest, BoneKey(ChestBone) });
		}
	}

	// chest_space carries the clavicles, the neck and the head wherever FK or IK put the chest.
	FRigElementKey ChestSpace = ChestParent;
	if (ChestBone != INDEX_NONE)
	{
		ChestSpace = Layout.Null(TEXT("chest_space"), ChestParent, ToWorld(At(ChestBone), OwnRotation(ChestBone, false)), ChestBone);
		Backward1.Add({ ChestSpace, BoneKey(ChestBone) });
		ForwardChest.Add({ ChestSpace, BoneKey(ChestBone) });
	}

	// ---- Neck and head ----
	struct { FRigElementKey Control, Space, Anchor, IKControl, IKSpace, Mid; FName Local, Switch, Stretch; TArray<FRigElementKey> FKControls; } Head;
	if (Body.Head != INDEX_NONE && Body.Pelvis != INDEX_NONE)
	{
		FRigElementKey Parent = ChestSpace;
		for (int32 Index = 0; Index < Body.Neck.Num(); ++Index)
		{
			Parent = Layout.Control(FString::Printf(TEXT("neck_%02d_ctrl"), Index + 1), Parent, ToWorld(At(Body.Neck[Index]), FQuat::Identity), Body.Neck[Index], false,
				{ TEXT("Circle_Thick"), Colors::Yellow, FVector(2.0, 2.0, 10.0) });
			Drive(Body.Neck[Index], Parent, ForwardChest, Backward1);
			Head.FKControls.Add(Parent);
		}
		const FTransform HeadGlobal = ToWorld(At(Body.Head), FQuat::Identity);
		Head.Space = Layout.Null(TEXT("head_fk_space"), ChestSpace, HeadGlobal, Body.Head);
		Head.Anchor = Layout.Null(TEXT("head_fk_anchor"), BodyControl, HeadGlobal, Body.Head);
		Anchors.Add(Head.Anchor);
		Backward1.Add({ Head.Space, BoneKey(Bones[Body.Head].Parent) });
		Backward1.Add({ Head.Anchor, Head.Space });
		Head.Control = Layout.Control(TEXT("head_ctrl"), Head.Space, HeadGlobal, Body.Head, false, { TEXT("Arrow4_Thick"), Colors::Yellow, FVector(3.0, 3.0, 10.0), FVector(0.0, 0.0, 15.0) });
		Head.Local = Layout.Channel(TEXT("head_local"), Head.Control, ERigControlType::Bool, 1.0f, TEXT("local"));
		Drive(Body.Head, Head.Control, ForwardLimbs, Backward2);
		Head.FKControls.Add(Head.Control);

		if (!Body.Neck.IsEmpty())
		{
			Head.IKSpace = Layout.Null(TEXT("head_ik_space"), ChestSpace, HeadGlobal, Body.Head);
			Head.IKControl = Layout.Control(TEXT("head_ik_ctrl"), Head.IKSpace, HeadGlobal, Body.Head, false, { TEXT("Arrow4_Thick"), Colors::HeadIK, FVector(3.0, 3.0, 10.0), FVector(0.0, 0.0, 16.0) });
			Head.Mid = Layout.Null(TEXT("head_mid"), Head.IKControl, ToWorld((At(Body.Neck[0]) + At(Body.Head)) * 0.5, FQuat::Identity), Body.Head);
			Head.Stretch = Layout.Channel(TEXT("head_stretch"), Head.IKControl, ERigControlType::Bool, 0.0f, TEXT("Stretch"));
			Backward2.Add({ Head.IKControl, BoneKey(Body.Head) });
		}
	}

	// ---- Arms and legs ----
	TArray<FRigElementKey> ExtraSpace; // per bone: the null that carries the controls of the bones hanging from it
	ExtraSpace.SetNum(NumBones);
	TArray<FVector> HandZ;             // per bone: the hand's Z in body space, for its fingers
	HandZ.Init(FVector::ZeroVector, NumBones);
	TArray<FLimbRig> LimbRigs;
	for (const FLimb& Limb : Body.Limbs)
	{
		FLimbRig& Parts = LimbRigs.AddDefaulted_GetRef();
		Parts.Limb = Limb;
		const bool bRight = Limb.Side == ESide::Right;
		const FString Side = FString(Limb.Number > 1 ? FString::FromInt(Limb.Number) : FString()) + (bRight ? TEXT("_r") : TEXT("_l")); // thigh_l, a second one thigh2_l
		const FLinearColor Color = bRight ? Colors::Right : Colors::Left;
		const FVector A = At(Limb.A, bRight);
		const FVector B = At(Limb.B, bRight);
		const FVector C = At(Limb.C, bRight);
		const FVector Pole = MirrorX(Facing.GetRotation().UnrotateVector(Limb.PoleDirection), bRight);
		const EBoneKind Kind = Limb.bLeg ? EBoneKind::Leg : EBoneKind::Arm;
		const FQuat RotationA = BoneRotation(Limb.A, bRight, Kind, B - A, Pole);
		const FQuat RotationB = BoneRotation(Limb.B, bRight, Kind, C - B, Pole);
		const FString Part = Limb.bLeg ? TEXT("leg") : TEXT("arm");
		const FTransform PoleGlobal = ToWorld(B + (Limb.bLeg ? 1.0 : -1.0) * RotationB.GetAxisY() * (C - A).Size() * 0.5, FQuat::Identity, bRight);
		const FStyle PoleStyle{ TEXT("Sphere_Solid"), Color, FVector(0.7) };
		const FRigElementKey Base = BoneKey(Bones[Limb.A].Parent); // the clavicle or chest, the pelvis
		const FRigElementKey Controls = Layout.Null(Part + Side + TEXT("_controls_space"), OffsetControl, (bRight ? Mirror : FTransform::Identity) * RootGlobal, RootBone);

		FRigElementKey Clavicle;
		if (Limb.Clavicle != INDEX_NONE)
		{
			const FVector ClavicleAt = At(Limb.Clavicle, bRight);
			Clavicle = Layout.Control(TEXT("clavicle") + Side + TEXT("_ctrl"), ChestSpace, ToWorld(ClavicleAt, BoneRotation(Limb.Clavicle, bRight, EBoneKind::Clavicle, A - ClavicleAt, FVector::UpVector), bRight),
				Limb.Clavicle, true, { TEXT("Arrow_Solid"), Color, FVector(1.5, 1.2, 10.0), FVector(15.0, 0.0, 11.0), QuarterTurn });
			Drive(Limb.Clavicle, Clavicle, ForwardChest, Backward1);
			AlwaysShown.Add(Clavicle);
		}

		// FK: three controls on the bones, under a space that follows the pelvis (leg), or the shoulder with the body's rotation (arm).
		const FString Names[3] = { Limb.bLeg ? TEXT("thigh") : TEXT("upperarm"), Limb.bLeg ? TEXT("calf") : TEXT("lowerarm"), Limb.bLeg ? TEXT("foot") : TEXT("hand") };
		const FLinearColor FKColor = bRight && Limb.bLeg ? Colors::RightBright : Color;
		const FTransform GlobalA = ToWorld(A, RotationA, bRight);
		Parts.Space = Layout.Null(Names[0] + Side + TEXT("_fk_ctrl_space"), Controls, GlobalA, Limb.A);
		if (Limb.bLeg)
		{
			Backward1.Add({ Parts.Space, Base });
			ForwardLimbs.Add({ Parts.Space, Base });
		}

		const FVector Forward = Limb.Ball != INDEX_NONE ? At(Limb.Ball, bRight) - C : FVector::RightVector;
		FQuat RotationC;
		if (Limb.bLeg)
		{
			RotationC = BoneRotation(Limb.C, bRight, EBoneKind::Foot, Forward, FVector::UpVector);
		}
		else
		{
			// A hand points along its fingers; its Z is away from the thumb.
			FVector Fingers = FVector::ZeroVector;
			FVector Thumb = FVector::ZeroVector;
			for (const int32 Child : Bones[Limb.C].Children)
			{
				if (Bones[Child].bKeep)
				{
					(Lower(Child).Contains(TEXT("thumb")) ? Thumb : Fingers) += At(Child, bRight) - C;
				}
			}
			const FVector HandDirection = Fingers.IsNearlyZero() ? C - B : Fingers;
			RotationC = BoneRotation(Limb.C, bRight, EBoneKind::Hand, HandDirection, Thumb.IsNearlyZero() ? RotationB.GetAxisZ() : -Thumb);
			HandZ[Limb.C] = RotationC.GetAxisZ();
		}
		const FTransform GlobalC = ToWorld(C, RotationC, bRight);
		const FTransform HandControl = ToWorld(C, Reaxis(RotationC, FVector::XAxisVector, -FVector::ZAxisVector), bRight);
		const double Rings[3] = { Limb.bLeg ? 3.5 : 2.5, Limb.bLeg ? 2.5 : 2.0, Limb.bLeg ? 2.0 : 1.6 };
		const FTransform Globals[3] = { GlobalA, ToWorld(B, RotationB, bRight), Limb.bLeg ? GlobalC : HandControl };
		const int32 LimbBones[3] = { Limb.A, Limb.B, Limb.C };
		FRigElementKey Parent = Parts.Space;
		for (int32 Index = 0; Index < 3; ++Index)
		{
			Parent = Layout.Control(Names[Index] + Side + TEXT("_fk_ctrl"), Parent, Globals[Index], LimbBones[Index], true,
				{ TEXT("Circle_Thick"), FKColor, FVector(Rings[Index], Rings[Index], 10.0), FVector::ZeroVector, RingAroundX });
			Drive(LimbBones[Index], Parent, ForwardLimbs, Backward2);
			Parts.FKControls.Add(Parent);
		}
		if (!Limb.bLeg)
		{
			Parts.Local = Layout.Channel(Part + Side + TEXT("_fk_local"), Parts.FKControls[0], ERigControlType::Bool, 0.0f, TEXT("local"));
			Parts.Anchor = Layout.Null(Part + Side + TEXT("_fk_anchor"), Clavicle.IsValid() ? Clavicle : ChestSpace, GlobalA, Limb.A);
			Anchors.Add(Parts.Anchor);
		}

		// IK: the hand or foot target and the pole. A foot target is lined up with the world; a hand target with the hand.
		const TArray<FRigElementKey> Spaces = Limb.bLeg ? TArray<FRigElementKey>{ BodyControl, HipsControl } : TArray<FRigElementKey>{ BodyControl, ChestSpace, Clavicle };
		if (Limb.bLeg)
		{
			Parts.IKControl = Layout.Control(Names[2] + Side + TEXT("_ik_ctrl"), Controls, ToWorld(C, FQuat::Identity, bRight), Limb.C, false,
				{ TEXT("Box_Thick"), Color, FVector(1.2, 1.2, 1.0), FVector(0.0, 0.0, -1.8) }, Spaces);
		}
		else
		{
			Parts.IKControl = Layout.Control(Names[2] + Side + TEXT("_ik_ctrl"), Controls, HandControl, Limb.C, true,
				{ TEXT("Box_Thick"), Color, FVector::OneVector, FVector::ZeroVector, RingAroundX }, Spaces);
		}
		Parts.Effector = Parts.IKControl;
		Parts.Stretch = Layout.Channel(Part + Side + TEXT("_stretch_switch"), Parts.IKControl, ERigControlType::Bool, 0.0f, TEXT("Stretch"));
		Parts.Softness = Layout.Channel(Part + Side + TEXT("_softness"), Parts.IKControl, ERigControlType::Float, 0.0f, TEXT("Softness"), 2.0f);
		Parts.Pole = Layout.Control(Part + Side + TEXT("_pv_ik_ctrl"), Controls, PoleGlobal, Limb.B, true, PoleStyle, Spaces);
		Parts.Switch = Layout.Channel(Part + Side + TEXT("_fk_ik_switch"), GlobalControl, ERigControlType::Bool, Limb.bLeg ? 1.0f : 0.0f, *(Part + Side + TEXT("_fk_ik_switch")));
		Parts.IKControls = { Parts.IKControl, Parts.Pole };
		Backward2.Add({ Parts.IKControl, BoneKey(Limb.C) });
		Backward2.Add({ Parts.Pole, BoneKey(Limb.B) });

		if (Limb.bLeg && Limb.Ball != INDEX_NONE)
		{
			// The ball of the foot, and the pivots a planted foot rolls over: heel, toe tip and ball (a "reverse foot").
			const FVector Ball = At(Limb.Ball, bRight);
			const FQuat BallRotation = BoneRotation(Limb.Ball, bRight, EBoneKind::Ball, Forward, FVector::UpVector);
			const FTransform BallFK = ToWorld(Ball, Reaxis(BallRotation, -FVector::YAxisVector, FVector::XAxisVector), bRight);
			const FRigElementKey BallControl = Layout.Control(TEXT("ball") + Side + TEXT("_fk_ctrl"), Parts.FKControls.Last(), BallFK, Limb.Ball, true,
				{ TEXT("Circle_Thick"), FKColor, FVector(1.5, 1.5, 10.0), FVector::ZeroVector, RingAroundY });
			Drive(Limb.Ball, BallControl, ForwardLimbs, Backward2);
			Parts.FKControls.Add(BallControl);

			const FLinearColor PivotColor = bRight ? Colors::RightPivot : Colors::LeftPivot;
			const FQuat Pivot = Reaxis(RotationC, -FVector::YAxisVector, -FVector::XAxisVector);
			const FVector HeelAt(C.X - 1.53 * Size, C.Y - 2.35 * Size, Ball.Z - 0.12 * Size);
			const FVector TipAt = Ball + FVector(-0.19, 2.98, -0.14) * Size;
			const FString Suffix = Side + TEXT("_ctrl");
			const FString& Foot = Side;
			const FStyle PivotStyle{ TEXT("Sphere_Thick"), PivotColor, FVector(0.5, 0.5, 0.001) };
			const FTransform HeelGlobal = ToWorld(HeelAt, Pivot, bRight);
			const FTransform TipGlobal = ToWorld(TipAt, Pivot, bRight);
			const FTransform BallGlobal = ToWorld(Ball, Pivot, bRight);
			const FTransform AnkleGlobal = ToWorld(C, Pivot, bRight);

			Parts.HeelControl = Layout.Control(TEXT("heel") + Suffix, Parts.IKControl, HeelGlobal, Limb.C, true, PivotStyle);
			Parts.Heel = Layout.Null(TEXT("heel") + Foot, Parts.IKControl, HeelGlobal, Limb.C);
			Parts.TipControl = Layout.Control(TEXT("tip") + Suffix, Parts.Heel, TipGlobal, Limb.Ball, true, PivotStyle);
			Parts.Tip = Layout.Null(TEXT("tip") + Foot, Parts.Heel, TipGlobal, Limb.Ball);
			Parts.BallIKControl = Layout.Control(TEXT("ball") + Side + TEXT("_ik_ctrl"), Parts.Tip, ToWorld(Ball, FQuat::Identity, bRight), Limb.Ball, false,
				{ TEXT("Circle_Thick"), Color, FVector(1.3, 1.3, 10.0), FVector::ZeroVector, bRight ? RingAroundY.Inverse() : RingAroundY });
			Parts.BallPivot = Layout.Null(TEXT("foot_bk1") + Foot, Parts.Tip, BallGlobal, Limb.Ball);
			Parts.BallPivotControl = Layout.Control(TEXT("foot_bk1") + Suffix, Parts.BallPivot, BallGlobal, Limb.Ball, true, { TEXT("Box_Thick"), PivotColor, FVector(0.5, 0.5, 1.0) });
			Parts.Effector = Layout.Null(TEXT("foot_ik") + Foot, Parts.BallPivotControl, AnkleGlobal, Limb.C);
			Parts.RollSpace = Layout.Null(TEXT("foot_roll") + Foot + TEXT("_bfr"), Parts.BallPivotControl, AnkleGlobal, Limb.C);
			Parts.RollControl = Layout.Control(TEXT("foot_roll") + Suffix, Parts.RollSpace, AnkleGlobal, Limb.C, true, { TEXT("Sphere_Thick"), PivotColor });
			Parts.RollBlend = Layout.Channel(TEXT("roll_blend") + Suffix, Parts.RollControl, ERigControlType::Float, 1.0f, TEXT("Blend"));
			Parts.IKControls.Append({ Parts.HeelControl, Parts.TipControl, Parts.BallIKControl, Parts.BallPivotControl, Parts.RollControl });
			// Baking to the rig keeps the foot's motion on the foot target: the pivots go back to rest.
			Backward2.Append({ { Parts.HeelControl, Parts.IKControl }, { Parts.Heel, Parts.IKControl }, { Parts.TipControl, Parts.Heel }, { Parts.Tip, Parts.Heel },
				{ Parts.BallPivot, Parts.Tip }, { Parts.BallPivotControl, Parts.BallPivot }, { Parts.RollSpace, Parts.BallPivotControl }, { Parts.RollControl, Parts.RollSpace } });
			Backward2.Add({ Parts.BallIKControl, BoneKey(Limb.Ball) });

			ExtraSpace[Limb.Ball] = Layout.Null(TEXT("toes") + Side + TEXT("_space"), Controls, ToWorld(Ball, BallRotation, bRight), Limb.Ball);
			Backward2.Add({ ExtraSpace[Limb.Ball], BoneKey(Limb.Ball) });
			ForwardExtras.Add({ ExtraSpace[Limb.Ball], BoneKey(Limb.Ball) });
		}
		else if (!Limb.bLeg)
		{
			ExtraSpace[Limb.C] = Layout.Null(TEXT("fingers") + Side + TEXT("_space"), Controls, GlobalC, Limb.C);
			Backward2.Add({ ExtraSpace[Limb.C], BoneKey(Limb.C) });
			ForwardExtras.Add({ ExtraSpace[Limb.C], BoneKey(Limb.C) });
		}
		OutReport.IKLimbs.Add(FString::Printf(TEXT("%s (%s > %s > %s)"), *(Part + Side), *Bones[Limb.A].Name.ToString(), *Bones[Limb.B].Name.ToString(), *Bones[Limb.C].Name.ToString()));
	}
	if (!Head.IKSpace.Name.IsNone())
	{
		Head.Switch = Layout.Channel(TEXT("neck_fk_ik_switch"), GlobalControl, ERigControlType::Bool, 0.0f, TEXT("neck_fk_ik_switch"));
	}
	const FName ShowSwitch = Layout.Channel(TEXT("ShowBodyControls"), GlobalControl, ERigControlType::Bool, 1.0f, TEXT("ShowBodyControls"));

	// ---- The other bones: fingers, toes, and whatever else hangs from the body (hair, a tail, a jaw), one FK control each. Bones between
	// two body bones (a fifth spine bone, an extra shoulder bone) get none: they go with the bone above them. ----
	TArray<bool> bLeadsToRole = bHasRole;
	for (int32 Index = NumBones - 1; Index > 0; --Index)
	{
		if (bLeadsToRole[Index])
		{
			bLeadsToRole[Bones[Index].Parent] = true;
		}
	}
	const TArray<FVector> Direction = GetBoneDirections(Bones);
	for (int32 Index = 1; Index < NumBones; ++Index)
	{
		FBone& Bone = Bones[Index];
		if (!Bone.bKeep || bLeadsToRole[Index])
		{
			continue;
		}
		FRigElementKey Parent(Bones[Bone.Parent].Control, ERigElementType::Control);
		if (Bones[Bone.Parent].Control.IsNone())
		{
			FRigElementKey& Space = ExtraSpace[Bone.Parent];
			if (!Space.IsValid())
			{
				Space = Layout.Null(Bones[Bone.Parent].Name.ToString() + TEXT("_space"), OffsetControl, FTransform(Bones[Bone.Parent].Global.GetRotation(), Bones[Bone.Parent].Global.GetLocation()), Bone.Parent);
				Backward2.Add({ Space, BoneKey(Bone.Parent) });
				ForwardExtras.Add({ Space, BoneKey(Bone.Parent) });
			}
			Parent = Space;
		}

		// Which hand or foot it is on, if any.
		const FLimb* OnLimb = nullptr;
		for (int32 Above = Bone.Parent; Above != INDEX_NONE && !OnLimb; Above = Bones[Above].Parent)
		{
			OnLimb = Body.Limbs.FindByPredicate([Above](const FLimb& Limb) { return Above == Limb.C || Above == Limb.Ball; });
		}

		const FString Name = Bone.Name.ToString() + TEXT("_ctrl");
		FRigElementKey Key;
		if (OnLimb)
		{
			const bool bRight = OnLimb->Side == ESide::Right;
			const FVector Along = MirrorX(Facing.GetRotation().UnrotateVector(Direction[Index]), bRight);
			const FVector Z = OnLimb->bLeg ? FVector::XAxisVector : HandZ[OnLimb->C];
			const FQuat Rotation = BoneRotation(Index, bRight, Lower(Index).Contains(TEXT("thumb")) ? EBoneKind::Thumb : EBoneKind::Finger, Along, Z);
			Key = Layout.Control(Name, Parent, ToWorld(At(Index, bRight), Rotation, bRight), Index, true, OnLimb->bLeg
				? FStyle{ TEXT("Arrow_Thick"), bRight ? Colors::Right : Colors::Left, FVector(0.25, 0.25, 2.5), FVector(0.0, -2.0, 0.0), RingAroundX }
				: FStyle{ TEXT("Arrow_Thick"), bRight ? Colors::RightBright : Colors::Left, FVector(0.3, 0.3, 2.5), FVector(0.0, 2.0, 0.0), FQuat(1.0, 0.0, 0.0, 0.0) });
		}
		else
		{
			const ESide Side = GetSide(Bone.Name.ToString());
			const FLinearColor Color = Side == ESide::Left ? Colors::Left : Side == ESide::Right ? Colors::Right : Colors::Yellow;
			const double Length = Bone.Children.IsEmpty() ? 0.0 : (Bones[Bone.Children[0]].Global.GetLocation() - Bone.Global.GetLocation()).Size();
			const double Radius = FMath::Clamp(Length * 0.22, Height * 0.012, Height * 0.05);
			const FTransform Shape = MakeShapeTransform(*Rig, TEXT("Circle_Thick"), Bone.Global.GetRotation().UnrotateVector(Direction[Index]), Radius);
			Key = Layout.ControlWithShape(Name, Parent, FTransform(Bone.Global.GetRotation(), Bone.Global.GetLocation()), Index, true, TEXT("Circle_Thick"), Color, Shape);
		}
		Bone.Control = Key.Name;
		Drive(Index, Key, ForwardExtras, Backward2);
		AlwaysShown.Add(Key);
	}

	if (!Layout.FirstError.IsEmpty())
	{
		OutError = FText::Format(LOCTEXT("AddControlFailed", "Could not add {0} to the rig."), FText::FromString(Layout.FirstError));
		return nullptr;
	}

	// ---- Graph ----
	Progress.EnterProgressFrame(1.0f, LOCTEXT("ProgressGraph", "Building the graph..."));
	FSolve Graph;
	Graph.Controller = Controller;

	URigVMNode* ForwardEvent = nullptr;
	for (URigVMNode* Node : Model->GetNodes())
	{
		const URigVMUnitNode* Unit = Cast<URigVMUnitNode>(Node);
		if (Unit && Unit->GetScriptStruct() == FRigUnit_BeginExecution::StaticStruct())
		{
			ForwardEvent = Node;
			Controller->SetNodePosition(Node, FVector2D(0.0, 0.0), false);
			break;
		}
	}
	if (!ForwardEvent)
	{
		ForwardEvent = Graph.Add(FRigUnit_BeginExecution::StaticStruct(), FVector2D(0.0, 0.0));
	}
	const FString Location = TEXT("Transform.Translation");
	const FString Rotation = TEXT("Transform.Rotation");
	const FString Result = TEXT("Result");

	// Construction Event: puts every null and control where it belongs on the mesh the rig is used with, from the mesh's own bones, so a rig
	// made for one character fits the others on its skeleton. A control that is lined up with the world keeps its rotation.
	{
		Graph.Begin(Graph.Add(FRigUnit_PrepareForExecution::StaticStruct(), FVector2D(0.0, -2400.0)), FVector2D(350.0, -2400.0));
		TArray<FRigElementKey> Items;
		TArray<FRigElementKey> PlacedOn;
		TArray<FString> Offsets;
		TArray<FString> Turns;
		for (const FLayout::FPlaced& Placed : Layout.Placed)
		{
			const FTransform& Bone = Bones[Placed.Bone].Global;
			Items.Add(Placed.Key);
			PlacedOn.Add(BoneKey(Placed.Bone));
			Offsets.Add(TransformText(Placed.Global.GetRelativeTransform(FTransform(Placed.bTurnsWithBone ? Bone.GetRotation() : FQuat::Identity, Bone.GetLocation()))));
			Turns.Add(Placed.bTurnsWithBone ? TEXT("1.000000") : TEXT("0.000000"));
		}
		Graph.Block(TEXT("Place the controls on the mesh's bones"), 2150.0, 1000.0);
		URigVMNode* Loop = Graph.ForEach(Items, Graph.At(0.0, 0.0));
		URigVMNode* On = Graph.Beside(Loop, FRigElementKey::StaticStruct(), TEXT("FRigElementKey"), Graph.At(300.0, 200.0), FSolve::KeysText(PlacedOn));
		URigVMNode* Offset = Graph.Beside(Loop, TBaseStructure<FTransform>::Get(), TEXT("FTransform"), Graph.At(300.0, 400.0), TEXT("(") + FString::Join(Offsets, TEXT(",")) + TEXT(")"));
		URigVMNode* Turn = Graph.Beside(Loop, nullptr, TEXT("float"), Graph.At(300.0, 600.0), TEXT("(") + FString::Join(Turns, TEXT(",")) + TEXT(")"));
		URigVMNode* Bone = Graph.Add(FRigUnit_GetTransform::StaticStruct(), Graph.At(600.0, 200.0));
		Graph.Link(On, TEXT("Element"), Bone, TEXT("Item"));
		Graph.Set(Bone, TEXT("Space"), TEXT("GlobalSpace"));
		Graph.Set(Bone, TEXT("bInitial"), TEXT("True"));
		URigVMNode* Turned = Graph.Add(FRigVMFunction_MathQuaternionSlerp::StaticStruct(), Graph.At(950.0, 450.0));
		Graph.Link(Bone, Rotation, Turned, TEXT("B"));
		Graph.Link(Turn, TEXT("Element"), Turned, TEXT("T"));
		URigVMNode* Place = Graph.Add(FRigVMFunction_MathTransformMul::StaticStruct(), Graph.At(1250.0, 300.0));
		Graph.Link(Offset, TEXT("Element"), Place, TEXT("A"));
		Graph.Link(Bone, Location, Place, TEXT("B.Translation"));
		Graph.Link(Turned, Result, Place, TEXT("B.Rotation"));
		URigVMNode* SetNode = Graph.Add(FRigUnit_SetTransform::StaticStruct(), Graph.At(1700.0, 0.0));
		Graph.Link(Loop, TEXT("Element"), SetNode, TEXT("Item"));
		Graph.Link(Place, Result, SetNode, TEXT("Value"));
		Graph.Set(SetNode, TEXT("Space"), TEXT("GlobalSpace"));
		Graph.Set(SetNode, TEXT("bInitial"), TEXT("True"));
		Graph.Then(SetNode);
	}

	// Backwards Solve: every control goes where its bone is. It never looks at the switches (a layered rig still has the last frame's values
	// in them here); what the Forward Solve needs for a switch's other position is left in the anchor nulls.
	{
		Graph.Begin(Graph.Add(FRigUnit_InverseExecution::StaticStruct(), FVector2D(0.0, -1100.0)), FVector2D(350.0, -1100.0));
		Graph.Follow(TEXT("Body, chest and neck controls from their bones"), Backward1);
		TArray<FFollow> ToAnchors;
		for (const FLimbRig& Parts : LimbRigs)
		{
			if (!Parts.Limb.bLeg)
			{
				Graph.MixedSpace(Parts.Space, BoneKey(Bones[Parts.Limb.A].Parent), BodyControl);
				ToAnchors.Add({ Parts.Anchor, Parts.Space });
			}
		}
		if (Head.IKSpace.IsValid())
		{
			Graph.MixedSpace(Head.IKSpace, ChestSpace, BodyControl);
		}
		Graph.Follow(TEXT("Anchors"), ToAnchors);
		Graph.Follow(TEXT("Head, limb and finger controls from their bones"), Backward2);
	}

	// Forward Solve: the FK controls pose the bones, then each IK corrects that pose by how far its controls were moved away from it. IK
	// controls that were not keyed sit exactly on the FK pose and change nothing, so as a layer the rig gives the animation back exactly.
	Graph.Begin(ForwardEvent, FVector2D(350.0, 0.0));
	Graph.Follow(TEXT("Root and pelvis"), ForwardBody);
	if (SpineIK.Chest.IsValid())
	{
		// The first spine bone starts at hips_ctrl and points at the next joint, so turning the hips leaves the back where it is.
		Graph.Block(TEXT("First spine bone: from the hips to the next joint"), 1500.0, 700.0);
		const FRigElementKey First = BoneKey(SpineBones[0]);
		const FRigElementKey Second = BoneKey(SpineBones[1]);
		URigVMNode* GetFirst = Graph.Get(First, Graph.At(0.0, 100.0));
		URigVMNode* GetSecond = Graph.Get(Second, Graph.At(0.0, 250.0));
		URigVMNode* Wanted = Graph.Project(Second, SpineControls[0], Graph.At(0.0, 400.0));
		URigVMNode* Now = Graph.Sub(Graph.At(350.0, 200.0), GetSecond, Location, GetFirst, Location);
		URigVMNode* Then = Graph.Sub(Graph.At(350.0, 400.0), Wanted, Location, GetFirst, Location);
		URigVMNode* Swing = Graph.Op(FRigVMFunction_MathQuaternionFromTwoVectors::StaticStruct(), Graph.At(600.0, 300.0), Now, Result, Then, Result);
		URigVMNode* Turned = Graph.Op(FRigVMFunction_MathQuaternionMul::StaticStruct(), Graph.At(850.0, 200.0), Swing, Result, GetFirst, Rotation);
		Graph.SetRotationOf(First, Graph.At(1150.0, 0.0), Turned, Result, nullptr, FString());
		Graph.Cursor.X += 1600.0;
	}
	Graph.Follow(TEXT("Spine FK"), ForwardSpine);
	if (SpineIK.Chest.IsValid())
	{
		TArray<FRigElementKey> Chain;
		TArray<double> Along;
		double Total = 0.0;
		for (int32 Index = 0; Index < SpineBones.Num(); ++Index)
		{
			Total += Index > 0 ? (At(SpineBones[Index]) - At(SpineBones[Index - 1])).Size() : 0.0;
			Chain.Add(BoneKey(SpineBones[Index]));
			Along.Add(Total);
		}
		for (double& Value : Along)
		{
			Value /= FMath::Max(Total, UE_KINDA_SMALL_NUMBER);
		}
		const FRigElementKey Top = Chain.Last();
		URigVMNode* Hips = Graph.Get(HipsControl, Graph.At(-100.0, 1900.0));
		URigVMNode* HipsRest = Graph.Get(SpineIK.HipsAnchor, Graph.At(-100.0, 2050.0));
		URigVMNode* HipsTangent = Graph.Get(SpineIK.HipsTangent, Graph.At(-100.0, 2200.0));
		URigVMNode* HipsTangentRest = Graph.Project(SpineIK.HipsTangent, SpineIK.HipsAnchor, Graph.At(-100.0, 2350.0));
		URigVMNode* ChestTangent = Graph.Get(SpineIK.ChestTangent, Graph.At(-100.0, 2500.0));
		URigVMNode* ChestTangentRest = Graph.Project(SpineIK.ChestTangent, Top, Graph.At(-100.0, 2650.0));
		URigVMNode* Chest = Graph.Get(SpineIK.Chest, Graph.At(-100.0, 2800.0));
		URigVMNode* ChestRest = Graph.Project(SpineIK.Chest, Top, Graph.At(-100.0, 2950.0));
		URigVMNode* HipsMoved = Graph.Sub(Graph.At(250.0, 1950.0), Hips, Location, HipsRest, Location);
		TArray<FSolve::FHandle> Handles;
		Handles.Add({ HipsMoved, [](double U) { return (1.0 - U) * (1.0 - U) * (1.0 - U); } });
		Handles.Add({ Graph.Sub(Graph.At(250.0, 2250.0), HipsTangent, Location, HipsTangentRest, Location), [](double U) { return 3.0 * U * (1.0 - U) * (1.0 - U); } });
		Handles.Add({ Graph.Sub(Graph.At(250.0, 2550.0), ChestTangent, Location, ChestTangentRest, Location), [](double U) { return 3.0 * U * U * (1.0 - U); } });
		Handles.Add({ Graph.Sub(Graph.At(250.0, 2850.0), Chest, Location, ChestRest, Location), [](double U) { return U * U * U; } });
		URigVMNode* RestInverse = Graph.Add(FRigVMFunction_MathQuaternionInverse::StaticStruct(), Graph.At(250.0, 3000.0));
		Graph.Link(ChestRest, Rotation, RestInverse, TEXT("Value"));
		URigVMNode* ChestTurn = Graph.Op(FRigVMFunction_MathQuaternionMul::StaticStruct(), Graph.At(450.0, 3000.0), Chest, Rotation, RestInverse, Result);
		Graph.Curve(TEXT("Spine IK"), Chain, Along, Handles, HipsMoved, ChestTurn, SpineIK.Stretch, Graph.SwitchWeight(SpineIK.Switch, Graph.At(0.0, 200.0)));
	}
	Graph.Follow(TEXT("Clavicles and neck"), ForwardChest);
	for (const FLimbRig& Parts : LimbRigs)
	{
		if (!Parts.Limb.bLeg)
		{
			Graph.MixedSpace(Parts.Space, BoneKey(Bones[Parts.Limb.A].Parent), BodyControl, Parts.Local, Parts.Anchor);
		}
	}
	if (Head.Control.IsValid())
	{
		// "local" on: the head goes with the neck. Off: it goes with the body, starting from where the animation has it.
		const FRigElementKey Neck = BoneKey(Bones[Body.Head].Parent);
		Graph.Block(Head.Space.Name.ToString(), 1300.0, 700.0);
		URigVMNode* OnNeck = Graph.Project(Head.Space, Neck, Graph.At(0.0, 100.0));
		URigVMNode* OnBody = Graph.Get(Head.Anchor, Graph.At(0.0, 300.0));
		URigVMNode* Mix = Graph.Slerp(Graph.At(620.0, 300.0), OnBody, Rotation, OnNeck, Rotation);
		Graph.Link(Graph.SwitchWeight(Head.Local, Graph.At(200.0, 500.0)), Result, Mix, TEXT("T"));
		URigVMNode* SetSpace = Graph.SetTransformOf(Head.Space, Graph.At(900.0, 0.0), nullptr, FString());
		Graph.Link(OnNeck, Location, SetSpace, TEXT("Value.Translation"));
		Graph.Link(OnNeck, TEXT("Transform.Scale3D"), SetSpace, TEXT("Value.Scale3D"));
		Graph.Link(Mix, Result, SetSpace, TEXT("Value.Rotation"));
		Graph.Cursor.X += 1400.0;
	}
	if (Head.IKSpace.IsValid())
	{
		Graph.MixedSpace(Head.IKSpace, ChestSpace, BodyControl);
	}
	Graph.Follow(TEXT("Head, arm and leg FK"), ForwardLimbs);
	if (Head.IKControl.IsValid())
	{
		TArray<FRigElementKey> Chain;
		TArray<double> Along;
		double Total = 0.0;
		TArray<int32> Joints = Body.Neck;
		Joints.Add(Body.Head);
		for (int32 Index = 0; Index < Joints.Num(); ++Index)
		{
			Total += Index > 0 ? (At(Joints[Index]) - At(Joints[Index - 1])).Size() : 0.0;
			Chain.Add(BoneKey(Joints[Index]));
			Along.Add(Total);
		}
		for (double& Value : Along)
		{
			Value /= FMath::Max(Total, UE_KINDA_SMALL_NUMBER);
		}
		URigVMNode* Target = Graph.Get(Head.IKControl, Graph.At(-100.0, 1900.0));
		URigVMNode* TargetRest = Graph.Project(Head.IKControl, Chain.Last(), Graph.At(-100.0, 2050.0));
		URigVMNode* Mid = Graph.Get(Head.Mid, Graph.At(-100.0, 2200.0));
		URigVMNode* MidRest = Graph.Project(Head.Mid, Chain.Last(), Graph.At(-100.0, 2350.0));
		TArray<FSolve::FHandle> Handles;
		Handles.Add({ Graph.Sub(Graph.At(250.0, 2250.0), Mid, Location, MidRest, Location), [](double U) { return 2.0 * U * (1.0 - U); } });
		Handles.Add({ Graph.Sub(Graph.At(250.0, 1950.0), Target, Location, TargetRest, Location), [](double U) { return U * U; } });
		URigVMNode* RestInverse = Graph.Add(FRigVMFunction_MathQuaternionInverse::StaticStruct(), Graph.At(250.0, 2100.0));
		Graph.Link(TargetRest, Rotation, RestInverse, TEXT("Value"));
		URigVMNode* Turn = Graph.Op(FRigVMFunction_MathQuaternionMul::StaticStruct(), Graph.At(450.0, 2100.0), Target, Rotation, RestInverse, Result);
		Graph.Curve(TEXT("Neck IK"), Chain, Along, Handles, nullptr, Turn, Head.Stretch, Graph.SwitchWeight(Head.Switch, Graph.At(0.0, 200.0)));
	}
	for (const FLimbRig& Parts : LimbRigs)
	{
		AddFootRoll(Graph, Parts);
		AddLimbIK(Graph, Parts, Bones);
	}
	Graph.Follow(TEXT("Fingers, toes and the other bones"), ForwardExtras);

	// Which controls show: a limb's FK or IK ones by its switch, and none at all with ShowBodyControls off.
	{
		Graph.Block(TEXT("Control visibility"), 800.0 + (LimbRigs.Num() + 2) * 1300.0, 700.0);
		URigVMNode* ShowAll = Graph.Switch(ShowSwitch, Graph.At(0.0, 450.0));
		TArray<FRigElementKey> Always = AlwaysShown;
		const auto ShowByMode = [&Graph, ShowAll, &Result](FName Switch, const TArray<FRigElementKey>& FK, const TArray<FRigElementKey>& IK)
		{
			URigVMNode* Mode = Graph.Switch(Switch, Graph.At(0.0, 250.0));
			URigVMNode* Not = Graph.Add(FRigVMFunction_MathBoolNot::StaticStruct(), Graph.At(250.0, 350.0));
			Graph.Link(Mode, TEXT("BoolValue"), Not, TEXT("Value"));
			URigVMNode* ShowFK = Graph.Op(FRigVMFunction_MathBoolAnd::StaticStruct(), Graph.At(450.0, 350.0), Not, Result, ShowAll, TEXT("BoolValue"));
			URigVMNode* ShowIK = Graph.Op(FRigVMFunction_MathBoolAnd::StaticStruct(), Graph.At(450.0, 250.0), Mode, TEXT("BoolValue"), ShowAll, TEXT("BoolValue"));
			Graph.Show(FK, ShowFK, Result);
			Graph.Show(IK, ShowIK, Result);
		};
		if (SpineIK.Chest.IsValid())
		{
			ShowByMode(SpineIK.Switch, SpineControls, { SpineIK.HipsTangent, SpineIK.Chest, SpineIK.ChestTangent });
		}
		else
		{
			Always.Append(SpineControls);
		}
		if (Head.IKControl.IsValid())
		{
			ShowByMode(Head.Switch, Head.FKControls, { Head.IKControl });
		}
		else
		{
			Always.Append(Head.FKControls);
		}
		for (const FLimbRig& Parts : LimbRigs)
		{
			ShowByMode(Parts.Switch, Parts.FKControls, Parts.IKControls);
		}
		Always.RemoveAll([&GlobalControl](const FRigElementKey& Key) { return Key == GlobalControl; }); // ShowBodyControls is on it
		Graph.Show(Always, ShowAll, TEXT("BoolValue"));
	}

	// The anchors go back to their initial place for rigs that are not layered, where the Backwards Solve only runs while baking.
	if (!Anchors.IsEmpty())
	{
		Graph.Cursor.X += 200.0;
		Graph.Block(TEXT("Reset the anchors"), 1100.0, 450.0);
		URigVMNode* Loop = Graph.ForEach(Anchors, Graph.At(0.0, 0.0));
		URigVMNode* Initial = Graph.Add(FRigUnit_GetTransform::StaticStruct(), Graph.At(300.0, 150.0));
		Graph.Link(Loop, TEXT("Element"), Initial, TEXT("Item"));
		Graph.Set(Initial, TEXT("Space"), TEXT("LocalSpace"));
		Graph.Set(Initial, TEXT("bInitial"), TEXT("True"));
		URigVMNode* Reset = Graph.Add(FRigUnit_SetTransform::StaticStruct(), Graph.At(700.0, 0.0));
		Graph.Link(Loop, TEXT("Element"), Reset, TEXT("Item"));
		Graph.Link(Initial, TEXT("Transform"), Reset, TEXT("Value"));
		Graph.Set(Reset, TEXT("Space"), TEXT("LocalSpace"));
		Graph.Then(Reset);
		Graph.EndLoop(Loop);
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
			if (OutReport.bReplaced)
			{
				AnimBenchControlGroups::UpdateForRebuiltRig(*Groups, Controls);
			}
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
