// Bot brain: item fetching, weapon choice and grenades (T-0025). Part of UBotBrainComponent.

#include "BotBrainComponent.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/AI/BotAimComponent.h"
#include "Shooter/AI/BotGround.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/Projectile.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Shooter/PickUps/PickUp.h"
#include "Shooter/PickUps/AmmoPickUp.h"
#include "Shooter/PickUps/GrenadePickUp.h"
#include "Shooter/Search/SearchShop.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"

namespace
{
	// ---------- weapon values ----------

	// 0..10 value of a weapon type for a bot at the given distance to its enemy
	float WeaponRangeScore(EWeaponType Type, float Range)
	{
		switch (Type)
		{
		case EWeaponType::EWT_Pistol:        return 2.f;
		case EWeaponType::EWT_SMG:           return Range < 1600.f ? 5.f : 3.f;
		case EWeaponType::EWT_AssualtRifle:  return Range < 600.f ? 6.f : (Range < 3000.f ? 6.5f : 5.5f);
		case EWeaponType::EWT_LMG:           return Range < 600.f ? 5.f : (Range < 3500.f ? 7.f : 5.5f);
		case EWeaponType::EWT_ShotGun:       return Range < 700.f ? 9.f : (Range < 1200.f ? 4.f : 1.f);
		case EWeaponType::EWT_Marksman:      return Range > 1800.f ? 8.f : (Range > 700.f ? 6.f : 3.f);
		case EWeaponType::EWT_SniperRifle:   return Range > 2200.f ? 9.f : (Range > 700.f ? 5.f : 2.f);
		case EWeaponType::EWT_RocketLuncher: return Range < 500.f ? 3.f : (Range < 3000.f ? 7.f : 5.f);
		case EWeaponType::EWT_GranadeLuncher: return Range < 500.f ? 3.f : (Range < 2500.f ? 6.f : 5.f);
		default: return 0.f;
		}
	}
	float WeaponBaseValue(EWeaponType Type) { return WeaponRangeScore(Type, 1200.f); }

	// ---------- shared item cache (refreshed every 2 s for all bots) ----------

	struct FBotRack
	{
		TWeakObjectPtr<AWeapon> Weapon;
		FVector Location = FVector::ZeroVector;
		EWeaponType Type = EWeaponType::EWT_MAX;
		float RespawnDelay = 60.f;
		double VanishTime = -1.0; // < 0 = the weapon is there
	};
	struct FBotItemCache
	{
		TWeakObjectPtr<UWorld> World;
		double RefreshTime = -100.0;
		bool bRacksInit = false;
		TArray<TWeakObjectPtr<AWeapon>> Weapons; // loose, unowned weapons (not flags)
		TArray<TWeakObjectPtr<APickUp>> Pickups;
		TArray<FBotRack> Racks;
	};
	FBotItemCache GItemCache;

	bool IsLooseWeapon(const AWeapon* W)
	{
		return W != nullptr && !W->IsActorBeingDestroyed() && W->GetOwner() == nullptr && !W->bDestroyWeapon && W->GetIsReplicated() && W->GetAttachParentActor() == nullptr;
	}

	void RefreshItemCache(UWorld* World, double Now)
	{
		if (GItemCache.World.Get() != World)
		{
			GItemCache = FBotItemCache();
			GItemCache.World = World;
		}
		if (Now - GItemCache.RefreshTime < 2.0) return;
		GItemCache.RefreshTime = Now;
		GItemCache.Weapons.Reset();
		GItemCache.Pickups.Reset();
		for (TActorIterator<AWeapon> It(World); It; ++It)
		{
			AWeapon* W = *It;
			if (IsLooseWeapon(W) && W->GetWeaponType() != EWeaponType::EWT_Flag)
			{
				GItemCache.Weapons.Add(W);
			}
		}
		for (TActorIterator<APickUp> It(World); It; ++It)
		{
			if (!It->IsActorBeingDestroyed())
			{
				GItemCache.Pickups.Add(*It);
			}
		}

		// Racks: the first scan of a world records the map-placed weapons; later new weapons next to an empty rack are its respawn
		if (!GItemCache.bRacksInit)
		{
			GItemCache.bRacksInit = true;
			for (const TWeakObjectPtr<AWeapon>& Weak : GItemCache.Weapons)
			{
				AWeapon* W = Weak.Get();
				if (W == nullptr || !W->bRespawnAfterPickup) continue;
				FBotRack Rack;
				Rack.Weapon = W;
				Rack.Location = W->GetActorLocation();
				Rack.Type = W->GetWeaponType();
				Rack.RespawnDelay = W->RespawnDelay;
				GItemCache.Racks.Add(Rack);
			}
			return;
		}
		for (FBotRack& Rack : GItemCache.Racks)
		{
			const AWeapon* W = Rack.Weapon.Get();
			const bool bPresent = IsLooseWeapon(W) && FVector::DistSquared(W->GetActorLocation(), Rack.Location) < 150.f * 150.f;
			if (bPresent)
			{
				Rack.VanishTime = -1.0;
				continue;
			}
			if (Rack.VanishTime < 0.0)
			{
				Rack.VanishTime = Now;
			}
			for (const TWeakObjectPtr<AWeapon>& Weak : GItemCache.Weapons)
			{
				AWeapon* Candidate = Weak.Get();
				if (Candidate && Candidate->GetWeaponType() == Rack.Type && FVector::DistSquared(Candidate->GetActorLocation(), Rack.Location) < 120.f * 120.f)
				{
					Rack.Weapon = Candidate;
					Rack.VanishTime = -1.0;
					break;
				}
			}
		}
	}

