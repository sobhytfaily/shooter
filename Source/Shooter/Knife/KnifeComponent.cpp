#include "KnifeComponent.h"
#include "Shooter/ShooterComponent/BodyGlove.h"
#include "Shooter/ShooterComponent/DeathFallComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/StreamableManager.h"
#include "Shooter/Knife/KnifeHands.h"
#include "Shooter/ShooterAnimInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Engine/GameInstance.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/Levels/LevelSubsystem.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Props/SmashProps.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"
#include "Shooter/ShooterComponent/Gloves.h"
#include "Shooter/ShooterComponent/LagCompensationComponent.h"
#include "Shooter/ShooterComponent/ShooterMovementComponent.h"
#include "Shooter/Weapon/Projectile.h"
#include "Shooter/Weapon/ShotMarks.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogKnife, Log, All);   // log LogKnife Verbose: every move, hit and answer

using namespace KnifeRules;

namespace
{
	bool IsSlash(EKnifeMove What) { return What == EKnifeMove::SlashLeft || What == EKnifeMove::SlashRight; }
	bool IsAttack(EKnifeMove What) { return IsSlash(What) || What == EKnifeMove::Stab || What == EKnifeMove::Backstab; }
	/** The two that go far */
	bool IsStab(EKnifeMove What) { return What == EKnifeMove::Stab || What == EKnifeMove::Backstab; }
	float NextOf(EKnifeMove What) { return What == EKnifeMove::Backstab ? BackNext : What == EKnifeMove::Stab ? StabNext : SlashNext; }
#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<float> CKneels(TEXT("knife.Kneels"), Kneels, TEXT("0: as it was, a level look passes over whoever kneels"));
	float LowBy() { return CKneels.GetValueOnGameThread(); }
#else
	float LowBy() { return Kneels; }
#endif
	float HitOf(EKnifeMove What) { return What == EKnifeMove::Backstab ? BackHit : What == EKnifeMove::Stab ? StabHit : SlashHit; }
	/** Does the victim have their back to that place? */
	bool IsBehind(const AActor& Victim, const FVector& From, float Angle)
	{
		return (Victim.GetActorForwardVector().GetSafeNormal2D() | (Victim.GetActorLocation() - From).GetSafeNormal2D()) >= FMath::Cos(FMath::DegreesToRadians(Angle));
	}
	/** From an eye to the surface of the body as it is seen, cm. How far they kneel below the eye does not count: whoever stands over them stands right behind them */
	float Gap(const AShooterCharacter& Who, const FVector& At)
	{
		const UCapsuleComponent* Hull = Who.GetCapsuleComponent();
		const FVector Middle = ULagCompensationComponent::SeenMiddle(Who), Up(0.f, 0.f, Hull->GetScaledCapsuleHalfHeight_WithoutHemisphere());
		const FVector Eye(At.X, At.Y, FMath::Max(At.Z - 90., FMath::Min(At.Z, Middle.Z + Up.Z)));
		return FMath::PointDistToSegment(Eye, Middle - Up, Middle + Up) - Hull->GetScaledCapsuleRadius();
	}
}

UKnifeComponent::UKnifeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;   // the owner's hands call OwnerTick, everybody else needs none
	SetIsReplicatedByDefault(true);
}

void UKnifeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// The owner knows first: what it hears of these would be a trip old
	DOREPLIFETIME_CONDITION(UKnifeComponent, bOut, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(UKnifeComponent, Seen, COND_SkipOwner);
	DOREPLIFETIME(UKnifeComponent, Knife);
	DOREPLIFETIME(UKnifeComponent, Finish);
	DOREPLIFETIME(UKnifeComponent, OwnerId);
	DOREPLIFETIME(UKnifeComponent, Gloves);
}

void UKnifeComponent::BeginPlay()
{
	Super::BeginPlay();
	OnRep_Knife();
	OnRep_Gloves();
	if (bOut) HangGun();   // somebody who had it out when this player joined
}

// ---------------------------------------------------------------- small things
AShooterCharacter* UKnifeComponent::Me() const { return Cast<AShooterCharacter>(GetOwner()); }
UCombatComponent* UKnifeComponent::Hands() const { return Me() ? Me()->GetCombat() : nullptr; }
double UKnifeComponent::Now() const { return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0; }
bool UKnifeComponent::IsOwn() const { return Me() && Me()->IsLocallyControlled() && Me()->IsPlayerControlled(); }
bool UKnifeComponent::HasGun() const { return Hands() && IsValid(Hands()->EquippedWeapon); }

bool UKnifeComponent::MayHold() const
{
	const AShooterCharacter* Body = Me();
	return Body && Hands() && !Body->IsElimed() && !Body->AreHandsLocked() && !Hands()->bHoldingTheFlag && !Body->IsUsingBomb() && !Body->IsClimbing() && !Body->IsOnLadderState();
}

bool UKnifeComponent::HandsFree() const
{
	return MayHold() && !Me()->AreHandsBusy() && (Hands()->CombatState == ECombatState::ECS_Unoccupied || Hands()->CombatState == ECombatState::ECS_Reloading);
}

EKnifeMove UKnifeComponent::GetMove() const
{
	if (!bOut) return EKnifeMove::None;
	// Away goes on until the gun is up, however late the word of it comes
	return Move == EKnifeMove::Away || GetMoveTime() < GetMoveLength(Move) ? Move : EKnifeMove::None;
}

float UKnifeComponent::GetMoveTime() const { return (float)(Now() - MoveBegan) * (Move == EKnifeMove::Draw ? DrawPace : 1.f); }

