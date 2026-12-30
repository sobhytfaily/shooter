// Test: does every attachment really do to the gun what the weapons page says? "gun.Truth" puts each one on each gun it fits and measures
// the gun itself: kick, cone, damage over distance, speeds, rounds. Host only, in a match. docs/systems/attachments.md

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Shooter/Loadout/GunSetups.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/GunStats.h"
#include "Shooter/Weapon/WeaponAttachment.h"

DEFINE_LOG_CATEGORY_STATIC(LogGunTruth, Display, All);

namespace GunTruth
{
	struct FMeasured { float Up = 0.f, Side = 0.f, Hip = 0.f, Aimed = 0.f, Range = 0.f, Aim = 0.f, Move = 0.f, Reload = 0.f, Rounds = 0.f; };

	FMeasured Measure(AShooterCharacter& Me, AWeapon& Gun)
	{
		FMeasured Out;
		// The same dice for every gun, so only the gun makes a difference
		FMath::RandInit(11);
		float Return = 0.f;
		static float Start = 1000.f;
		Start += 10.f;   // a new burst
		for (int32 i = 0; i < 30; ++i) { const FVector2D Kick = Gun.TakeRecoil(Start + i * 0.1f, Return); Out.Up += Kick.Y; Out.Side += FMath::Abs(Kick.X); }
		UCombatComponent* Combat = Me.GetCombat();
		AWeapon* const InHand = Combat->TakeForTest(&Gun);
		Out.Hip = Combat->GetSpreadDeg(false);
		Out.Aimed = Combat->GetSpreadDeg(true);
		Out.Move = Me.GetGroundMoveSpeed(false, true);
		Combat->TakeForTest(InHand);
		float Low = 0.f, High = 40000.f;   // where a hit has lost half of what it can lose
		const float Near = Gun.CalculateDamageWithFalloff(0.f, 100.f), Half = (Near + Gun.CalculateDamageWithFalloff(High, 100.f)) * 0.5f;
		if (Near - Half > 0.1f) for (int32 i = 0; i < 40; ++i) { const float Mid = (Low + High) * 0.5f; (Gun.CalculateDamageWithFalloff(Mid, 100.f) > Half ? Low : High) = Mid; }
		else Low = 0.f;
		Out.Range = Low;
		Out.Aim = Gun.GetAimSpeed();
		Out.Reload = Gun.ReloadSpeed;
		Out.Rounds = Gun.GetMagCapacity();
		return Out;
	}

