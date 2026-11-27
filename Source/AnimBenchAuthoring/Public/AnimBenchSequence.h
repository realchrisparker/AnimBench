// AnimBench - Copyright (c) 2026 Job Studios. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ControlRigAssetReference.h"
#include "MovieSceneSequence.h"
#include "AnimBenchSequence.generated.h"

class AActor;
class UControlRig;
class USkeletalMesh;
class USkeleton;

/**
 * The AnimBench authoring asset.
 *
 * A movie scene sequence that is not tied to any level. It owns its UMovieScene, so keys, layers and Control Rig channels are
 * saved by the engine's own serialization. The preview character is built from PreviewMesh and ControlRig and lives in the
 * editor's own preview world, never in a level.
 */
UCLASS(BlueprintType, HideCategories = (Object), meta = (DisplayName = "AnimBench Sequence"))
class ANIMBENCHAUTHORING_API UAnimBenchSequence : public UMovieSceneSequence
{
	GENERATED_BODY()

public:
	UAnimBenchSequence(const FObjectInitializer& ObjectInitializer);

	/** Creates the movie scene and gives it animation-friendly defaults. Called by the factory on a new asset. */
	void Initialize();

	/** Skeletal mesh the character is previewed with. */
	UPROPERTY(EditAnywhere, Category = "Character")
	TSoftObjectPtr<USkeletalMesh> PreviewMesh;

	/**
	 * Control Rig used to pose the character: a Control Rig Blueprint or a Control Rig asset (the kind 5.8 creates). When empty, a
	 * basic FK rig is used.
	 */
	UPROPERTY(EditAnywhere, Category = "Character")
	FControlRigAssetSoftReference ControlRig;

	/**
	 * Basic FK rig only: show the controls of helper bones (IK targets, twist, weapon and similar; see Project Settings > AnimBench).
	 * When off they are hidden and switched off, so those bones follow the animation underneath.
	 */
	UPROPERTY(EditAnywhere, Category = "Character")
	bool bShowHelperControls = false;

	/** Before ControlRig, only Control Rig Blueprints could be used. Moved to ControlRig on load. */
	UPROPERTY()
	TSoftClassPtr<UControlRig> ControlRigClass_DEPRECATED;

	/**
	 * The skeleton the Control Rig track was built for. Lets the editor notice that the preview mesh now uses a different skeleton
	 * (the rig and its keys no longer fit). Empty on assets that were made before this was recorded.
	 */
	UPROPERTY()
	TSoftObjectPtr<USkeleton> RigSkeleton;

	/** Binding of the character in the movie scene. Invalid until the character has been set up in the editor. */
	UPROPERTY()
	FGuid CharacterBindingId;

	/** Tells the sequence which live object in the preview world the character binding resolves to. Not saved. */
	void SetPreviewCharacter(AActor* InCharacter);
	AActor* GetPreviewCharacter() const { return PreviewCharacter.Get(); }

	//~ UObject interface
	virtual void PostLoad() override;

	//~ UMovieSceneSequence interface
	virtual void BindPossessableObject(const FGuid& ObjectId, UObject& PossessedObject, UObject* Context) override;
	virtual bool CanPossessObject(UObject& Object, UObject* InPlaybackContext) const override;
	virtual void LocateBoundObjects(const FGuid& ObjectId, UObject* Context, TArray<UObject*, TInlineAllocator<1>>& OutObjects) const override;
	virtual UMovieScene* GetMovieScene() const override;
	virtual UObject* GetParentObject(UObject* Object) const override;
	virtual void UnbindPossessableObjects(const FGuid& ObjectId) override;
	virtual void UnbindObjects(const FGuid& ObjectId, const TArray<UObject*>& InObjects, UObject* Context) override;
	virtual void UnbindInvalidObjects(const FGuid& ObjectId, UObject* Context) override;
	virtual ETrackSupport IsTrackSupportedImpl(TSubclassOf<UMovieSceneTrack> InTrackClass) const override;

private:
	UPROPERTY()
	TObjectPtr<UMovieScene> MovieScene;

	/** The live preview actor. Transient: it is rebuilt every time the asset is opened. */
	TWeakObjectPtr<AActor> PreviewCharacter;
};
