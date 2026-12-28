// Pictures for the store: soldiers of a running match posed, lit and looked at through a lens. Places are cm ahead, right and up from the player's feet, as the player looked when the set was opened.
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/SpotLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "Particles/ParticleSystem.h"
#include "Shooter/Game/MapSoldiers.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/Search/BombBlast.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/WeaponAttachment.h"

#if !UE_BUILD_SHIPPING
struct FPhotoHands
{
	static void Aim(UCombatComponent& Hands) { Hands.SetAiming(true); }
	static void Hold(UCombatComponent& Hands, AWeapon* Gun) { AWeapon* Old = Hands.EquippedWeapon; Hands.EquipPrimaryWeapon(Gun); if (Old && Old != Gun) Old->Destroy(); }
};

namespace PhotoSet
{
	static FTransform Floor;
	static TWeakObjectPtr<ACameraActor> Lens;
	static TArray<TWeakObjectPtr<ASpotLight>> Lamps;

	static float F(const TArray<FString>& A, int32 i, float Else = 0.f) { return A.IsValidIndex(i) ? FCString::Atof(*A[i]) : Else; }

	static AShooterCharacter* Mine(UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	}

	/** Lit by the lamps of the set as well */
	static void Studio(AActor* Who)
	{
		TArray<UPrimitiveComponent*> Parts;
		if (Who) Who->GetComponents(Parts, true);
		for (UPrimitiveComponent* Each : Parts) Each->SetLightingChannels(true, true, false);
	}

	/** The nth other one of that side; "me" is the player */
	static AShooterCharacter* Who(UWorld* World, const FString& Side, int32 Nth)
	{
		AShooterCharacter* Me = Mine(World);
		if (Me == nullptr || Side == TEXT("me")) return Me;
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
			if (*It != Me && !It->IsElimed() && (Me->GetTeam() != ETeam::ET_NoTeam && It->GetTeam() == Me->GetTeam()) == (Side == TEXT("mate")) && Nth-- == 0) return *It;
		return nullptr;
	}

