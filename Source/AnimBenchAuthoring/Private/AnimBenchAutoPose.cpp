// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

// Auto Pose (issue #32, item 5). The hands and feet are placed (by an IK control, or a target from Python or an agent) and the rest of
// the body follows: the hips, spine, clavicles, neck and head move so the hands reach, the weight stays over the feet and the head
// looks where it should. No model is involved: a small solver works on the character's own rig.
//
//   1. Which controls do what: each transform control is moved a little and the skeleton is watched (the rig's forward solve is run on
//      its hierarchy directly). A control that moves the pelvis and the chest but not the feet carries the hips; one that turns the
//      chest but not the pelvis is part of the spine; and so on. So it works on any rig, whatever its controls are called.
//   2. The smallest change of those controls that puts the hands and feet where they should be, keeps the centre of mass over the feet
//      on the ground and the head level (or looking at the reach): damped least squares, each control's turn weighed by how stiff that
//      part of the body is, so a bend is spread over the spine and the hips do their share.
//   3. The result is keyed at the playhead on the "Auto-pose" layer, held at no change on the key poses before and after it, so only
//      this pose changes. Turn the layer off to compare, delete it to reject.
//
// Auto Pose After Dragging runs the same thing when a drag of a hand or foot IK control ends in the viewport.

#include "AnimBenchToolkit.h"
#include "AnimBenchEditorDialogs.h"
#include "AnimBenchEditorLibrary.h"
#include "AnimBenchLog.h"
#include "AnimBenchSequence.h"
#include "AnimBenchViewAids.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "ControlRig.h"
#include "Editor.h"
#include "HAL/PlatformTime.h"
#include "ISequencer.h"
#include "MovieScene.h"
#include "Rigs/RigHierarchy.h"
#include "ScopedTransaction.h"
#include "Sequencer/MovieSceneControlRigParameterSection.h"
#include "Sequencer/MovieSceneControlRigParameterTrack.h"
#include "TimerManager.h"
#include "Units/Execution/RigUnit_BeginExecution.h"

#define LOCTEXT_NAMESPACE "AnimBenchAutoPose"

namespace AnimBenchToolkitPrivate
{
	/** The section's channels that hold a control's keys (AnimBenchToolkit.cpp). */
	TArray<FMovieSceneChannel*> GetControlChannels(UMovieSceneControlRigParameterSection& Section, const FRigControlElement& Control);
}

namespace AnimBenchAutoPosePrivate
{
	const TCHAR* LayerName = TEXT("Auto-pose");

	/** The bones the solver watches. */
	enum ELandmark : int32
	{
		Root, Pelvis, Chest, Head,
		ShoulderL, ShoulderR, ElbowL, ElbowR, HandL, HandR,
		HipL, HipR, KneeL, KneeR, FootL, FootR, ToeL, ToeR,
		NumLandmarks
	};

	int32 Shoulder(int32 Side) { return ShoulderL + Side; }
	int32 Elbow(int32 Side) { return ElbowL + Side; }
	int32 Hand(int32 Side) { return HandL + Side; }
	int32 Hip(int32 Side) { return HipL + Side; }
	int32 Knee(int32 Side) { return KneeL + Side; }
	int32 Foot(int32 Side) { return FootL + Side; }
	int32 Toe(int32 Side) { return ToeL + Side; }
	uint32 Bit(int32 Landmark) { return 1u << Landmark; }
	/** One side's arm (shoulder, elbow, hand) or leg (knee, foot, toes; not the hip, which goes with the pelvis). */
	uint32 ArmBits(int32 Side) { return Bit(Shoulder(Side)) | Bit(Elbow(Side)) | Bit(Hand(Side)); }
	uint32 LegBits(int32 Side) { return Bit(Knee(Side)) | Bit(Foot(Side)) | Bit(Toe(Side)); }

	/** Lower case, letters and digits only, after any namespace ("mixamorig:LeftArm" -> "leftarm"). */
	FString Normalized(const FName& Name)
	{
		FString Text = Name.ToString();
		int32 Colon = INDEX_NONE;
		if (Text.FindLastChar(TEXT(':'), Colon))
		{
			Text.RightChopInline(Colon + 1);
		}
		FString Out;
		for (const TCHAR Char : Text)
		{
			if (FChar::IsAlnum(Char))
			{
				Out.AppendChar(FChar::ToLower(Char));
			}
		}
		return Out;
	}

	/** The landmarks' bones (hierarchy indices), found from bone names the way the agent tools' body.py does. */
	bool FindLandmarks(URigHierarchy& Hierarchy, TArray<int32>& OutBones)
	{
		OutBones.Init(INDEX_NONE, NumLandmarks);
		TMap<FString, int32> ByName;
		Hierarchy.ForEach<FRigBoneElement>([&](FRigBoneElement* Bone) -> bool
		{
			ByName.FindOrAdd(Normalized(Bone->GetFName()), Bone->GetIndex());
			if (OutBones[Root] == INDEX_NONE && Hierarchy.GetFirstParent(Bone->GetIndex()) == INDEX_NONE)
			{
				OutBones[Root] = Bone->GetIndex();
			}
			return true;
		});
		const auto Single = [&](int32 Landmark, std::initializer_list<const TCHAR*> Candidates)
		{
			for (const TCHAR* Candidate : Candidates)
			{
				if (const int32* Found = ByName.Find(Candidate))
				{
					OutBones[Landmark] = *Found;
					return;
				}
			}
		};
		const auto Sided = [&](int32 Left, std::initializer_list<const TCHAR*> Candidates)
		{
			static const TCHAR* Tokens[2][2] = { { TEXT("l"), TEXT("left") }, { TEXT("r"), TEXT("right") } };
			for (int32 Side = 0; Side < 2; ++Side)
			{
				for (const TCHAR* Candidate : Candidates)
				{
					for (const TCHAR* Token : Tokens[Side])
					{
						const int32* Found = ByName.Find(FString(Candidate) + Token);
						Found = Found ? Found : ByName.Find(FString(Token) + Candidate);
						if (Found)
						{
							OutBones[Left + Side] = *Found;
							break;
						}
					}
					if (OutBones[Left + Side] != INDEX_NONE)
					{
						break;
					}
				}
			}
		};
		Single(Pelvis, { TEXT("pelvis"), TEXT("hips"), TEXT("hip") });
		Single(Chest, { TEXT("spine05"), TEXT("spine04"), TEXT("spine03"), TEXT("chest"), TEXT("upperchest"), TEXT("spine2") });
		Single(Head, { TEXT("head") });
		Sided(ShoulderL, { TEXT("upperarm"), TEXT("arm") });
		Sided(ElbowL, { TEXT("lowerarm"), TEXT("forearm") });
		Sided(HandL, { TEXT("hand") });
		Sided(HipL, { TEXT("thigh"), TEXT("upleg"), TEXT("upperleg") });
		Sided(KneeL, { TEXT("calf"), TEXT("lowerleg"), TEXT("shin"), TEXT("leg") });
		Sided(FootL, { TEXT("foot") });
		Sided(ToeL, { TEXT("ball"), TEXT("toebase"), TEXT("toe") });
		// The body needs at least its hips, chest and feet.
		return OutBones[Pelvis] != INDEX_NONE && OutBones[Chest] != INDEX_NONE && OutBones[FootL] != INDEX_NONE && OutBones[FootR] != INDEX_NONE;
	}

	FQuat RotationFromVector(const FVector& Vector)
	{
		const double Angle = Vector.Size();
		return Angle > UE_DOUBLE_SMALL_NUMBER ? FQuat(Vector / Angle, Angle) : FQuat::Identity;
	}

	enum class EDofKind : uint8
	{
		Hips,     // moves the pelvis and everything above it: turns and moves
		Pelvis,   // tilts the pelvis alone
		Spine,    // turns the chest, not the pelvis
		Neck,     // turns the head, not the chest
		Clavicle, // moves a shoulder
		Arm,      // FK arm: moves a hand, not its shoulder (only when that hand has a target)
		Leg       // FK leg: moves a foot (only when the foot has no IK control)
	};

