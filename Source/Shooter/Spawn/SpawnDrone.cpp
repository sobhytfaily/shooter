#include "SpawnDrone.h"
#include "Shooter/Game/SoldierWardrobe.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "UObject/ConstructorHelpers.h"

namespace SpawnDrone
{
	float Ease(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }
	constexpr float DroneSize = 1.8f;
}

ASpawnDrone::ASpawnDrone()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;   // after the soldier has moved
	SetReplicates(false);
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	auto Part = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* New = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		New->SetupAttachment(Root);
		New->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		New->SetCanEverAffectNavigation(false);
		New->SetCastShadow(false);
		return New;
	};
	Drone = Part(TEXT("Drone"));
	Cone = Part(TEXT("Cone"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Bot(TEXT("/Game/ParagonDekker/FX/Meshes/Bots/SM_Dekker_BotFriend"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeShape(TEXT("/Engine/BasicShapes/Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> PrintMat(TEXT("/Game/BluePrints/Spawn/M_SoldierPrint"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ConeMat(TEXT("/Game/BluePrints/Spawn/M_PrintCone"));
	if (Bot.Succeeded()) Drone->SetStaticMesh(Bot.Object);
	if (ConeShape.Succeeded()) Cone->SetStaticMesh(ConeShape.Object);
	PrintLook = PrintMat.Object;
	ConeLook = ConeMat.Object;
	Drone->SetRelativeScale3D(FVector(SpawnDrone::DroneSize));
}

ASpawnDrone* ASpawnDrone::Send(AShooterCharacter* Soldier)
{
	UWorld* World = Soldier ? Soldier->GetWorld() : nullptr;
	if (World == nullptr || World->GetNetMode() == NM_DedicatedServer || Soldier->GetMesh() == nullptr) return nullptr;
	FActorSpawnParameters Params;
	Params.Owner = Soldier;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASpawnDrone* New = World->SpawnActor<ASpawnDrone>(ASpawnDrone::StaticClass(), FTransform(Soldier->GetActorLocation()), Params);
	if (New == nullptr) return nullptr;
	New->Soldier = Soldier;
	New->Side = FMath::RandBool() ? 1.f : -1.f;
	New->ConeCopy = New->Cone->CreateDynamicMaterialInstance(0, New->ConeLook);
	New->Tick(0.f);
	return New;
}

UMaterialInstanceDynamic* ASpawnDrone::Dress(UMaterialInterface* Look, UMaterialInterface* Own, UObject* Outer)
{
	if (Look == nullptr || Own == nullptr) return nullptr;
	UMaterialInstanceDynamic* Copy = UMaterialInstanceDynamic::Create(USoldierWardrobe::EffectFor(Look, Own), Outer);
	for (const TCHAR* Name : { TEXT("NormalMap"), TEXT("OrmMap") })
	{
		UTexture* Fine = nullptr;
		if (Own->GetTextureParameterValue(FHashedMaterialParameterInfo(Name), Fine) && Fine) Copy->SetTextureParameterValue(Name, Fine);
	}
	UTexture* Picture = nullptr;
	if (!Own->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Sheet")), Picture))
	{
		TArray<UTexture*> Used;
		Own->GetUsedTextures(Used);
		if (Used.Num() > 0) Picture = Used[0];
	}
	if (Picture) Copy->SetTextureParameterValue(TEXT("Sheet"), Picture);
	FLinearColor Tint = FLinearColor::White;
	Own->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint);
	Copy->SetVectorParameterValue(TEXT("Tint"), Tint);
	float Weave = 0.f;
	if (Own->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("WeaveSize")), Weave)) Copy->SetScalarParameterValue(TEXT("WeaveSize"), Weave);
	return Copy;
}

void ASpawnDrone::Wrap(UMeshComponent* Mesh, TObjectPtr<UMaterialInterface>& Own, TObjectPtr<UMaterialInstanceDynamic>& Copy)
{
	if (Mesh == nullptr || PrintLook == nullptr) return;
	UMaterialInterface* Now = Mesh->GetMaterial(0);
	if (Now == nullptr || (Copy && Now == Copy)) return;
	if (AShooterCharacter* Who = Soldier.Get(); Who && Who->GetMesh() == Mesh && Who->GetKnife()) { Who->GetKnife()->bArriving = true; Who->GetKnife()->ShowGloves(); }
	// New, or the team's clothes have just arrived
	Own = Now;
	Copy = Dress(PrintLook, Own, this);
	Mesh->SetMaterial(0, Copy);
}

void ASpawnDrone::WrapSleeves(AShooterCharacter* Who)
{
	if (BodyCopy == nullptr || SleevesFor.Get() == BodyCopy || !Who->IsLocallyControlled()) return;
	SleevesFor = BodyCopy;
	Who->ArrivingSleeves = nullptr;
	UMaterialInterface* Sleeves = Who->GetFirstPersonClothes();
	SleeveCopy = Sleeves == BodyCopy ? nullptr : Dress(PrintLook, Sleeves, this);
	Who->ArrivingSleeves = SleeveCopy;
}

void ASpawnDrone::Unwrap()
{
	AShooterCharacter* Who = Soldier.Get();
	if (Who == nullptr) return;
	if (Who->ArrivingSleeves == SleeveCopy) Who->ArrivingSleeves = nullptr;
	if (UKnifeComponent* Hands = Who->GetKnife(); Hands && Hands->bArriving) { Hands->bArriving = false; Hands->ShowGloves(); }
	if (BodyCopy && Who->GetMesh() && Who->GetMesh()->GetMaterial(0) == BodyCopy) Who->GetMesh()->SetMaterial(0, BodyOwn);
	if (HeadCopy && Who->GetHeadwear() && Who->GetHeadwear()->GetMaterial(0) == HeadCopy) Who->GetHeadwear()->SetMaterial(0, HeadOwn);
	if (Held.IsValid()) Held->SetActorHiddenInGame(false);
	Held.Reset();
}

void ASpawnDrone::SetFront(float Z)
{
	for (UMaterialInstanceDynamic* Each : { BodyCopy.Get(), HeadCopy.Get(), SleeveCopy.Get() })
	{
		if (Each) Each->SetScalarParameterValue(TEXT("Front"), Z);
	}
}

void ASpawnDrone::Finish()
{
	if (bDone) return;
	bDone = true;
	LeftAt = Age;
	LeaveFrom = Drone->GetComponentLocation();
	Unwrap();
}

void ASpawnDrone::EndPlay(const EEndPlayReason::Type Reason)
{
	Unwrap();
	Super::EndPlay(Reason);
}

void ASpawnDrone::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	using namespace SpawnDrone;
	const bool bFirst = Age == 0.f;
	Age += DeltaTime;
	AShooterCharacter* Who = Soldier.Get();
	if (Who && Who->IsElimed()) { Finish(); Who = nullptr; }
	if (Who == nullptr && !bDone) Finish();

	if (Who && !bDone)
	{
		Wrap(Who->GetMesh(), BodyOwn, BodyCopy);
		Wrap(Who->GetHeadwear(), HeadOwn, HeadCopy);
		WrapSleeves(Who);
		const FVector Hips = Who->GetMesh()->GetSocketLocation(TEXT("pelvis")), Head = Who->GetMesh()->GetSocketLocation(TEXT("head"));
		const FVector Mid = Hips * 0.6 + Head * 0.4;
		const FVector Under = FVector(Mid.X, Mid.Y, Who->GetActorLocation().Z - Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		Feet = bFirst ? Under : FMath::VInterpTo(Feet, Under, DeltaTime, 25.f);
		if (bFirst)
		{
			FHitResult Roof;
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(SpawnDrone), true, Who);
			const FVector From = Who->GetActorLocation();
			if (GetWorld()->LineTraceSingleByChannel(Roof, From, From + FVector(0.f, 0.f, 320.f), ECC_Visibility, Params)) Hover = FMath::Clamp(Roof.ImpactPoint.Z - Feet.Z - 22.f, 190.f, 255.f);
		}
		// The gun comes last, once there are hands to hold it
		AWeapon* Gun = Who->GetCombat() ? Who->GetCombat()->GetHudEquippedWeapon() : nullptr;
		if (Gun && Held.Get() != Gun && !Who->IsUsingBomb())
		{
			if (Held.IsValid()) Held->SetActorHiddenInGame(false);
			Held = Gun;
			Gun->SetActorHiddenInGame(true);
		}
	}

	const float Front = FMath::Lerp(-4.f, 196.f, FMath::Clamp((Age - PrintStart) / (PrintEnd - PrintStart), 0.f, 1.f));
	if (!bDone)
	{
		SetFront(Feet.Z + Front);
		if (Held.IsValid() && Front > 150.f) Held->SetActorHiddenInGame(false);
		if (Age >= PrintEnd) Finish();
	}

	// The drone: floats in a little from above, hangs still while it works, and rises out of sight
	const float Come = PrintStart + 0.25f;
	FVector At = Feet + FVector(0.f, 0.f, Hover + FMath::Sin(Age * 3.f) * 2.f);
	const FRotator Turn(0.f, Age * 25.f * Side, 0.f);
	float Size = 1.f;
	if (!bDone)
	{
		At.Z += 90.f * (1.f - Ease(Age / Come));
		Size = Ease(Age / (Come * 0.6f));
	}
	else
	{
		const float L = FMath::Clamp((Age - LeftAt) / LeaveSeconds, 0.f, 1.f);
		At = LeaveFrom + FVector(0.f, 0.f, 320.f * L * L);
		Size = 1.f - Ease((L - 0.5f) / 0.5f);
		if (L >= 1.f) { Destroy(); return; }
	}
	Drone->SetWorldLocationAndRotation(At, Turn);
	Drone->SetWorldScale3D(FVector(DroneSize * FMath::Max(Size, 0.01f)));

	// A faint light down to where it works
	const float Fade = bDone ? FMath::Clamp(1.f - (Age - LeftAt) / 0.3f, 0.f, 1.f) : Ease((Age - PrintStart + 0.1f) / 0.2f);
	const bool bOwnEyes = Who && Who->IsInFirstPersonView();
	for (UStaticMeshComponent* Each : { Drone.Get(), Cone.Get() }) Each->SetOwnerNoSee(bOwnEyes);
	Cone->SetVisibility(Fade > 0.f);
	if (!bDone)
	{
		const FVector Foot(Feet.X, Feet.Y, Feet.Z + 2.f), Tip = At - FVector(0.f, 0.f, 10.f);
		Cone->SetWorldLocation((Foot + Tip) * 0.5f);
		Cone->SetWorldScale3D(FVector(0.95f, 0.95f, (Tip.Z - Foot.Z) / 100.f));
	}
	if (ConeCopy) ConeCopy->SetScalarParameterValue(TEXT("Strength"), Fade);
}