	// ---------- grenade ballistics ----------

	// Launch direction that makes a projectile with Speed and Gravity (positive uu/s^2) pass through Target
	bool SolveLaunchDir(const FVector& Start, const FVector& Target, float Speed, float Gravity, bool bHighArc, FVector& OutDir)
	{
		const FVector D = Target - Start;
		const float Dx = D.Size2D();
		if (Dx < 50.f || Gravity <= 1.f) return false;
		const float V2 = Speed * Speed;
		const float Disc = V2 * V2 - Gravity * (Gravity * Dx * Dx + 2.f * D.Z * V2);
		if (Disc < 0.f) return false;
		const float Root = FMath::Sqrt(Disc);
		const float Theta = FMath::Atan((V2 + (bHighArc ? Root : -Root)) / (Gravity * Dx));
		const FVector Flat = FVector(D.X, D.Y, 0.f).GetSafeNormal();
		OutDir = Flat * FMath::Cos(Theta) + FVector(0.f, 0.f, FMath::Sin(Theta));
		return true;
	}

	constexpr float GrenadeSelfSafeDistance = 650.f; // frag outer radius is 550 (hand) / 450 (launcher)
	constexpr float GrenadeFriendSafeDistance = 700.f;
}

// ================== items ==================

bool UBotBrainComponent::TryStartFetch(AShooterCharacter* Pawn, AShooterAIController* AI, float Now, float MaxRadius)
{
	UWorld* World = GetWorld();
	const UBotAimComponent* Aim = AI->GetBotAim();
	if (World == nullptr || Aim == nullptr || Pawn->IsHoldingTheFlag()) return false;
	const FBotDifficultyPreset& Preset = Aim->GetPreset();
	float Radius = FMath::Max(Preset.ItemSeekRadius, 500.f);
	if (MaxRadius > 0.f) Radius = FMath::Min(Radius, MaxRadius);

	RefreshItemCache(World, Now);

	for (auto It = FetchBlacklist.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || It.Value() < Now) It.RemoveCurrent();
	}

	EWeaponType Prim = EWeaponType::EWT_Pistol, Sec = EWeaponType::EWT_Pistol;
	bool bHasSec = false;
	int32 SecRounds = 0, Frags = 0, Smokes = 0;
	const bool bHasWeapon = Pawn->GetBotLoadout(Prim, bHasSec, Sec, SecRounds, Frags, Smokes);
	int32 Mag = 0, Cap = 0, Carried = 0;
	bool bAuto = true, bSecUsable = false;
	Pawn->GetBotWeaponStatus(Mag, Cap, Carried, bAuto, bSecUsable);
	const float HealthFrac = Pawn->getMaxHealth() > 1.f ? FMath::Clamp(Pawn->getHealth() / Pawn->getMaxHealth(), 0.f, 1.f) : 1.f;
	const FVector MyLocation = Pawn->GetActorLocation();
	const TArray<FBotTargetMemory> Memory = AI->GetTargetMemory();

	auto DangerFactor = [&](const FVector& L)
	{
		for (const FBotTargetMemory& M : Memory)
		{
			if (Now - M.LastPerceivedTime < 6.f && FVector::DistSquared(M.LastKnownLocation, L) < 1200.f * 1200.f) return 0.35f;
		}
		return 1.f;
	};
	auto Falloff = [&](float Dist) { return FMath::Clamp(1.f - 0.6f * Dist / Radius, 0.f, 1.f); };
	const bool bShop = SearchShop::IsHere(World);
	auto WantWeapon = [&](EWeaponType T) -> float
	{
		if (T == EWeaponType::EWT_Flag || T == EWeaponType::EWT_MAX) return 0.f;
		if (!bHasWeapon) return 12.f;
		if (bShop)
		{
			// One pistol and one big gun: worth a walk only if it is better than the one it takes the place of
			if (T == EWeaponType::EWT_Pistol) return 0.f;
			const EWeaponType Big = Prim != EWeaponType::EWT_Pistol ? Prim : bHasSec ? Sec : EWeaponType::EWT_Pistol;
			if (Big == EWeaponType::EWT_Pistol) return 8.f + WeaponBaseValue(T);
			return WeaponBaseValue(T) > WeaponBaseValue(Big) + 1.f ? 5.f : 0.f;
		}
		if (T == Prim || (bHasSec && T == Sec)) return 0.f;
		const float V = WeaponBaseValue(T);
		const float CurBest = FMath::Max(WeaponBaseValue(Prim), bHasSec ? WeaponBaseValue(Sec) : 0.f);
		if (CurBest <= 2.5f) return 8.f + V; // only a pistol: anything is an upgrade
		if (!bHasSec) return V >= 2.5f ? V + 3.f : 1.5f; // a second gun on the back is always worth having
		// Both slots full: worth it if it beats the weaker of the two (that one gets replaced, see UpdateFetch)
		const float Worst = FMath::Min(WeaponBaseValue(Prim), WeaponBaseValue(Sec));
		return V > Worst + 0.5f ? (V - Worst) * 2.f + 2.f : 0.f;
	};

	constexpr float Threshold = 1.2f;
	float BestScore = Threshold;
	AActor* BestItem = nullptr;
	FVector BestLocation = FVector::ZeroVector;
	float BestWaitUntil = 0.f;

	int32 WeaponsInRange = 0;
	float BestWeaponScore = 0.f;
	FString BestWeaponName;
	for (const TWeakObjectPtr<AWeapon>& Weak : GItemCache.Weapons)
	{
		AWeapon* W = Weak.Get();
		if (!IsLooseWeapon(W) || FetchBlacklist.Contains(W)) continue;
		const float Dist = FVector::Dist(MyLocation, W->GetActorLocation());
		if (Dist > Radius) continue;
		++WeaponsInRange;
		{
			const float S = WantWeapon(W->GetWeaponType()) * Falloff(Dist) * DangerFactor(W->GetActorLocation());
			if (S > BestWeaponScore) { BestWeaponScore = S; BestWeaponName = FString::Printf(TEXT("%s@%.0f"), *W->GetClass()->GetName(), Dist); }
		}
		const float Score = WantWeapon(W->GetWeaponType()) * Falloff(Dist) * DangerFactor(W->GetActorLocation());
		if (Score > BestScore)
		{
			BestScore = Score; BestItem = W; BestLocation = W->GetActorLocation(); BestWaitUntil = 0.f;
		}
	}

	for (const TWeakObjectPtr<APickUp>& Weak : GItemCache.Pickups)
	{
		APickUp* P = Weak.Get();
		if (P == nullptr || P->IsActorBeingDestroyed() || FetchBlacklist.Contains(P)) continue;
		const float Dist = FVector::Dist(MyLocation, P->GetActorLocation());
		if (Dist > Radius) continue;
		float Want = 0.f;
		if (const AAmmoPickUp* Ammo = Cast<AAmmoPickUp>(P))
		{
			EWeaponType A = Ammo->GetAmmoWeaponType();
			if (bHasWeapon && A != Prim && !(bHasSec && A == Sec) && RoundsFit(A, Prim)) A = Prim;
			if (bHasWeapon && A == Prim)
			{
				const float Need = Carried <= 0 ? 1.f : FMath::Clamp(1.f - Carried / (float)FMath::Max(Cap * 3, 30), 0.f, 1.f);
				Want = 9.f * Need;
			}
			else if (bHasSec && A == Sec)
			{
				Want = 5.f * FMath::Clamp(1.f - SecRounds / 10.f, 0.f, 1.f);
			}
		}
		else if (const AGrenadePickUp* Nade = Cast<AGrenadePickUp>(P))
		{
			// Frags are worth a detour when low; smokes only a small one
			Want = Nade->IsSmoke() ? (Smokes < 1 ? 2.5f : 0.f) : (Frags < 2 ? 4.f : (Frags < 4 ? 2.f : 0.f));
		}
		else
		{
			// Blueprint buff pickups (health, shield, speed, jump...): judged by class name
			const FString Name = P->GetClass()->GetName();
			if (Name.Contains(TEXT("Health")) || Name.Contains(TEXT("Heal")))
			{
				Want = (1.f - HealthFrac) * 10.f;
			}
			else if (Name.Contains(TEXT("Shield")))
			{
				Want = 3.f + (1.f - HealthFrac) * 3.f;
			}
			else if (Name.Contains(TEXT("Speed")) || Name.Contains(TEXT("Jump")))
			{
				Want = 2.5f;
			}
			else
			{
				Want = HealthFrac < 0.6f ? 6.f : 1.5f;
			}
		}
		const float Score = Want * Falloff(Dist) * DangerFactor(P->GetActorLocation());
		if (Score > BestScore)
		{
			BestScore = Score; BestItem = P; BestLocation = P->GetActorLocation(); BestWaitUntil = 0.f;
		}
	}

	// Empty weapon racks: be there when they respawn (skilled bots only)
	if (Preset.RespawnAwareness > 0.f)
	{
		for (const FBotRack& Rack : GItemCache.Racks)
		{
			if (Rack.VanishTime < 0.0 || Rack.RespawnDelay <= 0.f) continue;
			const float Dist = FVector::Dist(MyLocation, Rack.Location);
			if (Dist > Radius) continue;
			const float TimeUntil = (float)(Rack.VanishTime + Rack.RespawnDelay - Now);
			if (TimeUntil > Dist / 450.f + (BotSplit::IsOn() ? 1.5f : 5.f) || TimeUntil < -20.f) continue;
			if (FMath::FRand() > Preset.RespawnAwareness) continue;
			const float Score = WantWeapon(Rack.Type) * Falloff(Dist) * 0.8f * DangerFactor(Rack.Location);
			if (Score > BestScore)
			{
				BestScore = Score; BestItem = nullptr; BestLocation = Rack.Location;
				BestWaitUntil = Now + FMath::Max(TimeUntil, 0.f) + (BotSplit::IsOn() ? 4.f + Dist / 450.f : 12.f);   // no standing about at an empty rack
			}
		}
	}

	UE_LOG(LogTemp, Verbose, TEXT("[BotItems] %s state=%d radius=%.0f hand=%d back=%d(has %d) cache=%d inRange=%d bestWeapon=%s score=%.2f -> %s"),
		*Pawn->GetName(), (int32)State, Radius, (int32)Prim, (int32)Sec, bHasSec ? 1 : 0, GItemCache.Weapons.Num(), WeaponsInRange,
		BestWeaponName.IsEmpty() ? TEXT("-") : *BestWeaponName, BestWeaponScore,
		BestItem ? *BestItem->GetClass()->GetName() : (BestWaitUntil > 0.f ? TEXT("wait at rack") : TEXT("nothing")));
	if (BestItem == nullptr && BestWaitUntil <= 0.f) return false;
	FVector OnNav;
	if (!ProjectToNav(BestLocation, OnNav))
	{
		if (BestItem) FetchBlacklist.Add(BestItem, Now + 30.f);
		return false;
	}
	// Only items a soldier can walk to: a gun on a floor with no way up made bots wait at the door below it, over and over
	const UNavigationPath* Way = UNavigationSystemV1::FindPathToLocationSynchronously(World, MyLocation, OnNav, Pawn);
	if (Way == nullptr || !Way->IsValid()) return false;   // the bot stands off the walkable ground itself (a ladder, a roof): try again later
	if (Way->IsPartial())
	{
		UE_LOG(LogTemp, Log, TEXT("[BotItems] %s skips %s at %s: no way there"), *Pawn->GetName(), *GetNameSafe(BestItem), *OnNav.ToCompactString());
		if (BestItem) FetchBlacklist.Add(BestItem, Now + 120.f);
		return false;
	}
	EnterFetch(BestItem, OnNav, BestWaitUntil, Now);
	return true;
}