	/** A control the solver may turn (and, for the hips, move). */
	struct FDof
	{
		int32 Control = INDEX_NONE;
		FName Name;
		int32 Depth = 0;
		EDofKind Kind = EDofKind::Spine;
		int32 Side = INDEX_NONE;
		bool bMoves = false;
		/** Where its values start in the solver's vector: 3 for the turn, then 3 for the move. */
		int32 First = 0;
		/** How much a turn of one radian costs, in centimetres of missed reach; the same for a move of one centimetre. */
		double TurnCost = 10.0;
		double MoveCost = 0.3;
		/** Turns beyond this (radians) cost a lot more. */
		double TurnLimit = 0.6;
	};

	/** The solver. It works on the rig's hierarchy directly and puts it back as it was (BasePose) whenever it is done with a try. */
	class FSolver
	{
	public:
		FSolver(UControlRig& InRig, const FAnimBenchAutoPoseSettings& InSettings) : Rig(InRig), Hierarchy(*InRig.GetHierarchy()), Settings(InSettings) {}

		/**
		 * Finds the landmarks, the body's axes, what each of Candidates does, the targets. Keep are left out of what the solver changes.
		 * False with OutError when the body cannot be posed.
		 */
		bool Prepare(const TArray<FName>& Candidates, const TArray<FName>& Keep, FText& OutError);
		/** Searches for the pose. Returns the number of tries the rig was run. */
		int32 Solve();
		/** What the rig gives the moved controls at the solution (CaptureRigOutput's spaces are taken by the caller), and puts the base pose back. */
		void ApplySolution() { Apply(X); }
		void Restore() { Hierarchy.SetPose(BasePose); }
		/** The controls that changed (enough to key). */
		TArray<FName> GetMovedControls() const;
		/** Each part with somewhere to be, and how far it is from there with the hierarchy as it is now. */
		void MeasureMisses(TArray<FName>& OutParts, TArray<float>& OutMisses);
		/** How far the centre of mass is outside the support, as the hierarchy is now (-1 with no support). */
		double MeasureOffBalance();
		bool HasAnythingToDo() const { return !Dofs.IsEmpty(); }
		/** Prepare fails with an empty error unless one of the kept controls carries a hand or a foot. */
		bool bOnlyForKeptEffector = false;
		int32 NumDofs() const { return Dofs.Num(); }
		FString DescribeDofs() const;

	private:
		void RunForwardSolve();
		void ReadLandmarks(TArray<FTransform>& Out) const;
		/** The base pose with one control turned and moved (in the rig's space, about its own pivot), run through the forward solve. */
		void ApplyOne(int32 Control, const FQuat& Turn, const FVector& Move);
		/** The base pose with every DOF changed by Values, run through the forward solve. */
		void Apply(const TArray<double>& Values);
		void Residuals(const TArray<FTransform>& Landmarks, const TArray<double>& Values, TArray<double>& Out) const;
		double Evaluate(const TArray<double>& Values, TArray<double>& OutResiduals);
		FVector CenterOfMass(const TArray<FTransform>& Landmarks) const;
		/** The vector from the centre of mass (seen from above) to the nearest point of the support; zero inside it. */
		FVector2D OutsideSupport(const FVector& Com) const;

		UControlRig& Rig;
		URigHierarchy& Hierarchy;
		const FAnimBenchAutoPoseSettings& Settings;
		FRigPose BasePose;
		TArray<int32> Bones;
		TArray<FTransform> BaseLandmarks;
		FVector Up = FVector::UpVector;
		FVector Forward = FVector(0.0, 1.0, 0.0);
		FVector Left = FVector(1.0, 0.0, 0.0);
		double ArmLength[2] = { 0.0, 0.0 };

		TArray<FDof> Dofs;
		TArray<double> X;
		int32 NumValues = 0;
		int32 Runs = 0;

		// What should be where.
		bool bHandTarget[2] = { false, false };
		FVector HandTarget[2];
		bool bFootTarget[2] = { false, false };
		FVector FootTarget[2];
		bool bToeTarget[2] = { false, false };
		FVector ToeTarget[2];
		/** The IK control that carries a hand or foot (it stays where it is: the solver never moves it), or INDEX_NONE. */
		int32 HandEffector[2] = { INDEX_NONE, INDEX_NONE };
		int32 FootEffector[2] = { INDEX_NONE, INDEX_NONE };
		/**
		 * An FK leg (no IK control carries the foot): its foot keeps its turn (the foot and toe points leave it free to roll about the
		 * line between them) and its knee stays in the leg's plane (the hip and ankle leave it free to swing about the line between them).
		 */
		bool bFKLeg[2] = { false, false };
		FQuat FootRotation0[2];
		FVector LegNormal0[2];

		// Balance: the support seen from above (the feet on the ground), as a convex polygon.
		TArray<FVector2D> Support;

		// The head.
		enum class EHeadGoal : uint8 { None, Level, Look };
		EHeadGoal HeadGoal = EHeadGoal::None;
		FVector LookPoint = FVector::ZeroVector;
		FVector HeadForwardLocal = FVector::ForwardVector;
		FVector HeadUpLocal = FVector::UpVector;
		FVector HeadForward0 = FVector::ForwardVector;
		FVector HeadUp0 = FVector::UpVector;
	};

	void FSolver::RunForwardSolve()
	{
		if (Rig.SupportsEvent(FRigUnit_PreBeginExecution::EventName))
		{
			Rig.Execute(FRigUnit_PreBeginExecution::EventName);
		}
		Rig.Execute(FRigUnit_BeginExecution::EventName);
		if (Rig.SupportsEvent(FRigUnit_PostBeginExecution::EventName))
		{
			Rig.Execute(FRigUnit_PostBeginExecution::EventName);
		}
		++Runs;
	}

	void FSolver::ReadLandmarks(TArray<FTransform>& Out) const
	{
		Out.SetNum(NumLandmarks);
		for (int32 Index = 0; Index < NumLandmarks; ++Index)
		{
			Out[Index] = Bones[Index] != INDEX_NONE ? Hierarchy.GetGlobalTransform(Bones[Index]) : FTransform::Identity;
		}
	}

	void FSolver::ApplyOne(int32 Control, const FQuat& Turn, const FVector& Move)
	{
		Hierarchy.SetPose(BasePose);
		FTransform Global = Hierarchy.GetGlobalTransform(Control);
		Global.SetRotation((Turn * Global.GetRotation()).GetNormalized());
		Global.AddToTranslation(Move);
		Hierarchy.SetGlobalTransform(Control, Global, /*bAffectChildren*/ true);
		RunForwardSolve();
	}

	void FSolver::Apply(const TArray<double>& Values)
	{
		Hierarchy.SetPose(BasePose);
		// Parents first (Dofs is sorted by depth): a child's turn is about where its parent has put it.
		for (const FDof& Dof : Dofs)
		{
			FTransform Global = Hierarchy.GetGlobalTransform(Dof.Control);
			const FVector Turn(Values[Dof.First], Values[Dof.First + 1], Values[Dof.First + 2]);
			Global.SetRotation((RotationFromVector(Turn) * Global.GetRotation()).GetNormalized());
			if (Dof.bMoves)
			{
				Global.AddToTranslation(FVector(Values[Dof.First + 3], Values[Dof.First + 4], Values[Dof.First + 5]));
			}
			Hierarchy.SetGlobalTransform(Dof.Control, Global, /*bAffectChildren*/ true);
		}
		RunForwardSolve();
	}

