// Test: "gun.Air" writes how wide the gun in the hands shoots right now, and how many of 4000 shots at somebody's chest would hit them 10, 20 and 40 m away

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/ShooterComponent/CombatComponent.h"

#if !UE_BUILD_SHIPPING
DEFINE_LOG_CATEGORY_STATIC(LogAirShot, Display, All);

static FAutoConsoleCommandWithWorldAndArgs GAirShot(TEXT("gun.Air"), TEXT("Test: the cone of the gun now, standing or in a jump"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		const UCombatComponent* Arms = Me ? Me->GetCombat() : nullptr;
		const AWeapon* Gun = Me ? Me->GetEqiuppedWeapon() : nullptr;
		if (Arms == nullptr || Gun == nullptr) return;
		FString Hits;
		for (const bool bAimed : { false, true })
		{
			const float Cone = Arms->GetSpreadDeg(bAimed);
			Hits += FString::Printf(TEXT(" | %s %.2f deg:"), bAimed ? TEXT("aimed") : TEXT("hip"), Cone);
			for (const float Away : { 1000.f, 2000.f, 4000.f })
			{
				int32 In = 0;
				for (int32 i = 0; i < 4000; ++i)
				{
					const FVector Way = AWeapon::RandomDirInCone(FVector::ForwardVector, Cone, Arms->GetAirShare());
					const double Side = Way.Y / Way.X * Away, Up = Way.Z / Way.X * Away;
					In += FMath::Abs(Side) < 25. && Up < 50. && Up > -125.;
				}
				Hits += FString::Printf(TEXT(" %.0f%%"), In / 40.f);
			}
		}
		UE_LOG(LogAirShot, Display, TEXT("[Air] %s %s share %.2f vz %.0f%s"), Args.Num() ? *Args[0] : TEXT(""), *Gun->GetClass()->GetName(), Arms->GetAirShare(), Me->GetVelocity().Z, *Hits);
	}));
#endif