bool UBotBrainComponent::IsFetchCommitted(const AShooterCharacter* Pawn) const
{
	if (Pawn == nullptr) return false;
	// With nothing to shoot with, the item is the only thing that helps
	int32 Mag = 0, Cap = 0, Carried = 0;
	bool bAuto = true, bSecUsable = false;
	if (!Pawn->GetBotWeaponStatus(Mag, Cap, Carried, bAuto, bSecUsable) || (Mag + Carried <= 0 && !bSecUsable)) return true;
	// Otherwise only the last step, when it is as good as in hand. Waiting at an empty rack, or an item on the floor above, never goes before an enemy in view
	const FVector Away = FetchLocation - Pawn->GetActorLocation();
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	return FetchTarget.IsValid() && Away.Size2D() < 220.f && FMath::Abs(Away.Z) < 150.f && (FetchArriveTime < 0.f || Now - FetchArriveTime < 0.6f);
}

bool UBotBrainComponent::IsUnderArmed(AShooterCharacter* Pawn) const
{
	EWeaponType Prim = EWeaponType::EWT_Pistol, Sec = EWeaponType::EWT_Pistol;
	bool bHasSec = false;
	int32 SecRounds = 0, Frags = 0, Smokes = 0;
	if (!Pawn->GetBotLoadout(Prim, bHasSec, Sec, SecRounds, Frags, Smokes)) return true;
	int32 Mag = 0, Cap = 0, Carried = 0;
	bool bAuto = true, bSecUsable = false;
	Pawn->GetBotWeaponStatus(Mag, Cap, Carried, bAuto, bSecUsable);
	if (Mag + Carried <= 0 && !bSecUsable) return true;
	return Prim == EWeaponType::EWT_Pistol && (!bHasSec || Sec == EWeaponType::EWT_Pistol);
}