float UKnifeComponent::GetMoveLength(EKnifeMove Of) const
{
	switch (Of)
	{
	case EKnifeMove::Draw: return DrawTime;
	case EKnifeMove::SlashLeft:
	case EKnifeMove::SlashRight: return SlashNext;
	case EKnifeMove::Stab: return StabNext;
	case EKnifeMove::Backstab: { const FKnifeMoves::FMove* Own = FKnifeMoves::Get().Find(SeenKnife, EKnifeMove::Backstab); return Own ? FMath::Max(Own->Length, BackNext) : BackNext; }
	case EKnifeMove::Inspect: { const FKnifeMoves::FMove* Own = FKnifeMoves::Get().Find(SeenKnife, EKnifeMove::Inspect); return Own ? Own->Length : InspectTime; }   // every knife has its own
	case EKnifeMove::Away: return AwayTime;
	default: return 0.f;
	}
}

void UKnifeComponent::SetKnife(FName NewKnife, FName NewFinish, const FString& NewOf)
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority()) return;
	Knife = NewKnife.IsNone() ? FName(TEXT("field")) : NewKnife;
	Finish = NewFinish;
	OwnerId = NewOf;
	OnRep_Knife();
	GetOwner()->ForceNetUpdate();
}

bool UKnifeComponent::MayShow() const
{
	const UWorld* World = GetWorld();
	if (World == nullptr || World->GetNetMode() == NM_Standalone || (Finish.IsNone() && Knife == TEXT("field"))) return true;
	return MayShow(TEXT("knife"), KnifeLook::IdOf(Knife, Finish).ToString());
}

bool UKnifeComponent::MayShow(const TCHAR* What, const FString& Id) const
{
	const UWorld* World = GetWorld();
	if (World == nullptr || World->GetNetMode() == NM_Standalone) return true;
#if !UE_BUILD_SHIPPING
	if (OwnerId.IsEmpty()) return true;
#endif
	ULevelSubsystem* Levels = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<ULevelSubsystem>() : nullptr;
	if (Levels == nullptr || OwnerId.IsEmpty() || Id.IsEmpty() || Id == TEXT("None")) return false;
	if (IsOwn() && Levels->IsOpen(What, Id)) return true;
	return Levels->Owns(OwnerId, What, Id) == ULevelSubsystem::EOwns::Yes;
}

void UKnifeComponent::OnRep_Knife()
{
	const bool bMay = MayShow();
	SeenKnife = bMay ? Knife : FName(TEXT("field"));
	SeenFinish = bMay ? Finish : FName();
	Loaded = KnifeLook::Warm(SeenKnife, SeenFinish);
	// Not heard yet, or not theirs: asked again now and then, the levels answer from what they know
	if (GetWorld() == nullptr) return;
	if (bMay) GetWorld()->GetTimerManager().ClearTimer(AskTimer);
	else if (!AskTimer.IsValid()) GetWorld()->GetTimerManager().SetTimer(AskTimer, this, &UKnifeComponent::OnRep_Knife, 1.f, true);
}

void UKnifeComponent::SetGloves(FName New, const FString& NewOf)
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority()) return;
	Gloves = New;
	if (!NewOf.IsEmpty()) OwnerId = NewOf;
	OnRep_Gloves();
	GetOwner()->ForceNetUpdate();
}

void UKnifeComponent::OnRep_Gloves()
{
	const bool bMay = Gloves.IsNone() || MayShow(TEXT("gloves"), Gloves.ToString());
	SeenGloves = bMay && FGloves::Has(Gloves) ? Gloves : FName();
	if (GetWorld() == nullptr) return;
	ShowGloves();
	if (bMay) GetWorld()->GetTimerManager().ClearTimer(GlovesTimer);
	else if (!GlovesTimer.IsValid()) GetWorld()->GetTimerManager().SetTimer(GlovesTimer, this, &UKnifeComponent::OnRep_Gloves, 1.f, true);
}

void UKnifeComponent::ShowGloves()
{
	AShooterCharacter* Body = Me();
	if (Body == nullptr || Body->GetMesh() == nullptr || GetWorld() == nullptr || GetNetMode() == NM_DedicatedServer || (Body->DeathFall && Body->DeathFall->IsFalling())) return;
	// The player too, who sees them in third person. Nobody has any while they are still being printed
	const USkeletalMesh* Whole = Body->GetWholeBody();
	FName Want = bArriving ? FName() : SeenGloves;
	if (!SeenGloves.IsNone() && (WarmFor != SeenGloves || WarmBody != Whole))
	{
		WarmFor = SeenGloves;
		WarmBody = Whole;
		Warm = FGloves::Warm(SeenGloves, Whole, FStreamableDelegate::CreateUObject(this, &UKnifeComponent::ShowGloves));
	}
	if (!Want.IsNone() && FGloves::Bare(Whole) == nullptr) Want = NAME_None;   // on its way
	const bool bOn = FGloves::DressBody(Body->GetMesh(), Want, BodyGloves);
	Body->WearBody(bOn ? FGloves::Bare(Whole) : nullptr);
}

FString UKnifeComponent::GetTitle() const
{
	return KnifeLook::Title(SeenKnife, SeenFinish);
}

float UKnifeComponent::GetPace() const
{
	const AWeapon* Pistol = Me() && Me()->DefaultWeaponClass ? Me()->DefaultWeaponClass->GetDefaultObject<AWeapon>() : nullptr;
	return Pace * (Pistol ? Pistol->CarrySpeed : 1.f);
}

