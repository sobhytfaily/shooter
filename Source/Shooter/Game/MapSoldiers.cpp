#include "MapSoldiers.h"
#include "EngineUtils.h"
#include "PhysicsEngine/PhysicsAsset.h"

const AMapSoldiers* AMapSoldiers::In(const UWorld* World)
{
	if (World == nullptr) return nullptr;
	// Asked for every soldier and every frame of the own sleeves: look once a map
	static TWeakObjectPtr<const UWorld> Seen;
	static TWeakObjectPtr<const AMapSoldiers> Here;
	if (Seen.Get() != World || (!Here.IsValid() && !World->HasBegunPlay()))
	{
		Seen = World;
		Here = nullptr;
		for (TActorIterator<AMapSoldiers> It(World); It; ++It) { Here = *It; break; }
	}
	return Here.Get();
}

UPhysicsAsset* AMapSoldiers::HitBoxesOf(const UWorld* World)
{
	const AMapSoldiers* Found = In(World);
	return Found ? Found->HitBoxes.Get() : nullptr;
}

const TArray<FTeamLook>* AMapSoldiers::LooksOf(const UWorld* World, ETeam Team)
{
	const AMapSoldiers* Found = Team == ETeam::ET_MAX ? nullptr : In(World);
	if (Found == nullptr) return nullptr;
	const TArray<FTeamLook>& Looks = Team == ETeam::ET_GreenTeam ? Found->GreenLooks : Team == ETeam::ET_GreyTeam ? Found->GreyLooks : Found->SoloLooks;
	return Looks.Num() > 0 ? &Looks : nullptr;
}