bool UBotBrainComponent::TryOpportunisticFetch(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	if (Now < NextItemScanTime || Now - AI->GetLastDamageTime() < 2.f) return false;
	NextItemScanTime = Now + FMath::FRandRange(1.5f, 2.5f);
	return TryStartFetch(Pawn, AI, Now, IsUnderArmed(Pawn) ? -1.f : 2200.f);
}

void UBotBrainComponent::EnterFetch(AActor* Item, const FVector& Location, float WaitUntil, float Now)
{
	EnterState(EBotBrainState::Fetch, Now);
	StopFiring(CachedPawn.Get());
	FetchTarget = Item;
	FetchLocation = Location;
	FetchWaitUntil = WaitUntil;
	FetchArriveTime = -1.f;
	bFetchPreSwapDone = false;
}

void UBotBrainComponent::UpdateFetch(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	auto Finish = [&](bool bBlacklist)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[BotItems] %s fetch ended after %.1fs blacklist=%d arrived=%d item=%s"), *Pawn->GetName(),
			Now - StateEnterTime, bBlacklist ? 1 : 0, FetchArriveTime >= 0.f ? 1 : 0, FetchTarget.IsValid() ? *FetchTarget->GetClass()->GetName() : TEXT("gone"));
		if (bBlacklist)
		{
			if (AActor* Item = FetchTarget.Get()) FetchBlacklist.Add(Item, Now + 30.f);
		}
		Pawn->SetBotSprint(false);
		NextItemScanTime = Now + 1.5f;
		EnterRoam(Now);
	};

	AActor* Item = FetchTarget.Get();
	const bool bWaitingForRack = FetchWaitUntil > 0.f && Item == nullptr;
	if (Now - StateEnterTime > 35.f) { Finish(true); return; }
	if (!bWaitingForRack)
	{
		if (Item == nullptr || Item->IsActorBeingDestroyed()) { Finish(false); return; }
		if (const AWeapon* W = Cast<AWeapon>(Item))
		{
			if (!IsLooseWeapon(W)) { Finish(false); return; }
		}
	}

	if (FetchArriveTime < 0.f)
	{
		if (!bHasMoveGoal)
		{
			FVector Dest;
			if (!ProjectToNav(FetchLocation, Dest) || !MoveTo(AI, Dest, 50.f)) { Finish(true); return; }
		}
		Pawn->SetBotSprint(FVector::Dist2D(Pawn->GetActorLocation(), FetchLocation) > 700.f);
		if (FVector::Dist2D(Pawn->GetActorLocation(), FetchLocation) < 110.f || HasArrived(Pawn, AI, 150.f))
		{
			FetchArriveTime = Now;
			StopMoving(AI);
			Pawn->SetBotSprint(false);
		}
		return;
	}

	if (bWaitingForRack)
	{
		// Standing at an empty rack: grab whatever respawns here
		RefreshItemCache(GetWorld(), Now);
		for (const TWeakObjectPtr<AWeapon>& Weak : GItemCache.Weapons)
		{
			AWeapon* W = Weak.Get();
			if (IsLooseWeapon(W) && FVector::DistSquared(W->GetActorLocation(), FetchLocation) < 250.f * 250.f)
			{
				FetchTarget = W;
				FetchArriveTime = Now;
				return;
			}
		}
		if (Now > FetchWaitUntil) Finish(false);
		return;
	}

	if (AWeapon* W = Cast<AWeapon>(Item))
	{
		EWeaponType Prim = EWeaponType::EWT_Pistol, Sec = EWeaponType::EWT_Pistol;
		bool bHasSec = false;
		int32 SecRounds = 0, Frags = 0, Smokes = 0;
		const bool bHasWeapon = Pawn->GetBotLoadout(Prim, bHasSec, Sec, SecRounds, Frags, Smokes);
		// Both slots full: the gun in hand is the one replaced, so put the better gun on the back first
		if (bHasWeapon && bHasSec && !bFetchPreSwapDone && !SearchShop::IsHere(GetWorld()) && WeaponBaseValue(Prim) > WeaponBaseValue(Sec))
		{
			bFetchPreSwapDone = true;
			Pawn->BotSwapWeapon();
			return;
		}
		if (Pawn->BotEquipOverlappingWeapon(W))
		{
			UE_LOG(LogTemp, Verbose, TEXT("[BotItems] %s picked up %s"), *Pawn->GetName(), *W->GetClass()->GetName());
			// With one gun the pickup goes on the back: take it in hand (it was fetched because it is wanted)
			EWeaponType NewPrim = Prim, NewSec = Sec;
			bool bNowHasSec = false;
			if (Pawn->GetBotLoadout(NewPrim, bNowHasSec, NewSec, SecRounds, Frags, Smokes) && bNowHasSec && !bHasSec
				&& NewSec == W->GetWeaponType() && NewSec != EWeaponType::EWT_Pistol)
			{
				Pawn->BotSwapWeapon();
			}
			Finish(false);
			return;
		}
	}
	if (APickUp* P = Cast<APickUp>(Item))
	{
		const float Dist = FVector::Dist(Pawn->GetActorLocation(), P->GetActorLocation());
		if (Dist < 260.f)
		{
			// Standing at it but the sphere did not fire (sphere offset, arrived before it armed): collect it directly
			P->BotTouch(Pawn);
			if (P->IsConsumed() || P->IsActorBeingDestroyed())
			{
				UE_LOG(LogTemp, Verbose, TEXT("[BotItems] %s collected %s"), *Pawn->GetName(), *P->GetClass()->GetName());
				Finish(false);
				return;
			}
		}
		if (!bFetchPreSwapDone && Now - FetchArriveTime > 0.6f)
		{
			bFetchPreSwapDone = true;
			UE_LOG(LogTemp, Verbose, TEXT("[BotItems] %s at %s but not collected: dist=%.0f dz=%.0f overlapping=%d"), *Pawn->GetName(),
				*P->GetClass()->GetName(), Dist, P->GetActorLocation().Z - Pawn->GetActorLocation().Z, Pawn->IsOverlappingActor(P) ? 1 : 0);
			MoveTo(AI, P->GetActorLocation(), 5.f);
		}
	}
	if (Now - FetchArriveTime > 4.f)
	{
		Finish(true); // the pickup did not trigger (blocked / not reachable)
	}
}