	FVector FSolver::CenterOfMass(const TArray<FTransform>& L) const
	{
		// Rough shares of the body's mass: head 8 %, trunk 50 %, each arm 5 %, each leg 16 %.
		FVector Sum = L[Head].GetLocation() * 0.081 + (L[Pelvis].GetLocation() + L[Chest].GetLocation()) * (0.497 * 0.5);
		double Total = 0.081 + 0.497;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (Bones[Shoulder(Side)] != INDEX_NONE && Bones[Hand(Side)] != INDEX_NONE)
			{
				Sum += (L[Shoulder(Side)].GetLocation() + L[Hand(Side)].GetLocation()) * (0.05 * 0.5);
				Total += 0.05;
			}
			const FVector HipPoint = Bones[Hip(Side)] != INDEX_NONE ? L[Hip(Side)].GetLocation() : L[Pelvis].GetLocation();
			Sum += (HipPoint + L[Foot(Side)].GetLocation()) * (0.161 * 0.5);
			Total += 0.161;
		}
		return Sum / Total;
	}

	FVector2D FSolver::OutsideSupport(const FVector& Com) const
	{
		const FVector2D Point(FVector::DotProduct(Com, Forward), FVector::DotProduct(Com, Left));
		if (Support.IsEmpty())
		{
			return FVector2D::ZeroVector;
		}
		if (Support.Num() == 1)
		{
			return Support[0] - Point;
		}
		// Inside when on the inner side of every edge (counter-clockwise polygon); otherwise to the nearest point of its outline.
		bool bInside = Support.Num() >= 3;
		FVector2D Nearest = Support[0];
		double NearestDistance = UE_BIG_NUMBER;
		for (int32 Index = 0; Index < Support.Num(); ++Index)
		{
			const FVector2D A = Support[Index];
			const FVector2D B = Support[(Index + 1) % Support.Num()];
			const FVector2D Edge = B - A;
			if (FVector2D::CrossProduct(Edge, Point - A) < 0.0)
			{
				bInside = false;
			}
			const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, Edge) / FMath::Max(Edge.SizeSquared(), UE_SMALL_NUMBER), 0.0, 1.0);
			const FVector2D OnEdge = A + Edge * T;
			const double Distance = FVector2D::DistSquared(OnEdge, Point);
			if (Distance < NearestDistance)
			{
				NearestDistance = Distance;
				Nearest = OnEdge;
			}
		}
		return bInside ? FVector2D::ZeroVector : Nearest - Point;
	}

	void FSolver::Residuals(const TArray<FTransform>& L, const TArray<double>& Values, TArray<double>& Out) const
	{
		Out.Reset();
		const auto AddVector = [&Out](const FVector& Vector, double Weight)
		{
			Out.Add(Vector.X * Weight);
			Out.Add(Vector.Y * Weight);
			Out.Add(Vector.Z * Weight);
		};

		// Hands and feet where they should be (centimetres). Feet count more: a foot that slides is worse than a hand that misses.
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (bHandTarget[Side])
			{
				AddVector(L[Hand(Side)].GetLocation() - HandTarget[Side], 1.0);
				// Reaching with a straight arm is the last resort: the body comes closer once the target is past 95 % of the arm.
				if (Bones[Shoulder(Side)] != INDEX_NONE && ArmLength[Side] > 1.0)
				{
					const double Reach = FVector::Dist(HandTarget[Side], L[Shoulder(Side)].GetLocation()) / ArmLength[Side];
					Out.Add(40.0 * FMath::Max(0.0, Reach - 0.95));
				}
			}
			if (bFootTarget[Side])
			{
				AddVector(L[Foot(Side)].GetLocation() - FootTarget[Side], 3.0);
			}
			if (bToeTarget[Side])
			{
				AddVector(L[Toe(Side)].GetLocation() - ToeTarget[Side], 3.0);
			}
			if (bFKLeg[Side])
			{
				const FQuat FootRotation = L[Foot(Side)].GetRotation();
				AddVector(FootRotation.GetAxisX() - FootRotation0[Side].GetAxisX(), 20.0);
				AddVector(FootRotation.GetAxisZ() - FootRotation0[Side].GetAxisZ(), 20.0);
				if (!LegNormal0[Side].IsZero())
				{
					const FVector HipPoint = L[Hip(Side)].GetLocation();
					const FVector Normal = FVector::CrossProduct(L[Knee(Side)].GetLocation() - HipPoint, L[Foot(Side)].GetLocation() - HipPoint).GetSafeNormal();
					AddVector(Normal - LegNormal0[Side], 15.0);
				}
			}
		}

		// The weight over the feet on the ground.
		if (Settings.bKeepBalance && !Support.IsEmpty())
		{
			const FVector2D Outside = OutsideSupport(CenterOfMass(L));
			Out.Add(Outside.X * 0.8);
			Out.Add(Outside.Y * 0.8);
		}

		// The head: level, or looking at something.
		if (HeadGoal != EHeadGoal::None && Bones[Head] != INDEX_NONE)
		{
			const FQuat HeadRotation = L[Head].GetRotation();
			const FVector HeadForward = HeadRotation.RotateVector(HeadForwardLocal);
			const FVector HeadUp = HeadRotation.RotateVector(HeadUpLocal);
			if (HeadGoal == EHeadGoal::Level)
			{
				AddVector(HeadForward - HeadForward0, 12.0);
				AddVector(HeadUp - HeadUp0, 12.0);
			}
			else
			{
				const FVector ToPoint = (LookPoint - L[Head].GetLocation()).GetSafeNormal();
				AddVector(HeadForward - ToPoint, 9.0);
				// No roll: the head's side axis stays level.
				Out.Add(FVector::DotProduct(FVector::CrossProduct(HeadForward, HeadUp), Up) * 12.0);
			}
		}

		// Every change costs, so the body moves no more than it has to, spread over the joints that can share it.
		for (const FDof& Dof : Dofs)
		{
			const FVector Turn(Values[Dof.First], Values[Dof.First + 1], Values[Dof.First + 2]);
			AddVector(Turn, Dof.TurnCost);
			Out.Add(60.0 * FMath::Max(0.0, Turn.Size() - Dof.TurnLimit));
			if (Dof.bMoves)
			{
				AddVector(FVector(Values[Dof.First + 3], Values[Dof.First + 4], Values[Dof.First + 5]), Dof.MoveCost);
			}
		}
	}

	double FSolver::Evaluate(const TArray<double>& Values, TArray<double>& OutResiduals)
	{
		Apply(Values);
		TArray<FTransform> Landmarks;
		ReadLandmarks(Landmarks);
		Residuals(Landmarks, Values, OutResiduals);
		double Cost = 0.0;
		for (const double Value : OutResiduals)
		{
			Cost += Value * Value;
		}
		return Cost;
	}

	bool FSolver::Prepare(const TArray<FName>& Candidates, const TArray<FName>& Keep, FText& OutError)
	{
		if (!FindLandmarks(Hierarchy, Bones))
		{
			OutError = LOCTEXT("NoBody", "Auto Pose could not find the character's pelvis, chest and feet among its bones.");
			return false;
		}
		BasePose = Hierarchy.GetPose(false, ERigElementType::All, FRigElementKeyCollection());
		ReadLandmarks(BaseLandmarks);

		// The body's axes, from the reference pose: left from the hips (or shoulders), forward from the feet to the toes.
		const auto RestLocation = [this](int32 Landmark) { return Hierarchy.GetInitialGlobalTransform(Bones[Landmark]).GetLocation(); };
		const auto Horizontal = [this](const FVector& Vector) { return (Vector - Up * FVector::DotProduct(Vector, Up)).GetSafeNormal(); };
		FVector RestLeft = FVector::ZeroVector;
		if (Bones[HipL] != INDEX_NONE && Bones[HipR] != INDEX_NONE)
		{
			RestLeft = Horizontal(RestLocation(HipL) - RestLocation(HipR));
		}
		if (RestLeft.IsNearlyZero() && Bones[ShoulderL] != INDEX_NONE && Bones[ShoulderR] != INDEX_NONE)
		{
			RestLeft = Horizontal(RestLocation(ShoulderL) - RestLocation(ShoulderR));
		}
		if (RestLeft.IsNearlyZero())
		{
			RestLeft = Horizontal(RestLocation(FootL) - RestLocation(FootR));
		}
		FVector RestForward = FVector::ZeroVector;
		if (Bones[ToeL] != INDEX_NONE && Bones[ToeR] != INDEX_NONE)
		{
			RestForward = Horizontal(RestLocation(ToeL) - RestLocation(FootL) + RestLocation(ToeR) - RestLocation(FootR));
		}
		if (RestForward.IsNearlyZero())
		{
			RestForward = FVector::CrossProduct(Up, RestLeft).GetSafeNormal();
		}
		if (RestForward.IsNearlyZero())
		{
			RestForward = FVector(0.0, 1.0, 0.0);
		}
		Forward = RestForward;
		Left = (RestLeft - Forward * FVector::DotProduct(RestLeft, Forward)).GetSafeNormal();
		if (Left.IsNearlyZero())
		{
			Left = FVector::CrossProduct(Forward, Up);
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (Bones[Shoulder(Side)] != INDEX_NONE && Bones[Elbow(Side)] != INDEX_NONE && Bones[Hand(Side)] != INDEX_NONE)
			{
				ArmLength[Side] = FVector::Dist(RestLocation(Shoulder(Side)), RestLocation(Elbow(Side))) + FVector::Dist(RestLocation(Elbow(Side)), RestLocation(Hand(Side)));
			}
		}
		if (Bones[Head] != INDEX_NONE)
		{
			const FQuat RestHead = Hierarchy.GetInitialGlobalTransform(Bones[Head]).GetRotation();
			HeadForwardLocal = RestHead.UnrotateVector(Forward);
			HeadUpLocal = RestHead.UnrotateVector(Up);
			HeadForward0 = BaseLandmarks[Head].GetRotation().RotateVector(HeadForwardLocal);
			HeadUp0 = BaseLandmarks[Head].GetRotation().RotateVector(HeadUpLocal);
		}

		// What each control does: turned a little, and moved a little, which landmarks follow.
		struct FEffect
		{
			int32 Control = INDEX_NONE;
			FName Name;
			uint32 Turned = 0;
			uint32 Moved = 0;
			double Gain[NumLandmarks] = {};
			/** When moved: how much each side's upper arm and thigh changed length (an IK limb keeps its bones' lengths). */
			double ArmStretch[2] = {};
			double LegStretch[2] = {};
		};
		const FQuat TestTurn(FVector(0.3, 0.5, 0.81).GetSafeNormal(), FMath::DegreesToRadians(6.0));
		// Downward: straight IK legs cannot reach higher, so a move up would drag the feet with the hips.
		const FVector TestMove = FVector(0.48, 0.6, -0.64).GetSafeNormal() * 3.0;
		const auto Changed = [this](const TArray<FTransform>& Now, uint32& OutMask, double* OutGain)
		{
			OutMask = 0;
			for (int32 Landmark = 0; Landmark < NumLandmarks; ++Landmark)
			{
				if (Bones[Landmark] == INDEX_NONE)
				{
					continue;
				}
				const double Distance = FVector::Dist(Now[Landmark].GetLocation(), BaseLandmarks[Landmark].GetLocation());
				// The pelvis, chest and head count when they turn too (the head control turns about the head bone itself).
				const bool bTurns = (Landmark == Pelvis || Landmark == Chest || Landmark == Head)
					&& Now[Landmark].GetRotation().AngularDistance(BaseLandmarks[Landmark].GetRotation()) > FMath::DegreesToRadians(1.0);
				if (OutGain)
				{
					OutGain[Landmark] = Distance;
				}
				if (Distance > 0.2 || bTurns)
				{
					OutMask |= Bit(Landmark);
				}
			}
		};
		const auto SegmentLength = [this](const TArray<FTransform>& Pose, int32 A, int32 B)
		{
			return Bones[A] != INDEX_NONE && Bones[B] != INDEX_NONE ? FVector::Dist(Pose[A].GetLocation(), Pose[B].GetLocation()) : 0.0;
		};
		TArray<FEffect> Effects;
		TArray<FTransform> Now;
		for (const FName& Name : Candidates)
		{
			const int32 Control = Hierarchy.GetIndex(FRigElementKey(Name, ERigElementType::Control));
			if (Control == INDEX_NONE)
			{
				continue;
			}
			FEffect& Effect = Effects.AddDefaulted_GetRef();
			Effect.Control = Control;
			Effect.Name = Name;
			ApplyOne(Control, TestTurn, FVector::ZeroVector);
			ReadLandmarks(Now);
			Changed(Now, Effect.Turned, nullptr);
			ApplyOne(Control, FQuat::Identity, TestMove);
			ReadLandmarks(Now);
			Changed(Now, Effect.Moved, Effect.Gain);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				Effect.ArmStretch[Side] = FMath::Abs(SegmentLength(Now, Shoulder(Side), Elbow(Side)) - SegmentLength(BaseLandmarks, Shoulder(Side), Elbow(Side)));
				Effect.LegStretch[Side] = FMath::Abs(SegmentLength(Now, Hip(Side), Knee(Side)) - SegmentLength(BaseLandmarks, Hip(Side), Knee(Side)));
			}
		}
		Restore();

		const auto Has = [](uint32 Mask, int32 Landmark) { return (Mask & Bit(Landmark)) != 0; };
		const uint32 FeetMask = Bit(FootL) | Bit(FootR) | Bit(ToeL) | Bit(ToeR);
		const auto Depth = [this](int32 Index)
		{
			int32 Count = 0;
			for (int32 Parent = Hierarchy.GetFirstParent(Index); Parent != INDEX_NONE && Count < 256; Parent = Hierarchy.GetFirstParent(Parent))
			{
				++Count;
			}
			return Count;
		};

		// The IK controls that carry a hand or a foot. Moving one moves that hand (or foot) and bends the limb: the elbow (or knee) moves
		// too, while the upper bone keeps its length and the shoulder (or hip) stays. An FK control moved instead takes its bone away
		// from the one above it (the elbow stays, or the upper arm stretches).
		const auto FindEffector = [&](int32 Side, bool bArm) -> int32
		{
			const int32 End = bArm ? Hand(Side) : Foot(Side);
			const int32 Middle = bArm ? Elbow(Side) : Knee(Side);
			const uint32 Allowed = bArm ? (Bit(Elbow(Side)) | Bit(Hand(Side))) : LegBits(Side);
			if (Bones[End] == INDEX_NONE || Bones[Middle] == INDEX_NONE)
			{
				return INDEX_NONE;
			}
			int32 Best = INDEX_NONE;
			double BestGain = 0.0;
			int32 BestDepth = 0;
			for (int32 Index = 0; Index < Effects.Num(); ++Index)
			{
				const FEffect& Effect = Effects[Index];
				const double Stretch = bArm ? Effect.ArmStretch[Side] : Effect.LegStretch[Side];
				if (!Has(Effect.Moved, End) || !Has(Effect.Moved, Middle) || (Effect.Moved & ~Allowed) != 0 || Stretch > 0.05)
				{
					continue;
				}
				const int32 EffectDepth = Depth(Effect.Control);
				if (Best == INDEX_NONE || Effect.Gain[End] > BestGain + 0.05 || (FMath::IsNearlyEqual(Effect.Gain[End], BestGain, 0.05) && EffectDepth < BestDepth))
				{
					Best = Index;
					BestGain = Effect.Gain[End];
					BestDepth = EffectDepth;
				}
			}
			return Best;
		};
		int32 HandCandidate[2], FootCandidate[2];
		for (int32 Side = 0; Side < 2; ++Side)
		{
			HandCandidate[Side] = FindEffector(Side, /*bArm*/ true);
			FootCandidate[Side] = FindEffector(Side, /*bArm*/ false);
		}

		const auto MovesNoRoot = [&](const FEffect& Effect) { return Bones[Root] == INDEX_NONE || !Has(Effect.Moved, Root) || Bones[Root] == Bones[Pelvis]; };

		// The hips: moving the control moves the pelvis and the chest (and the head), not the root bone; the one that carries the most.
		// With IK feet it must leave the feet alone (a control that carries the legs too, such as CR_Mannequin_Body's body_offset_ctrl,
		// would drag them); with FK legs the legs are turned to keep the feet where they are.
		int32 HipsIndex = INDEX_NONE;
		{
			int32 BestCount = 0;
			int32 BestDepth = 0;
			for (int32 Index = 0; Index < Effects.Num(); ++Index)
			{
				const FEffect& Effect = Effects[Index];
				if (!Has(Effect.Moved, Pelvis) || !Has(Effect.Moved, Chest) || !MovesNoRoot(Effect))
				{
					continue;
				}
				bool bDragsAnIKFoot = false;
				for (int32 Side = 0; Side < 2; ++Side)
				{
					bDragsAnIKFoot |= FootCandidate[Side] != INDEX_NONE && Has(Effect.Moved, Foot(Side));
				}
				if (bDragsAnIKFoot)
				{
					continue;
				}
				const int32 Count = FPlatformMath::CountBits(Effect.Moved);
				const int32 EffectDepth = Depth(Effect.Control);
				if (HipsIndex == INDEX_NONE || Count > BestCount || (Count == BestCount && EffectDepth < BestDepth))
				{
					HipsIndex = Index;
					BestCount = Count;
					BestDepth = EffectDepth;
				}
			}
		}

		// The targets: given ones first, then the IK controls, then (feet on FK) where the feet are now.
		for (int32 Side = 0; Side < 2; ++Side)
		{
			HandEffector[Side] = HandCandidate[Side] != INDEX_NONE ? Effects[HandCandidate[Side]].Control : INDEX_NONE;
			FootEffector[Side] = FootCandidate[Side] != INDEX_NONE ? Effects[FootCandidate[Side]].Control : INDEX_NONE;
			if (HandEffector[Side] != INDEX_NONE)
			{
				bHandTarget[Side] = true;
				HandTarget[Side] = Hierarchy.GetGlobalTransform(HandEffector[Side]).GetLocation();
			}
			bFootTarget[Side] = true;
			FootTarget[Side] = FootEffector[Side] != INDEX_NONE ? Hierarchy.GetGlobalTransform(FootEffector[Side]).GetLocation() : BaseLandmarks[Foot(Side)].GetLocation();
			// An FK foot also keeps its toes where they are, so it stays flat.
			if (FootEffector[Side] == INDEX_NONE && Bones[Toe(Side)] != INDEX_NONE)
			{
				bToeTarget[Side] = true;
				ToeTarget[Side] = BaseLandmarks[Toe(Side)].GetLocation();
			}
			if (FootEffector[Side] == INDEX_NONE && Bones[Hip(Side)] != INDEX_NONE && Bones[Knee(Side)] != INDEX_NONE)
			{
				bFKLeg[Side] = true;
				FootRotation0[Side] = BaseLandmarks[Foot(Side)].GetRotation();
				const FVector HipPoint = BaseLandmarks[Hip(Side)].GetLocation();
				const FVector Cross = FVector::CrossProduct(BaseLandmarks[Knee(Side)].GetLocation() - HipPoint, BaseLandmarks[Foot(Side)].GetLocation() - HipPoint);
				// A straight leg has no plane yet: then only the foot's turn is kept.
				LegNormal0[Side] = Cross.Size() > 20.0 ? Cross.GetSafeNormal() : FVector::ZeroVector;
			}
		}
		if (bOnlyForKeptEffector)
		{
			bool bKeptEffector = false;
			for (int32 Side = 0; Side < 2; ++Side)
			{
				bKeptEffector |= HandCandidate[Side] != INDEX_NONE && Keep.Contains(Effects[HandCandidate[Side]].Name);
				bKeptEffector |= FootCandidate[Side] != INDEX_NONE && Keep.Contains(Effects[FootCandidate[Side]].Name);
			}
			if (!bKeptEffector)
			{
				OutError = FText::GetEmpty();
				return false;
			}
		}
		for (const FAnimBenchAutoPoseTarget& Target : Settings.Targets)
		{
			const FString Part = Target.Part.ToString().ToLower();
			const int32 Side = Part.EndsWith(TEXT("_r")) ? 1 : (Part.EndsWith(TEXT("_l")) ? 0 : INDEX_NONE);
			if (Side == INDEX_NONE || !(Part.StartsWith(TEXT("hand")) || Part.StartsWith(TEXT("foot"))))
			{
				OutError = FText::Format(LOCTEXT("BadPart", "{0} is not a part Auto Pose can place: use hand_l, hand_r, foot_l or foot_r."), FText::FromName(Target.Part));
				return false;
			}
			if (Part.StartsWith(TEXT("hand")))
			{
				if (Bones[Hand(Side)] == INDEX_NONE)
				{
					OutError = FText::Format(LOCTEXT("NoHand", "The character has no {0} bone Auto Pose could find."), FText::FromName(Target.Part));
					return false;
				}
				bHandTarget[Side] = true;
				HandTarget[Side] = Target.Location;
			}
			else
			{
				// A foot moved somewhere else keeps the turn it has: its toes move with it.
				const FVector Shift = Target.Location - FootTarget[Side];
				FootTarget[Side] = Target.Location;
				if (bToeTarget[Side])
				{
					ToeTarget[Side] += Shift;
				}
			}
		}

		// The support: the feet on the ground (no higher than 8 cm above the lowest), heel to toe, seen from above.
		{
			double Lowest = UE_BIG_NUMBER;
			for (int32 Side = 0; Side < 2; ++Side)
			{
				Lowest = FMath::Min(Lowest, FVector::DotProduct(FootTarget[Side], Up));
			}
			TArray<FVector2D> Points;
			for (int32 Side = 0; Side < 2; ++Side)
			{
				if (FVector::DotProduct(FootTarget[Side], Up) > Lowest + 8.0)
				{
					continue;
				}
				const FVector Ankle = FootTarget[Side];
				const FVector ToePoint = bToeTarget[Side] ? ToeTarget[Side]
					: (Bones[Toe(Side)] != INDEX_NONE ? Ankle + (BaseLandmarks[Toe(Side)].GetLocation() - BaseLandmarks[Foot(Side)].GetLocation()) : Ankle + Forward * 12.0);
				const FVector Heel = Ankle - (ToePoint - Ankle) * 0.35;
				for (const FVector& Point : { Heel, ToePoint })
				{
					Points.Add(FVector2D(FVector::DotProduct(Point, Forward), FVector::DotProduct(Point, Left)));
				}
			}
			// Convex hull (gift wrapping; four points at most), counter-clockwise.
			if (Points.Num() >= 3)
			{
				int32 Start = 0;
				for (int32 Index = 1; Index < Points.Num(); ++Index)
				{
					if (Points[Index].X < Points[Start].X || (Points[Index].X == Points[Start].X && Points[Index].Y < Points[Start].Y))
					{
						Start = Index;
					}
				}
				int32 Current = Start;
				do
				{
					Support.Add(Points[Current]);
					int32 Next = (Current + 1) % Points.Num();
					for (int32 Index = 0; Index < Points.Num(); ++Index)
					{
						if (FVector2D::CrossProduct(Points[Next] - Points[Current], Points[Index] - Points[Current]) < 0.0)
						{
							Next = Index;
						}
					}
					Current = Next;
				}
				while (Current != Start && Support.Num() <= Points.Num());
			}
			else
			{
				Support = Points;
			}
		}

		// The head's goal.
		switch (Settings.Head)
		{
			case EAnimBenchAutoPoseHead::KeepLevel:
				HeadGoal = EHeadGoal::Level;
				break;
			case EAnimBenchAutoPoseHead::LookAt:
				HeadGoal = EHeadGoal::Look;
				LookPoint = Settings.LookAt;
				break;
			case EAnimBenchAutoPoseHead::FollowReach:
			{
				// The hand that reaches furthest for its arm, when it reaches far.
				HeadGoal = EHeadGoal::Level;
				double Furthest = 0.85;
				for (int32 Side = 0; Side < 2; ++Side)
				{
					if (bHandTarget[Side] && ArmLength[Side] > 1.0 && Bones[Shoulder(Side)] != INDEX_NONE)
					{
						const double Reach = FVector::Dist(HandTarget[Side], BaseLandmarks[Shoulder(Side)].GetLocation()) / ArmLength[Side];
						if (Reach > Furthest)
						{
							Furthest = Reach;
							HeadGoal = EHeadGoal::Look;
							LookPoint = HandTarget[Side];
						}
					}
				}
				break;
			}
			default:
				HeadGoal = EHeadGoal::None;
				break;
		}

		// The controls the solver may change, by what they do.
		const FEffect* Hips = HipsIndex != INDEX_NONE ? &Effects[HipsIndex] : nullptr;
		const uint32 ArmsMask = ArmBits(0) | ArmBits(1);
		for (const FEffect& Effect : Effects)
		{
			// Kept controls stay; the IK controls are where the hands and feet should be, not something to change.
			if (Keep.Contains(Effect.Name) || Effect.Control == HandEffector[0] || Effect.Control == HandEffector[1]
				|| Effect.Control == FootEffector[0] || Effect.Control == FootEffector[1])
			{
				continue;
			}
			FDof Dof;
			Dof.Control = Effect.Control;
			Dof.Name = Effect.Name;
			Dof.Depth = Depth(Effect.Control);
			bool bUse = false;
			if (&Effect == Hips)
			{
				// The hips hinge readily (a person bends at the hips before curling the back).
				Dof.Kind = EDofKind::Hips;
				Dof.bMoves = true;
				Dof.TurnCost = 6.0;
				Dof.MoveCost = 0.3;
				Dof.TurnLimit = 1.2;
				bUse = true;
			}
			else if (!MovesNoRoot(Effect) || (Hips && Effect.Control == Hips->Control))
			{
				bUse = false;
			}
			else if (Has(Effect.Turned, Chest) && !Has(Effect.Turned, Pelvis))
			{
				Dof.Kind = EDofKind::Spine;
				Dof.TurnCost = 12.0;
				Dof.TurnLimit = 0.6;
				bUse = (Effect.Turned & FeetMask) == 0;
			}
			else if (Has(Effect.Turned, Pelvis) && !Has(Effect.Turned, Chest))
			{
				Dof.Kind = EDofKind::Pelvis;
				Dof.TurnCost = 10.0;
				Dof.TurnLimit = 0.5;
				bool bDragsAnIKFoot = false;
				for (int32 Side = 0; Side < 2; ++Side)
				{
					bDragsAnIKFoot |= FootEffector[Side] != INDEX_NONE && Has(Effect.Turned, Foot(Side));
				}
				bUse = !bDragsAnIKFoot;
			}
			else if (Has(Effect.Turned, Head) && !Has(Effect.Turned, Chest) && (Effect.Turned & ArmsMask) == 0)
			{
				Dof.Kind = EDofKind::Neck;
				Dof.TurnCost = 7.0;
				Dof.TurnLimit = 0.7;
				bUse = HeadGoal != EHeadGoal::None;
			}
			else
			{
				for (int32 Side = 0; Side < 2 && !bUse; ++Side)
				{
					const int32 Other = 1 - Side;
					const uint32 OtherSide = ArmBits(Other) | LegBits(Other);
					if ((Effect.Turned & (OtherSide | Bit(Pelvis) | Bit(Chest) | Bit(Head))) != 0)
					{
						continue;
					}
					if (Has(Effect.Turned, Shoulder(Side)) && bHandTarget[Side])
					{
						Dof.Kind = EDofKind::Clavicle;
						Dof.Side = Side;
						Dof.TurnCost = 22.0;
						Dof.TurnLimit = 0.45;
						bUse = true;
					}
					else if (Has(Effect.Turned, Hand(Side)) && !Has(Effect.Turned, Shoulder(Side)) && bHandTarget[Side] && HandEffector[Side] == INDEX_NONE)
					{
						Dof.Kind = EDofKind::Arm;
						Dof.Side = Side;
						Dof.TurnCost = 2.0;
						Dof.TurnLimit = 2.5;
						bUse = true;
					}
					else if ((Has(Effect.Turned, Foot(Side)) || Has(Effect.Turned, Toe(Side))) && FootEffector[Side] == INDEX_NONE)
					{
						Dof.Kind = EDofKind::Leg;
						Dof.Side = Side;
						Dof.TurnCost = 1.0;
						Dof.TurnLimit = 3.0;
						bUse = true;
					}
				}
			}
			if (bUse)
			{
				Dofs.Add(Dof);
			}
		}
		Dofs.StableSort([](const FDof& A, const FDof& B) { return A.Depth < B.Depth; });
		for (FDof& Dof : Dofs)
		{
			Dof.First = NumValues;
			NumValues += Dof.bMoves ? 6 : 3;
		}
		X.Init(0.0, NumValues);
		if (Dofs.IsEmpty())
		{
			OutError = LOCTEXT("NoDofs", "Auto Pose found no control that moves the hips, the spine or the head of this rig (or they are all kept).");
			return false;
		}
		return true;
	}

	/** Solves A x = b (A square, n by n) by Gaussian elimination with partial pivoting. False when A is singular. */
	bool SolveLinear(TArray<double> A, TArray<double> B, int32 N, TArray<double>& OutX)
	{
		for (int32 Column = 0; Column < N; ++Column)
		{
			int32 Pivot = Column;
			for (int32 Row = Column + 1; Row < N; ++Row)
			{
				if (FMath::Abs(A[Row * N + Column]) > FMath::Abs(A[Pivot * N + Column]))
				{
					Pivot = Row;
				}
			}
			if (FMath::Abs(A[Pivot * N + Column]) < 1e-14)
			{
				return false;
			}
			if (Pivot != Column)
			{
				for (int32 K = 0; K < N; ++K)
				{
					Swap(A[Pivot * N + K], A[Column * N + K]);
				}
				Swap(B[Pivot], B[Column]);
			}
			for (int32 Row = Column + 1; Row < N; ++Row)
			{
				const double Factor = A[Row * N + Column] / A[Column * N + Column];
				if (Factor == 0.0)
				{
					continue;
				}
				for (int32 K = Column; K < N; ++K)
				{
					A[Row * N + K] -= Factor * A[Column * N + K];
				}
				B[Row] -= Factor * B[Column];
			}
		}
		OutX.SetNumZeroed(N);
		for (int32 Row = N - 1; Row >= 0; --Row)
		{
			double Sum = B[Row];
			for (int32 K = Row + 1; K < N; ++K)
			{
				Sum -= A[Row * N + K] * OutX[K];
			}
			OutX[Row] = Sum / A[Row * N + Row];
		}
		return true;
	}

	int32 FSolver::Solve()
	{
		// Levenberg-Marquardt with a Jacobian by forward differences (the rig is the function).
		TArray<double> Residual, Trial;
		double Cost = Evaluate(X, Residual);
		const int32 N = NumValues;
		double Lambda = 1e-2;
		const double TurnStep = 2e-3;
		const double MoveStep = 0.05;
		for (int32 Iteration = 0; Iteration < 40 && Runs < 4000; ++Iteration)
		{
			const int32 M = Residual.Num();
			TArray<double> Jacobian;
			Jacobian.SetNumZeroed(M * N);
			for (const FDof& Dof : Dofs)
			{
				for (int32 K = 0; K < (Dof.bMoves ? 6 : 3); ++K)
				{
					const int32 Column = Dof.First + K;
					const double Step = K < 3 ? TurnStep : MoveStep;
					TArray<double> Values = X;
					Values[Column] += Step;
					Evaluate(Values, Trial);
					for (int32 Row = 0; Row < M && Row < Trial.Num(); ++Row)
					{
						Jacobian[Row * N + Column] = (Trial[Row] - Residual[Row]) / Step;
					}
				}
			}
			TArray<double> Normal, Gradient;
			Normal.SetNumZeroed(N * N);
			Gradient.SetNumZeroed(N);
			for (int32 Row = 0; Row < M; ++Row)
			{
				for (int32 I = 0; I < N; ++I)
				{
					const double Ji = Jacobian[Row * N + I];
					if (Ji == 0.0)
					{
						continue;
					}
					Gradient[I] += Ji * Residual[Row];
					for (int32 J = I; J < N; ++J)
					{
						Normal[I * N + J] += Ji * Jacobian[Row * N + J];
					}
				}
			}
			for (int32 I = 0; I < N; ++I)
			{
				for (int32 J = 0; J < I; ++J)
				{
					Normal[I * N + J] = Normal[J * N + I];
				}
			}

			bool bImproved = false;
			while (Lambda < 1e7)
			{
				TArray<double> Damped = Normal;
				TArray<double> Rhs;
				for (int32 I = 0; I < N; ++I)
				{
					Damped[I * N + I] += Lambda * FMath::Max(Normal[I * N + I], 1e-6);
					Rhs.Add(-Gradient[I]);
				}
				TArray<double> Step;
				if (!SolveLinear(Damped, Rhs, N, Step))
				{
					Lambda *= 4.0;
					continue;
				}
				TArray<double> Values = X;
				for (int32 I = 0; I < N; ++I)
				{
					Values[I] += Step[I];
				}
				TArray<double> NewResidual;
				const double NewCost = Evaluate(Values, NewResidual);
				if (NewCost < Cost)
				{
					const double Gain = Cost - NewCost;
					X = Values;
					Residual = NewResidual;
					Cost = NewCost;
					Lambda = FMath::Max(Lambda / 3.0, 1e-7);
					bImproved = Gain > 1e-4 * FMath::Max(Cost, 1.0);
					break;
				}
				Lambda *= 4.0;
			}
			if (!bImproved)
			{
				break;
			}
		}
		Restore();
		return Runs;
	}

	TArray<FName> FSolver::GetMovedControls() const
	{
		TArray<FName> Moved;
		for (const FDof& Dof : Dofs)
		{
			const FVector Turn(X[Dof.First], X[Dof.First + 1], X[Dof.First + 2]);
			const double Move = Dof.bMoves ? FVector(X[Dof.First + 3], X[Dof.First + 4], X[Dof.First + 5]).Size() : 0.0;
			if (Turn.Size() > FMath::DegreesToRadians(0.05) || Move > 0.01)
			{
				Moved.Add(Dof.Name);
			}
		}
		return Moved;
	}

	void FSolver::MeasureMisses(TArray<FName>& OutParts, TArray<float>& OutMisses)
	{
		TArray<FTransform> L;
		ReadLandmarks(L);
		static const FName HandNames[2] = { TEXT("hand_l"), TEXT("hand_r") };
		static const FName FootNames[2] = { TEXT("foot_l"), TEXT("foot_r") };
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (bHandTarget[Side])
			{
				OutParts.Add(HandNames[Side]);
				OutMisses.Add(static_cast<float>(FVector::Dist(L[Hand(Side)].GetLocation(), HandTarget[Side])));
			}
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			OutParts.Add(FootNames[Side]);
			OutMisses.Add(static_cast<float>(FVector::Dist(L[Foot(Side)].GetLocation(), FootTarget[Side])));
		}
	}

	double FSolver::MeasureOffBalance()
	{
		if (Support.IsEmpty())
		{
			return -1.0;
		}
		TArray<FTransform> L;
		ReadLandmarks(L);
		return OutsideSupport(CenterOfMass(L)).Size();
	}

	FString FSolver::DescribeDofs() const
	{
		static const TCHAR* Kinds[] = { TEXT("hips"), TEXT("pelvis"), TEXT("spine"), TEXT("neck"), TEXT("clavicle"), TEXT("arm"), TEXT("leg") };
		TArray<FString> Parts;
		for (const FDof& Dof : Dofs)
		{
			Parts.Add(FString::Printf(TEXT("%s=%s"), *Dof.Name.ToString(), Kinds[static_cast<int32>(Dof.Kind)]));
		}
		FString Effectors;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			Effectors += FString::Printf(TEXT(" hand%d=%s foot%d=%s"), Side, HandEffector[Side] != INDEX_NONE ? *Hierarchy.Get(HandEffector[Side])->GetName() : TEXT("-"),
				Side, FootEffector[Side] != INDEX_NONE ? *Hierarchy.Get(FootEffector[Side])->GetName() : TEXT("-"));
		}
		return FString::Join(Parts, TEXT(", ")) + TEXT(";") + Effectors;
	}

	bool IsPoseControl(const FRigControlElement& Control)
	{
		switch (Control.Settings.ControlType)
		{
			case ERigControlType::Transform:
			case ERigControlType::EulerTransform:
			case ERigControlType::TransformNoScale:
			case ERigControlType::Rotator:
				return true;
			default:
				return false;
		}
	}
}

