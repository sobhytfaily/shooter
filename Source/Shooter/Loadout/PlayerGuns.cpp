#include "PlayerGuns.h"
#include "GunPaint.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/Knife/KnifeLook.h"
#include "Shooter/Levels/LevelSubsystem.h"
#include "Shooter/Range/RangeGameMode.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "TimerManager.h"

namespace PlayerGuns
{
	/** Everything that fits this gun, one after the other: the same on every machine */
	FThings Fits(const AWeapon& Plain)
	{
		FThings Out;
		for (const FAttachMount& Mount : Plain.Mounts) for (const FAttachFit& Fit : Mount.Fits) Out.Add(Fit.What);
		return Out;
	}
	constexpr uint8 TheKnife = 250;   // in place of a gun's number
	constexpr double Between = 5.;   // seconds between two changes that are told; the server is a little more patient
}

UPlayerGuns::UPlayerGuns()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UPlayerGuns::BeginPlay()
{
	Super::BeginPlay();
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (PC && PC->IsLocalController()) GetWorld()->GetTimerManager().SetTimerForNextTick(this, &UPlayerGuns::Send);
}

void UPlayerGuns::Send()
{
	const UGunSetups* Setups = UGunSetups::Get(this);
	if (Setups == nullptr) return;
	TArray<FSentGun> Guns;
	const TArrayView<const FGunOnPage> All = GunSetup::All();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		const FThings On = Setups->On(All[i].Key);
		const FName Camo = Setups->CamoOf(All[i].Key);
		if (On.Num() == 0 && Camo.IsNone()) continue;
		const FThings Fits = PlayerGuns::Fits(*GunSetup::ClassOf(All[i].Key).GetDefaultObject());
		FSentGun& One = Guns.AddDefaulted_GetRef();
		One.Gun = i;
		One.Camo = Camo;
		for (UWeaponAttachment* What : On) if (const int32 Which = Fits.IndexOfByKey(What); Which != INDEX_NONE && Which < 255) One.On.Add(Which);
	}
	if (const FName Knife = Setups->CamoOf(GunSetup::Knife); !Knife.IsNone())
	{
		FSentGun& One = Guns.AddDefaulted_GetRef();
		One.Gun = PlayerGuns::TheKnife;
		One.Camo = Knife;
	}
	if (bSent && Guns == Sent) return;   // the first time also when there is nothing on them: only what comes after it is a change
	bSent = true;
	Sent = Guns;
	SentAt = GetWorld()->GetRealTimeSeconds();
	ServerGuns(Guns);
}

void UPlayerGuns::Tell()
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	const double Wait = SentAt + PlayerGuns::Between - GetWorld()->GetRealTimeSeconds();
	if (Wait <= 0.) { Timers.ClearTimer(Later); Send(); }
	else Timers.SetTimer(Later, this, &UPlayerGuns::Send, Wait, false);
}

bool UPlayerGuns::IsSearch() const
{
	const AShooterGameState* State = GetWorld()->GetGameState<AShooterGameState>();
	return State && State->IsSearch();
}

