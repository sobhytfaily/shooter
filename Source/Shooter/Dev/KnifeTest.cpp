// Tests of the knife (docs/systems/knives.md), host only, in a match with bots:
//   knife.Truth                     checks by itself: one hit kills, the reach, walls, teammates, the pace, that no gun gets the credit, and what is in the hand after
//                                   a grenade, a swap, dropping guns and a death. High above the map, so nothing of it is in the way
//   Shooter.Knife <name> [finish]   puts that knife into the own hand
//   Shooter.Test.KnifeState <word>  what every soldier holds, as this machine sees it
//   Shooter.Test.BombSite            host: the bomb and a place to plant it for the one from another machine, or for the own soldier if there is none
//   Shooter.Test.ToLadder            host: the same one hangs on a ladder
//   Shooter.Test.KnifeCheat <how>    on a client with the knife out: tells the server a hit that never was (far, eye, twice, none). Nobody may die of it

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/Levels/LevelGuns.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/Loadout/GunSetups.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/ShooterComponent/LagCompensationComponent.h"
#include "Shooter/Search/BombSite.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/ShooterComponent/Ladder.h"
#include "Shooter/ShooterComponent/ShooterMovementComponent.h"
#include "Shooter/Weapon.h"

DEFINE_LOG_CATEGORY_STATIC(LogKnifeTruth, Display, All);

/** What a changed game could send */
struct FKnifeCheat
{
	static void Send(const FString& How, UWorld* World)
	{
		AShooterPlayerController* PC = World ? Cast<AShooterPlayerController>(World->GetFirstPlayerController()) : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (Me == nullptr || Me->HasAuthority()) return;
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
		{
			if (*It == Me || It->IsElimed()) continue;
			UKnifeComponent* K = Me->GetKnife();
			const float Time = PC->GetServerTime() - PC->SingleTripTime;
			const FVector Body = It->GetActorLocation(), Beside = Body + FVector(90.f, 0.f, 60.f);
			if (How != TEXT("none")) K->ServerAttack(EKnifeMove::Stab);
			// far: from where one stands. eye: as if one stood beside them. none: without any attack
			K->ServerCut(*It, How == TEXT("eye") ? Beside : Me->GetShotEye(), Body, Time);
			if (How == TEXT("twice")) K->ServerCut(*It, Me->GetShotEye(), Body, Time);
			UE_LOG(LogKnifeTruth, Display, TEXT("[Knife] cheat %s: %s at %.0f cm"), *How, *It->GetName(), FVector::Dist(Me->GetShotEye(), Body));
			return;
		}
	}
};

namespace KnifeTruth
{
	static FAutoConsoleCommandWithWorldAndArgs Cheat(TEXT("Shooter.Test.KnifeCheat"), TEXT("far, eye, twice or none"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { FKnifeCheat::Send(Args.Num() ? Args[0] : TEXT("far"), World); }));

	struct FTest
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AShooterCharacter> Victim;
		TWeakObjectPtr<AActor> Wall;
		TWeakObjectPtr<AWeapon> Gun, Other;
		TArray<TPair<float, TFunction<void()>>> Steps;   // what to do, and how long to wait after it
		int32 Next = 0, Checked = 0, Wrong = 0, Moves = 0, CamoBefore = 0;
		float Wait = 0.f, LastTime = 0.f;
		bool bCount = false;
		FVector Home = FVector::ZeroVector, Air = FVector::ZeroVector;

		APlayerController* PC() const { return World.IsValid() ? World->GetFirstPlayerController() : nullptr; }
		AShooterCharacter* Me() const { return PC() ? Cast<AShooterCharacter>(PC()->GetPawn()) : nullptr; }
		UKnifeComponent* Knife() const { return Me() ? Me()->GetKnife() : nullptr; }
		UCombatComponent* Hands() const { return Me() ? Me()->GetCombat() : nullptr; }

