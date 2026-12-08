// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchControlGroups.h"

#include "AnimBenchSettings.h"

#include "Animation/AnimationSettings.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "ObjectTools.h"
#include "Tools/ControlRigPoseMirrorTable.h"
#include "UObject/AssetRegistryTagsContext.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimBenchControlGroups)

const FName UAnimBenchControlGroups::MadeForTag(TEXT("AnimBenchMadeFor"));

int32 UAnimBenchControlGroups::FindGroup(const FString& Name) const
{
	const FString Wanted = Name.TrimStartAndEnd();
	return Groups.IndexOfByPredicate([&Wanted](const FAnimBenchControlGroup& Group) { return Group.Name.Equals(Wanted, ESearchCase::IgnoreCase); });
}

FString UAnimBenchControlGroups::MakeMadeForKey(const FSoftObjectPath& InRig, const FSoftObjectPath& InSkeleton)
{
	// By package: a Blueprint rig may be referred to by its class (CR_Rig.CR_Rig_C) or by its asset (CR_Rig.CR_Rig).
	if (!InRig.IsNull())
	{
		return InRig.GetLongPackageName();
	}
	return InSkeleton.IsNull() ? FString() : TEXT("FK:") + InSkeleton.GetLongPackageName();
}

FString UAnimBenchControlGroups::GetMadeForKey() const
{
	return MakeMadeForKey(Rig, Skeleton.ToSoftObjectPath());
}

void UAnimBenchControlGroups::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
	Super::GetAssetRegistryTags(Context);
	Context.AddTag(FAssetRegistryTag(MadeForTag, GetMadeForKey(), FAssetRegistryTag::TT_Hidden));
}

namespace AnimBenchControlGroups
{
	namespace
	{
		enum class EPart : uint8
		{
			None,
			Root,
			Torso,
			Head,
			Arm,
			Fingers,
			Leg
		};

		enum class ESide : uint8
		{
			Center,
			Left,
			Right,
			/** A starter group of both sides (Hands, Legs, Feet). */
			Both
		};

		/**
		 * The words of a name, lower case: split at anything that is not a letter or a digit, where a lower-case letter is followed by an
		 * upper-case one (LeftUpLeg), and between letters and digits (Spine1). "mixamorig:LeftHandIndex1" -> mixamorig, left, hand, index, 1.
		 */
		TArray<FString> SplitWords(const FString& Name)
		{
			TArray<FString> Words;
			FString Word;
			const auto Flush = [&Words, &Word]()
			{
				if (!Word.IsEmpty())
				{
					Words.Add(Word.ToLower());
					Word.Reset();
				}
			};
			for (int32 Index = 0; Index < Name.Len(); ++Index)
			{
				const TCHAR Char = Name[Index];
				if (!FChar::IsAlnum(Char))
				{
					Flush();
					continue;
				}
				if (!Word.IsEmpty())
				{
					const TCHAR Previous = Word[Word.Len() - 1];
					const bool bCamel = FChar::IsLower(Previous) && FChar::IsUpper(Char);
					const bool bDigitChange = FChar::IsDigit(Previous) != FChar::IsDigit(Char);
					if (bCamel || bDigitChange)
					{
						Flush();
					}
				}
				Word.AppendChar(Char);
			}
			Flush();
			return Words;
		}