UMovieSceneControlRigParameterSection* FAnimBenchToolkit::FindOrCreateAutoPoseLayer(bool bCreate)
{
	UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	if (!Track)
	{
		return nullptr;
	}
	const TArray<UMovieSceneControlRigParameterSection*> Sections = GetLayerSections();
	for (int32 Index = 1; Index < Sections.Num(); ++Index)
	{
		if (GetLayerName(Sections[Index], Index) == AnimBenchAutoPosePrivate::LayerName)
		{
			if (bCreate && !Sections[Index]->IsActive())
			{
				Sections[Index]->Modify();
				Sections[Index]->SetIsActive(true);
			}
			return Sections[Index];
		}
	}
	return bCreate ? CreateLayerSection(*Track, AnimBenchAutoPosePrivate::LayerName) : nullptr;
}

void FAnimBenchToolkit::AutoPose(const FAnimBenchAutoPoseSettings& Settings, FAnimBenchAutoPoseResult& OutResult, bool bOnlyForKeptEffector)
{
	using namespace AnimBenchAutoPosePrivate;

	OutResult = FAnimBenchAutoPoseResult();
	UMovieSceneControlRigParameterTrack* Track = GetRigTrack();
	UMovieSceneControlRigParameterSection* KeySection = nullptr;
	UControlRig* ControlRig = GetRigAndSection(KeySection);
	if (!Track || !ControlRig || !Sequencer.IsValid())
	{
		OutResult.Message = LOCTEXT("NoRig", "The character has no Control Rig.").ToString();
		return;
	}
	const double StartTime = FPlatformTime::Seconds();
	const int32 Frame = GetCurrentFrame();
	OutResult.Frame = Frame;
	const UMovieScene* MovieScene = Sequence->GetMovieScene();
	const FFrameRate TickRate = MovieScene->GetTickResolution();
	const FFrameRate DisplayRate = MovieScene->GetDisplayRate();
	const auto ToTicks = [&](int32 DisplayFrame) { return FFrameRate::TransformTime(FFrameTime(DisplayFrame), DisplayRate, TickRate).RoundToFrame(); };
	const auto ToDisplay = [&](FFrameNumber Ticks) { return FFrameRate::TransformTime(FFrameTime(Ticks), TickRate, DisplayRate).RoundToFrame().Value; };
	const FFrameTime SavedTime = Sequencer->GetLocalTime().Time;

	// The controls it may move: keyable transform controls, not the ones to keep.
	URigHierarchy* Hierarchy = ControlRig->GetHierarchy();
	for (const FName& Name : Settings.KeepControls)
	{
		if (!Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control)))
		{
			OutResult.Message = FText::Format(LOCTEXT("UnknownKeep", "{0} is not a control of {1}."), FText::FromName(Name), FText::FromString(ControlRig->GetName())).ToString();
			return;
		}
	}
	TArray<FName> Candidates;
	for (const FName& Name : GetKeyableControls(*ControlRig, KeySection, /*bOnlySelected*/ false))
	{
		const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
		if (Control && IsPoseControl(*Control))
		{
			Candidates.Add(Name);
		}
	}

	// Solve on the pose the character has now, then put the rig back.
	EvaluateCharacterNow();
	FSolver Solver(*ControlRig, Settings);
	Solver.bOnlyForKeptEffector = bOnlyForKeptEffector;
	FText Error;
	if (!Solver.Prepare(Candidates, Settings.KeepControls, Error))
	{
		EvaluateCharacterNow();
		OutResult.Message = Error.ToString();
		return;
	}
	const int32 Runs = Solver.Solve();
	const TArray<FName> Moved = Solver.GetMovedControls();
	TMap<FName, FTransform> Targets;
	if (!Moved.IsEmpty())
	{
		Solver.ApplySolution();
		Targets = CaptureRigOutput(*ControlRig, Moved);
		Solver.Restore();
	}
	EvaluateCharacterNow();
	UE_LOG(LogAnimBench, Verbose, TEXT("AutoPose controls: %s"), *Solver.DescribeDofs());

	if (!Moved.IsEmpty())
	{
		// The key poses around the playhead on the other layers (Base, and the layers that are on), or the ends of the playback range:
		// the Auto-pose layer is held at no change there, so the change fades in and out between them and stops at them.
		UMovieSceneControlRigParameterSection* Existing = FindOrCreateAutoPoseLayer(/*bCreate*/ false);
		const TArray<UMovieSceneControlRigParameterSection*> Sections = GetLayerSections();
		TSet<int32> KeyPoses;
		for (int32 Index = 0; Index < Sections.Num(); ++Index)
		{
			if (Sections[Index] == Existing || (Index > 0 && !Sections[Index]->IsActive()))
			{
				continue;
			}
			for (const FMovieSceneChannelEntry& Entry : Sections[Index]->GetChannelProxy().GetAllEntries())
			{
				for (FMovieSceneChannel* Channel : Entry.GetChannels())
				{
					TArray<FFrameNumber> Times;
					Channel->GetKeys(TRange<FFrameNumber>::All(), &Times, nullptr);
					for (const FFrameNumber& Time : Times)
					{
						KeyPoses.Add(ToDisplay(Time));
					}
				}
			}
		}
		int32 RangeStart = 0, RangeEnd = 0;
		Sequence->GetPlaybackFrames(RangeStart, RangeEnd);
		int32 Before = INDEX_NONE, After = INDEX_NONE;
		for (const int32 KeyPose : KeyPoses)
		{
			if (KeyPose < Frame && (Before == INDEX_NONE || KeyPose > Before))
			{
				Before = KeyPose;
			}
			if (KeyPose > Frame && (After == INDEX_NONE || KeyPose < After))
			{
				After = KeyPose;
			}
		}
		if (Before == INDEX_NONE && RangeStart < Frame)
		{
			Before = RangeStart;
		}
		if (After == INDEX_NONE && RangeEnd > Frame)
		{
			After = RangeEnd;
		}

		// Which controls need holding there: those the layer has no key for between there and the playhead.
		const auto LayerHasKeyBetween = [&](const FName& Name, int32 From, int32 To)
		{
			const FRigControlElement* Control = Hierarchy->Find<FRigControlElement>(FRigElementKey(Name, ERigElementType::Control));
			if (!Existing || !Control)
			{
				return false;
			}
			for (FMovieSceneChannel* Channel : AnimBenchToolkitPrivate::GetControlChannels(*Existing, *Control))
			{
				TArray<FFrameNumber> Times;
				Channel->GetKeys(TRange<FFrameNumber>::All(), &Times, nullptr);
				for (const FFrameNumber& Time : Times)
				{
					const int32 KeyFrame = ToDisplay(Time);
					if (KeyFrame >= From && KeyFrame <= To)
					{
						return true;
					}
				}
			}
			return false;
		};
		struct FHold
		{
			int32 Frame = 0;
			TArray<FName> Controls;
			TMap<FName, FTransform> Output;
		};
		TArray<FHold> Holds;
		for (const int32 HoldFrame : { Before, After })
		{
			if (HoldFrame == INDEX_NONE)
			{
				continue;
			}
			FHold Hold;
			Hold.Frame = HoldFrame;
			for (const FName& Name : Moved)
			{
				if (!LayerHasKeyBetween(Name, FMath::Min(HoldFrame, Frame + (HoldFrame < Frame ? -1 : 1)), FMath::Max(HoldFrame, Frame + (HoldFrame < Frame ? -1 : 1))))
				{
					Hold.Controls.Add(Name);
				}
			}
			if (Hold.Controls.IsEmpty())
			{
				continue;
			}
			// What the rig gives there now (before the change), measured before anything is keyed.
			Sequencer->SetLocalTimeDirectly(FFrameTime(ToTicks(HoldFrame)), /*bEvaluate*/ false);
			EvaluateCharacterNow();
			Hold.Output = CaptureRigOutput(*ControlRig, Hold.Controls);
			Holds.Add(MoveTemp(Hold));
		}

		const FScopedTransaction Transaction(LOCTEXT("AutoPose", "Auto Pose"));
		Track->Modify();
		UMovieSceneSection* SavedKeySection = Track->GetSectionToKey();
		UMovieSceneControlRigParameterSection* Layer = FindOrCreateAutoPoseLayer(/*bCreate*/ true);
		if (!Layer)
		{
			Sequencer->SetLocalTimeDirectly(SavedTime, /*bEvaluate*/ false);
			EvaluateCharacterNow();
			OutResult.Message = LOCTEXT("NoLayer", "Could not add the Auto-pose layer to the Control Rig track.").ToString();
			return;
		}
		Layer->Modify();
		Track->SetSectionToKey(Layer);
		Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::MovieSceneStructureItemsChanged);

		const auto KeyAt = [&](int32 KeyFrame, const TArray<FName>& Controls, const TMap<FName, FTransform>& Output)
		{
			Sequencer->SetLocalTimeDirectly(FFrameTime(ToTicks(KeyFrame)), /*bEvaluate*/ false);
			EvaluateCharacterNow();
			KeyRigOutput(*ControlRig, Controls, Output);
		};
		// Twice: the first key a new layer gets without an editor tick in between holds the whole value, not the difference (see Make
		// Variations); keyed again, every key is the difference.
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const FHold& Hold : Holds)
			{
				KeyAt(Hold.Frame, Hold.Controls, Hold.Output);
			}
			KeyAt(Frame, Moved, Targets);
		}
		Layer->MarkAsChanged();
		if (SavedKeySection && Track->GetAllSections().Contains(SavedKeySection))
		{
			Track->SetSectionToKey(SavedKeySection);
		}
		Sequence->MarkPackageDirty();
	}

	Sequencer->SetLocalTimeDirectly(FFrameTime(ToTicks(Frame)), /*bEvaluate*/ false);
	Sequencer->NotifyMovieSceneDataChanged(EMovieSceneDataChangeType::TrackValueChanged);
	EvaluateCharacterNow();

	// How it came out, measured on the character as it is now.
	OutResult.bDone = true;
	OutResult.KeyedControls = Moved;
	Solver.MeasureMisses(OutResult.Parts, OutResult.Misses);
	OutResult.OffBalance = static_cast<float>(Solver.MeasureOffBalance());
	float WorstMiss = 0.f;
	FName WorstPart;
	for (int32 Index = 0; Index < OutResult.Parts.Num(); ++Index)
	{
		if (OutResult.Misses[Index] > WorstMiss)
		{
			WorstMiss = OutResult.Misses[Index];
			WorstPart = OutResult.Parts[Index];
		}
	}
	FString Message = Moved.IsEmpty()
		? FString::Printf(TEXT("Nothing to change at frame %d: the body already suits where the hands and feet are."), Frame)
		: FString::Printf(TEXT("Frame %d posed: %d %s keyed on the %s layer."), Frame, Moved.Num(), Moved.Num() == 1 ? TEXT("control") : TEXT("controls"), LayerName);
	if (WorstMiss > 1.f)
	{
		Message += FString::Printf(TEXT(" %s is still %.0f cm from where it should be (out of reach)."), *WorstPart.ToString(), WorstMiss);
	}
	if (Settings.bKeepBalance && OutResult.OffBalance > 1.f)
	{
		Message += FString::Printf(TEXT(" The weight is %.0f cm outside the feet."), OutResult.OffBalance);
	}
	OutResult.Message = Message;
	UE_LOG(LogAnimBench, Log, TEXT("AutoPose at frame %d: %d controls of %d keyed, %d rig runs, %.2f s. %s"), Frame, Moved.Num(), Solver.NumDofs(), Runs,
		FPlatformTime::Seconds() - StartTime, *Message);
}

