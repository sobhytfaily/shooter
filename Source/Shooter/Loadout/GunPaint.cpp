#include "GunPaint.h"
#include "Shooter/Levels/LevelSubsystem.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Engine/GameInstance.h"
#include "GunSetups.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"

UGunPaint::UGunPaint()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

UMaterialInterface* UGunPaint::Find(FName Camo)
{
	return Camo.IsNone() ? nullptr : LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/Camos/M_Camo_%s.M_Camo_%s"), *Camo.ToString(), *Camo.ToString()), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

const UGunPaintTable* UGunPaint::Table()
{
	return LoadObject<UGunPaintTable>(nullptr, TEXT("/Game/BluePrints/Weapon/Camos/DA_GunPaint.DA_GunPaint"));
}

FVector2f UGunPaint::HeartOf(const AWeapon& Gun, const FVector4f& Frame)
{
	// The middle of its body on the mesh, y along the barrel and z up: what has one middle sits there. Read off pictures with a grid (docs/weapons/camos/README.md)
	static const TMap<FString, FVector2f> Known = {
		{ TEXT("ar"), { 8.4f, 9.0f } }, { TEXT("ak"), { 9.f, 14.5f } }, { TEXT("smg"), { 6.f, 6.5f } }, { TEXT("launcher"), { 20.f, 18.f } }, { TEXT("pistol"), { 6.5f, 8.f } },
	};
	const FVector2f* Here = Known.Find(GunSetup::KeyOf(&Gun));
	return Here ? *Here : FVector2f(FMath::Lerp(Frame.X, Frame.Y, 0.40f), FMath::Lerp(Frame.Z, Frame.W, 0.62f));
}

bool UGunPaint::MayShow(const AWeapon* Gun)
{
	const UWorld* World = Gun ? Gun->GetWorld() : nullptr;
	if (World == nullptr || Gun->GetCamo().IsNone()) return false;
	if (World->GetNetMode() == NM_Standalone || !Gun->GetIsReplicated()) return true;   // alone, or on the stage of a page: there is nobody to show off to
	const FString& Of = Gun->GetCamoOf();
#if !UE_BUILD_SHIPPING
	if (Of.IsEmpty()) return true;   // put on by a test
#endif
	ULevelSubsystem* Levels = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<ULevelSubsystem>() : nullptr;
	if (Levels == nullptr || Of.IsEmpty()) return false;
	const APlayerController* Me = World->GetFirstPlayerController();
	const FString Key = GunSetup::KeyOf(Gun), Id = Gun->GetCamo().ToString();
	if (Me && Me->IsLocalController() && ULevelSubsystem::IdOf(Me->PlayerState) == Of && Levels->IsOpen(Key, Id)) return true;   // their own, on their own screen: at once
	return Levels->Owns(Of, Key, Id) == ULevelSubsystem::EOwns::Yes;
}

void UGunPaint::Refresh(AWeapon* Gun)
{
	if (Gun == nullptr || Gun->GetNetMode() == NM_DedicatedServer) return;
	UMaterialInterface* Look = MayShow(Gun) ? Find(Gun->GetCamo()) : nullptr;
	if (Look == nullptr && Gun->Paint == nullptr) return;
	if (Gun->Paint == nullptr)
	{
		Gun->Paint = NewObject<UGunPaint>(Gun, NAME_None, RF_Transient);
		Gun->Paint->RegisterComponent();
	}
	UGunPaint& Me = *Gun->Paint;
	Me.Undo();
	const UGunPaintTable* List = Table();
	USkeletalMeshComponent* Mesh = Gun->GetWeaponMesh();
	Me.bLiving = Look && List && List->Living.Contains(Gun->GetCamo());
	Me.SetComponentTickEnabled(Look != nullptr);
	Me.SetComponentTickInterval(Me.bLiving ? 0.f : 0.2f);   // the others only have to hear who holds them
	Me.Shown = -1.f;
	Me.DamageSeen = Gun->GetCamoDamage();
	if (Look == nullptr || List == nullptr || Mesh == nullptr || Mesh->GetSkeletalMeshAsset() == nullptr) return;
	const FBox Box = Mesh->GetSkeletalMeshAsset()->GetBounds().GetBox();
	// With a short gun most of its height is the grip and the magazine: what belongs in the middle has to be in the middle of its body
	const FVector4f Frame(Box.Min.Y, Box.Max.Y, FMath::Max(Box.Min.Z, Box.Max.Z - 0.42 * Box.GetSize().Y), Box.Max.Z);
	const float Size = FMath::Clamp(FMath::Pow(91.f / FMath::Max(float(Box.GetSize().Y), 1.f), 0.6f), 1.f, 2.1f);   // a pistol's pattern is finer
	Me.Cover(Mesh, Frame, Size);
	// What feels like the body of the gun is painted with it. Sights, magnifiers, lasers, lights and charms stay as they came: nothing loud around what one aims through
	const FName Body[] = { *FString::Printf(TEXT("Slot%d"), (int32)EAttachSlot::Stock), *FString::Printf(TEXT("Slot%d"), (int32)EAttachSlot::Magazine), *FString::Printf(TEXT("Slot%d"), (int32)EAttachSlot::Muzzle),
		*FString::Printf(TEXT("Slot%d"), (int32)EAttachSlot::Grip), *FString::Printf(TEXT("Slot%d"), (int32)EAttachSlot::Bipod) };
	TArray<UStaticMeshComponent*> Parts;
	Gun->GetComponents(Parts);
	for (UStaticMeshComponent* Part : Parts)
	{
		if (!Gun->IsAttachedPart(Part) || Part->ComponentHasTag(TEXT("Glass"))) continue;
		for (const FName Slot : Body) if (Part->ComponentHasTag(Slot)) { Me.Cover(Part, Frame, Size); break; }
	}
	Me.TickComponent(0.f, LEVELTICK_All, nullptr);
}

void UGunPaint::Undo()
{
	for (const FCovered& Each : Covered) if (Each.Part.IsValid() && Each.Own.IsValid()) Each.Part->SetMaterial(Each.Slot, Each.Own.Get());
	Covered.Reset();
	Paints.Reset();
}

void UGunPaint::Cover(UMeshComponent* Part, const FVector4f& Frame, float Size)
{
	AWeapon* Gun = CastChecked<AWeapon>(GetOwner());
	const UGunPaintTable* List = Table();
	const TArray<FName> Names = Part->GetMaterialSlotNames();
	const FTransform Place = Part->GetComponentTransform().GetRelativeTransform(Gun->GetWeaponMesh()->GetComponentTransform());
	for (int32 i = 0; i < Part->GetNumMaterials(); ++i)
	{
		UMaterialInterface* Own = Part->GetMaterial(i);
		if (Own == nullptr || (Names.IsValidIndex(i) && List->Bare.Contains(Names[i]))) continue;
		UMaterialInstanceDynamic* New = UMaterialInstanceDynamic::Create(Find(Gun->GetCamo()), this);
		if (const FGunBase* Base = List->Bases.FindByPredicate([Own](const FGunBase& Each) { return Each.Own == Own; }))
		{
			if (Base->Sheet) New->SetTextureParameterValue(TEXT("Sheet"), Base->Sheet);
			if (Base->Bumps) New->SetTextureParameterValue(TEXT("Bumps"), Base->Bumps);
			New->SetVectorParameterValue(TEXT("Flat"), Base->Flat);
		}
		else
		{
			UTexture* Sheet = nullptr;
			if (Own->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Sheet")), Sheet) && Sheet) New->SetTextureParameterValue(TEXT("Sheet"), Sheet);
			else New->SetVectorParameterValue(TEXT("Flat"), FLinearColor(0.12f, 0.12f, 0.12f, 1.f));
		}
		New->SetVectorParameterValue(TEXT("Frame"), FLinearColor(Frame.X, Frame.Y, Frame.Z, Frame.W));
		const FVector2f Heart = HeartOf(*Gun, Frame) * Size;
		New->SetVectorParameterValue(TEXT("Heart"), FLinearColor(Heart.X, Heart.Y, 0.f, 0.f));
		New->SetVectorParameterValue(TEXT("Place"), FLinearColor(Place.GetLocation().X, Place.GetLocation().Y, Place.GetLocation().Z, Place.GetScale3D().X));
		New->SetScalarParameterValue(TEXT("Size"), Size);
		Covered.Add({ Part, i, Own });
		Paints.Add(New);
		Part->SetMaterial(i, New);
	}
}

void UGunPaint::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Function)
{
	if (Function) Super::TickComponent(DeltaTime, TickType, Function);
	const float Dt = FMath::Min(DeltaTime, 0.1f);
	AWeapon* Gun = Cast<AWeapon>(GetOwner());
	if (Gun == nullptr) return;
	// Its own light: all of it in one's own hands, little on the stage, which has lamps, and on others, whom it must not give away
	const APawn* Hand = Cast<APawn>(Gun->GetOwner());
	if (const float Now = bShowOff ? 0.30f : Hand && Hand->IsLocallyControlled() && Hand->IsPlayerControlled() ? 1.f : 0.30f; Now != Shown)
	{
		Shown = Now;
		for (UMaterialInstanceDynamic* Each : Paints) if (Each) Each->SetScalarParameterValue(TEXT("Show"), Now);
	}
	if (!bLiving) return;
	Clock += Dt;
	Kill = FMath::Max(0.f, Kill - Dt / 1.3f);
	Head = FMath::Max(0.f, Head - Dt / 0.9f);
	float WantStreak = FMath::Min(10.f, Gun->GetCamoDamage() / 100.f), WantRounds = 1.f, WantHealth = 1.f;
	if (bShowOff)
	{
		// A match in twelve seconds: it hits, and hits again, and rests
		const float T = FMath::Fmod(Clock, 12.f);
		const bool bFiring = T > 2.f && T < 6.f;
		Heat = FMath::Clamp(Heat + Dt * (bFiring ? 0.34f : -0.22f), 0.f, 1.f);
		Frost = FMath::Clamp(Frost + Dt * (bFiring ? -0.45f : 0.20f), 0.f, 1.f);
		WantRounds = bFiring ? 1.f - (T - 2.f) / 4.3f : T < 2.f || T > 7.f ? 1.f : 0.07f;
		WantStreak = FMath::Clamp((T - 2.f) * 2.f, 0.f, 8.f);
		Owed = bFiring ? Owed + Dt * 60.f : 0.f;
		WantHealth = T > 7.f && T < 9.5f ? 0.25f : 1.f;
	}
	else
	{
		// 130 of damage and it is as hot as it gets: one enemy brought down gets it glowing, the next one sets it on fire
		if (const int32 Now = Gun->GetCamoDamage(); Now < DamageSeen) DamageSeen = Now;   // let go: from the start
		else if (Now > DamageSeen)
		{
			const float Dealt = Now - DamageSeen;
			DamageSeen = Now;
			Owed += Dealt;
			Warm = FMath::Min(1.f, Warm + Dealt / 130.f);
			Frost = FMath::Max(0.f, Frost - Dealt / 110.f);
			LastHit = GetWorld()->GetTimeSeconds();
		}
		const double Quiet = GetWorld()->GetTimeSeconds() - LastHit;
		if (Quiet > 2.) { Warm = FMath::Max(0.f, Warm - Dt * 0.11f); Owed = 0.f; }
		Heat = FMath::FInterpTo(Heat, Warm, Dt, Warm > Heat ? 7.f : 3.f);
		const AShooterCharacter* Holder = Cast<AShooterCharacter>(Gun->GetOwner());
		const bool bStill = Holder == nullptr || Holder->GetVelocity().SizeSquared() < FMath::Square(60.);
		if (Quiet > 1.5) Frost = FMath::Min(1.f, Frost + Dt * (bStill ? 0.16f : 0.055f));
		// The rounds are only for Last Drop and Honeycomb. Who holds it is told how many there are; the others count what they see
		const int32 Most = FMath::Max(1, Gun->GetMagCapacity());
		const bool bMine = Gun->HasAuthority() || (Holder && Holder->IsLocallyControlled());
		if (Holder && Holder->GetCombatState() == ECombatState::ECS_Reloading) Fired = 0;
		WantRounds = FMath::Clamp(bMine ? float(Gun->GetAmmo()) / Most : 1.f - float(Fired) / Most, 0.f, 1.f);
		if (Holder) WantHealth = FMath::Clamp(Holder->getHealth() / FMath::Max(1.f, Holder->getMaxHealth()), 0.f, 1.f);
	}
	// What bursts does so with a hit that hurts. While hits keep coming, again and again, each one with room to be seen
	if (Owed >= 25.f && Kill < 0.35f) { Kill = Head = 1.f; Owed = 0.f; }
	Streak = FMath::FInterpTo(Streak, WantStreak, Dt, 3.5f);
	Rounds = FMath::FInterpTo(Rounds, WantRounds, Dt, 9.f);
	Health = FMath::FInterpTo(Health, WantHealth, Dt, 5.f);
	Beat += Dt * FMath::Lerp(2.6f, 1.05f, Health);
	const FLinearColor Live(Heat, Streak, Rounds, Health), More(Head, Kill, Frost, Beat);
	for (UMaterialInstanceDynamic* Each : Paints) if (Each)
	{
		Each->SetVectorParameterValue(TEXT("Live"), Live);
		Each->SetVectorParameterValue(TEXT("More"), More);
	}
}