bool UBotBrainComponent::ChooseWeaponForRange(AShooterCharacter* Pawn, bool bEngaging, float Now)
{
	if (Now < NextSwapCheckTime) return false;
	NextSwapCheckTime = Now + 0.75f;
	EWeaponType Prim, Sec;
	bool bHasSec;
	int32 SecRounds, Frags, Smokes;
	if (!Pawn->GetBotLoadout(Prim, bHasSec, Sec, SecRounds, Frags, Smokes) || !bHasSec || SecRounds <= 0) return false;
	int32 Mag = 0, Cap = 0, Carried = 0;
	bool bAuto = true, bSecUsable = false;
	if (!Pawn->GetBotWeaponStatus(Mag, Cap, Carried, bAuto, bSecUsable)) return false;

	const float Range = (bEngaging && LastEngageRange > 0.f) ? LastEngageRange : 1200.f;
	const float PrimScore = (Mag > 0 || Carried > 0) ? WeaponRangeScore(Prim, Range) : 0.f;
	const float SecScore = WeaponRangeScore(Sec, Range);
	if (SecScore > PrimScore + 1.5f)
	{
		Pawn->BotSwapWeapon();
		return true;
	}
	return false;
}

// ================== grenades ==================

bool UBotBrainComponent::PlanGrenade(AShooterCharacter* Pawn, AShooterAIController* AI, const FVector& TargetPoint, bool bSmoke, float Now)
{
	UWorld* World = GetWorld();
	if (World == nullptr) return false;
	const FVector Start = Pawn->GetPawnViewLocation();
	const FVector MyLocation = Pawn->GetActorLocation();
	// As fast as the grenade in that slot really flies
	const UCombatComponent* Hand = Pawn->GetCombatComponent();
	const TSubclassOf<AProjectile> Thrown = Hand ? Hand->GetSlotClass(bSmoke) : nullptr;
	const UProjectileMovementComponent* Flight = Thrown ? Thrown->GetDefaultObject<AProjectile>()->GetProjectileMovement() : nullptr;
	const float Speed = Flight ? Flight->InitialSpeed : 2000.f;
	const float Gravity = -World->GetGravityZ();

	// Only the flat throw. The other solution is a mortar shot at 70 degrees and more: they stood there staring at the sky to line it up
	const int32 Arcs = BotLooks::IsCalm() ? 1 : 2;
	for (int32 Arc = 0; Arc < Arcs; ++Arc)
	{
		FVector Dir;
		if (!SolveLaunchDir(Start, TargetPoint, Speed, Gravity, Arc == 1, Dir)) continue;

		FPredictProjectilePathParams Params;
		Params.StartLocation = Start - FVector(0.f, 0.f, 25.f) + Dir * 50.f;
		Params.LaunchVelocity = Dir * Speed;
		Params.bTraceWithCollision = true;
		Params.ProjectileRadius = 10.f;
		Params.MaxSimTime = 4.f;
		Params.bTraceWithChannel = true;
		Params.TraceChannel = ECollisionChannel::ECC_Visibility;
		Params.bTraceComplex = true;   // as the grenade itself flies
		Params.ActorsToIgnore.Add(Pawn);
		Params.SimFrequency = 15.f;
		Params.OverrideGravityZ = World->GetGravityZ();
		FPredictProjectilePathResult Result;
		UGameplayStatics::PredictProjectilePath(this, Params, Result);
		if (Result.PathData.Num() == 0) continue;
		const FVector Landing = Result.HitResult.bBlockingHit ? FVector(Result.HitResult.ImpactPoint) : Result.PathData.Last().Location;

		if (FVector::Dist(Landing, TargetPoint) > (bSmoke ? 450.f : 350.f)) continue;
		if (!bSmoke)
		{
			if (FVector::Dist(Landing, MyLocation) < GrenadeSelfSafeDistance) continue;
			bool bFriendNear = false;
			for (TActorIterator<AShooterCharacter> It(World); It; ++It)
			{
				const AShooterCharacter* Other = *It;
				if (Other == nullptr || Other == Pawn || Other->IsElimed()) continue;
				if (!AI->IsEnemy(Other) && FVector::Dist(Other->GetActorLocation(), Landing) < GrenadeFriendSafeDistance)
				{
					bFriendNear = true;
					break;
				}
			}
			if (bFriendNear) return false; // never frag near an ally, whatever the arc
		}
		GrenadeAimDir = Dir;
		GrenadeAimPoint = Start + Dir * 2000.f;
#if !UE_BUILD_SHIPPING
		UE_LOG(LogTemp, Log, TEXT("[BotItems] plans a throw %.0f degrees up"), FMath::RadiansToDegrees(FMath::Asin(Dir.Z)));
#endif
		return true;
	}
	return false;
}

