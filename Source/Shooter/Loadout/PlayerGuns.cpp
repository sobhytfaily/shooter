#include "PlayerGuns.h"
#include "GunClasses.h"
#include "GunPaint.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/Knife/KnifeLook.h"
#include "Shooter/Levels/LevelSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "Shooter/Range/RangeGameMode.h"
#include "Shooter/Search/SearchGameMode.h"
#include "Shooter/Search/SearchHands.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/ShooterComponent/Gloves.h"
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
	constexpr uint8 TheKnife = 250, TheGloves = 251;   // in place of a gun's number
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
	if (GetOwner()->HasAuthority()) bClasses = GunClasses::IsOn();
	if (PC && PC->IsLocalController())
	{
		GetWorld()->GetTimerManager().SetTimerForNextTick(this, &UPlayerGuns::Send);
		GetWorld()->GetTimerManager().SetTimerForNextTick(this, &UPlayerGuns::TellClass);
	}
}

void UPlayerGuns::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UPlayerGuns, bClasses, COND_OwnerOnly);
}

namespace PlayerGuns
{
	/** How one gun or the knife goes to the host. Class: UGunSetups::General or one of the classes */
	bool Write(const UGunSetups& Setups, int32 Gun, int32 Class, FSentGun& One)
	{
		const FString Key = Gun == TheKnife ? FString(GunSetup::Knife) : Gun == TheGloves ? FString(GunSetup::Gloves) : FString(GunSetup::All()[Gun].Key);
		One.Gun = Gun;
		One.Camo = Setups.CamoOf(Key, Class);
		if (Gun >= TheKnife) return !One.Camo.IsNone();
		const FThings On = Setups.On(Key, Class);
		if (On.Num() == 0) return !One.Camo.IsNone();
		const FThings Fitting = Fits(*GunSetup::ClassOf(Key).GetDefaultObject());
		for (UWeaponAttachment* What : On) if (const int32 Which = Fitting.IndexOfByKey(What); Which != INDEX_NONE && Which < 255) One.On.Add(Which);
		return true;
	}
	int32 NumberOf(const FString& Key) { return GunSetup::All().IndexOfByPredicate([&Key](const FGunOnPage& Each) { return Key == Each.Key; }); }
}

void UPlayerGuns::Send()
{
	const UGunSetups* Setups = UGunSetups::Get(this);
	if (Setups == nullptr) return;
	TArray<FSentGun> Guns;
	const TArrayView<const FGunOnPage> All = GunSetup::All();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		FSentGun One;
		if (PlayerGuns::Write(*Setups, i, UGunSetups::General, One)) Guns.Add(One);
	}
	for (const uint8 What : { PlayerGuns::TheKnife, PlayerGuns::TheGloves }) if (FSentGun One; PlayerGuns::Write(*Setups, What, UGunSetups::General, One)) Guns.Add(One);
	if (bSent && Guns == Sent) return;   // the first time also when there is nothing on them: only what comes after it is a change
	bSent = true;
	Sent = Guns;
	SentAt = GetWorld()->GetRealTimeSeconds();
	ServerGuns(Guns);
}

void UPlayerGuns::Tell()
{
	TellClass();
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	const double Wait = SentAt + PlayerGuns::Between - GetWorld()->GetRealTimeSeconds();
	if (Wait <= 0.) { Timers.ClearTimer(Later); Send(); }
	else Timers.SetTimer(Later, this, &UPlayerGuns::Send, Wait, false);
}

void UPlayerGuns::TellClass()
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	const UGunSetups* Setups = UGunSetups::Get(this);
	const UGunClasses* Classes = UGunClasses::Get(this);
	if (PC == nullptr || !PC->IsLocalController() || !bClasses || Setups == nullptr || Classes == nullptr) return;
	const int32 Which = Classes->GetChosen();
	const FGunClass& Class = Classes->At(Which);
	FSentClass New;
	New.Big = PlayerGuns::NumberOf(Class.Big);
	New.Small = PlayerGuns::NumberOf(Class.Small);
	New.bFlash = Class.bFlash;
	for (const int32 Gun : { int32(New.Big), int32(New.Small), int32(PlayerGuns::TheKnife), int32(PlayerGuns::TheGloves) }) if (FSentGun One; PlayerGuns::Write(*Setups, Gun, Which, One)) New.Looks.Add(One);
	if (bClassSent && New == SentClass) return;
	bClassSent = true;
	SentClass = New;
	ServerClass(New);
}