		void Check(bool bRight, const FString& What)
		{
			++Checked;
			if (!bRight) ++Wrong;
			UE_LOG(LogKnifeTruth, Display, TEXT("[Truth] %s%s"), bRight ? TEXT("") : TEXT("WRONG "), *What);
		}
		void Key(const FKey& K, bool bDown) const { if (PC()) PC()->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), K, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f, false, 0)); }
		void Then(float Wait_, TFunction<void()> Do) { Steps.Emplace(Wait_, MoveTemp(Do)); }
		void Tap(const FKey& K, float After) { Then(0.05f, [this, K] { Key(K, true); }); Then(After, [this, K] { Key(K, false); }); }

		bool bBack = false;   // the next ones have their back to the knife
		bool bLow = false;    // the next ones kneel, their feet on the same floor
		bool bShort = false;  // only those who kneel and the teammates
		FVector VictimAt = FVector::ZeroVector;
		/** The body as it is seen, not the hull. Taken from beside a wall it needs a moment to stand as usual again, so this is done twice */
		void Seat()
		{
			if (Me()) Me()->TeleportTo(Air, FRotator::ZeroRotator, false, true);
			if (Victim.IsValid()) Victim->TeleportTo(VictimAt - (ULagCompensationComponent::SeenMiddle(*Victim) - Victim->GetActorLocation()), Victim->GetActorRotation(), false, true);
			// A teleport lets them fall again
			for (AShooterCharacter* Who : { Victim.Get(), Me() }) if (Who) { Who->GetCharacterMovement()->StopMovementImmediately(); Who->GetCharacterMovement()->DisableMovement(); }
		}
		/** Somebody alive and unprotected stands there in the air, the surface of their body this far from the own eye */
		void Put(float Away, float Beside, bool bMate)
		{
			Victim.Reset();
			AShooterCharacter* Mine = Me();
			if (Mine == nullptr) return;
			Mine->GetCharacterMovement()->DisableMovement();
			Mine->TeleportTo(Air, FRotator::ZeroRotator, false, true);
			PC()->SetControlRotation(FRotator::ZeroRotator);
			const AShooterPlayerState* State = Mine->GetPlayerState<AShooterPlayerState>();
			for (TActorIterator<AShooterCharacter> It(World.Get()); It; ++It)
			{
				if (*It == Mine || It->IsPlayerControlled() || It->IsElimed() || It->GetSpawnProtectionLeft() > 0.f || (State && State->IsMateOf(It->GetPlayerState<AShooterPlayerState>())) != bMate) continue;
				if (AController* Mind = It->GetController())
				{
					Mind->SetActorTickEnabled(false);
					Mind->StopMovement();
					for (UActorComponent* Part : Mind->GetComponents()) if (Part) Part->SetComponentTickEnabled(false);
				}
				It->GetCharacterMovement()->DisableMovement();
				const FVector At = Air + FRotator(0.f, Beside, 0.f).RotateVector(FVector(Away + It->GetCapsuleComponent()->GetScaledCapsuleRadius(), 0.f, 0.f));
				const FRotator Facing(0.f, bBack ? 0.f : 180.f, 0.f);
				if (AController* Mind = It->GetController()) Mind->SetControlRotation(Facing);
				float Down = 0.f;
				if (bLow != (bool)It->bIsCrouched)
				{
					// Without ground under them nobody kneels
					It->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
					It->GetCharacterMovement()->bWantsToCrouch = bLow;
					if (bLow) It->GetCharacterMovement()->Crouch(); else It->GetCharacterMovement()->UnCrouch();
					It->SetUsingBomb(bLow);
					It->GetCharacterMovement()->DisableMovement();
				}
				if (bLow) Down = Mine->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
				It->TeleportTo(At - FVector(0.f, 0.f, Down), Facing, false, true);
				Victim = *It;
				VictimAt = At - FVector(0.f, 0.f, Down);
				if (bLow) UE_LOG(LogKnifeTruth, Display, TEXT("[Truth] kneels: %d, %.0f lower"), (int32)It->bIsCrouched, Down);
				Seat();
				break;
			}
		}
		static void Health(AShooterCharacter* Who, float To)
		{
			if (const FFloatProperty* Value = Who ? FindFProperty<FFloatProperty>(Who->GetClass(), TEXT("Health")) : nullptr) Value->SetPropertyValue_InContainer(Who, To);
		}
		/** Three from the front: the third one kills */
		void Thrice(bool bStab)
		{
			Then(0.3f, [=, this] { bBack = false; Put(100.f, 0.f, false); });
			Then(0.2f, [this] { Seat(); });
			for (int32 i = 1; i <= KnifeRules::FrontHits; ++i)
			{
				Tap(bStab ? EKeys::RightMouseButton : EKeys::LeftMouseButton, 0.95f);
				Then(0.05f, [=, this] { if (Victim.IsValid()) Check(Victim->IsElimed() == (i == KnifeRules::FrontHits), FString::Printf(TEXT("%s from the front, hit %d: health %.0f"), bStab ? TEXT("stab") : TEXT("slash"), i, Victim->getHealth())); });
			}
		}
		/** One attack on somebody at that place, and what it does: 0 nothing, 1 hurts, 2 kills */
		void Case(const TCHAR* Name, bool bStab, float Away, float Beside, bool bMate, bool bWall, int32 Does)
		{
			Then(0.3f, [=, this]
			{
				Put(Away, Beside, bMate);
				if (bWall && World.IsValid())
				{
					AStaticMeshActor* New = World->SpawnActor<AStaticMeshActor>(Air + FVector(Away * 0.6f, 0.f, 0.f), FRotator::ZeroRotator);
					New->SetMobility(EComponentMobility::Movable);
					New->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
					New->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
					New->SetActorScale3D(FVector(0.1f, 6.f, 6.f));
					Wall = New;
				}
				if (Victim.IsValid() && Victim->getHealth() < Victim->getMaxHealth()) UE_LOG(LogKnifeTruth, Display, TEXT("[Truth] %s: not at full health"), Name);
			});
			Then(0.2f, [this] { Seat(); });
			Then(0.1f, [this] { Seat(); });
			Tap(bStab ? EKeys::RightMouseButton : EKeys::LeftMouseButton, 0.95f);
			Then(0.05f, [=, this]
			{
				if (Wall.IsValid()) Wall->Destroy();
				if (!Victim.IsValid()) { UE_LOG(LogKnifeTruth, Display, TEXT("[Truth] skipped, nobody for it: %s"), Name); return; }
				Check(Victim->IsElimed() == (Does == 2) && (Victim->getHealth() < Victim->getMaxHealth() - 1.f) == (Does > 0), FString::Printf(TEXT("%s: %s, health %.0f"), Name, Victim->IsElimed() ? TEXT("dead") : TEXT("alive"), Victim->getHealth()));
				if (Victim->IsElimed()) Check(Victim->LastDamageCause == AShooterCharacter::CauseKnife && Victim->LastDamageGun == (uint8)ELevelGun::Other, FString::Printf(TEXT("   the kill belongs to the knife (cause %d, gun %d)"), Victim->LastDamageCause, Victim->LastDamageGun));
				// Out of the way of the next one
				if (!Victim->IsElimed()) Health(Victim.Get(), Victim->getMaxHealth());
				if (!Victim->IsElimed()) Victim->TeleportTo(Air + FVector(0.f, 3000.f, 0.f), FRotator::ZeroRotator, false, true);
			});
		}
		/** Back on the ground where it all began */
		void Down(float After)
		{
			Then(After, [this]
			{
				Me()->TeleportTo(Home, FRotator::ZeroRotator, false, true);
				Me()->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			});
		}
		FString Hangs(const AWeapon* Gun_) const { return Gun_ ? Gun_->GetAttachParentSocketName().ToString() : TEXT("-"); }
		void InHand(const TCHAR* When, bool bKnife, bool bGun)
		{
			Then(0.05f, [=, this]
			{
				const UKnifeComponent* K = Knife();
				if (K == nullptr) { Check(false, FString::Printf(TEXT("%s: nobody there"), When)); return; }
				const AWeapon* Has = Hands()->GetHudEquippedWeapon();
				const bool bUp = Has && Has->GetAttachParentSocketName() == FName(TEXT("RightHandSocket"));
				Check(K->IsOut() == bKnife && bUp == bGun && Me()->GetShooterMovement()->bWantsKnife == bKnife, FString::Printf(TEXT("%s: knife %d, gun %s on %s, state %d, feet %d"), When, K->IsOut(), *GetNameSafe(Has), *Hangs(Has), (int32)Me()->GetCombatState(), Me()->GetShooterMovement()->bWantsKnife));
			});
		}

		void Write()
		{
			Then(0.5f, [this]
			{
				Home = Me()->GetActorLocation();
				Air = Home + FVector(0.f, 0.f, 9000.f);
				Gun = Hands()->GetHudEquippedWeapon();
				Other = Hands()->GetHudSecondaryWeapon();
				CamoBefore = Gun.IsValid() ? Gun->GetCamoDamage() : 0;
				Put(100.f, 0.f, false);
				UE_LOG(LogKnifeTruth, Display, TEXT("[Truth] in the hand %s, on the back %s"), *GetNameSafe(Gun.Get()), *GetNameSafe(Other.Get()));
			});
			InHand(TEXT("at the start"), false, true);
			Tap(EKeys::Three, 0.6f);
			InHand(TEXT("after 3"), true, false);
			using namespace KnifeRules;
			auto Low = [this]
			{
				// Somebody kneeling, as over the bomb: looked at straight ahead, not down
				Then(0.02f, [this] { bLow = true; });
				Case(TEXT("slash at somebody kneeling"), false, 75.f, 0.f, false, false, 1);
				Case(TEXT("stab at somebody kneeling"), true, 85.f, 0.f, false, false, 1);
				Then(0.02f, [this] { bBack = true; });
				Case(TEXT("slash into the back of somebody kneeling"), false, 45.f, 0.f, false, false, 2);
				Then(0.02f, [this] { bBack = bLow = false; });
			};
			const bool bMates = World->GetGameState<AShooterGameState>()->IsSearch();   // there a knife hurts them, as bullets do
			auto Mates = [=, this]
			{
				Case(TEXT("slash at a teammate"), false, 90.f, 0.f, true, false, bMates);
				Case(TEXT("stab at a teammate"), true, 90.f, 0.f, true, false, bMates);
				Then(0.02f, [this] { bBack = true; });
				Case(TEXT("slash into the back of a teammate"), false, 60.f, 0.f, true, false, bMates ? 2 : 0);
				Then(0.02f, [this] { bBack = false; });
			};
			if (bShort)
			{
				Low(); Mates();
				Then(0.f, [this] { UE_LOG(LogKnifeTruth, Display, TEXT("[Truth] done: %d checked, %d wrong"), Checked, Wrong); });
				return;
			}
			Case(TEXT("slash at one metre"), false, 100.f, 0.f, false, false, true);
			Case(TEXT("slash just within reach"), false, SlashReach - 6.f, 0.f, false, false, true);
			Case(TEXT("slash just past the reach"), false, SlashReach + 20.f, 0.f, false, false, false);
			Case(TEXT("slash a little beside"), false, 100.f, 22.f, false, false, true);
			Case(TEXT("slash far beside"), false, 100.f, 48.f, false, false, false);
			Then(0.02f, [this] { bBack = true; });
			Case(TEXT("slash into the back from right behind"), false, BackReach - 8.f, 0.f, false, false, 2);
			Then(0.02f, [this] { Check(Knife() && Knife()->Backstabs == 1, TEXT("   with the special one")); });
			Case(TEXT("stab into the back from right behind"), true, 60.f, 0.f, false, false, 2);
			Case(TEXT("slash at a back from further away"), false, BackReach + 20.f, 0.f, false, false, 1);
			Case(TEXT("stab at a back from further away"), true, StabReach - 10.f, 0.f, false, false, 1);
			Case(TEXT("slash at a back past the reach"), false, StabReach + 20.f, 0.f, false, false, false);
			Then(0.02f, [this] { bBack = false; });
			Thrice(false);
			Thrice(true);
			Case(TEXT("slash with a wall between"), false, 100.f, 0.f, false, true, false);
			Case(TEXT("stab just within reach"), true, StabReach - 6.f, 0.f, false, false, true);
			Case(TEXT("stab just past the reach"), true, StabReach + 20.f, 0.f, false, false, false);
			Case(TEXT("stab with a wall between"), true, 115.f, 0.f, false, true, false);
			Low();
			Mates();
			Down(0.5f);
			Then(0.05f, [this]
			{
				Check(!Gun.IsValid() || Gun->GetCamoDamage() == CamoBefore, TEXT("the gun on the back got nothing of it"));
				const AWeapon* Pistol = GunSetup::ClassOf(TEXT("pistol")).GetDefaultObject();
				const float With = Me()->GetGroundMoveSpeed(false, true), Walk = Me()->GetGroundMoveSpeed(false, false);
				Me()->GetShooterMovement()->bWantsKnife = false;
				AWeapon* const Was = Hands()->TakeForTest(nullptr);
				const float Bare = Me()->GetGroundMoveSpeed(false, true), BareWalk = Me()->GetGroundMoveSpeed(false, false);
				Hands()->TakeForTest(Was);
				Me()->GetShooterMovement()->bWantsKnife = true;
				const float Share = Pistol ? Pistol->CarrySpeed : 1.f;
				Check(FMath::IsNearlyEqual(With / (Bare * Share), Pace, 0.005f) && FMath::IsNearlyEqual(Walk / (BareWalk * Share), Pace, 0.005f), FString::Printf(TEXT("pace: sprint %.0f, walk %.0f; the bare pistol %.0f and %.0f (x%.3f)"), With, Walk, Bare * Share, BareWalk * Share, With / (Bare * Share)));
				Moves = 0; bCount = true; LastTime = 1000.f;
				Key(EKeys::LeftMouseButton, true);
			});
			Then(2.02f, [] {});
			Then(0.6f, [this] { Key(EKeys::LeftMouseButton, false); bCount = false; Check(Moves == 5, FString::Printf(TEXT("held for 2.1 s: %d slashes"), Moves)); });
			// Looking at it, and out of that at once
			Tap(EKeys::F, 0.5f);
			Then(0.05f, [this] { Check(Knife()->GetMove() == EKnifeMove::Inspect, FString::Printf(TEXT("F looks at it: %s"), *UEnum::GetValueAsString(Knife()->GetMove()))); });
			Then(0.05f, [this] { Key(EKeys::LeftMouseButton, true); });
			Then(0.6f, [this] { Key(EKeys::LeftMouseButton, false); Check(Knife()->GetMove() == EKnifeMove::SlashLeft || Knife()->GetMove() == EKnifeMove::SlashRight, TEXT("a slash ends that at once")); });
			// Grenade
			Then(0.1f, [this] { Key(EKeys::G, true); });
			Then(1.8f, [this] { Check(!Knife()->IsOut(), TEXT("grenade: the knife is gone at once")); Key(EKeys::G, false); });
			InHand(TEXT("after the throw"), false, true);
			// Swaps
			Tap(EKeys::Three, 0.6f);
			Tap(EKeys::Three, 0.9f);
			InHand(TEXT("3 and 3 again"), false, true);
			Tap(EKeys::Three, 0.6f);
			Tap(EKeys::Two, 1.f);
			InHand(TEXT("3 and then 2"), false, true);
			Then(0.05f, [this] { Gun = Hands()->GetHudEquippedWeapon(); Other = Hands()->GetHudSecondaryWeapon(); UE_LOG(LogKnifeTruth, Display, TEXT("[Truth] 2 brought %s, %s hangs on %s"), *GetNameSafe(Gun.Get()), *GetNameSafe(Other.Get()), *Hangs(Other.Get())); });
			Then(0.1f, [this] { Key(EKeys::LeftMouseButton, true); });
			Then(1.2f, [this] { Key(EKeys::LeftMouseButton, false); Check(Gun.IsValid() && World->GetTimeSeconds() - Gun->FiredAt < 0.3, TEXT("and it shoots")); });
			// Letting go of guns
			Tap(EKeys::Three, 0.6f);
			Tap(EKeys::N, 0.2f);
			Then(0.05f, [this] { Check(Knife()->IsOut() && Hands()->GetHudEquippedWeapon() == Gun.Get(), TEXT("with the knife in the hand N drops nothing")); });
			Tap(EKeys::Three, 1.f);
			Tap(EKeys::N, 1.f);
			Then(0.05f, [this]
			{
				if (Other.IsValid()) Check(Hands()->GetHudEquippedWeapon() == Other.Get() && Gun.IsValid() && Gun->GetWeaponState() == EWeaponState::EWS_Dropped && !Knife()->IsOut(), TEXT("N: the gun lies there, the other one is up"));
			});
			Then(0.05f, [this] { if (Hands()->GetHudEquippedWeapon()) Key(EKeys::N, true); });
			Then(1.f, [this] { Key(EKeys::N, false); });
			InHand(TEXT("both guns dropped"), true, false);
			for (const FKey& K : { EKeys::One, EKeys::Two, EKeys::Three, EKeys::R, EKeys::N, EKeys::B }) Tap(K, 0.4f);
			InHand(TEXT("1, 2, 3, R, N and B without a gun"), true, false);
			Case(TEXT("slash without any gun"), false, 100.f, 0.f, false, false, true);
			Down(0.5f);
			Then(0.1f, [this] { Key(EKeys::G, true); });
			Then(0.1f, [this] { Key(EKeys::G, false); });
			Then(2.6f, [this] { Check(!Knife()->IsOut(), TEXT("grenade without a gun: the knife is gone")); });
			InHand(TEXT("after that throw it is back by itself"), true, false);
			Then(0.5f, [this] { if (Gun.IsValid()) Hands()->EquipWeapon(Gun.Get()); });
			InHand(TEXT("picked a gun up"), false, true);
			// Death
			Tap(EKeys::Three, 0.6f);
			Then(0.2f, [this] { Victim = Me(); UGameplayStatics::ApplyDamage(Me(), 9999.f, nullptr, nullptr, UDamageType::StaticClass()); });
			Then(9.f, [this] { Check(Victim.IsValid() && Victim->IsElimed() && !Victim->GetKnife()->IsOut(), TEXT("dead: no knife out")); });
			InHand(TEXT("the next life"), false, true);
			Then(0.f, [this] { UE_LOG(LogKnifeTruth, Display, TEXT("[Truth] done: %d checked, %d wrong"), Checked, Wrong); });
		}

		bool Tick(float DeltaTime)
		{
			if (!World.IsValid()) return false;
			if (const UKnifeComponent* K = Knife(); bCount && K)
			{
				if (K->GetMove() != EKnifeMove::None && K->GetMoveTime() < LastTime) ++Moves;
				LastTime = K->GetMoveTime();
			}
			for (Wait -= DeltaTime; Wait <= 0.f; Wait += Steps[Next++].Key)
			{
				if (Next >= Steps.Num()) return false;
				if (Me() || Next == Steps.Num() - 1) Steps[Next].Value();
			}
			return true;
		}
	};

	static FAutoConsoleCommandWithWorldAndArgs Truth(TEXT("knife.Truth"), TEXT("Checks the knife by itself. Host, in a match with bots"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const TSharedRef<FTest> Test = MakeShared<FTest>();
			Test->bShort = Args.Num() > 0;
			Test->World = World;
			if (Test->Me() == nullptr || !Test->Me()->HasAuthority()) return;
			Test->Write();
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Test](float DeltaTime) { return Test->Tick(DeltaTime); }));
		}));

	static FAutoConsoleCommandWithWorldAndArgs Wear(TEXT("Shooter.Knife"), TEXT("Shooter.Knife <name> [finish]: the knife in the own hand (host)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
			if (Me && Me->GetKnife() && Args.Num()) Me->GetKnife()->SetKnife(FName(*Args[0]), Args.Num() > 1 ? FName(*Args[1]) : NAME_None);
		}));

	static FAutoConsoleCommandWithWorldAndArgs ToSite(TEXT("Shooter.Test.BombSite"), TEXT("The bomb and a place to plant it, for the other player"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			ABomb* Bomb = World ? ABomb::Get(World) : nullptr;
			AShooterCharacter* Who = nullptr;
			if (World) for (TActorIterator<AShooterCharacter> It(World); It; ++It) if (It->IsPlayerControlled() && !It->IsElimed() && (Who == nullptr || !It->IsLocallyControlled())) Who = *It;
			if (Bomb == nullptr || Who == nullptr) return;
			for (TActorIterator<ABombSite> It(World); It; ++It)
			{
				const FVector At = It->GetActorLocation();
				FHitResult Ground;
				if (!World->LineTraceSingleByChannel(Ground, At + FVector(120.f, 0.f, 250.f), At + FVector(120.f, 0.f, -500.f), ECC_Visibility)) continue;
				Who->TeleportTo(Ground.ImpactPoint + FVector(0.f, 0.f, 92.f), Who->GetActorRotation());
				Bomb->GiveTo(Who);
				UE_LOG(LogKnifeTruth, Display, TEXT("[Knife] %s at %s, can %d"), *Who->GetName(), *Who->GetActorLocation().ToCompactString(), (int32)Bomb->WhatCanDo(Who));
				return;
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs ToLadder(TEXT("Shooter.Test.ToLadder"), TEXT("Puts the other player on a ladder"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			AShooterCharacter* Who = nullptr;
			if (World) for (TActorIterator<AShooterCharacter> It(World); It; ++It) if (It->IsPlayerControlled() && !It->IsElimed() && (Who == nullptr || !It->IsLocallyControlled())) Who = *It;
			if (Who == nullptr || !Who->HasAuthority()) return;
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				FLadder Found;
				if (It->IsA<APawn>() || !FLadder::FindNear(World, It->GetActorLocation(), Found)) continue;
				Who->TeleportTo(FVector(Found.Stand().X, Found.Stand().Y, Found.Top - 150.f), Who->GetActorRotation(), false, true);
				UE_LOG(LogKnifeTruth, Display, TEXT("[Knife] %s on a ladder at %s"), *Who->GetName(), *Who->GetActorLocation().ToCompactString());
				return;
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs Say(TEXT("Shooter.Test.KnifeState"), TEXT("What every player holds, as this machine sees it"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (World) for (TActorIterator<AShooterCharacter> It(World); It; ++It)
			{
				const UKnifeComponent* K = It->GetKnife();
				if (K == nullptr || (!It->IsPlayerControlled() && It->GetPlayerState() && It->GetPlayerState()->IsABot())) continue;
				const AWeapon* Gun = It->GetCombat()->GetHudEquippedWeapon(); const AWeapon* Back = It->GetCombat()->GetHudSecondaryWeapon();
				UE_LOG(LogKnifeTruth, Display, TEXT("[Knife] %s %s%s: out %d %s %s %.2f s, gun %s on %s, back %s on %s, state %d, feet %d speed %.0f, health %.0f dead %d, taken %d refused %d, protected %.1f"), Args.Num() ? *Args[0] : TEXT(""), *It->GetName(), It->IsLocallyControlled() ? TEXT(" (own)") : TEXT(""),
					K->IsOut(), *K->GetKnife().ToString(), *UEnum::GetValueAsString(K->GetMove()).RightChop(12), K->GetMoveTime(), *GetNameSafe(Gun), Gun ? *Gun->GetAttachParentSocketName().ToString() : TEXT("-"), *GetNameSafe(Back), Back ? *Back->GetAttachParentSocketName().ToString() : TEXT("-"),
					(int32)It->GetCombatState(), It->GetShooterMovement()->bWantsKnife, It->GetVelocity().Size2D(), It->getHealth(), It->IsElimed(), K->Taken, K->Refused, It->GetSpawnProtectionLeft());
			}
		}));
}
#endif