void UPlayerGuns::ServerGuns_Implementation(const TArray<FSentGun>& Guns)
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	// A game that joined before the levels server had answered it said "nothing on them" first: what comes shortly after that is what they came with
	const bool bLate = bTold && Said.On.Num() == 0 && Said.Camos.Num() == 0 && Now - ToldAt < 30.;
	if (bTold && !bLate && (IsSearch() || Now - ToldAt < PlayerGuns::Between * 0.5)) return;   // everybody goes through a match of Search and Destroy with what they came with
	UE_LOG(LogTemp, Display, TEXT("[Guns] %s has told what is on %d guns%s"), *GetNameSafe(GetOwner()), Guns.Num(), bTold ? TEXT(", again") : TEXT(""));
	const bool bAtOnce = !bTold || bLate || ARangeGameMode::Is(this);
	bTold = true;
	ToldAt = Now;
	Said = FSet();
	const TArrayView<const FGunOnPage> All = GunSetup::All();
	for (const FSentGun& One : Guns)
	{
		if (One.Gun == PlayerGuns::TheKnife)
		{
			if (FName Knife, Finish; KnifeLook::Read(One.Camo.ToString(), Knife, Finish)) Said.Camos.Add(GunSetup::Knife, KnifeLook::IdOf(Knife, Finish));
			continue;
		}
		if (One.Gun >= All.Num() || One.On.Num() > 16) continue;   // one for each place at most, there are eleven
		const FThings Fits = PlayerGuns::Fits(*GunSetup::ClassOf(All[One.Gun].Key).GetDefaultObject());
		FThings& On = Said.On.FindOrAdd(All[One.Gun].Key);
		for (const uint8 Which : One.On) if (Fits.IsValidIndex(Which) && Fits[Which]) On.AddUnique(Fits[Which]);
		if (UGunPaint::Find(One.Camo)) Said.Camos.Add(All[One.Gun].Key, One.Camo);
	}
	bNext = !bAtOnce;
	Next = FSet();
	Asked = 0.f;
	GetWorld()->GetTimerManager().ClearTimer(Timer);
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (PC && PC->IsLocalController())   // the host's own have been looked at already, and what it wears the others check for themselves
	{
		(bNext ? Next : Mine) = Said;
		if (!bNext) DressCarried();
	}
	else if (Said.On.Num() || Said.Camos.Num()) GetWorld()->GetTimerManager().SetTimer(Timer, this, &UPlayerGuns::Check, 0.5f, true, 0.1f);
}

void UPlayerGuns::Check()
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	ULevelSubsystem* Levels = GetWorld()->GetGameInstance()->GetSubsystem<ULevelSubsystem>();
	Asked += 0.5f;
	if (PC == nullptr || PC->PlayerState == nullptr || Levels == nullptr || Asked > 240.f) { GetWorld()->GetTimerManager().ClearTimer(Timer); return; }
	using EOwns = ULevelSubsystem::EOwns;
	const FString Id = ULevelSubsystem::IdOf(PC->PlayerState);
	// The levels server is away, for this machine and not only for this player: then nobody can be asked, and nobody shall lose their sights for it.
	// The camos are still checked by every game that shows them
	const bool bNobody = Asked > 20.f && !Levels->HasOwners();
	FSet& Theirs = bNext ? Next : Mine;
	int32 Waiting = 0, Before = Theirs.Camos.Num(), Now = 0;
	for (const TPair<FString, FThings>& Each : Theirs.On) Before += Each.Value.Num();
	for (const TPair<FString, FThings>& Each : Said.On) for (UWeaponAttachment* What : Each.Value)
	{
		const bool bYes = bNobody || Levels->Owns(Id, Each.Key, GunSetup::IdOf(What)) == EOwns::Yes;
		if (bYes) Theirs.On.FindOrAdd(Each.Key).AddUnique(What);
		(bYes ? Now : Waiting) += 1;
	}
	for (const TPair<FString, FName>& Each : Said.Camos)
	{
		const bool bYes = bNobody || Levels->Owns(Id, Each.Key, Each.Value.ToString()) == EOwns::Yes;
		if (bYes) Theirs.Camos.Add(Each.Key, Each.Value);
		(bYes ? Now : Waiting) += 1;
	}
	if (Now > Before)
	{
		UE_LOG(LogTemp, Display, TEXT("[Guns] %d theirs, %d not (yet), after %.1f s%s%s"), Now, Waiting, Asked, bNobody ? TEXT(", nobody to ask") : TEXT(""), bNext ? TEXT(", for the next life") : TEXT(""));
		if (!bNext) DressCarried();
	}
	if (Waiting == 0) GetWorld()->GetTimerManager().ClearTimer(Timer);
}