bool UPlayerGuns::HasClasses() const { return bClasses && !IsSearch() && !ARangeGameMode::Is(this); }

bool UPlayerGuns::HasClasses(const APlayerController* PC)
{
	const UPlayerGuns* Guns = PC ? PC->FindComponentByClass<UPlayerGuns>() : nullptr;
	return Guns && Guns->HasClasses();
}

bool UPlayerGuns::WantsFlash(const AController* Who, bool bOtherwise)
{
	const UPlayerGuns* Guns = Who ? Who->FindComponentByClass<UPlayerGuns>() : nullptr;
	return Guns && Guns->HasClasses() && Guns->bClassSent ? Guns->SentClass.bFlash : bOtherwise;
}

void UPlayerGuns::ServerClass_Implementation(const FSentClass& Class)
{
	const TArrayView<const FGunOnPage> All = GunSetup::All();
	if (!bClasses || !All.IsValidIndex(Class.Big) || !All.IsValidIndex(Class.Small) || Class.Looks.Num() > 4) return;
	if (!GunClasses::Big().Contains(All[Class.Big].Key) || !GunClasses::Small().Contains(All[Class.Small].Key)) return;
	const bool bFirst = Wanted.Big == 255;
	Wanted = Class;
	if (ClassSince == 0.) ClassSince = GetWorld()->GetRealTimeSeconds();
	// Already asked now, so the answer is there when it is needed
	FSet Told, Known;
	int32 Now = 0;
	Read(Class.Looks, Told);
	if (const APlayerController* PC = Cast<APlayerController>(GetOwner()); PC && !PC->IsLocalController()) Sort(Told, Known, false, Now);
	// The body can be there before its player has said a word
	AShooterCharacter* Body = Cast<AController>(GetOwner()) ? Cast<AShooterCharacter>(Cast<AController>(GetOwner())->GetPawn()) : nullptr;
	if (bFirst && Body && Armed != Body && Body->GetGameTimeSinceCreation() < 15.f) Arm(Body);
}

void UPlayerGuns::Arm(AShooterCharacter* Body)
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	UCombatComponent* Combat = Body ? Body->GetCombat() : nullptr;
	if (PC == nullptr || Combat == nullptr || Wanted.Big == 255 || !HasClasses() || Body->IsElimed()) return;
	Armed = Body;
	Worn = Wanted;
	WornSaid = WornMine = FSet();
	Read(Worn.Looks, WornSaid);
	int32 Now = 0, Waiting = 0;
	if (PC->IsLocalController()) WornMine = WornSaid;
	else Waiting = Sort(WornSaid, WornMine, false, Now);
	const TArrayView<const FGunOnPage> All = GunSetup::All();
	FSearchHands::Start(Body, GunSetup::ClassOf(All[Worn.Small].Key), GunSetup::ClassOf(All[Worn.Big].Key), Worn.bFlash);
	UE_LOG(LogTemp, Display, TEXT("[Classes] %s starts with %s and %s, %s; %d things and camos theirs, %d not (yet)"), *GetNameSafe(PC), All[Worn.Big].Key, All[Worn.Small].Key, Worn.bFlash ? TEXT("flash") : TEXT("smoke"), PC->IsLocalController() ? -1 : Now, Waiting);
	GetWorld()->GetTimerManager().ClearTimer(ClassTimer);
	if (Waiting) GetWorld()->GetTimerManager().SetTimer(ClassTimer, this, &UPlayerGuns::CheckClass, 0.5f, true);
}

void UPlayerGuns::CheckClass()
{
	const ULevelSubsystem* Levels = GetWorld()->GetGameInstance()->GetSubsystem<ULevelSubsystem>();
	const double Asking = GetWorld()->GetRealTimeSeconds() - ClassSince;
	int32 Before = WornMine.Camos.Num(), Now = 0;
	for (const TPair<FString, FThings>& Each : WornMine.On) Before += Each.Value.Num();
	const int32 Waiting = Levels ? Sort(WornSaid, WornMine, Asking > 20. && !Levels->HasOwners(), Now) : 0;
	if (Now > Before) DressCarried();
	if (Waiting == 0 || Asking > 240.) GetWorld()->GetTimerManager().ClearTimer(ClassTimer);
}

