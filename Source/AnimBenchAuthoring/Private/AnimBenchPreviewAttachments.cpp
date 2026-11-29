// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#include "AnimBenchPreviewAttachments.h"

#include "AnimBenchPreviewScene.h"
#include "AnimBenchSequence.h"
#include "AnimBenchToolkit.h"
#include "AnimBenchViewportClient.h"
#include "SAnimBenchViewport.h"

#include "Animation/Skeleton.h"
#include "ComponentAssetBroker.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"

FAnimBenchPreviewAttachments::FAnimBenchPreviewAttachments(FAnimBenchToolkit& InToolkit)
	: Toolkit(InToolkit)
{
}

FAnimBenchPreviewAttachments::~FAnimBenchPreviewAttachments()
{
	Clear();
}

void FAnimBenchPreviewAttachments::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObjects(Components);
}

TArray<FString> FAnimBenchPreviewAttachments::GetShownNames() const
{
	TArray<FString> Names;
	for (const USceneComponent* Component : Components)
	{
		if (IsValid(Component) && Component->IsRegistered())
		{
			const UObject* Asset = nullptr;
			if (const UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Component))
			{
				Asset = StaticMesh->GetStaticMesh();
			}
			else if (const USkinnedMeshComponent* SkinnedMesh = Cast<USkinnedMeshComponent>(Component))
			{
				Asset = SkinnedMesh->GetSkinnedAsset();
			}
			Names.Add(FString::Printf(TEXT("%s@%s"), *GetNameSafe(Asset), *Component->GetAttachSocketName().ToString()));
		}
	}
	return Names;
}

TArray<FAnimBenchPreviewAttachments::FWanted> FAnimBenchPreviewAttachments::GatherWanted() const
{
	TArray<FWanted> Wanted;
	const UAnimBenchSequence* Sequence = Toolkit.Sequence;
	const USkeletalMeshComponent* MeshComponent = Toolkit.GetRoleMeshComponent(0);
	USkeletalMesh* Mesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	if (!Sequence || !Mesh)
	{
		return Wanted;
	}

	// What was attached in Epic's Skeleton editor (Add Preview Asset), on the skeleton and on the mesh.
	if (Sequence->bShowSkeletonPreviewAssets)
	{
		auto AddFrom = [&Wanted](const FPreviewAssetAttachContainer& Container)
		{
			for (int32 Index = 0; Index < Container.Num(); ++Index)
			{
				if (UObject* Asset = Container[Index].GetAttachedObject())
				{
					Wanted.Add({ Asset, Container[Index].AttachedTo, FTransform::Identity });
				}
			}
		};
		if (const USkeleton* Skeleton = Mesh->GetSkeleton())
		{
			AddFrom(Skeleton->PreviewAttachedAssetContainer);
		}
		AddFrom(Mesh->GetPreviewAttachedAssetContainer());
	}

	for (const FAnimBenchPreviewAttachment& Attachment : Sequence->PreviewAttachments)
	{
		UObject* Asset = Attachment.bVisible ? Attachment.Mesh.LoadSynchronous() : nullptr;
		if (Asset)
		{
			Wanted.Add({ Asset, Attachment.AttachTo, FTransform(Attachment.Rotation, Attachment.Location, Attachment.Scale) });
		}
	}
	return Wanted;
}

void FAnimBenchPreviewAttachments::Tick(float DeltaTime)
{
	const TArray<FWanted> Wanted = GatherWanted();

	// The mesh component is part of the signature: a new character (another mesh) needs the attachments again.
	FString NewSignature = FString::Printf(TEXT("%p;"), Toolkit.GetRoleMeshComponent(0));
	for (const FWanted& Entry : Wanted)
	{
		NewSignature += FString::Printf(TEXT("%s@%s:%s;"), *Entry.Asset->GetPathName(), *Entry.AttachTo.ToString(), *Entry.Offset.ToString());
	}

	const bool bComponentsGone = Components.ContainsByPredicate([](const USceneComponent* Component) { return !IsValid(Component) || !Component->IsRegistered(); });
	if (NewSignature != Signature || bComponentsGone)
	{
		Signature = NewSignature;
		Rebuild(Wanted);
	}
}

void FAnimBenchPreviewAttachments::Rebuild(const TArray<FWanted>& Wanted)
{
	Clear();

	USkeletalMeshComponent* MeshComponent = Toolkit.GetRoleMeshComponent(0);
	if (!MeshComponent || !Toolkit.PreviewScene.IsValid())
	{
		return;
	}

	for (const FWanted& Entry : Wanted)
	{
		// The component Epic's editors use for this kind of asset: a static mesh, a skeletal mesh, a particle system...
		const TSubclassOf<UActorComponent> ComponentClass = FComponentAssetBrokerage::GetPrimaryComponentForAsset(Entry.Asset->GetClass());
		if (!ComponentClass || !ComponentClass->IsChildOf(USceneComponent::StaticClass()))
		{
			continue;
		}

		USceneComponent* Component = NewObject<USceneComponent>(GetTransientPackage(), ComponentClass, NAME_None, RF_Transient);
		if (!FComponentAssetBrokerage::AssignAssetToComponent(Component, Entry.Asset))
		{
			continue;
		}

		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component))
		{
			Primitive->bSelectable = false; // clicks go to the controls, never to the prop
		}
		Component->SetHiddenInGame(true); // left out of game view, so pose thumbnails show only the character
		Component->SetupAttachment(MeshComponent, Entry.AttachTo);
		Component->SetRelativeTransform(Entry.Offset);
		Toolkit.PreviewScene->AddComponent(Component, Entry.Offset);
		Components.Add(Component);
	}

	// The viewport only redraws when something in it changes; new or removed attachments are such a change.
	if (Toolkit.ViewportWidget.IsValid() && Toolkit.ViewportWidget->GetAnimBenchViewportClient().IsValid())
	{
		Toolkit.ViewportWidget->GetAnimBenchViewportClient()->Invalidate();
	}
}

void FAnimBenchPreviewAttachments::Clear()
{
	for (USceneComponent* Component : Components)
	{
		if (IsValid(Component))
		{
			if (Toolkit.PreviewScene.IsValid())
			{
				Toolkit.PreviewScene->RemoveComponent(Component);
			}
			Component->DestroyComponent();
		}
	}
	Components.Reset();
}
