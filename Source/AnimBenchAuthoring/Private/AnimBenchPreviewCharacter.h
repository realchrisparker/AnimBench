// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/SkeletalMeshActor.h"
#include "AnimBenchPreviewCharacter.generated.h"

/**
 * The character in the AnimBench viewport. Held the way a Character Blueprint holds its mesh: a plain root, with the skeletal mesh
 * under it turned -90 degrees, so a mesh modelled facing +Y (the UE5 Mannequin, MetaHumans, most marketplace characters) faces +X,
 * the actor's forward. The viewport's Front, Back, Left and Right views then show the character as they would in a level. A Transform
 * track moves the root, so the mesh keeps facing forward. Exports are unaffected: bones are recorded relative to the mesh.
 *
 * Lives only in the AnimBench preview world; never placed in a level or saved.
 */
UCLASS(Transient, NotPlaceable, NotBlueprintable)
class AAnimBenchPreviewCharacter : public ASkeletalMeshActor
{
	GENERATED_BODY()

public:
	AAnimBenchPreviewCharacter(const FObjectInitializer& ObjectInitializer);

	/** The mesh's turn relative to the actor (the same as a Character Blueprint's mesh). */
	static const FRotator MeshRotation;
};