		/**
		 * The body part and side of a control, from the words of its name. The first word that names a part decides it. bOutFoot: a leg
		 * control of the foot itself (foot, heel, ankle, ball, toe), not of the thigh, calf or knee.
		 */
		void Classify(const FString& Name, EPart& OutPart, ESide& OutSide, bool& bOutFoot)
		{
			static const TSet<FString> FootWords = { TEXT("foot"), TEXT("heel"), TEXT("ankle"), TEXT("ball"), TEXT("toe"), TEXT("toes"), TEXT("toebase") };
			static const TSet<FString> FingerWords = { TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("finger"), TEXT("fingers"), TEXT("metacarpal") };
			static const TSet<FString> HeadWords = { TEXT("neck"), TEXT("head") };
			static const TSet<FString> LegWords = { TEXT("thigh"), TEXT("upleg"), TEXT("calf"), TEXT("leg"), TEXT("knee"), TEXT("shin"), TEXT("foot"), TEXT("heel"), TEXT("ankle"), TEXT("ball"), TEXT("toe"), TEXT("toes"), TEXT("toebase") };
			static const TSet<FString> ArmWords = { TEXT("clavicle"), TEXT("shoulder"), TEXT("upperarm"), TEXT("arm"), TEXT("lowerarm"), TEXT("forearm"), TEXT("elbow"), TEXT("hand"), TEXT("wrist") };
			static const TSet<FString> TorsoWords = { TEXT("pelvis"), TEXT("hips"), TEXT("spine"), TEXT("chest"), TEXT("body"), TEXT("torso") };
			static const TSet<FString> RootWords = { TEXT("root"), TEXT("global"), TEXT("world") };

			const TArray<FString> Words = SplitWords(Name);
			OutSide = ESide::Center;
			OutPart = EPart::None;
			bOutFoot = false;
			// Display switches of the rig (CR_Mannequin_Body's ShowBodyControls) are not part of the body.
			if (Words.Contains(TEXT("show")) || Words.Contains(TEXT("visibility")))
			{
				return;
			}
			for (const FString& Word : Words)
			{
				if (Word == TEXT("l") || Word == TEXT("left"))
				{
					OutSide = ESide::Left;
				}
				else if (Word == TEXT("r") || Word == TEXT("right"))
				{
					OutSide = ESide::Right;
				}
			}

			// Fingers before arms (Mixamo's LeftHandIndex1 has "hand" in it too), legs and arms before the torso and the root
			// (ik_foot_root is a foot helper, not the root).
			OutPart = EPart::None;
			// The toe tip pivot of a foot (tip_l_ctrl). Elsewhere in a name, "tip" is the end of anything (hair_tip_l).
			if (!Words.IsEmpty() && Words[0] == TEXT("tip"))
			{
				OutPart = EPart::Leg;
				bOutFoot = true;
				return;
			}
			for (const TSet<FString>* Set : { &FingerWords, &HeadWords, &LegWords, &ArmWords })
			{
				for (const FString& Word : Words)
				{
					if (Set->Contains(Word))
					{
						OutPart = Set == &FingerWords ? EPart::Fingers : Set == &HeadWords ? EPart::Head : Set == &LegWords ? EPart::Leg : EPart::Arm;
						bOutFoot = OutPart == EPart::Leg && FootWords.Contains(Word);
						return;
					}
				}
			}
			for (const FString& Word : Words)
			{
				// "hip" with a side is a thigh (some skeletons); without one it is the pelvis.
				if (Word == TEXT("hip"))
				{
					OutPart = OutSide == ESide::Center ? EPart::Torso : EPart::Leg;
					return;
				}
				if (TorsoWords.Contains(Word))
				{
					OutPart = EPart::Torso;
					return;
				}
			}
			for (const FString& Word : Words)
			{
				if (RootWords.Contains(Word))
				{
					OutPart = EPart::Root;
					return;
				}
			}
		}
	}