void UBotBrainComponent::CancelGrenadeThrow(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	GrenadePhase = EGrenadePhase::None;
	AI->ClearLookOverride();
	GrenadeCooldownEnd = FMath::Max(GrenadeCooldownEnd, Now + 2.f);
}

void UBotBrainComponent::UpdateGrenades(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	UCombatComponent* Combat = Pawn->GetCombatComponent();
	const UBotAimComponent* Aim = AI->GetBotAim();
	if (Combat == nullptr || Aim == nullptr) return;
	const FBotDifficultyPreset& Preset = Aim->GetPreset();
	const ECombatState CombatState = Pawn->GetCombatState();

	if (GrenadePhase != EGrenadePhase::None)
	{
		if (Pawn->IsHoldingTheFlag())
		{
			CancelGrenadeThrow(Pawn, AI, Now);
			return;
		}
		AI->SetLookOverride(GrenadeAimPoint, true); // re-applied every tick: a state change clears it
		switch (GrenadePhase)
		{
		case EGrenadePhase::Aiming:
		{
			if (Now - GrenadePhaseStart > 2.5f) { CancelGrenadeThrow(Pawn, AI, Now); return; }
			const bool bAligned = FVector::DotProduct(AI->GetControlRotation().Vector(), GrenadeAimDir) >= FMath::Cos(FMath::DegreesToRadians(4.f));
			if (bAligned && CombatState == ECombatState::ECS_Unoccupied)
			{
				// Same press / hold / release flow as a player (hold-to-aim grenades)
				if (bGrenadeSmoke) Combat->SmokeGrenadeButtonPressed(); else Combat->GrenadeButtonPressed();
				if (Pawn->GetCombatState() == ECombatState::ECS_ThrowingGernade)
				{
					GrenadePhase = EGrenadePhase::Holding;
					GrenadePhaseStart = Now;
				}
				else
				{
					CancelGrenadeThrow(Pawn, AI, Now);
				}
			}
			return;
		}
		case EGrenadePhase::Holding:
			if (CombatState != ECombatState::ECS_ThrowingGernade)
			{
				CancelGrenadeThrow(Pawn, AI, Now);
			}
			else if (Now - GrenadePhaseStart >= 0.6f)
			{
				if (bGrenadeSmoke) Combat->SmokeGrenadeButtonReleased(); else Combat->GrenadeButtonReleased();
				GrenadePhase = EGrenadePhase::Releasing;
				GrenadePhaseStart = Now;
			}
			return;
		case EGrenadePhase::Releasing:
			if (CombatState != ECombatState::ECS_ThrowingGernade || Now - GrenadePhaseStart > 3.f)
			{
				GrenadePhase = EGrenadePhase::None;
				AI->ClearLookOverride();
				GrenadeCooldownEnd = Now + Preset.GrenadeCooldown * FMath::FRandRange(0.9f, 1.3f);
			}
			return;
		default:
			return;
		}
	}

	// Agreed with the team: smoke or flash into the site before going in
	if (Now < SearchThrowUntil && CombatState == ECombatState::ECS_Unoccupied && State != EBotBrainState::Engage)
	{
		if (PlanGrenade(Pawn, AI, SearchThrowAt, true, Now))
		{
			SearchThrowUntil = 0.f;
			bGrenadeSmoke = true;
			GrenadePhase = EGrenadePhase::Aiming;
			GrenadePhaseStart = Now;
			StopFiring(Pawn);
			Pawn->SetBotSprint(false);
			UE_LOG(LogTemp, Log, TEXT("[Tactics] throws %s in"), Combat->HasFlash() ? TEXT("a flash") : TEXT("smoke"));
			return;
		}
	}

	// ---- decide whether to start a throw (about once a second) ----
	if (Now < NextGrenadeCheckTime) return;
	NextGrenadeCheckTime = Now + FMath::FRandRange(0.8f, 1.4f);

	FBotTargetMemory Target;
	const bool bHaveTarget = AI->GetBestTarget(Target) && Target.Actor.IsValid();
	if (bHaveTarget)
	{
		// Camper tracking: how long this enemy has stayed within 150 uu of one spot
		if (CamperTarget.Get() != Target.Actor.Get() || FVector::DistSquared(CamperAnchor, Target.Actor->GetActorLocation()) > 150.f * 150.f)
		{
			CamperTarget = Target.Actor;
			CamperAnchor = Target.Actor->GetActorLocation();
			CamperSince = Now;
		}
	}
	else
	{
		CamperTarget.Reset();
		return;
	}
	if (Now < GrenadeCooldownEnd || CombatState != ECombatState::ECS_Unoccupied || Pawn->IsHoldingTheFlag()) return;

	EWeaponType Prim, Sec;
	bool bHasSec;
	int32 SecRounds, Frags = 0, Smokes = 0;
	if (!Pawn->GetBotLoadout(Prim, bHasSec, Sec, SecRounds, Frags, Smokes)) return;

	const float Age = Now - Target.LastPerceivedTime;
	if (!Target.bCurrentlyVisible && Age > 4.f) return;
	const FVector MyLocation = Pawn->GetActorLocation();
	const FVector TargetLocation = Target.bCurrentlyVisible ? Target.Actor->GetActorLocation() : Target.LastKnownLocation;
	const float Dist = FVector::Dist(MyLocation, TargetLocation);
	const float HealthFrac = Pawn->getMaxHealth() > 1.f ? Pawn->getHealth() / Pawn->getMaxHealth() : 1.f;

	auto BeginThrow = [&](bool bSmoke)
	{
		bGrenadeSmoke = bSmoke;
		GrenadePhase = EGrenadePhase::Aiming;
		GrenadePhaseStart = Now;
		StopFiring(Pawn);
		Pawn->SetBotSprint(false);
	};

	// Flash: into the corner an enemy has just gone behind, or at one it stands against
	const bool bFlash = Combat->HasFlash();
	if (bFlash && Smokes > 0 && Dist > 600.f && Dist < 2100.f && (Target.bCurrentlyVisible ? HealthFrac < 0.6f : Target.LastSense != EBotSenseSource::Hearing) && FMath::FRand() <= Preset.SmokeChance * 0.7f)
	{
		if (PlanGrenade(Pawn, AI, TargetLocation - FVector(0.f, 0.f, 60.f), true, Now)) { BeginThrow(true); return; }
	}

	// Smoke to break line of sight when hurt and still under fire
	if (!bFlash && Smokes > 0 && HealthFrac < 0.4f && Target.bCurrentlyVisible && Dist > 700.f && Dist < 2500.f && FMath::FRand() <= Preset.SmokeChance)
	{
		const FVector Flat = FVector(TargetLocation.X - MyLocation.X, TargetLocation.Y - MyLocation.Y, 0.f).GetSafeNormal();
		const FVector Point = MyLocation + Flat * FMath::Clamp(Dist * 0.45f, 450.f, 900.f) - FVector(0.f, 0.f, 80.f);
		if (PlanGrenade(Pawn, AI, Point, true, Now))
		{
			BeginThrow(true);
			RetreatUntil = Now + 6.f;
			return;
		}
	}

	if (Frags <= 0 || Dist < 900.f || Dist > 3200.f) return;

	const bool bBehindCover = !Target.bCurrentlyVisible && Age < 4.f && Target.LastSense != EBotSenseSource::Hearing;
	int32 Grouped = 0;
	for (const FBotTargetMemory& M : AI->GetTargetMemory())
	{
		if (M.Actor.IsValid() && Now - M.LastPerceivedTime < 3.f && FVector::DistSquared(M.LastKnownLocation, TargetLocation) < 600.f * 600.f)
		{
			++Grouped;
		}
	}
	const bool bGroup = Grouped >= 2;
	const bool bCamper = Target.bCurrentlyVisible && Now - CamperSince >= 3.f;
	if (!bBehindCover && !bGroup && !bCamper) return;
	if (FMath::FRand() > Preset.GrenadeChance * (bGroup ? 1.5f : 1.f)) return;

	const FVector Error2D = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal() * FMath::FRandRange(0.f, Preset.GrenadeAimErrorUU);
	const FVector Point = TargetLocation - FVector(0.f, 0.f, 80.f) + Error2D;
	if (PlanGrenade(Pawn, AI, Point, false, Now))
	{
		BeginThrow(false);
	}
}