bool UKnifeComponent::AllowsPace(bool bWanted)
{
	if (bOut) { PaceSince = -1.0; return bWanted; }
	if (!bWanted)
	{
		if (PaceSince >= 0.0 && Now() - PaceSince > 3.0) PaceSince = -1.0;
		return false;
	}
	if (PaceSince < 0.0) PaceSince = Now();
	return Now() - PaceSince < PaceSpare;
}

void UKnifeComponent::Hear(FName Set, float Volume, float OwnVolume)
{
	UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
	if (Audio == nullptr) return;
	// Every knife has a voice of its own: Knife_Catch_Karambit before Knife_Catch
	const FName Own(*FString::Printf(TEXT("%s_%s"), *Set.ToString(), *SeenKnife.ToString()));
	// A set without a file is silent. The player's own are centred, everybody else's come from where they are
	Audio->PlayBody(Me(), Audio->HasSet(Own) ? Own : Set, Volume, OwnVolume, ECarry::Close);
}

void UKnifeComponent::HearBlow(float OwnVolume)
{
	// Nothing warns the victim: the turn in the hand is not heard by others, only the blow itself, just before it lands
	GetWorld()->GetTimerManager().SetTimer(BlowTimer, FTimerDelegate::CreateWeakLambda(this, [this, OwnVolume]
	{
		if (Me() && !Me()->IsElimed() && bOut && Move == EKnifeMove::Backstab) Hear(TEXT("Knife_SwingHeavy"), 0.8f, OwnVolume);
	}), BackHit - 0.12f, false);
}

void UKnifeComponent::HearHit(bool bStab, float Volume)
{
	const UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
	Hear(bStab && Audio && Audio->HasSet(TEXT("Knife_HitStab")) ? TEXT("Knife_HitStab") : TEXT("Knife_HitBody"), Volume, Volume);
}

// ---------------------------------------------------------------- in and out of the hand
void UKnifeComponent::HangGun()
{
	UCombatComponent* C = Hands();
	AShooterCharacter* Body = Me();
	if (C == nullptr || !HasGun() || Body->IsElimed()) return;
	if (bOut) C->AttachActorToBackPack(C->EquippedWeapon);
	else if (Body->IsUsingBomb() || Body->IsClimbing()) Body->StowWeapon(true);
	else if (C->CombatState != ECombatState::ECS_ThrowingGernade) C->AttachActorToRightHand(C->EquippedWeapon);
}

void UKnifeComponent::Begin(EKnifeMove What)
{
	Move = What;
	MoveBegan = Now();
	UE_LOG(LogKnife, Verbose, TEXT("%s: %s"), *GetNameSafe(GetOwner()), *UEnum::GetValueAsString(What));
	if (GetOwner()->HasAuthority()) Seen = (uint8)What | (uint8)(((Seen >> 3) + 1) << 3);
	if (IsOwn()) switch (What)
	{
	case EKnifeMove::Draw: Hear(TEXT("Knife_Draw"), 0.7f, 0.7f); break;
	case EKnifeMove::Away: Hear(TEXT("Knife_Away"), 0.6f, 0.6f); break;
	case EKnifeMove::SlashLeft:
	case EKnifeMove::SlashRight: Hear(TEXT("Knife_Swing"), 0.8f, 0.75f); break;
	case EKnifeMove::Stab: Hear(TEXT("Knife_Stab"), 0.8f, 0.8f); break;
	case EKnifeMove::Backstab: if (!Me()->IsInFirstPersonView()) HearBlow(0.8f); break;   // in first person the move brings its own sounds: the turn in the hand, the blow, the way out
	default: break;
	}
	else Watch(What);
}

void UKnifeComponent::ComesOut()
{
	AShooterCharacter* Body = Me();
	GetWorld()->GetTimerManager().ClearTimer(GoneTimer);
	bOut = true;
	Body->StopInspect();
	HangGun();
	if (IsOwn())
	{
		if (UShooterMovementComponent* Legs = Body->GetShooterMovement()) Legs->bWantsKnife = true;
		HitAt = AskedAt = WantUntil = -1.0;
		bHeld = false;
		bLeftNext = true;
		NextAt = Now() + DrawReady;
	}
	Begin(EKnifeMove::Draw);
}

void UKnifeComponent::Gone(bool bGunUp)
{
	GetWorld()->GetTimerManager().ClearTimer(GoneTimer);
	if (!bOut) return;
	bOut = false;
	Move = EKnifeMove::None;
	bHitOpen = false;
	HitAt = AskedAt = -1.0;
	bHeld = false;
	NoGunFor = 0.f;
	UE_LOG(LogKnife, Verbose, TEXT("%s: gone"), *GetNameSafe(GetOwner()));
	HangGun();
	UCombatComponent* C = Hands();
	if (IsOwn())
	{
		if (UShooterMovementComponent* Legs = Me()->GetShooterMovement()) Legs->bWantsKnife = false;
		if (C && bGunUp) C->ReadyTrigger(GunReady);
		if (C && bGunUp && C->bAimButtonPressed) C->SetAiming(true);   // held since it was on its way
	}
	if (C && bGunUp && HasGun())
	{
		C->EquippedWeapon->SetHudAmmo();
		if (GetNetMode() != NM_DedicatedServer) C->PlayEquipedWeaponSound(C->EquippedWeapon);
		C->ReloadEmptyWeapon();
	}
}

void UKnifeComponent::Toggle()
{
	if (bOut && Move != EKnifeMove::Away) PutAway(EKnifeThen::InHand);
	else TakeOut();
}