	TArray<FAnimBenchControlGroup> MakeStarterGroups(const TArray<FControlInfo>& Controls)
	{
		struct FStarter
		{
			const TCHAR* Name;
			EPart Part;
			ESide Side;
			FLinearColor Color;
			/** Only the leg controls of the foot itself (Feet). */
			bool bFeetOnly = false;
		};
		// Left side blue, right side red (the usual animation convention), the middle of the body and both-sides groups in warm and
		// neutral colors. A control is in one left, right or middle group, and also in the both-sides group of its part.
		static const FStarter Starters[] = {
			{ TEXT("Root"), EPart::Root, ESide::Center, FLinearColor(0.35f, 0.35f, 0.38f) },
			{ TEXT("Torso"), EPart::Torso, ESide::Center, FLinearColor(0.85f, 0.65f, 0.1f) },
			{ TEXT("Legs"), EPart::Leg, ESide::Both, FLinearColor(0.15f, 0.55f, 0.55f) },
			{ TEXT("Head"), EPart::Head, ESide::Center, FLinearColor(0.2f, 0.65f, 0.3f) },
			{ TEXT("Left Arm"), EPart::Arm, ESide::Left, FLinearColor(0.15f, 0.4f, 0.9f) },
			{ TEXT("Right Arm"), EPart::Arm, ESide::Right, FLinearColor(0.85f, 0.18f, 0.15f) },
			{ TEXT("Left Fingers"), EPart::Fingers, ESide::Left, FLinearColor(0.35f, 0.65f, 1.0f) },
			{ TEXT("Right Fingers"), EPart::Fingers, ESide::Right, FLinearColor(1.0f, 0.45f, 0.4f) },
			{ TEXT("Hands"), EPart::Fingers, ESide::Both, FLinearColor(0.6f, 0.4f, 0.85f) },
			{ TEXT("Left Leg"), EPart::Leg, ESide::Left, FLinearColor(0.1f, 0.25f, 0.65f) },
			{ TEXT("Right Leg"), EPart::Leg, ESide::Right, FLinearColor(0.6f, 0.1f, 0.1f) },
			{ TEXT("Feet"), EPart::Leg, ESide::Both, FLinearColor(0.9f, 0.5f, 0.15f), /*bFeetOnly*/ true },
		};

		TArray<FAnimBenchControlGroup> Groups;
		for (const FStarter& Starter : Starters)
		{
			FAnimBenchControlGroup& Group = Groups.AddDefaulted_GetRef();
			Group.Name = Starter.Name;
			Group.Color = Starter.Color;
		}
		for (const FControlInfo& Control : Controls)
		{
			if (Control.bCurve)
			{
				continue;
			}
			EPart Part;
			ESide Side;
			bool bFoot;
			Classify(Control.Name.ToString(), Part, Side, bFoot);
			const bool bSided = Part == EPart::Arm || Part == EPart::Fingers || Part == EPart::Leg;
			if (Part == EPart::None || (bSided && Side == ESide::Center))
			{
				continue; // not a body part, or a limb helper without a side (ik_hand_root, ik_hand_gun)
			}
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Starters); ++Index)
			{
				const FStarter& Starter = Starters[Index];
				const bool bSideFits = !bSided || Starter.Side == Side || Starter.Side == ESide::Both;
				if (Starter.Part == Part && bSideFits && (!Starter.bFeetOnly || bFoot))
				{
					Groups[Index].Controls.Add(Control.Name);
				}
			}
		}
		Groups.RemoveAll([](const FAnimBenchControlGroup& Group) { return Group.Controls.IsEmpty(); });
		return Groups;
	}

	FName GetMirroredControlName(FName Control)
	{
		const UAnimationSettings* Settings = UAnimationSettings::Get();
		if (!Settings)
		{
			return Control;
		}
		const FString Mirrored = FControlRigPoseMirrorTable::GetMirrorString(Control.ToString(), Settings->MirrorFindReplaceExpressions);
		return Mirrored.IsEmpty() ? Control : FName(*Mirrored);
	}

	FLinearColor GetGroupColor(int32 Index)
	{
		static const FLinearColor Colors[] = {
			FLinearColor(0.25f, 0.45f, 0.85f),
			FLinearColor(0.85f, 0.35f, 0.2f),
			FLinearColor(0.3f, 0.7f, 0.35f),
			FLinearColor(0.75f, 0.3f, 0.75f),
			FLinearColor(0.9f, 0.7f, 0.15f),
			FLinearColor(0.2f, 0.7f, 0.75f),
			FLinearColor(0.85f, 0.25f, 0.45f),
			FLinearColor(0.5f, 0.5f, 0.55f),
		};
		const int32 Count = UE_ARRAY_COUNT(Colors);
		return Colors[((Index % Count) + Count) % Count];
	}

	namespace
	{
		/** The name without a short asset-type prefix (CR_Mannequin_Body -> Mannequin_Body, SK_Mannequin -> Mannequin). */
		FString WithoutNamingPrefix(const FString& Name)
		{
			int32 Underscore = INDEX_NONE;
			if (Name.FindChar(TEXT('_'), Underscore) && Underscore >= 1 && Underscore <= 4 && Underscore < Name.Len() - 1)
			{
				for (int32 Index = 0; Index < Underscore; ++Index)
				{
					if (!FChar::IsUpper(Name[Index]))
					{
						return Name;
					}
				}
				return Name.Mid(Underscore + 1);
			}
			return Name;
		}
	}

	UAnimBenchControlGroups* FindGroupsAsset(const FSoftObjectPath& Rig, const FSoftObjectPath& Skeleton)
	{
		const FString Key = UAnimBenchControlGroups::MakeMadeForKey(Rig, Skeleton);
		if (Key.IsEmpty())
		{
			return nullptr;
		}
		IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> Assets;
		AssetRegistry.GetAssetsByClass(UAnimBenchControlGroups::StaticClass()->GetClassPathName(), Assets);
		// Sorted, so the same asset wins every time when two were made for one rig (a copy in the Content Browser).
		Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.PackageName.LexicalLess(B.PackageName); });
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.GetTagValueRef<FString>(UAnimBenchControlGroups::MadeForTag) == Key)
			{
				return Cast<UAnimBenchControlGroups>(Asset.GetAsset());
			}
		}
		// Made in this session and not yet in the registry's tags (an unsaved asset's tags are only gathered when it is saved).
		for (TObjectIterator<UAnimBenchControlGroups> It; It; ++It)
		{
			if (!It->HasAnyFlags(RF_ClassDefaultObject | RF_Transient) && IsValid(*It) && It->GetMadeForKey() == Key && It->GetPackage() != GetTransientPackage())
			{
				return *It;
			}
		}
		return nullptr;
	}

	UAnimBenchControlGroups* FindOrCreateGroupsAsset(const FSoftObjectPath& Rig, const FSoftObjectPath& Skeleton, FText& OutError)
	{
		if (UAnimBenchControlGroups* Existing = FindGroupsAsset(Rig, Skeleton))
		{
			return Existing;
		}
		if (Rig.IsNull() && Skeleton.IsNull())
		{
			OutError = NSLOCTEXT("AnimBench", "GroupsNoRig", "The character has no Control Rig to make groups for.");
			return nullptr;
		}

		const FString BaseName = Rig.IsNull()
			? TEXT("CG_") + WithoutNamingPrefix(Skeleton.GetAssetName()) + TEXT("_FK")
			: TEXT("CG_") + WithoutNamingPrefix(FPackageName::GetShortName(Rig.GetLongPackageName()));
		FString PackageName = GetDefault<UAnimBenchSettings>()->GetControlGroupsFolder() + TEXT("/") + ObjectTools::SanitizeObjectName(BaseName);
		FText Reason;
		if (!FPackageName::IsValidLongPackageName(PackageName, /*bIncludeReadOnlyRoots*/ false, &Reason))
		{
			OutError = FText::Format(NSLOCTEXT("AnimBench", "GroupsBadPath", "The Control Groups asset cannot be made as {0}: {1} Check Project Settings > AnimBench > Control Groups Folder."), FText::FromString(PackageName), Reason);
			return nullptr;
		}
		// A different asset of that name (made for another rig of the same name elsewhere): take a numbered name.
		if (FindObject<UObject>(nullptr, *(PackageName + TEXT(".") + FPackageName::GetShortName(PackageName))) || FPackageName::DoesPackageExist(PackageName))
		{
			FString UniqueAssetName;
			FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get().CreateUniqueAssetName(PackageName, FString(), PackageName, UniqueAssetName);
		}

		UPackage* Package = CreatePackage(*PackageName);
		UAnimBenchControlGroups* Asset = NewObject<UAnimBenchControlGroups>(Package, *FPackageName::GetShortName(PackageName), RF_Public | RF_Standalone | RF_Transactional);
		Asset->Rig = Rig;
		Asset->Skeleton = Rig.IsNull() ? TSoftObjectPtr<USkeleton>(Skeleton) : TSoftObjectPtr<USkeleton>();
		FAssetRegistryModule::AssetCreated(Asset);
		Asset->MarkPackageDirty();
		return Asset;
	}

	int32 AddStarterGroups(UAnimBenchControlGroups& Asset, const TArray<FControlInfo>& Controls, TArray<FString>* OutSkipped)
	{
		int32 Added = 0;
		for (FAnimBenchControlGroup& Group : MakeStarterGroups(Controls))
		{
			if (Asset.FindGroup(Group.Name) != INDEX_NONE)
			{
				if (OutSkipped)
				{
					OutSkipped->Add(Group.Name);
				}
				continue;
			}
			Asset.Groups.Add(MoveTemp(Group));
			++Added;
		}
		if (Added > 0)
		{
			Asset.MarkPackageDirty();
		}
		return Added;
	}

	void UpdateForRebuiltRig(UAnimBenchControlGroups& Asset, const TArray<FControlInfo>& Controls)
	{
		TSet<FName> Names;
		for (const FControlInfo& Control : Controls)
		{
			Names.Add(Control.Name);
		}
		const TArray<FAnimBenchControlGroup> Starters = MakeStarterGroups(Controls);
		bool bChanged = false;
		for (FAnimBenchControlGroup& Group : Asset.Groups)
		{
			if (Group.Controls.RemoveAll([&Names](const FName& Name) { return !Names.Contains(Name); }) == 0)
			{
				continue;
			}
			bChanged = true;
			if (const FAnimBenchControlGroup* Starter = Starters.FindByPredicate([&Group](const FAnimBenchControlGroup& Other) { return Other.Name.Equals(Group.Name, ESearchCase::IgnoreCase); }))
			{
				for (const FName& Name : Starter->Controls)
				{
					Group.Controls.AddUnique(Name);
				}
			}
		}
		if (bChanged)
		{
			Asset.Groups.RemoveAll([](const FAnimBenchControlGroup& Group) { return Group.Controls.IsEmpty(); });
			Asset.MarkPackageDirty();
		}
	}
}