bool UPlayerGuns::IsSearch() const
{
	if (GetWorld()->GetAuthGameMode<ASearchGameMode>()) return true;   // the state of the match does not know it yet when the first bodies come
	const AShooterGameState* State = GetWorld()->GetGameState<AShooterGameState>();
	return State && State->IsSearch();
}

void UPlayerGuns::Read(const TArray<FSentGun>& Guns, FSet& Out)
{
	const TArrayView<const FGunOnPage> All = GunSetup::All();
	for (const FSentGun& One : Guns)
	{
		if (One.Gun == PlayerGuns::TheKnife)
		{
			if (FName Knife, Finish; KnifeLook::Read(One.Camo.ToString(), Knife, Finish)) Out.Camos.Add(GunSetup::Knife, KnifeLook::IdOf(Knife, Finish));
			continue;
		}
		if (One.Gun == PlayerGuns::TheGloves)
		{
			if (FGloves::Has(One.Camo)) Out.Camos.Add(GunSetup::Gloves, One.Camo);
			continue;
		}
		if (One.Gun >= All.Num() || One.On.Num() > 16) continue;   // one for each place at most, there are eleven
		const FThings Fits = PlayerGuns::Fits(*GunSetup::ClassOf(All[One.Gun].Key).GetDefaultObject());
		FThings& On = Out.On.FindOrAdd(All[One.Gun].Key);
		for (const uint8 Which : One.On) if (Fits.IsValidIndex(Which) && Fits[Which]) On.AddUnique(Fits[Which]);
		if (UGunPaint::Find(One.Camo)) Out.Camos.Add(All[One.Gun].Key, One.Camo);
	}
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
	Read(Guns, Said);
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

int32 UPlayerGuns::Sort(const FSet& All, FSet& Theirs, bool bNobody, int32& Now) const
{
	using EOwns = ULevelSubsystem::EOwns;
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	ULevelSubsystem* Levels = GetWorld()->GetGameInstance()->GetSubsystem<ULevelSubsystem>();
	if (PC == nullptr || PC->PlayerState == nullptr || Levels == nullptr) return 1;
	const FString Id = ULevelSubsystem::IdOf(PC->PlayerState);
	int32 Waiting = 0;
	for (const TPair<FString, FThings>& Each : All.On) for (UWeaponAttachment* What : Each.Value)
	{
		const bool bYes = bNobody || Levels->Owns(Id, Each.Key, GunSetup::IdOf(What)) == EOwns::Yes;
		if (bYes) Theirs.On.FindOrAdd(Each.Key).AddUnique(What);
		(bYes ? Now : Waiting) += 1;
	}
	for (const TPair<FString, FName>& Each : All.Camos)
	{
		const bool bYes = bNobody || Levels->Owns(Id, Each.Key, Each.Value.ToString()) == EOwns::Yes;
		if (bYes) Theirs.Camos.Add(Each.Key, Each.Value);
		(bYes ? Now : Waiting) += 1;
	}
	return Waiting;
}

void UPlayerGuns::Check()
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	ULevelSubsystem* Levels = GetWorld()->GetGameInstance()->GetSubsystem<ULevelSubsystem>();
	Asked += 0.5f;
	if (PC == nullptr || PC->PlayerState == nullptr || Levels == nullptr || Asked > 240.f) { GetWorld()->GetTimerManager().ClearTimer(Timer); return; }
	// The levels server is away, for this machine and not only for this player: then nobody can be asked, and nobody shall lose their sights for it.
	// The camos are still checked by every game that shows them
	const bool bNobody = Asked > 20.f && !Levels->HasOwners();
	FSet& Theirs = bNext ? Next : Mine;
	int32 Before = Theirs.Camos.Num(), Now = 0;
	for (const TPair<FString, FThings>& Each : Theirs.On) Before += Each.Value.Num();
	const int32 Waiting = Sort(Said, Theirs, bNobody, Now);
	if (Now > Before)
	{
		UE_LOG(LogTemp, Display, TEXT("[Guns] %d theirs, %d not (yet), after %.1f s%s%s"), Now, Waiting, Asked, bNobody ? TEXT(", nobody to ask") : TEXT(""), bNext ? TEXT(", for the next life") : TEXT(""));
		if (!bNext) DressCarried();
	}
	if (Waiting == 0) GetWorld()->GetTimerManager().ClearTimer(Timer);
}

