#pragma once

#include "CoreMinimal.h"
#include "GameFramework/DamageType.h"
#include "HeadshotDamage.generated.h"

/** Damage of a shot to the head: the kill feed and the killer's sound tell it apart */
UCLASS()
class SHOOTER_API UHeadshotDamage : public UDamageType
{
	GENERATED_BODY()
public:
	static TSubclassOf<UDamageType> Type(bool bHeadShot) { return bHeadShot ? StaticClass() : UDamageType::StaticClass(); }
};