void UKnifeComponent::TakeOut()
{
	if (!IsOwn() || !MayHold() || (bOut && Move != EKnifeMove::Away)) return;
	UCombatComponent* C = Hands();
	if (!HandsFree())
	{
		// In the middle of a swap or a throw: as soon as the hands are free
		if (WantUntil < Now()) WantUntil = Now() + WaitForHands;
		return;
	}
	C->FireButtonPressed(false);
	C->SetAiming(false);
	C->CancelReload();
	Me()->GetWorldTimerManager().ClearTimer(Me()->SprintOutFireTimer);
	++Orders;
	ComesOut();
	if (!GetOwner()->HasAuthority()) ServerTake(Orders);
}

void UKnifeComponent::ServerTake_Implementation(uint8 Order)
{
	LastOrder = Order;
	UCombatComponent* C = Hands();
	if (C == nullptr || !MayHold() || C->CombatState == ECombatState::ECS_ThrowingGernade) { Tell(); return; }
	C->SettleReload(false);   // the new magazine stays in the gun that goes to the back
	if (C->CombatState == ECombatState::ECS_Reloading) C->CancelReload();
	if (C->CombatState == ECombatState::ECS_SwapingWeapons) C->ServerFinishSwap_Implementation();
	C->bAiming = false;
	ComesOut();
}

void UKnifeComponent::PutAway(EKnifeThen Then)
{
	WantUntil = -1.0;
	if (!IsOwn() || !bOut || Move == EKnifeMove::Away || !HasGun()) return;   // nothing else to take: it stays
	UCombatComponent* C = Hands();
	bool bOther = false;
	if (const AWeapon* Back = C->SecondaryWeapon; IsValid(Back) && Then != EKnifeThen::InHand)
	{
		// One pistol and something bigger: 1 is the big one, 2 the pistol. Two of a kind: 1 is the one that was in the hand
		const bool bHandPistol = C->EquippedWeapon->GetWeaponType() == EWeaponType::EWT_Pistol, bBackPistol = Back->GetWeaponTypeConst() == EWeaponType::EWT_Pistol;
		bOther = bHandPistol != bBackPistol ? bHandPistol == (Then == EKnifeThen::Primary) : Then == EKnifeThen::Secondary;
	}
	if (bOther) C->TurnGuns();
	++Orders;
	HitAt = AskedAt = -1.0;
	bHeld = false;
	Begin(EKnifeMove::Away);
	if (!GetOwner()->HasAuthority()) ServerAway(Orders, bOther);
}

void UKnifeComponent::ServerAway_Implementation(uint8 Order, bool bOther)
{
	LastOrder = Order;
	if (!bOut || !HasGun()) { Tell(); return; }
	if (bOther && IsValid(Hands()->SecondaryWeapon)) Hands()->TurnGuns();
	Begin(EKnifeMove::Away);
	// The owner says when it is gone. Should that never come, it goes by itself
	GetWorld()->GetTimerManager().SetTimer(GoneTimer, FTimerDelegate::CreateWeakLambda(this, [this] { Gone(true); }), AwayTime + 1.f, false);
}

void UKnifeComponent::ServerGone_Implementation(uint8 Order)
{
	if (Order == LastOrder && bOut && Move == EKnifeMove::Away) Gone(true);
}

void UKnifeComponent::StowNow()
{
	WantUntil = -1.0;
	if (!bOut) return;
	if (IsOwn())
	{
		++Orders;
		Gone(false);
		if (!GetOwner()->HasAuthority()) ServerStow(Orders);
	}
	else if (GetOwner()->HasAuthority()) Gone(false);
}

void UKnifeComponent::ServerStow_Implementation(uint8 Order)
{
	LastOrder = Order;
	Gone(false);
}

void UKnifeComponent::Force(bool bNew)
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || bNew == bOut || Me()->IsBotControlled()) return;
	if (bNew && !MayHold()) return;   // later, by the owner's own rule (OwnerTick)
	if (bNew) ComesOut(); else Gone(false);
	Tell();
}

void UKnifeComponent::Tell()
{
	if (!IsOwn()) ClientIs(bOut, LastOrder, Hands() ? Hands()->EquippedWeapon : nullptr);
}

void UKnifeComponent::ClientIs_Implementation(bool bNew, uint8 Order, AWeapon* InHand)
{
	UE_LOG(LogKnife, Verbose, TEXT("the server says %d, order %d of %d"), bNew, Order, Orders);
	if (Order != Orders || GetOwner()->HasAuthority()) return;
	// A gun taken from the back in advance goes back there
	if (UCombatComponent* C = Hands(); C && IsValid(InHand) && InHand == C->SecondaryWeapon) C->TurnGuns();
	if (bNew == bOut) return;
	if (bNew)
	{
		if (UCombatComponent* C = Hands()) { C->FireButtonPressed(false); C->SetAiming(false); C->CancelReload(); }
		ComesOut();
	}
	else Gone(false);
}

void UKnifeComponent::Died()
{
	if (UShooterAnimInstance* Body = Me() && Me()->GetMesh() ? Cast<UShooterAnimInstance>(Me()->GetMesh()->GetAnimInstance()) : nullptr) Body->DropKnife();
	GetWorld()->GetTimerManager().ClearTimer(GoneTimer);
	GetWorld()->GetTimerManager().ClearTimer(WatchTimer);
	bOut = false;
	Move = EKnifeMove::None;
	HitAt = AskedAt = WantUntil = -1.0;
	bHeld = bHitOpen = false;
	if (UShooterMovementComponent* Legs = Me() ? Me()->GetShooterMovement() : nullptr) Legs->bWantsKnife = false;
}