void UPlayerGuns::Dress(AWeapon* Gun) const
{
	const FThings Want = Mine.On.FindRef(GunSetup::KeyOf(Gun));
	const AController* Mind = Cast<AController>(GetOwner());
	const FName Camo = Mine.Camos.FindRef(GunSetup::KeyOf(Gun));
	Gun->SetCamo(Camo, Camo.IsNone() || Mind == nullptr ? FString() : ULevelSubsystem::IdOf(Mind->PlayerState));
	const TArray<TObjectPtr<UWeaponAttachment>>& Has = Gun->GetAttachedAll();
	if (Want.Num() == Has.Num() && !Want.ContainsByPredicate([&Has](UWeaponAttachment* What) { return !Has.Contains(What); })) return;
	Gun->Dress(Want);
	UE_LOG(LogTemp, Display, TEXT("[Guns] %s for %s: %s, %d of %d rounds"), *Gun->GetName(), *GetNameSafe(GetOwner()), *FString::JoinBy(Want, TEXT(" "), [](const UWeaponAttachment* What) { return GunSetup::IdOf(What); }), Gun->GetAmmo(), Gun->GetMagCapacity());
}

void UPlayerGuns::DressCarried()
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	const AShooterCharacter* Body = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	if (UKnifeComponent* Hand = Body ? Body->GetKnife() : nullptr)
	{
		FName Knife, Finish;
		if (KnifeLook::Read(Mine.Camos.FindRef(GunSetup::Knife).ToString(), Knife, Finish)) Hand->SetKnife(Knife, Finish, ULevelSubsystem::IdOf(PC->PlayerState));
		else Hand->SetKnife(NAME_None, NAME_None);
	}
	const UCombatComponent* Combat = Body ? Body->GetCombat() : nullptr;
	if (Combat == nullptr) return;
	for (AWeapon* Each : { Combat->GetHudEquippedWeapon(), Combat->GetHudSecondaryWeapon() }) if (IsValid(Each) && Each->FreshFor == Body) Dress(Each);
}

void UPlayerGuns::Taken(AWeapon* Gun, AShooterCharacter* By)
{
	if (Gun == nullptr || By == nullptr || Gun->bKeepsLook || !By->HasAuthority() || Gun->GetWeaponState() != EWeaponState::EWS_intial || Gun->GetWeaponType() == EWeaponType::EWT_Flag) return;
	Gun->FreshFor = By;   // a body gets its first gun before it gets its player
	const AController* Mind = By->GetController();
	if (const UPlayerGuns* Guns = Mind ? Mind->FindComponentByClass<UPlayerGuns>() : nullptr) Guns->Dress(Gun);
}

void UPlayerGuns::Arrived(AShooterCharacter* Body)
{
	const AController* Mind = Body && Body->HasAuthority() ? Body->GetController() : nullptr;
	UPlayerGuns* Guns = Mind ? Mind->FindComponentByClass<UPlayerGuns>() : nullptr;
	if (Guns == nullptr) return;
	if (Guns->bNext)   // a new life: what was changed in the last one counts. What the server has not confirmed yet comes to it as soon as it has
	{
		Guns->bNext = false;
		Guns->Mine = MoveTemp(Guns->Next);
		Guns->Next = FSet();
	}
	Guns->DressCarried();
}

FThings UPlayerGuns::ForMe(const AWeapon* Gun)
{
	FThings Out;
	if (Gun == nullptr) return Out;
	if (Gun->GetWeaponState() == EWeaponState::EWS_intial && Gun->GetAttachedAll().Num() == 0)
	{
		const UGunSetups* Setups = UGunSetups::Get(Gun);
		const APlayerController* PC = Gun->GetWorld()->GetFirstPlayerController();
		UPlayerGuns* Guns = PC ? PC->FindComponentByClass<UPlayerGuns>() : nullptr;
		if (Setups == nullptr || Guns == nullptr) return Out;
		if (Guns->InUse.Num() == 0 || ARangeGameMode::Is(Gun) || (PC->GetPawn() && Guns->InUseBy != PC->GetPawn() && !Guns->IsSearch()))   // changed later: from the next life on
		{
			Guns->InUseBy = PC->GetPawn();
			for (const FGunOnPage& Each : GunSetup::All()) Guns->InUse.Add(Each.Key, Setups->On(Each.Key));
		}
		return Guns->InUse.FindRef(GunSetup::KeyOf(Gun));
	}
	for (UWeaponAttachment* On : Gun->GetAttachedAll()) if (On) Out.Add(On);
	return Out;
}