	static FAutoConsoleCommandWithWorldAndArgs Open(TEXT("photo.Open"), TEXT("photo.Open: the set begins at the player's feet"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		const AShooterCharacter* Me = Mine(World);
		if (Me == nullptr) return;
		Floor = FTransform(FRotator(0.f, Me->GetControlRotation().Yaw, 0.f), Me->GetActorLocation() - FVector(0.f, 0.f, Me->GetDefaultHalfHeight()));
		for (const TWeakObjectPtr<ASpotLight>& Each : Lamps) if (Each.IsValid()) Each->Destroy();
		Lamps.Reset();
	}));

	static FAutoConsoleCommandWithWorldAndArgs Pose(TEXT("photo.Pose"), TEXT("photo.Pose mate|foe|me n ahead right turn pitch gun camo|none [aim] [crouch] [attachment,attachment]"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		AShooterCharacter* Man = A.Num() > 7 ? Who(World, A[0], (int32)F(A, 1)) : nullptr;
		if (Man == nullptr) { UE_LOG(LogTemp, Warning, TEXT("[Photo] nobody for %s"), *FString::Join(A, TEXT(" "))); return; }
		AController* Mind = Man->GetController();
		if (Mind && !Mind->IsPlayerController())
		{
			Mind->SetActorTickEnabled(false);
			Mind->StopMovement();
			for (UActorComponent* Part : Mind->GetComponents()) if (Part) Part->SetComponentTickEnabled(false);
		}
		FVector At = Floor.TransformPosition(FVector(F(A, 2), F(A, 3), 0.f));
		FHitResult Ground;
		FCollisionQueryParams Params(NAME_None, false, Man);
		if (World->LineTraceSingleByChannel(Ground, At + FVector(0.f, 0.f, 150.f), At - FVector(0.f, 0.f, 600.f), ECC_Visibility, Params)) At.Z = Ground.ImpactPoint.Z;
		const FRotator Way(F(A, 5), Floor.Rotator().Yaw + F(A, 4), 0.f);
		if (Mind) Mind->SetControlRotation(Way);
		Man->TeleportTo(At + FVector(0.f, 0.f, Man->GetDefaultHalfHeight() + 2.f), FRotator(0.f, Way.Yaw, 0.f), false, true);
		if (Man == Mine(World)) { Man->SetActorTickEnabled(false); Man->inFirst = false; TArray<UStaticMeshComponent*> Worn; Man->GetComponents(Worn); for (UStaticMeshComponent* Each : Worn) if (Each->GetName().Contains(TEXT("Mask"))) { Each->SetVisibility(true); Each->SetHiddenInGame(false); Each->SetOwnerNoSee(false); } }   // seen from outside like everybody else, with the knife others see
		if (A[6].StartsWith(TEXT("knife.")))   // knife.karambit magma: in the hand of whoever stands there
		{
			if (UKnifeComponent* Knife = Man->GetKnife()) { Knife->SetKnife(FName(*A[6].Mid(6)), A[7] == TEXT("none") ? NAME_None : FName(*A[7])); Knife->Force(true); }
			for (int32 i = 8; i < A.Num(); ++i) if (A[i] == TEXT("crouch")) Man->Crouch();
			return;
		}
		UClass* Class = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), *A[6], *A[6]));
		UCombatComponent* Hands = Man->GetCombat();
		AWeapon* Gun = Class ? World->SpawnActor<AWeapon>(Class, Man->GetActorTransform()) : nullptr;
		if (Gun && Hands)
		{
			FPhotoHands::Hold(*Hands, Gun);
			if (A[7] != TEXT("none")) Gun->SetCamo(FName(*A[7]));
			for (int32 i = 8; i < A.Num(); ++i)
			{
				if (A[i] == TEXT("aim")) FPhotoHands::Aim(*Hands);
				else if (A[i] == TEXT("crouch")) Man->Crouch();
				else
				{
					TArray<FString> Things;
					A[i].ParseIntoArray(Things, TEXT(","));
					for (const FString& One : Things)
						if (UWeaponAttachment* What = LoadObject<UWeaponAttachment>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/Attachments/DA_%s.DA_%s"), *One, *One))) Gun->Attach(What);
				}
			}
		}
		Studio(Man);
		Studio(Gun);
		UE_LOG(LogTemp, Display, TEXT("[Photo] %s stands, gun %s"), *Man->GetName(), *GetNameSafe(Gun));
	}));

	static FAutoConsoleCommandWithWorldAndArgs Lamp(TEXT("photo.Lamp"), TEXT("photo.Lamp ahead right up  to: ahead right up  red green blue candela [cone] [size]"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (World == nullptr || A.Num() < 10) return;
		const FVector At = Floor.TransformPosition(FVector(F(A, 0), F(A, 1), F(A, 2))), To = Floor.TransformPosition(FVector(F(A, 3), F(A, 4), F(A, 5)));
		ASpotLight* New = World->SpawnActor<ASpotLight>(At, (To - At).Rotation());
		if (New == nullptr) return;
		USpotLightComponent* Light = Cast<USpotLightComponent>(New->GetLightComponent());
		Light->SetMobility(EComponentMobility::Movable);
		New->SetActorRotation((To - At).Rotation());   // spawned, it still has the class's own quarter turn on top and shines at the floor
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetLightColor(FLinearColor(F(A, 6), F(A, 7), F(A, 8)));
		Light->SetIntensity(F(A, 9));
		Light->SetAttenuationRadius(3000.f);
		Light->SetOuterConeAngle(F(A, 10, 40.f));
		Light->SetInnerConeAngle(F(A, 10, 40.f) * 0.4f);
		Light->SetSourceRadius(F(A, 11, 12.f));
		Light->SetLightingChannels(false, true, false);   // for the people only: the floor and the walls keep the light of the place
		Light->SetVolumetricScatteringIntensity(0.f);
		Lamps.Add(New);
	}));

	static FAutoConsoleCommandWithWorldAndArgs Wear(TEXT("photo.Wear"), TEXT("photo.Wear mate|foe|me n look: the nth clothes of the map for that side"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		AShooterCharacter* Man = A.Num() > 2 ? Who(World, A[0], (int32)F(A, 1)) : nullptr;
		const TArray<FTeamLook>* Looks = Man ? AMapSoldiers::LooksOf(World, Man->GetTeam()) : nullptr;
		if (Looks == nullptr) return;
		Man->OwnLook = (*Looks)[(int32)F(A, 2) % Looks->Num()];
		const ETeam Team = Man->GetTeam();
		Man->SetTeamColor(Team == ETeam::ET_GreyTeam ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam);   // dressed anew only when the side changes
		Man->SetTeamColor(Team);
	}));

	static FAutoConsoleCommandWithWorldAndArgs Look(TEXT("photo.Lens"), TEXT("photo.Lens ahead right up  to: ahead right up  fov [fstop, 0: all sharp] [focus cm, 0: on the point looked at] [exposure]; photo.Lens off"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (PC == nullptr) return;
		if (A.Num() < 7) { if (Lens.IsValid()) Lens->Destroy(); PC->SetViewTarget(PC->GetPawn()); PC->PlayerCameraManager->CameraStyle = NAME_Default; return; }
		const FVector At = Floor.TransformPosition(FVector(F(A, 0), F(A, 1), F(A, 2))), To = Floor.TransformPosition(FVector(F(A, 3), F(A, 4), F(A, 5)));
		if (!Lens.IsValid()) Lens = World->SpawnActor<ACameraActor>();
		Lens->SetActorLocationAndRotation(At, (To - At).Rotation());
		UCameraComponent* Eye = Lens->GetCameraComponent();
		Eye->bConstrainAspectRatio = false;
		Eye->SetFieldOfView(F(A, 6));
		FPostProcessSettings& Film = Eye->PostProcessSettings;
		Film.bOverride_MotionBlurAmount = Film.bOverride_VignetteIntensity = true;
		Film.MotionBlurAmount = Film.VignetteIntensity = 0.f;
		if (F(A, 7) > 0.f)
		{
			Film.bOverride_DepthOfFieldFstop = Film.bOverride_DepthOfFieldFocalDistance = Film.bOverride_DepthOfFieldSensorWidth = true;
			Film.DepthOfFieldFstop = F(A, 7);
			Film.DepthOfFieldSensorWidth = 36.f;
			Film.DepthOfFieldFocalDistance = F(A, 8) > 0.f ? F(A, 8) : FVector::Dist(At, To);
		}
		if (A.IsValidIndex(9)) { Film.bOverride_AutoExposureBias = true; Film.AutoExposureBias = F(A, 9); }
		PC->SetViewTarget(Lens.Get());
		PC->PlayerCameraManager->CameraStyle = TEXT("FreeCam");
	}));

	static TMap<FIntVector, TWeakObjectPtr<ABombBlast>> Blows;
	static FAutoConsoleCommandWithWorldAndArgs Blast(TEXT("photo.Blast"), TEXT("photo.Blast ahead right up [arm]: the big explosion there; armed a second before, it knows the ground. As many places as wanted"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (World == nullptr || A.Num() < 3) return;
		const FVector At = Floor.TransformPosition(FVector(F(A, 0), F(A, 1), F(A, 2)));
		TWeakObjectPtr<ABombBlast>& Blow = Blows.FindOrAdd(FIntVector(At / 10.f));
		if (A.Num() > 3) { if (Blow.IsValid()) Blow->Destroy(); Blow = World->SpawnActor<ABombBlast>(); if (Blow.IsValid()) Blow->Arm(At); }
		else if (Blow.IsValid()) Blow->Go(At, 0.f);
	}));

	static FAutoConsoleCommandWithWorldAndArgs Thing(TEXT("photo.Thing"), TEXT("photo.Thing path under /Game, ahead right up turn pitch roll [scale]: any model, in the air too"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		UStaticMesh* Shape = World && A.Num() > 6 ? LoadObject<UStaticMesh>(nullptr, *(TEXT("/Game/") + A[0] + TEXT(".") + FPaths::GetBaseFilename(A[0]))) : nullptr;
		if (Shape == nullptr) { UE_LOG(LogTemp, Warning, TEXT("[Photo] no model %s"), *FString::Join(A, TEXT(" "))); return; }
		AStaticMeshActor* New = World->SpawnActor<AStaticMeshActor>(Floor.TransformPosition(FVector(F(A, 1), F(A, 2), F(A, 3))), Floor.Rotator());
		New->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		New->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		New->GetStaticMeshComponent()->SetStaticMesh(Shape);
		New->SetActorRotation(Floor.GetRotation() * FRotator(F(A, 5), F(A, 4), F(A, 6)).Quaternion());
		New->SetActorScale3D(FVector(F(A, 7, 1.f)));
	}));

	static FAutoConsoleCommandWithWorldAndArgs Sun(TEXT("photo.Sun"), TEXT("photo.Sun turn pitch red green blue strength sky [sky red green blue]: another time of day; the turn counts from the way the set looks"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (World == nullptr || A.Num() < 7) return;
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			It->GetLightComponent()->SetMobility(EComponentMobility::Movable);
			It->SetActorRotation(FRotator(F(A, 1), Floor.Rotator().Yaw + F(A, 0), 0.f));
			It->GetLightComponent()->SetLightColor(FLinearColor(F(A, 2), F(A, 3), F(A, 4)));
			It->GetLightComponent()->SetIntensity(F(A, 5));
		}
		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			It->GetLightComponent()->SetIntensity(F(A, 6));
			if (A.IsValidIndex(9)) It->GetLightComponent()->SetLightColor(FLinearColor(F(A, 7), F(A, 8), F(A, 9)));
		}
	}));

	static FAutoConsoleCommandWithWorldAndArgs Fog(TEXT("photo.Fog"), TEXT("photo.Fog density falloff red green blue"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (World == nullptr || A.Num() < 5) return;
		for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
		{
			UExponentialHeightFogComponent* Air = It->GetComponent();
			Air->SetFogDensity(F(A, 0)); Air->SetFogHeightFalloff(F(A, 1));
			Air->SetFogInscatteringColor(FLinearColor(F(A, 2), F(A, 3), F(A, 4)));
			Air->SetDirectionalInscatteringColor(FLinearColor(F(A, 2), F(A, 3), F(A, 4)));
		}
	}));

	static FAutoConsoleCommandWithWorldAndArgs Dome(TEXT("photo.Dome"), TEXT("photo.Dome red green blue: everything on the sky ball times this; photo.Dome name value [g b]: one setting of its material"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (World == nullptr || A.Num() < 2) return;
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			UStaticMeshComponent* Ball = It->GetStaticMeshComponent();
			if (Ball == nullptr || Ball->GetStaticMesh() == nullptr || Ball->Bounds.SphereRadius < 40000.f) continue;
			UMaterialInstanceDynamic* Paint = Ball->CreateDynamicMaterialInstance(0);
			if (Paint == nullptr) continue;
			if (A.Num() > 3) Paint->SetVectorParameterValue(FName(*A[0]), FLinearColor(F(A, 1), F(A, 2), F(A, 3)));
			else Paint->SetScalarParameterValue(FName(*A[0]), F(A, 1));
		}
	}));

	/** Who walks or runs for the picture, and where to */
	struct FGoer { TWeakObjectPtr<AShooterCharacter> Man; FVector Way; float Speed; };
	static TArray<FGoer> Goers;
	static FAutoConsoleCommandWithWorldAndArgs Go(TEXT("photo.Go"), TEXT("photo.Go mate|foe|me n ahead right speed: walks that way, until the picture is taken"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		AShooterCharacter* Man = A.Num() > 4 ? Who(World, A[0], (int32)F(A, 1)) : nullptr;
		if (Man == nullptr) return;
		Goers.RemoveAll([Man](const FGoer& G) { return !G.Man.IsValid() || G.Man == Man; });
		Goers.Add({ Man, Floor.TransformVectorNoScale(FVector(F(A, 2), F(A, 3), 0.f)).GetSafeNormal(), F(A, 4) });
		static bool bRuns = false;
		if (bRuns) return;
		bRuns = true;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) { for (const FGoer& G : Goers) if (AShooterCharacter* M = G.Man.Get()) { M->GetCharacterMovement()->MaxWalkSpeed = G.Speed; M->GetCharacterMovement()->Velocity = G.Way * G.Speed + FVector(0.f, 0.f, M->GetCharacterMovement()->Velocity.Z); M->AddMovementInput(G.Way, 1.f, true); } return true; }));
	}));

	static FAutoConsoleCommandWithWorldAndArgs GunValue(TEXT("photo.Gun"), TEXT("photo.Gun mate|foe|me n name value: a value of the gun he holds, to fit a hand while looking at it. Vectors: x,y,z  curls: x,y,z,w  turns: p,y,r"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		AShooterCharacter* Man = A.Num() > 3 ? Who(World, A[0], (int32)F(A, 1)) : nullptr;
		AWeapon* Gun = Man ? Man->GetEqiuppedWeapon() : nullptr;
		FProperty* What = Gun ? Gun->GetClass()->FindPropertyByName(FName(*A[2])) : nullptr;
		if (What == nullptr) return;
		TArray<FString> N;
		A[3].ParseIntoArray(N, TEXT(","));
		FString Text = A[3];
		if (const FStructProperty* Many = CastField<FStructProperty>(What))
			Text = Many->Struct->GetFName() == NAME_Rotator ? FString::Printf(TEXT("(Pitch=%s,Yaw=%s,Roll=%s)"), *N[0], *N[1], *N[2])
				: N.Num() > 3 ? FString::Printf(TEXT("(X=%s,Y=%s,Z=%s,W=%s)"), *N[0], *N[1], *N[2], *N[3]) : FString::Printf(TEXT("(X=%s,Y=%s,Z=%s)"), *N[0], *N[1], *N[2]);
		What->ImportText_InContainer(*Text, Gun, Gun, PPF_None);
	}));

	static FAutoConsoleCommandWithWorldAndArgs Flash(TEXT("photo.Flash"), TEXT("photo.Flash mate|foe|me n: the flame of a shot at that muzzle"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		AShooterCharacter* Man = A.Num() > 1 ? Who(World, A[0], (int32)F(A, 1)) : nullptr;
		AWeapon* Gun = Man ? Man->GetEqiuppedWeapon() : nullptr;
		UParticleSystem* Flame = LoadObject<UParticleSystem>(nullptr, TEXT("/Game/BluePrints/Weapon/Marks/P_Rifle_MuzzleFlash_Own.P_Rifle_MuzzleFlash_Own"));
		if (Gun && Flame) UGameplayStatics::SpawnEmitterAttached(Flame, Gun->GetWeaponMesh(), TEXT("MuzzleFlash"));
	}));
}
#endif