	void Run(UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (Me == nullptr || !Me->HasAuthority() || Me->GetCombat() == nullptr) return;
		int32 Checked = 0, Wrong = 0, Idle = 0;
		for (const TCHAR* Key : { TEXT("ar"), TEXT("ak"), TEXT("lmg"), TEXT("smg"), TEXT("shotgun"), TEXT("sniper"), TEXT("pistol"), TEXT("glock"), TEXT("deagle"), TEXT("marksman"), TEXT("rocket"), TEXT("launcher") })
		{
			const TSubclassOf<AWeapon> Class = GunSetup::ClassOf(Key);
			FActorSpawnParameters How;
			How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AWeapon* Gun = Class ? World->SpawnActor<AWeapon>(Class, Me->GetActorLocation() + FVector(0.f, 0.f, 4000.f), FRotator::ZeroRotator, How) : nullptr;
			if (Gun == nullptr) continue;
			const FMeasured Bare = Measure(*Me, *Gun);
			UE_LOG(LogGunTruth, Display, TEXT("[Truth] %s bare: up %.2f side %.2f hip %.2f aimed %.2f half damage lost at %.0f aim %.2f sprint %.0f reload %.2f rounds %.0f"), Key, Bare.Up, Bare.Side, Bare.Hip, Bare.Aimed, Bare.Range, Bare.Aim, Bare.Move, Bare.Reload, Bare.Rounds);
			UE_LOG(LogGunTruth, Display, TEXT("[Truth] %s reload takes %.2f s"), Key, FGunStats::Of(Gun, {}).ReloadTime);
			TSet<UWeaponAttachment*> All;
			for (const FAttachMount& Mount : Gun->Mounts) for (const FAttachFit& Fit : Mount.Fits) if (Fit.What) All.Add(Fit.What);
			TMap<FName, FString> Reticles;   // every sight has its own, or they all look the same
			for (UWeaponAttachment* What : All)
			{
				if (What->Sight.bSight && What->Sight.bDot && What->Slot == EAttachSlot::Optic)
				{
					FString& Other = Reticles.FindOrAdd(What->Sight.Reticle);
					if (What->Sight.Reticle.IsNone() || !Other.IsEmpty()) { UE_LOG(LogGunTruth, Display, TEXT("[Truth] WRONG %s %s: reticle %s, also that of %s"), Key, *What->GetName(), *What->Sight.Reticle.ToString(), *Other); ++Wrong; }
					Other = What->GetName();
				}
				for (int32 i = 0; i <= (int32)EAttachSlot::Charm; ++i) Gun->Detach((EAttachSlot)i);
				if (!Gun->Attach(What)) { UE_LOG(LogGunTruth, Display, TEXT("[Truth] WRONG %s %s does not go on"), Key, *What->GetName()); ++Wrong; continue; }
				const FMeasured Now = Measure(*Me, *Gun);
				const FGunStats Stats = FGunStats::Of(Gun, { What });
				++Checked;
				FString Says;
				auto Same = [&](const TCHAR* Name, float Own, float With, float Promised, bool bHas = true)
				{
					const float Real = Own > 0.0001f ? With / Own : 1.f;
					if (!FMath::IsNearlyEqual(Real, 1.f, 0.002f)) Says += FString::Printf(TEXT(" %s x%.2f"), Name, Real);
					if (bHas && !FMath::IsNearlyEqual(Real, Promised, 0.012f)) { UE_LOG(LogGunTruth, Display, TEXT("[Truth] WRONG %s %s: %s is x%.3f, promised x%.3f"), Key, *What->GetName(), Name, Real, Promised); ++Wrong; }
				};
				Same(TEXT("climb"), Bare.Up, Now.Up, What->Recoil);
				Same(TEXT("sideways"), Bare.Side, Now.Side, What->SideRecoil);
				const AWeapon* Plain = Class.GetDefaultObject();
				Same(TEXT("hip cone"), Bare.Hip, Now.Hip, What->Hip * (What->bLaser && !Plain->bHasLaser && Me->GetCombat()->IsLaserOn() ? Plain->LaserSpread : 1.f), Bare.Hip > 0.01f);
				Same(TEXT("aimed cone"), Bare.Aimed, Now.Aimed, What->Spread, Bare.Aimed > 0.01f);
				Same(TEXT("range"), Bare.Range, Now.Range, 1.f + Stats.Change[FGunStats::Range]);
				Same(TEXT("aim speed"), Bare.Aim, Now.Aim, 1.f + Stats.Change[FGunStats::Handling]);
				Same(TEXT("move speed"), Bare.Move, Now.Move, 1.f + Stats.Change[FGunStats::Mobility]);
				Same(TEXT("reload speed"), Bare.Reload, Now.Reload, 1.f + Stats.Change[FGunStats::Reload]);
				Same(TEXT("rounds"), Bare.Rounds, Now.Rounds, 1.f + Stats.Change[FGunStats::Magazine]);
				// Said on the page, and nothing behind it
				if (What->Reach != 1.f && Bare.Range <= 0.f) Says += TEXT(" (range means nothing here)");
				const bool bOther = What->SilentShots.Num() || What->Flash < 1.f || What->CrouchRecoil != 1.f || What->bLaser || What->bLight || What->Sight.bSight;
				if (Says.IsEmpty() && !bOther && What->Slot != EAttachSlot::Charm) { ++Idle; Says = TEXT(" NOTHING"); }
				UE_LOG(LogGunTruth, Display, TEXT("[Truth] %s %s:%s | %s"), Key, *What->GetName(), *Says, *What->Note);
			}
			Gun->Destroy();
		}
		UE_LOG(LogGunTruth, Display, TEXT("[Truth] done: %d checked, %d wrong, %d do nothing"), Checked, Wrong, Idle);
	}

	static FAutoConsoleCommandWithWorldAndArgs Command(TEXT("gun.Truth"), TEXT("Measures what every attachment does on every gun and compares it with what the weapons page says"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { Run(World); }));
}
#endif