void UKnifeComponent::OnRep_Out()
{
	if (Me() == nullptr || !HasBegunPlay()) return;
	Me()->StopInspect();
	const bool bGunUp = !bOut && Move == EKnifeMove::Away;
	if (!bOut) Move = EKnifeMove::None;
	HangGun();
	if (bGunUp && HasGun()) Hands()->PlayEquipedWeaponSound(Hands()->EquippedWeapon);
}

void UKnifeComponent::OnRep_Seen()
{
	if (!HasBegunPlay() || !bOut) return;   // over long before this player came
	Move = (EKnifeMove)(Seen & 7);
	MoveBegan = Now();
	Watch(Move);
}

// ---------------------------------------------------------------- the player's own hand
void UKnifeComponent::OwnerTick(float DeltaTime)
{
	if (!IsOwn() || Me()->IsElimed()) return;
	const double T = Now();
	if (bOut && (Me()->IsUsingBomb() || Me()->IsClimbing() || Hands()->bHoldingTheFlag)) { StowNow(); return; }   // hands that are needed for something else
	if (!bOut)
	{
		bHadGun |= HasGun();
		// Nothing else to hold: the knife comes by itself, also after a throw, the bomb or a ladder. A gun that is only on its way over the network gets a moment
		NoGunFor = bHadGun && !HasGun() ? NoGunFor + DeltaTime : 0.f;
		if (((WantUntil > T) || NoGunFor > 0.15f) && HandsFree()) TakeOut();
		return;
	}
	if (Move == EKnifeMove::Away)
	{
		if (GetMoveTime() < AwayTime) return;
		if (!GetOwner()->HasAuthority()) ServerGone(Orders);
		Gone(true);
		return;
	}
	if (HitAt >= 0.0 && T >= HitAt)
	{
		HitAt = -1.0;
		Hit();
		if (!bOut) return;
	}
	if (T < NextAt) return;
	if (AskedAt >= 0.0) TryAttack(bAskedStab);
	else if (bHeld) TryAttack(false);
}

void UKnifeComponent::Press(bool bStab)
{
	if (!IsOwn() || !bOut || Move == EKnifeMove::Away) return;
	if (!bStab) bHeld = true;
	const double T = Now();
	if (NextAt - T > Remember) return;
	bAskedStab = bStab;
	AskedAt = T;
	if (T >= NextAt) TryAttack(bStab);
}

void UKnifeComponent::Release(bool bStab)
{
	if (!bStab) bHeld = false;
}

bool UKnifeComponent::TryAttack(bool bStab)
{
	AskedAt = -1.0;
	if (!bOut || !MayHold() || Me()->getDisabledGameplay() || Hands()->CombatState != ECombatState::ECS_Unoccupied) return false;
	EKnifeMove What = bStab ? EKnifeMove::Stab : bLeftNext ? EKnifeMove::SlashLeft : EKnifeMove::SlashRight;
	// Somebody's back within reach: the special one, whichever button it was
	FVector Skin;
	Prey = Aimed(true, Skin);
	if (Prey.IsValid() && IsBehind(*Prey, Me()->GetActorLocation(), BehindAngle) && Gap(*Prey, Me()->GetShotEye()) <= BackReach) { What = EKnifeMove::Backstab; ++Backstabs; }
	if (IsSlash(What)) bLeftNext = !bLeftNext;
	// What the picture was late comes off the next pause, or holding the button gets slower with the frame rate
	const double T = Now(), Late = T - NextAt, From = Late > 0.0 && Late < 0.05 ? NextAt : T;
	NextAt = From + NextOf(What);
	HitAt = From + HitOf(What);
	Begin(What);
	if (GetOwner()->HasAuthority())
	{
		Me()->ProtectedUntil = 0.f;   // whoever attacks can be hurt again
		NoteBacks();
	}
	else ServerAttack(What);
	return true;
}

void UKnifeComponent::Inspect()
{
	if (!IsOwn() || !bOut || !MayHold() || Now() < NextAt || GetMove() == EKnifeMove::Away || GetMove() == EKnifeMove::Inspect) return;
	Begin(EKnifeMove::Inspect);
	if (!GetOwner()->HasAuthority()) ServerInspect();
}

void UKnifeComponent::ServerInspect_Implementation()
{
	if (bOut && Move != EKnifeMove::Away) Begin(EKnifeMove::Inspect);
}

FVector UKnifeComponent::GetWay(const FVector& Eye) const
{
	const AShooterCharacter* Body = Me();
	const FVector View = Body->GetBaseAimRotation().Vector();
	if (!IsOwn() || Body->IsInFirstPersonView()) return View;
	// Over the shoulder the crosshair is beside the eye's own line: towards what it is on, unless that is right in the face
	const FVector To = Body->GetHitTarget() - Eye;
	return To.SizeSquared() > FMath::Square(60.f) && (To.GetSafeNormal() | View) > 0.7f ? To.GetSafeNormal() : View;
}

