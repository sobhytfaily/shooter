#pragma once

#include "CoreMinimal.h"

class AShooterCharacter;
class UMeshComponent;
class UPoseableMeshComponent;
class UPrimitiveComponent;

/**
 * The player's own shadow in first person. The hidden body casts it, and that one runs, loads and strikes as the others see it:
 * on the ground lay another movement than the one in front of the eyes. This figure is never seen, it only casts the shadow:
 * the legs, the back and the head of the body, with the arms, the gun or the knife of the first person.
 * Only on this machine and only for its own player; hit boxes and everybody else keep the real body.
 */
class FOwnShadow
{
public:
	/** Arms: the first-person arms as posed for this picture. Parts: what they hold. Real: what the body holds, which must not cast a second shadow.
	 *  bKeepParts: the parts are hidden from the eye at a scope, but still held. Eye: where they are seen from. Aim: 1 with the gun at the eye */
	void Tick(AShooterCharacter& Who, UPoseableMeshComponent& Arms, const TArray<UMeshComponent*>& Parts, const TArray<UPrimitiveComponent*>& Real, bool bKeepParts, const FVector& Eye, float Aim);
	/** The body casts its own shadow again */
	void Off();
	static bool Wanted();
	/** What the arms hang from: the picture's own eye. rig.OwnShadow 2: the soldier's, so that the shadow can be filmed from outside */
	static struct FMinimalViewInfo EyeOf(const class APlayerController& PC, const AShooterCharacter& Who);
	/** Not while the picture dives down at the start or comes from another camera */
	static bool IsOwnEye(const APlayerController& PC, const AShooterCharacter& Who);

private:
	struct FPart
	{
		TWeakObjectPtr<UMeshComponent> Shade;
		FTransform InHand = FTransform::Identity;   // to the right hand, for when it is not drawn
		bool bKnown = false;
	};
	static void Ready(UMeshComponent& Shade, const UMeshComponent& From);
	static void Cast(UMeshComponent& Shade, bool bOn);
	void Hush(const TArray<UPrimitiveComponent*>& Real);

	TWeakObjectPtr<UPoseableMeshComponent> Figure;
	TMap<TWeakObjectPtr<UMeshComponent>, FPart> Shades;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> Hushed;   // cast no shadow for now
	bool bIsOn = false;
};
