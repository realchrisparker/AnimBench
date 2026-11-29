// AnimBench - Copyright (c) 2026 Job Studios. MIT License (see LICENSE).

#pragma once

#include "CoreMinimal.h"
#include "Animation/SkeletalMeshActor.h"
#include "AnimBenchPreviewCharacter.generated.h"

/**
 * The character in the AnimBench viewport: a plain root with the skeletal mesh under it.
 *
 * The mesh stays at the world origin, unturned, as in Epic's animation and Control Rig editors, so a mesh modelled facing +Y (the UE5
 * Mannequin, MetaHumans, most marketplace characters) faces +Y. It must not be turned: outside the level editor, Epic's Control Rig
 * edit mode draws and drags the controls as if the mesh were at the origin, unturned (FControlRigEditMode::
 * GetHostingSceneComponentTransform returns identity there). Turning the mesh -90 degrees to face +X, as a Character Blueprint does,
 * drew every control 90 degrees round the character.
 *
 * Lives only in the AnimBench preview world; never placed in a level or saved.
 */
UCLASS(Transient, NotPlaceable, NotBlueprintable)
class AAnimBenchPreviewCharacter : public ASkeletalMeshActor
{
	GENERATED_BODY()

public:
	AAnimBenchPreviewCharacter(const FObjectInitializer& ObjectInitializer);
};