AShooterCharacter* UKnifeComponent::FindTarget(const FVector& Eye, const FVector& Way, bool bStab, FVector& Place, bool bMates, const FVector* Camera) const
{
	const AShooterPlayerState* Mine = Me() ? Me()->GetPlayerState<AShooterPlayerState>() : nullptr;
	const ULagCompensationComponent* Lag = Me() ? Me()->GetLagCompansationComponent() : nullptr;
	const float Reach = bStab ? StabReach : SlashReach, Cone = bStab ? StabCone : SlashCone;
	AShooterCharacter* Best = nullptr;
	float Least = MAX_flt;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		AShooterCharacter* Who = *It;
		const bool bMate = Mine && Mine->IsMateOf(Who->GetPlayerState<AShooterPlayerState>());
		if (Who == Me() || Who->IsElimed() || Who->IsHidden() || (!bMates && bMate)) continue;
		const UCapsuleComponent* Hull = Who->GetCapsuleComponent();
		const float Radius = Hull->GetScaledCapsuleRadius(), Half = Hull->GetScaledCapsuleHalfHeight_WithoutHemisphere();
		const FVector Middle = ULagCompensationComponent::SeenMiddle(*Who), Up(0.f, 0.f, Half);   // where they are seen: the body stands half a metre behind the hull
		if (FVector::DistSquared(Eye, Middle) > FMath::Square(Reach + Radius + Half + 50.f)) continue;
		// Whoever kneels over the bomb is far below a level look: the hand comes down on them
		FVector Look = Way;
		if (const FVector Top = Middle + Up - Eye; Top.Z < -25.)
		{
			FRotator Turned = Way.Rotation();
			const float Low = Top.Rotation().Pitch - Turned.Pitch;
			if (Low < 0.f) { Turned.Pitch += FMath::Max(Low, -LowBy()); Look = Turned.Vector(); }
		}
		FVector OnWay, OnBody;
		// Over the shoulder the line of sight starts at the camera, the arm still at the soldier
		const FVector From = Camera ? *Camera : Eye;
		FMath::SegmentDistToSegmentSafe(From, From + (Camera ? Way : Look) * (Reach + FVector::Dist(From, Eye)), Middle - Up, Middle + Up, OnWay, OnBody);
		const FVector To = OnBody - Eye;
		const float Far = To.Size() - Radius;
		if (Far > Reach || (To | Look) < 0.f) continue;
		// The blade's own thickness, or a little beside the body: fair for a fight in which both run round each other
		float Beside = 0.f;
		if (FVector::Dist(OnWay, OnBody) > Radius + Sweep)
		{
			if (Camera) continue;   // from back there a few degrees are too much
			const float Long = FMath::Max(To.Size(), 1.f);
			Beside = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(float(To.GetSafeNormal() | Look), -1.f, 1.f)) - FMath::Asin(FMath::Min(Radius / Long, 1.f)));
			if (Beside > Cone) continue;
		}
		const float Score = FMath::Max(Beside, 0.f) * 4.f + Far * 0.2f + FVector::Dist(OnWay, OnBody) * 0.1f + (bMate ? 1000.f : 0.f);   // an enemy comes first
		if (Score >= Least) continue;
		// Never through a wall. Over a low one, whatever of them shows
		if (Lag && Lag->IsOccludedByWorld(Eye, OnBody, Who) && Lag->IsOccludedByWorld(Eye, Middle + FVector(0.f, 0.f, Half), Who)) continue;
		Least = Score;
		Best = Who;
		const FVector In = To.GetSafeNormal();
		FHitResult Skin;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(KnifeSkin), false);
		Place = Who->GetMesh() && Who->GetMesh()->LineTraceComponent(Skin, Eye, OnBody + In * 30.f, Params) ? FVector(Skin.ImpactPoint) : OnBody - In * Radius * 0.5f;
	}
	return Best;
}

void UKnifeComponent::Bleed(AShooterCharacter* Victim, const FVector& Eye, const FVector& Place) const
{
	const UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
	FHitResult Hit(Victim, Victim->GetMesh(), Place, (Eye - Place).GetSafeNormal());
	Hit.bBlockingHit = true;
	AShotMarks::Blood(this, Hit, Place - Eye, 1.1f, true, !(Audio && Audio->HasSet(TEXT("Knife_HitBody"))));
}

AShooterCharacter* UKnifeComponent::Aimed(bool bStab, FVector& Place) const
{
	const AShooterCharacter* Body = Me();
	const FVector Eye = Body->GetShotEye();
	AShooterCharacter* Victim = nullptr;
	// Over the shoulder two ways are fair: whoever the crosshair is on (the aim point is no help up close, it lies behind them), and straight ahead
	const APlayerController* Eyes = Cast<APlayerController>(Body->GetController());
	if (!Body->IsInFirstPersonView() && Eyes && Eyes->PlayerCameraManager)
	{
		const FVector Camera = Eyes->PlayerCameraManager->GetCameraLocation();
		Victim = FindTarget(Eye, Eyes->PlayerCameraManager->GetCameraRotation().Vector(), bStab, Place, HurtsMates(), &Camera);
	}
	return Victim ? Victim : FindTarget(Eye, Body->GetBaseAimRotation().Vector(), bStab, Place, HurtsMates());
}

bool UKnifeComponent::HurtsMates() const
{
	const AShooterGameState* State = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	return State && State->IsSearch();
}

AShooterCharacter* UKnifeComponent::Caught(const FVector& Eye, FVector& Place) const
{
	AShooterCharacter* Who = Prey.Get();
	if (Who == nullptr || Who->IsElimed() || Who->IsHidden()) return nullptr;
	const FVector Middle = ULagCompensationComponent::SeenMiddle(*Who) + FVector(0.f, 0.f, 25.f), To = Middle - Eye;
	const ULagCompensationComponent* Lag = Me()->GetLagCompansationComponent();
	if (Gap(*Who, Eye) > BackReach + BackFollow || (Lag && Lag->IsOccludedByWorld(Eye, Middle, Who))) return nullptr;
	const FVector In = To.GetSafeNormal();
	if ((In | Me()->GetBaseAimRotation().Vector()) < 0.3f) return nullptr;   // looked away: it goes where they look
	FHitResult Skin;
	Place = Who->GetMesh() && Who->GetMesh()->LineTraceComponent(Skin, Eye, Middle + In * 40.f, FCollisionQueryParams(SCENE_QUERY_STAT(KnifeSkin), false)) ? FVector(Skin.ImpactPoint) : Middle - In * 15.f;
	return Who;
}

