// Pictures for the store: soldiers of a running match posed, lit and looked at through a lens. Places are cm ahead, right and up from the player's feet, as the player looked when the set was opened.
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SpotLight.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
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
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetLightColor(FLinearColor(F(A, 6), F(A, 7), F(A, 8)));
		Light->SetIntensity(F(A, 9));
		Light->SetAttenuationRadius(3000.f);
		Light->SetOuterConeAngle(F(A, 10, 40.f));
		Light->SetInnerConeAngle(F(A, 10, 40.f) * 0.4f);
		Light->SetSourceRadius(F(A, 11, 12.f));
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

	static TWeakObjectPtr<ABombBlast> Blow;
	static FAutoConsoleCommandWithWorldAndArgs Blast(TEXT("photo.Blast"), TEXT("photo.Blast ahead right up [arm]: the big explosion there; armed a second before, it knows the ground"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (World == nullptr || A.Num() < 3) return;
		const FVector At = Floor.TransformPosition(FVector(F(A, 0), F(A, 1), F(A, 2)));
		if (A.Num() > 3) { if (Blow.IsValid()) Blow->Destroy(); Blow = World->SpawnActor<ABombBlast>(); if (Blow.IsValid()) Blow->Arm(At); }
		else if (Blow.IsValid()) Blow->Go(At, 0.f);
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
