#pragma once

#include "CoreMinimal.h"
#include "Components/PoseableMeshComponent.h"
#include "BodyGlove.generated.h"

/** Gloves on a soldier as others see them. His finger bones are those of a mitten, twice as long as a finger's: skinned to them a glove was drawn out to claws as soon as a finger bent.
 *  So it takes from him where the hand is and how far each joint is bent, and keeps the length of its own fingers (BodyGloveJoints.inl, written by docs/characters/gloves/worn.cpp) */
UCLASS(NotBlueprintable)
class SHOOTER_API UBodyGlove : public UPoseableMeshComponent
{
	GENERATED_BODY()
public:
	UBodyGlove();
	void Follow(class USkinnedMeshComponent* NewBody, class USkeletalMesh* Shape);
	virtual void RefreshBoneTransforms(FActorComponentTickFunction* TickFunction = nullptr) override;
	virtual bool ShouldUpdateTransform(bool bLODHasChanged) const override { return true; }
private:
	void Learn();
	TWeakObjectPtr<class USkinnedMeshComponent> Body;
	TWeakObjectPtr<const UObject> LearnedFrom, LearnedTo;
	struct FBone { int32 Theirs = INDEX_NONE, Parent = INDEX_NONE, Hand = INDEX_NONE; bool bFinger = false, bRoot = false; FTransform Rest; FVector Joint = FVector::ZeroVector; };
	TArray<FBone> Bones;
};