void UKnifeComponent::Hit()
{
	AShooterCharacter* Body = Me();
	const bool bStab = IsStab(Move);
	const float Reach = bStab ? StabReach : SlashReach;
	const FVector Eye = Body->GetShotEye(), Way = GetWay(Eye);
	FVector Place;
	AShooterCharacter* Victim = Move == EKnifeMove::Backstab ? Caught(Eye, Place) : nullptr;
	if (Victim == nullptr) Victim = Aimed(bStab, Place);
	if (Victim)
	{
		UE_LOG(LogKnife, Verbose, TEXT("%s cuts %s at %.0f cm"), *Body->GetName(), *Victim->GetName(), FVector::Dist(Eye, Place));
		// Seen and heard at once, whatever the way to the server takes
		Bleed(Victim, Eye, Place);
		HearHit(bStab, 0.9f);
		Body->NotifyHit(false, Victim);
		if (UFirstPersonRigComponent* Rig = Body->FindComponentByClass<UFirstPersonRigComponent>()) Rig->KnifeMet(true, bStab);
		Body->KickView(FVector2D(Move == EKnifeMove::SlashLeft ? -0.35f : Move == EKnifeMove::SlashRight ? 0.35f : 0.f, bStab ? -0.45f : -0.12f), 1.f, 0.05f);
		if (GetOwner()->HasAuthority()) Land(Victim, Eye, Place, Move == EKnifeMove::Backstab && Gap(*Victim, Eye) <= BackReach + BackFollow);
		else
		{
			const AShooterPlayerController* PC = Cast<AShooterPlayerController>(Body->GetController());
			ServerCut(Victim, Eye, Place, PC ? const_cast<AShooterPlayerController*>(PC)->GetServerTime() - PC->SingleTripTime : 0.f);
		}
		return;
	}
#if !UE_BUILD_SHIPPING
	if (UE_LOG_ACTIVE(LogKnife, Verbose)) for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		const FVector To = It->GetActorLocation() - Eye;
		if (*It != Body && To.Size() < 400.f) UE_LOG(LogKnife, Verbose, TEXT("%s cuts air: %s is %.0f cm away, %.0f degrees beside, dead %d hidden %d"), *Body->GetName(), *It->GetName(), To.Size(), FMath::RadiansToDegrees(FMath::Acos(To.GetSafeNormal() | Way)), It->IsElimed(), It->IsHidden());
	}
#endif
	Scrape(Eye, Way, Reach);
}

void UKnifeComponent::Scrape(const FVector& Eye, const FVector& Way, float Reach)
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(KnifeWall), true, Me());
	FHitResult Wall;
	bool bAny = false;
	// Carried guns and bodies are no walls
	for (int32 i = 0; i < 6; ++i)
	{
		bAny = GetWorld()->LineTraceSingleByChannel(Wall, Eye, Eye + Way * Reach, ECC_Visibility, Params);
		if (!bAny || Wall.GetActor() == nullptr || !(Wall.GetActor()->IsA<APawn>() || Wall.GetActor()->IsA<AWeapon>() || Wall.GetActor()->IsA<AProjectile>())) break;
		Params.AddIgnoredActor(Wall.GetActor());
		bAny = false;
	}
	if (IsOwn())
	{
		// Things that break: the way itself, as far as the first wall
		const FVector End = bAny ? FVector(Wall.ImpactPoint) : Eye + Way * Reach;
		ASmashProps::Shot(Me(), Eye, End, 1.f);
		if (!GetOwner()->HasAuthority() && bAny) ServerScrape(Eye, End);
	}
	if (!bAny) return;
	const UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
	AShotMarks::Hit(this, Wall, 0.35f, true, !(Audio && Audio->HasSet(TEXT("Knife_HitWall"))));
	Hear(TEXT("Knife_HitWall"), 0.7f, 0.7f);
	if (IsOwn())
	{
		Me()->KickView(FVector2D(0.f, 0.2f), 1.f, 0.05f);
		if (UFirstPersonRigComponent* Rig = Me()->FindComponentByClass<UFirstPersonRigComponent>()) Rig->KnifeMet(false, IsStab(Move));
	}
}

// ---------------------------------------------------------------- the server's word
void UKnifeComponent::ServerAttack_Implementation(EKnifeMove What)
{
	if (!IsAttack(What)) return;
	if (!bOut || Move == EKnifeMove::Away || !MayHold() || Me()->getDisabledGameplay()) { ++Refused; Tell(); return; }
	if (!Rate.Take(Now(), NextOf(What) * 0.95f, RateSpare)) { ++Refused; return; }
	Begin(What);
	NoteBacks();
	bHitOpen = true;
	HitOpenUntil = Now() + HitWait;
	Me()->ProtectedUntil = 0.f;   // whoever attacks can be hurt again
}

