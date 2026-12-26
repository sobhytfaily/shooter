#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "Shooter/ShooterCharacter.h"
#include "MapSoldiers.generated.h"

/**
 * Stands in a map whose soldiers wear their own clothes (Black Ice). It is a part of the map, so every machine has it without
 * anything being sent, and its bodies and clothes are only loaded with that map. Maps without it: everybody as always
 */
UCLASS()
class SHOOTER_API AMapSoldiers : public AInfo
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Soldiers")
	TArray<FTeamLook> GreenLooks;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Soldiers")
	TArray<FTeamLook> GreyLooks;
	/** Free for All */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Soldiers")
	TArray<FTeamLook> SoloLooks;

	/** What bullets meet, the same for every look: the bodies bring their own, and one of them has a bigger head */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Soldiers")
	TObjectPtr<UPhysicsAsset> HitBoxes;

	/** Null when this map has none for this team */
	static const TArray<FTeamLook>* LooksOf(const UWorld* World, ETeam Team);
	static UPhysicsAsset* HitBoxesOf(const UWorld* World);

private:
	static const AMapSoldiers* In(const UWorld* World);
};