void FAnimBenchToolkit::AutoPoseFromMenu()
{
	FAnimBenchAutoPoseSettings Settings;
	Settings.KeepControls = GetSelectedControls();
	FAnimBenchAutoPoseResult Result;
	AutoPose(Settings, Result);
	AnimBenchDialogs::Notify(FText::FromString(Result.Message), Result.bDone);
}

bool FAnimBenchToolkit::IsAutoPoseAfterDragOn() const
{
	return GetDefault<UAnimBenchViewSettings>()->bAutoPoseAfterDrag;
}

void FAnimBenchToolkit::SetAutoPoseAfterDrag(bool bOn)
{
	UAnimBenchViewSettings* Settings = GetMutableDefault<UAnimBenchViewSettings>();
	Settings->bAutoPoseAfterDrag = bOn;
	Settings->SaveConfig();
}

void FAnimBenchToolkit::OnGizmoDragEnded()
{
	if (!IsAutoPoseAfterDragOn() || !GEditor)
	{
		return;
	}
	// On the next tick: the edit mode has keyed the drag and closed its transaction by then, so Auto Pose is an undo step of its own.
	GEditor->GetTimerManager()->SetTimerForNextTick([WeakThis = TWeakPtr<FAnimBenchToolkit>(SharedThis(this))]()
	{
		const TSharedPtr<FAnimBenchToolkit> This = WeakThis.Pin();
		if (!This.IsValid() || !This->IsAutoPoseAfterDragOn() || !This->Sequencer.IsValid()
			|| This->Sequencer->GetPlaybackStatus() == EMovieScenePlayerStatus::Playing)
		{
			return;
		}
		FAnimBenchAutoPoseSettings Settings;
		Settings.KeepControls = This->GetSelectedControls();
		if (Settings.KeepControls.IsEmpty())
		{
			return;
		}
		FAnimBenchAutoPoseResult Result;
		This->AutoPose(Settings, Result, /*bOnlyForKeptEffector*/ true);
		// Quiet when it worked; a word when the hand is out of reach or the weight is off the feet (or it could not run).
		bool bWorthSaying = !Result.bDone && !Result.Message.IsEmpty();
		for (const float Miss : Result.Misses)
		{
			bWorthSaying |= Miss > 1.f;
		}
		bWorthSaying |= Result.OffBalance > 1.f;
		if (bWorthSaying)
		{
			AnimBenchDialogs::Notify(FText::FromString(Result.Message), Result.bDone);
		}
	});
}

#undef LOCTEXT_NAMESPACE
