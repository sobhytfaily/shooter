// Does every part of a body take the damage its blood promises? (docs/systems/lag-compensation.md)
//   Shooter.Test.HitParts [crouch] [aim] [first case] [through]   on the host: one enemy after another stands before the shooter (the player who joined, or the own soldier),
//                                    from nose to nose to a few metres away and turned every way, with 10000 health. All bots stop thinking.
//                                    On the machine of the shooter as well: aims at one part after another, fires, and writes down what each shot did.
//                                    through: the shooter gets the sniper, a second enemy stands right behind the first, and the line ends with what that one took.
// One line for each shot: "[Hits] at 90 turn 180 head: blood 1 damage 52". Blood without damage is a bug.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Camera/PlayerCameraManager.h"
#include "Components/ActorComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/OutputDevice.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"

DEFINE_LOG_CATEGORY_STATIC(LogHitParts, Display, All);

namespace HitParts
{
	/** Blood is only ever written down, so it is counted from there */
	struct FBloodCount : public FOutputDevice
	{
		FThreadSafeCounter Seen;
		FString Whose = TEXT("-");
		virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type, const FName&) override { if (const TCHAR* Found = FCString::Strstr(Text, TEXT("[Blood] "))) if (IsInGameThread() && FString(Found + 8).StartsWith(Whose)) Seen.Increment(); }
		virtual bool CanBeUsedOnMultipleThreads() const override { return true; }
	};

	template<typename T, typename P> T* Value(UObject* Of, const TCHAR* Name)
	{
		const P* Property = Of ? FindFProperty<P>(Of->GetClass(), Name) : nullptr;
		return Property ? Property->template ContainerPtrToValuePtr<T>(Of) : nullptr;
	}

	struct FTest
	{
		TWeakObjectPtr<UWorld> World;
		FBloodCount Blood;
		bool bCrouch = false, bAim = false, bThrough = false;
		// The host: who stands where
		TWeakObjectPtr<AShooterCharacter> Dummy, Shooter, Second;
		TSet<TWeakObjectPtr<AShooterCharacter>> Had;
		int32 Case = 0, First = 0;
		float CaseTime = 0.f;
		FVector Air = FVector::ZeroVector;
		float Way = 0.f;
		// The shooter: which part is next
		int32 Part = 0, BloodBefore = 0, Shots = 0, Lost = 0;
		bool bAimed = true;
		float Clock = 0.f, Before = 0.f, PressedAt = 0.f;
		TWeakObjectPtr<AShooterCharacter> Target;

		float Period = 0.9f, SecondBefore = 0.f;   // the bolt takes longer
		TWeakObjectPtr<AShooterCharacter> Behind;
		const TArray<FName>& Parts() const
		{
			static const TArray<FName> Few = { "skull", "spine_03", "pelvis" };
			if (bThrough) return Few;
			static const TArray<FName> Names = { "skull", "head", "neck_01", "spine_03", "spine_01", "pelvis", "upperarm_l", "lowerarm_r", "hand_l", "thigh_r", "calf_l", "foot_l", "foot_r" };
			return Names;
		}

		/** Skull: the middle of the head. The head's bone sits at its lower end, on the neck */
		static FVector PlaceOf(const AShooterCharacter* Who, FName Part)
		{
			if (Part != TEXT("skull")) return Who->GetMesh()->GetBoneLocation(Part);
			const FVector Low = Who->GetMesh()->GetBoneLocation(TEXT("head"));
			return Low + (Low - Who->GetMesh()->GetBoneLocation(TEXT("neck_01"))).GetSafeNormal() * 12.;
		}

		void Fill(AShooterCharacter* Who) const
		{
			AWeapon* Gun = Who ? Who->GetEqiuppedWeapon() : nullptr;
			int32* Ammo = Value<int32, FIntProperty>(Gun, TEXT("Ammo"));
			if (Ammo && *Ammo < 6) *Ammo = Gun->GetMagCapacity();
		}

		/** Where they are, a little over the ground, and the way with five clear metres */
		void Room(const AShooterCharacter* Who)
		{
			Air = Who->GetActorLocation() + FVector(0.f, 0.f, 25.f);
			FCollisionQueryParams Params(NAME_None, false);
			for (TActorIterator<AShooterCharacter> It(World.Get()); It; ++It) Params.AddIgnoredActor(*It);
			float Best = -1.f;
			for (float Yaw = 0.f; Yaw < 360.f; Yaw += 30.f)
			{
				FHitResult Hit;
				const bool bHit = World->SweepSingleByChannel(Hit, Air, Air + FRotator(0.f, Yaw, 0.f).Vector() * 520.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(40.f, 80.f), Params);
				const float Free = bHit ? Hit.Distance : 1000.f;
				if (Free > Best) { Best = Free; Way = Yaw; }
			}
			UE_LOG(LogHitParts, Display, TEXT("[Hits] room %.0f at yaw %.0f"), Best, Way);
		}

		void Host(float Delta)
		{
			AShooterCharacter* Mine = nullptr;
			for (TActorIterator<AShooterCharacter> It(World.Get()); It; ++It)
			{
				if (It->IsElimed()) continue;
				if (It->IsPlayerControlled())
				{
					if (Mine == nullptr || !It->IsLocallyControlled()) Mine = *It;
				}
				else if (AController* Mind = It->GetController())
				{
					Mind->SetActorTickEnabled(false);
					Mind->StopMovement();
					for (UActorComponent* Each : Mind->GetComponents()) if (Each) Each->SetComponentTickEnabled(false);
				}
			}
			if (Mine == nullptr) return;
			Fill(Mine);
			CaseTime += Delta;
			const bool bNew = Shooter != Mine || !Dummy.IsValid() || Dummy->IsElimed();
			if (!bNew && CaseTime < Period * (Parts().Num() + 1)) return;
			if (bNew)
			{
				if (Shooter != Mine) Room(Mine);
				if (bThrough && Shooter != Mine && Mine->GetCombat())
				{
					UClass* Class = LoadClass<AWeapon>(nullptr, TEXT("/Game/BluePrints/Weapon/BP_SniperRifle.BP_SniperRifle_C"));
					if (AWeapon* Gun = Class ? World->SpawnActor<AWeapon>(Class, Mine->GetActorTransform()) : nullptr) Mine->GetCombat()->EquipWeapon(Gun);
				}
				Shooter = Mine;
				Case = First;
			}
			else ++Case;
			CaseTime = 0.f;
			// The first of all stands before somebody the server has never rewound; every sixth case it is the next one's turn
			if (bNew || Case % 6 == 0)
			{
				Dummy.Reset();
				for (int32 Round = 0; Round < 2 && !Dummy.IsValid(); ++Round)
				{
					for (TActorIterator<AShooterCharacter> It(World.Get()); It && !Dummy.IsValid(); ++It)
					{
						if (*It == Mine || It->IsPlayerControlled() || It->IsElimed() || Had.Contains(*It) || (Mine->GetTeam() != ETeam::ET_NoTeam && It->GetTeam() == Mine->GetTeam())) continue;
						Dummy = *It;
					}
					if (!Dummy.IsValid()) Had.Reset();
				}
				if (!Dummy.IsValid()) return;
				Had.Add(Dummy);
				UE_LOG(LogHitParts, Display, TEXT("[Hits] now %s of team %d, body %s, before %s of team %d"), *Dummy->GetName(), (int32)Dummy->GetTeam(), *GetNameSafe(Dummy->GetMesh()->GetSkeletalMeshAsset()), *Mine->GetName(), (int32)Mine->GetTeam());
			}
			static const float Away[] = { 68.f, 85.f, 105.f, 130.f, 170.f, 400.f };
			static const float Turns[] = { 180.f, 90.f, 0.f, 250.f };
			const float Far = Away[Case % 6], Turn = Turns[Case / 6 % 4];
			for (AShooterCharacter* Each : { Mine, Dummy.Get() })
			{
				Each->GetCharacterMovement()->DisableMovement();
				Each->TeleportTo(Air + FRotator(0.f, Way, 0.f).Vector() * (Each == Mine ? 0.f : Far), FRotator(0.f, Way + (Each == Mine ? 0.f : Turn), 0.f), false, true);
			}
			// Nobody else in the line of fire
			int32 Place = 0;
			for (TActorIterator<AShooterCharacter> It(World.Get()); It; ++It)
			{
				if (*It == Mine || *It == Dummy.Get() || It->IsElimed()) continue;
				It->GetCharacterMovement()->DisableMovement();
				if (bThrough && !It->IsPlayerControlled() && (!Second.IsValid() || Second == *It || Second == Dummy || Second->IsElimed()) && (Mine->GetTeam() == ETeam::ET_NoTeam || It->GetTeam() != Mine->GetTeam()))
				{
					Second = *It;
					It->TeleportTo(Air + FRotator(0.f, Way, 0.f).Vector() * (Far + 90.f), FRotator(0.f, Way + Turn, 0.f), false, true);
					if (float* Most = Value<float, FFloatProperty>(*It, TEXT("MaxHealth"))) *Most = 10000.f;
					if (float* Health = Value<float, FFloatProperty>(*It, TEXT("Health"))) *Health = 10000.f;
					continue;
				}
				It->TeleportTo(Air + FRotator(0.f, Way, 0.f).RotateVector(FVector(-700.f, 90.f * (Place++ - 4), 0.f)), FRotator::ZeroRotator, false, true);
			}
			if (AController* Mind = Dummy->GetController()) Mind->SetControlRotation(FRotator(0.f, Way + Turn, 0.f));
			if (bCrouch) Dummy->Crouch();
			if (float* Most = Value<float, FFloatProperty>(Dummy.Get(), TEXT("MaxHealth"))) *Most = 10000.f;
			if (float* Health = Value<float, FFloatProperty>(Dummy.Get(), TEXT("Health"))) *Health = 10000.f;
			FString Sizes;
			for (const TPair<FName, UBoxComponent*>& Box : Dummy->HitCollisionBoxies) if (Box.Value) Sizes += FString::Printf(TEXT(" %s %.0fx%.0fx%.0f/%d"), *Box.Key.ToString(), Box.Value->GetScaledBoxExtent().X, Box.Value->GetScaledBoxExtent().Y, Box.Value->GetScaledBoxExtent().Z, (int32)Box.Value->GetCollisionEnabled());
			UE_LOG(LogHitParts, Display, TEXT("[Hits] case %d at %.0f turn %.0f, boxes%s"), Case, Far, Turn, *Sizes);
		}

		void Shoot(float Delta)
		{
			APlayerController* PC = World->GetFirstPlayerController();
			AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
			if (Me == nullptr || Me->IsElimed()) return;
			AShooterCharacter* Near = nullptr;
			for (TActorIterator<AShooterCharacter> It(World.Get()); It; ++It)
			{
				if (*It == Me || It->IsElimed() || It->IsPlayerControlled() || (Me->GetTeam() != ETeam::ET_NoTeam && It->GetTeam() == Me->GetTeam()) || It->GetDistanceTo(Me) > 500.f) continue;
				if (Near == nullptr || It->GetDistanceTo(Me) < Near->GetDistanceTo(Me)) Near = *It;
			}
			if (Near == nullptr) return;
			Fill(Me);
			const float Was = Clock;
			Clock += Delta;
			const FName Bone = Parts()[Part];
			// Over the shoulder the camera swings with the look: a few steps until the part is in the middle
			const FVector Own = Me->GetActorLocation(), Part3 = PlaceOf(Near, Bone);
			const FVector Shoulder = PC->PlayerCameraManager->GetCameraRotation().UnrotateVector(PC->PlayerCameraManager->GetCameraLocation() - Own);
			FRotator Look = PC->PlayerCameraManager->GetCameraRotation();
			if (Me->IsInFirstPersonView()) Look = (Part3 - PC->PlayerCameraManager->GetCameraLocation()).Rotation();
			else for (int32 i = 0; i < 12; ++i) Look = (Part3 - Own - Look.RotateVector(Shoulder)).Rotation();
			PC->SetControlRotation(Look);
			auto Trigger = [PC](bool bDown, const FKey& Key = EKeys::LeftMouseButton) { PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Key, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f, false, 0)); };
			if (bAim && Was < 0.05f && !Me->IsAimingConst()) Trigger(true, EKeys::RightMouseButton);
			if (Was < 0.35f && Clock >= 0.35f)
			{
				Target = Near;
				Before = Near->getHealth();
				Behind.Reset();
				for (TActorIterator<AShooterCharacter> It(World.Get()); bThrough && It; ++It) if (*It != Me && *It != Near && !It->IsElimed() && It->GetDistanceTo(Near) < 130.f) Behind = *It;
				SecondBefore = Behind.IsValid() ? Behind->getHealth() : 0.f;
				Blood.Whose = Near->GetName() + TEXT(" ");
				BloodBefore = Blood.Seen.GetValue();
				PressedAt = World->GetTimeSeconds();
				// With the shoulder camera a part beside the player's own body cannot be brought under the crosshair
				const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
				bAimed = FMath::PointDistToLine(Part3, PC->PlayerCameraManager->GetCameraRotation().Vector(), Eye) < 12.f && FVector::DotProduct(Part3 - Eye, PC->PlayerCameraManager->GetCameraRotation().Vector()) > 0.f;
				Trigger(true);
			}
			if (Was < 0.4f && Clock >= 0.4f)
			{
				Trigger(false);
				AWeapon* Gun = Me->GetEqiuppedWeapon();
				const FVector Eye = PC->PlayerCameraManager->GetCameraLocation(), Aim = PlaceOf(Near, Bone);
				auto Seen = [&](const FVector& At) { return PC->PlayerCameraManager->GetCameraRotation().UnrotateVector(At - Eye).ToCompactString(); };
				if (Gun) UE_LOG(LogHitParts, Verbose, TEXT("[Hits] seen from the eye: %s %s, crosshair on %s, shot from %s, muzzle %s, their middle %s, shot %d, rounds %d"), *Bone.ToString(), *Seen(Aim), *Seen(Me->GetHitTarget()), *Seen(Gun->GetShotOrigin()), *Seen(Gun->GetMuzzleLocation()), *Seen(Near->GetActorLocation()), Me->GetLastShotTime() >= PressedAt, Gun->GetAmmo());
			}
			if (Clock < Period) return;
			Clock = 0.f;
			Part = (Part + 1) % Parts().Num();
			const float Took = Before - Near->getHealth();
			if (Target != Near || Took < -0.5f) return;   // somebody else by now, or healed for the next case
			if (!bAimed) { UE_LOG(LogHitParts, Display, TEXT("[Hits] not aimed: %s at %.0f"), *Bone.ToString(), Near->GetDistanceTo(Me)); return; }
			if (Me->GetLastShotTime() < PressedAt - 0.01f) return;   // reloading, or the round has not begun
			const int32 Bled = Blood.Seen.GetValue() - BloodBefore;
			++Shots;
			if (bThrough) UE_LOG(LogHitParts, Display, TEXT("[Hits] through %s: first took %.0f, second %.0f"), *Bone.ToString(), Took, Behind.IsValid() ? SecondBefore - Behind->getHealth() : -1.f);
			Lost += Bled > 0 && Took < 0.5f;
			UE_LOG(LogHitParts, Display, TEXT("[Hits] at %.0f turn %.0f %s: blood %d damage %.0f%s | %s fp %d body %s | %d of %d lost"), FVector::Dist(Near->GetActorLocation(), Me->GetActorLocation()), FRotator::ClampAxis(Near->GetActorRotation().Yaw), *Bone.ToString(), Bled, Took,
				Bled > 0 && Took < 0.5f ? TEXT(" LOST") : Bled == 0 && Took < 0.5f ? TEXT(" MISS") : TEXT(""), *GetNameSafe(Me->GetEqiuppedWeapon() ? Me->GetEqiuppedWeapon()->GetClass() : nullptr), Me->IsInFirstPersonView(), *GetNameSafe(Near->GetMesh()->GetSkeletalMeshAsset()), Lost, Shots);
		}

		bool Tick(float Delta)
		{
			if (!World.IsValid() || World->bIsTearingDown) return false;
			if (World->GetNetMode() != NM_Client) Host(Delta);
			// With a guest the host only sets the stage
			if (World->GetNetMode() == NM_Client || (Shooter.IsValid() && Shooter->IsLocallyControlled())) Shoot(Delta);
			return true;
		}
	};

	static TSharedPtr<FTest> Now;
	static FAutoConsoleCommandWithWorldAndArgs Start(TEXT("Shooter.Test.HitParts"), TEXT("[crouch]: every part of a body, from near and far"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Now.IsValid()) GLog->RemoveOutputDevice(&Now->Blood);
			TSharedPtr<FTest> Test = MakeShared<FTest>();
			Now = Test;
			Test->World = World;
			Test->bCrouch = Args.Contains(TEXT("crouch"));
			Test->bAim = Args.Contains(TEXT("aim"));
			Test->bThrough = Args.Contains(TEXT("through"));
			if (Test->bThrough) Test->Period = 2.6f;
			for (const FString& Arg : Args) if (Arg.IsNumeric()) Test->First = FCString::Atoi(*Arg);
			GLog->AddOutputDevice(&Test->Blood);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Test](float Delta)
			{
				if (Now == Test && Test->Tick(Delta)) return true;
				GLog->RemoveOutputDevice(&Test->Blood);
				if (Now == Test) Now.Reset();
				return false;
			}));
		}));
}
#endif