void UKnifeComponent::ServerCut_Implementation(AShooterCharacter* Victim, FVector_NetQuantize Eye, FVector_NetQuantize Place, float Time)
{
	// One hit for each attack, and only shortly after it
	const bool bOpen = bHitOpen && Now() < HitOpenUntil && IsAttack(Move) && !Me()->IsElimed();
	bHitOpen = false;
	ULagCompensationComponent* Lag = Me()->GetLagCompansationComponent();
	// Whoever runs on while the special one is on its way is followed further than a cut goes
	const float Reach = Move == EKnifeMove::Backstab ? FMath::Max(StabReach, BackReach + BackFollow + (Victim && Victim->bIsCrouched ? LowSpare : 0.f)) : IsStab(Move) ? StabReach : SlashReach;
	if (!bOpen || Lag == nullptr || !Lag->ConfirmKnife(Victim, Eye, Reach + ReachSpare, Time, EyeSpare))
	{
		++Refused;
		UE_LOG(LogKnife, Log, TEXT("%s did not reach %s (open %d)"), *GetNameSafe(GetOwner()), *GetNameSafe(Victim), bOpen);
		return;
	}
	// The kill from behind is only for whoever really stands there
	Land(Victim, Eye, Place, Move == EKnifeMove::Backstab && Lag->ConfirmKnife(Victim, Eye, BackReach + BackFollow + (Victim->bIsCrouched ? LowSpare : 0.f) + ReachSpare, Time, EyeSpare));
}

void UKnifeComponent::NoteBacks()
{
	Backs.Reset();
	if (Move != EKnifeMove::Backstab) return;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == GetOwner() || It->IsElimed() || FVector::Dist(It->GetActorLocation(), Me()->GetActorLocation()) > BackReach + BackFollow + 150.f) continue;
		if (IsBehind(**It, Me()->GetActorLocation(), BehindSpare)) Backs.Add(*It);
	}
}

void UKnifeComponent::Land(AShooterCharacter* Victim, const FVector& Eye, const FVector& Place, bool bRightBehind)
{
	if (Victim == nullptr || Victim->IsElimed()) return;
	const AShooterPlayerState* Mine = Me()->GetPlayerState<AShooterPlayerState>();
	if (!HurtsMates() && Mine && Mine->IsMateOf(Victim->GetPlayerState<AShooterPlayerState>())) { ++Refused; return; }
	++Taken;
	// Where it went in is not the client's to say: no blood on the other side of the map
	const FVector At = FVector::Dist(Place, Victim->GetActorLocation()) < 250.f ? Place : Victim->GetActorLocation();
	MulticastCut(Victim, At);   // before the damage: the splash of a dying one comes from the last wound
	// From behind it is over at once. The attacker's place is the server's own here, not the one that was sent
	const bool bBehind = bRightBehind && (IsBehind(*Victim, Me()->GetActorLocation(), BehindSpare) || Backs.Contains(Victim));
	UE_LOG(LogKnife, Verbose, TEXT("%s lands on %s, behind %d"), *GetNameSafe(GetOwner()), *GetNameSafe(Victim), bBehind);
	UGameplayStatics::ApplyDamage(Victim, bBehind ? Damage : FMath::CeilToFloat(Victim->getMaxHealth() / FrontHits), Me()->GetController(), Me(), UKnifeDamage::StaticClass());
}

void UKnifeComponent::ServerScrape_Implementation(FVector_NetQuantize Eye, FVector_NetQuantize Place)
{
	const bool bOpen = bHitOpen && Now() < HitOpenUntil && IsAttack(Move);
	bHitOpen = false;
	const FVector Way = Place - Eye;
	if (!bOpen || Way.Size() > StabReach + 10.f || FVector::Dist(Eye, Me()->GetPawnViewLocation()) > EyeSpare) return;
	ASmashProps::Shot(Me(), Eye, Eye + Way * 1.02f, 1.f);
}

// ---------------------------------------------------------------- everybody else's screen
void UKnifeComponent::MulticastCut_Implementation(AShooterCharacter* Victim, FVector_NetQuantize Place)
{
	if (IsOwn() || Victim == nullptr || Me() == nullptr || GetNetMode() == NM_DedicatedServer) return;
	GetWorld()->GetTimerManager().ClearTimer(WatchTimer);   // it met a body, not the wall behind
	Bleed(Victim, Me()->GetPawnViewLocation(), Place);
	HearHit(IsStab(Move), 0.9f);
}

void UKnifeComponent::Watch(EKnifeMove What)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	switch (What)
	{
	case EKnifeMove::Draw: Hear(TEXT("Knife_Draw"), 0.5f, 0.f); break;
	case EKnifeMove::Away: Hear(TEXT("Knife_Away"), 0.4f, 0.f); break;
	case EKnifeMove::Backstab: HearBlow(0.f); break;
	case EKnifeMove::Stab: Hear(TEXT("Knife_Stab"), 0.8f, 0.f); break;
	case EKnifeMove::SlashLeft:
	case EKnifeMove::SlashRight: Hear(TEXT("Knife_Swing"), 0.8f, 0.f); break;
	default: return;
	}
	// What it scratches this machine finds by itself: nothing is sent for it
	if (IsAttack(What)) GetWorld()->GetTimerManager().SetTimer(WatchTimer, this, &UKnifeComponent::WatchHit, HitOf(What), false);
}

void UKnifeComponent::WatchHit()
{
	if (Me() == nullptr || Me()->IsElimed() || !bOut) return;
	const bool bStab = IsStab(Move);
	const FVector Eye = Me()->GetShotEye(), Way = GetWay(Eye);
	FVector Place;
	if (FindTarget(Eye, Way, bStab, Place, true) == nullptr) Scrape(Eye, Way, bStab ? StabReach : SlashReach);
}