void UPlayerGuns::Dress(AWeapon* Gun) const
{
	const FSet& Set = Gun->bFromClass ? WornMine : Mine;   // from a class, or from a rack
	const FThings Want = Set.On.FindRef(GunSetup::KeyOf(Gun));
	const AController* Mind = Cast<AController>(GetOwner());
	const FName Camo = Set.Camos.FindRef(GunSetup::KeyOf(Gun));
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
		const TMap<FString, FName>& Looks = (Armed == Body && HasClasses() ? WornMine : Mine).Camos;
		const FString Id = ULevelSubsystem::IdOf(PC->PlayerState);
		if (KnifeLook::Read(Looks.FindRef(GunSetup::Knife).ToString(), Knife, Finish)) Hand->SetKnife(Knife, Finish, Id);
		else Hand->SetKnife(NAME_None, NAME_None, Id);
		Hand->SetGloves(Looks.FindRef(GunSetup::Gloves), Id);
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

namespace PlayerGuns
{
	/** Where players start with a class, bots do not stand there with a pistol: a rifle mostly, now and then something else */
	void ArmBot(AShooterCharacter* Body)
	{
		const AShooterGameState* State = Body->GetWorld()->GetGameState<AShooterGameState>();
		const UCombatComponent* Combat = Body->GetCombat();
		if (!GunClasses::IsOn() || (State && State->IsSearch()) || ARangeGameMode::Is(Body) || Combat == nullptr || Body->IsElimed() || Body->GetGameTimeSinceCreation() > 5.f) return;
		if (const AWeapon* Has = Body->GetEqiuppedWeapon(); Has && Has->bFromClass) return;
		static const TCHAR* const Often[] = { TEXT("ar"), TEXT("ar"), TEXT("ar"), TEXT("ar"), TEXT("ak"), TEXT("ak"), TEXT("ak"), TEXT("ak"), TEXT("smg"), TEXT("smg"), TEXT("smg"), TEXT("shotgun"), TEXT("shotgun"), TEXT("lmg"), TEXT("lmg"), TEXT("marksman"), TEXT("marksman"), TEXT("sniper"), TEXT("sniper") };
		const TCHAR* Big = Often[FMath::RandHelper(UE_ARRAY_COUNT(Often))];
		FSearchHands::Start(Body, GunSetup::ClassOf(GunClasses::Small()[FMath::RandHelper(GunClasses::Small().Num())]), GunSetup::ClassOf(Big), false);
		UE_LOG(LogTemp, Display, TEXT("[Classes] %s starts with %s"), *GetNameSafe(Body), Big);
	}
}

void UPlayerGuns::Arrived(AShooterCharacter* Body)
{
	const AController* Mind = Body && Body->HasAuthority() ? Body->GetController() : nullptr;
	UPlayerGuns* Guns = Mind ? Mind->FindComponentByClass<UPlayerGuns>() : nullptr;
	if (Guns == nullptr) { if (Mind && !Mind->IsPlayerController()) PlayerGuns::ArmBot(Body); return; }
	if (Guns->bNext)   // a new life: what was changed in the last one counts. What the server has not confirmed yet comes to it as soon as it has
	{
		Guns->bNext = false;
		Guns->Mine = MoveTemp(Guns->Next);
		Guns->Next = FSet();
	}
	if (Guns->Armed != Body) Guns->Arm(Body);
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
			for (const FGunOnPage& Each : GunSetup::All()) Guns->InUse.Add(Each.Key, Setups->On(Each.Key, UGunSetups::General));
		}
		return Guns->InUse.FindRef(GunSetup::KeyOf(Gun));
	}
	for (UWeaponAttachment* On : Gun->GetAttachedAll()) if (On) Out.Add(On);
	return Out;
}
