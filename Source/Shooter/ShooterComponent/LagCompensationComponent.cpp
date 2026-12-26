

#include "LagCompensationComponent.h"
#include "Shooter/Weapon/HeadshotDamage.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/shotgun.h"
#include "Shooter/Weapon/Projectile.h"
#include "GameFramework/PlayerState.h"
#include "Shooter/Shooter.h"
#include "Kismet/GameplayStatics.h"
#include "DrawDebugHelpers.h"


ULagCompensationComponent::ULagCompensationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}


void ULagCompensationComponent::BeginPlay()
{
	Super::BeginPlay();
	// Frame history is only recorded and used on the server.
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		SetComponentTickEnabled(false);
	}

}



void ULagCompensationComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	SaveFramePackage();
}

void ULagCompensationComponent::SaveFramePackage()
{
	if (Character == nullptr || !Character->HasAuthority()) return;
	if (FrameHistory.Num() <= 1)
	{
		FFramePackage ThisFrame;
		SaveFramePackage(ThisFrame);
		FrameHistory.AddHead(MoveTemp(ThisFrame));
	}
	else
	{
		float HistoryLength = FrameHistory.GetHead()->GetValue().Time - FrameHistory.GetTail()->GetValue().Time;
		while (HistoryLength > MaxRecordTime)
		{
			FrameHistory.RemoveNode(FrameHistory.GetTail());
			HistoryLength = FrameHistory.GetHead()->GetValue().Time - FrameHistory.GetTail()->GetValue().Time;
		}
		FFramePackage ThisFrame;
		SaveFramePackage(ThisFrame);
		FrameHistory.AddHead(MoveTemp(ThisFrame));

		//ShowFramePackage(ThisFrame, FColor::Orange);
	}
}


void ULagCompensationComponent::SaveFramePackage(FFramePackage& Package)
{
	Character = Character == nullptr ? Cast<AShooterCharacter>(GetOwner()) : Character;
	if (Character)
	{
		Package.Time = GetWorld()->GetTimeSeconds();
		Package.Character = Character;
		if (const UCapsuleComponent* Capsule = Character->GetCapsuleComponent())
		{
			Package.Middle = Capsule->GetComponentLocation();
			Package.Seen = SeenMiddle(*Character);
			Package.Hull = FVector2D(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
		}
		// On the host, the body of a remote player trails behind where that player really is (smoothing). Other clients
		// are told the real place and aim there, so the history must hold that one.
		FVector Trail = FVector::ZeroVector;
		if (Character->GetMesh() && !Character->IsLocallyControlled() && Character->GetNetMode() == NM_ListenServer)
		{
			Trail = Character->GetMesh()->GetComponentLocation() - Character->GetActorTransform().TransformPosition(Character->GetBaseTranslationOffset());
			if (Trail.SizeSquared() > FMath::Square(250.f)) Trail = FVector::ZeroVector;   // ragdoll
		}
		for (const auto& BoxPair : Character->HitCollisionBoxies)
		{
			if (BoxPair.Value == nullptr) continue;
			FBoxInformation BoxInformation;
			BoxInformation.Location = BoxPair.Value->GetComponentLocation() - Trail;
			BoxInformation.Rotation = BoxPair.Value->GetComponentRotation();
			BoxInformation.BoxExtent = BoxPair.Value->GetScaledBoxExtent();
			Package.HitBoxInfo.Add(BoxPair.Key, BoxInformation);
			
			//DrawDebugBox(GetWorld(), BoxInformation.Location, BoxInformation.BoxExtent, FQuat(BoxInformation.Rotation), FColor::Red, true, 0, 20.f);
			
		}
	}
}
void ULagCompensationComponent::ShowFramePackage(const FFramePackage& Package, const FColor& Color)
{
	for (auto& BoxInfo : Package.HitBoxInfo)
	{
		DrawDebugBox(
			GetWorld(),
			BoxInfo.Value.Location,
			BoxInfo.Value.BoxExtent,
			FQuat(BoxInfo.Value.Rotation),
			Color,
			false,
			4.f
		);
	}
}
FServerSideRewindResult ULagCompensationComponent::ServerSideRewind(AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize& HitLocation, float HitTime, bool bHeadShotClaim)
{
	FFramePackage FrameToCheck = GetFrameToCheck(HitCharacter, HitTime);
	return ConfirmHit(FrameToCheck, HitCharacter, TraceStart, HitLocation, bHeadShotClaim);
}
FServerSideRewindResult ULagCompensationComponent::ProjectileServerSideRewind(AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize100& IntialVelocity, float HitTime, bool bHeadShotClaim)
{
	FFramePackage FrameToCheck = GetFrameToCheck(HitCharacter, HitTime);
	return ProjectileConfirmHit(FrameToCheck, HitCharacter, TraceStart, IntialVelocity, HitTime, bHeadShotClaim);
}

bool ULagCompensationComponent::IsValidHitCharacter(const AShooterCharacter* HitCharacter) const
{
	return HitCharacter != nullptr && HitCharacter != Character && !HitCharacter->IsElimed();
}

bool ULagCompensationComponent::ValidateScoreRequest(const FVector& TraceStart, float HitTime, float MaxStartDistance, bool bProjectile, bool bShotgun)
{
	Character = Character == nullptr ? Cast<AShooterCharacter>(GetOwner()) : Character;
	if (Character == nullptr || GetWorld() == nullptr) return false;

	const double Now = GetWorld()->GetTimeSeconds();
	// A real client's HitTime is about one RTT old on arrival; bound by the server-measured RTT of its connection
	const APlayerState* ShooterState = Character->GetPlayerState();
	const float RoundTrip = ShooterState ? ShooterState->GetPingInMilliseconds() * 0.001f : 0.f;
	// Ping reads 0 until the server has measured it (first ~second after joining): don't clamp to the margin then
	const float MaxHitTimeAge = RoundTrip > 0.f ? FMath::Min(MaxRecordTime, RoundTrip + HitTimePingMargin) : MaxRecordTime;
	if (HitTime < Now - MaxHitTimeAge || HitTime > Now + MaxHitTimeFuture) return false;
	if (FVector::DistSquared(TraceStart, Character->GetActorLocation()) > FMath::Square(MaxStartDistance)) return false;

	if (bProjectile)
	{
		// Credit matching (against the stored server-side shot) is done by ProjectileServerScoreRequest
		return true;
	}

	// Hitscan / shotgun: same gates as ServerFire (the honest client sends this RPC before ServerFire)
	UCombatComponent* Combat = Character->GetCombatComponent();
	AWeapon* Weapon = Character->GetEqiuppedWeapon();
	if (Combat && !bShotgun) Combat->SettleReload(true);
	if (Combat == nullptr || Weapon == nullptr || !Combat->CanServerAcceptShot(bShotgun)) return false;
	// With SSR off the server's own trace already applies damage; a score request would double-dip
	if (!Weapon->UsesServerSideRewind()) return false;

	// The listen-server host's own pawn is the authority; never rate-limit it
	if (Character->IsLocallyControlled()) return true;

	// The claimed trace start must be reachable from the shooter's server-side eye (no starting the trace behind cover)
	if (IsOccludedByWorld(Character->GetPawnViewLocation(), TraceStart, Character)) return false;

	// Every score request must be followed by a real ServerFire, which spends server ammo.
	// Reject clients that send hits without firing (would otherwise never run out of ammo).
	// Stale unmatched requests are expired only in NoteServerShot (an accepted shot), so time alone never
	// refills the allowance for a client that doesn't fire (BUG-034 / review finding)
	if (UnmatchedRequestTimes.Num() > FMath::CeilToInt(BurstShots)) return false;

	// Leaky-bucket rate limit with a burst allowance so honest jittered/bunched requests still pass
	const float Cost = Weapon->FireDelay * MinRequestIntervalScale;
	if (!Weapon->ClaimPace.Take(Now, Cost, FMath::Max(RequestJitterTolerance, BurstShots * Cost))) return false;
	UnmatchedRequestTimes.Add(Now);
	return true;
}

FVector ULagCompensationComponent::SeenMiddle(const AShooterCharacter& Who)
{
	const FVector Hull = Who.GetActorLocation();
	if (Who.GetMesh() == nullptr) return Hull;
	const FVector Hips = Who.GetMesh()->GetSocketLocation(TEXT("pelvis"));
	return Hull + FVector(Hips.X - Hull.X, Hips.Y - Hull.Y, 0.).GetClampedToMaxSize(90.);
}

bool ULagCompensationComponent::ConfirmKnife(AShooterCharacter* HitCharacter, const FVector& Eye, float Reach, float HitTime, float EyeSpare)
{
	Character = Character == nullptr ? Cast<AShooterCharacter>(GetOwner()) : Character;
	if (Character == nullptr || GetWorld() == nullptr || !IsValidHitCharacter(HitCharacter)) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	const APlayerState* State = Character->GetPlayerState();
	const float RoundTrip = State ? State->GetPingInMilliseconds() * 0.001f : 0.f;
	const float Oldest = RoundTrip > 0.f ? FMath::Min(MaxRecordTime, RoundTrip + HitTimePingMargin) : MaxRecordTime;
	if (HitTime < Now - Oldest || HitTime > Now + MaxHitTimeFuture) return false;
	// From where they are, and not from the far side of a wall
	const FVector Mine = Character->GetPawnViewLocation();
	if (FVector::DistSquared(Eye, Mine) > FMath::Square(EyeSpare) || IsOccludedByWorld(Mine, Eye, Character)) return false;
	const FFramePackage Then = GetFrameToCheck(HitCharacter, HitTime);
	if (Then.Character == nullptr || Then.Hull.X <= 0.f) return false;
	const float Half = FMath::Max(Then.Hull.Y - Then.Hull.X, 0.);
	const FVector Body = FMath::ClosestPointOnSegment(Eye, Then.Seen - FVector(0.f, 0.f, Half), Then.Seen + FVector(0.f, 0.f, Half));
	const float Far = FVector::Dist(Eye, Body) - Then.Hull.X;
	if (Far > Reach + NearHitSlack(HitCharacter, Then.Time)) return false;
	return !IsOccludedByWorld(Eye, Body, HitCharacter) || !IsOccludedByWorld(Eye, Then.Seen, HitCharacter) || !IsOccludedByWorld(Eye, Then.Seen + FVector(0.f, 0.f, Half), HitCharacter);
}

bool ULagCompensationComponent::IsSameShot(const AShooterCharacter* HitCharacter, const FVector& Start, const FVector& At, float HitTime) const
{
	const AWeapon* Gun = Character ? Character->GetEqiuppedWeapon() : nullptr;
	if (Gun == nullptr || !Gun->GoesThroughBodies() || LastThrough.Hit.Num() == 0 || LastThrough.Hit.Num() >= AWeapon::MostBodies) return false;
	if (HitTime != LastThrough.Time || !Start.Equals(LastThrough.Start, 0.1) || LastThrough.Hit.Contains(HitCharacter)) return false;
	// The points are sent in whole centimetres: a near one bends the line a little
	return FVector::DotProduct((At - Start).GetSafeNormal(), LastThrough.Way) > 0.9995;
}

void ULagCompensationComponent::NoteServerShot()
{
	// A real, accepted shot: drop requests that were never matched (their ServerFire was lost/rejected) so they
	// can't lock out later hits (BUG-034), then match this shot to the oldest remaining request
	if (const UWorld* World = GetWorld())
	{
		const double Now = World->GetTimeSeconds();
		while (UnmatchedRequestTimes.Num() > 0 && UnmatchedRequestTimes[0] < Now - UnmatchedRequestLifetime)
		{
			UnmatchedRequestTimes.RemoveAt(0);
		}
	}
	if (UnmatchedRequestTimes.Num() > 0)
	{
		UnmatchedRequestTimes.RemoveAt(0);
	}
}

void ULagCompensationComponent::GrantProjectileCredit(const FVector& InTraceStart, const FVector& InInitialVelocity, AWeapon* InWeapon, const FVector& InTarget)
{
	if (GetWorld() == nullptr) return;
	const double Now = GetWorld()->GetTimeSeconds();
	while (ProjectileCredits.Num() > 0 && (ProjectileCredits[0].Time < Now - MaxRecordTime || ProjectileCredits.Num() >= MaxProjectileCredits))
	{
		ProjectileCredits.RemoveAt(0);
	}
	FProjectileCredit Credit;
	Credit.Time = Now;
	Credit.TraceStart = InTraceStart;
	Credit.InitialVelocity = InInitialVelocity;
	Credit.Target = InTarget;
	Credit.Weapon = InWeapon;
	ProjectileCredits.Add(Credit);
}

bool ULagCompensationComponent::ConsumeProjectileCredit(const FVector& ClaimedTraceStart, const FVector& ClaimedVelocity, FProjectileCredit& OutCredit)
{
	if (GetWorld() == nullptr) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	while (ProjectileCredits.Num() > 0 && ProjectileCredits[0].Time < Now - MaxRecordTime)
	{
		ProjectileCredits.RemoveAt(0);
	}

	// Closest stored shot within tolerance (not the oldest: in a spray every credit is within tolerance, and taking
	// the oldest would rewind later hits along an earlier bullet's path)
	const FVector ClaimedWay = ClaimedVelocity.GetSafeNormal();
	if (ClaimedWay.IsNearlyZero()) return false;
	int32 BestIndex = INDEX_NONE;
	float BestError = TNumericLimits<float>::Max();
	for (int32 Index = 0; Index < ProjectileCredits.Num(); ++Index)
	{
		const FProjectileCredit& Credit = ProjectileCredits[Index];
		if (!Credit.Weapon.IsValid()) continue;
		const float StartError = FVector::Dist(Credit.TraceStart, ClaimedTraceStart);
		if (StartError > ProjectileCreditStartTolerance) continue;
		const float Speed = Credit.InitialVelocity.Size();
		if (FMath::Abs(ClaimedVelocity.Size() - Speed) > FMath::Max(Speed * ProjectileCreditVelocityTolerance, 1.f)) continue;
		// Both bullets fly to the same point, from muzzles that are never in quite the same place. Up close that is a wide angle between
		// them: comparing directions threw out honest hits on somebody a few steps away
		const FVector ToTarget = Credit.Target - ClaimedTraceStart;
		if (FVector::DotProduct(ToTarget, ClaimedWay) < -ProjectileCreditAimTolerance) continue;
		const float MaxAimError = ProjectileCreditAimTolerance + ProjectileCreditAimSlope * ToTarget.Size();
		const float AimError = FVector::CrossProduct(ToTarget, ClaimedWay).Size();
		if (AimError > MaxAimError) continue;
		const float Error = StartError / FMath::Max(ProjectileCreditStartTolerance, 1.f) + AimError / FMath::Max(MaxAimError, 0.1f);
		if (Error < BestError)
		{
			BestError = Error;
			BestIndex = Index;
		}
	}
	if (BestIndex == INDEX_NONE) return false;
	OutCredit = ProjectileCredits[BestIndex];
	ProjectileCredits.RemoveAt(BestIndex);
	return true;
}

bool ULagCompensationComponent::IsOccludedByWorld(const FVector& Start, const FVector& ImpactPoint, AShooterCharacter* HitCharacter) const
{
	UWorld* World = GetWorld();
	if (World == nullptr) return false;
	const FVector ToImpact = ImpactPoint - Start;
	const float Length = ToImpact.Size();
	if (Length <= OcclusionEndTolerance) return false;
	const FVector End = Start + ToImpact * ((Length - OcclusionEndTolerance) / Length);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(LagCompOcclusion), true);
	Params.AddIgnoredActor(GetOwner());
	Params.AddIgnoredActor(HitCharacter);
	// Pawns (their hit boxes / capsules), projectiles (their collision boxes block Visibility) and guns (carried, or
	// falling from somebody who has just died) never count as world occluders: skip them and keep tracing
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params)) return false;
		AActor* HitActor = Hit.GetActor();
		if (HitActor == nullptr) return true;
		if (Cast<APawn>(HitActor) == nullptr && Cast<AProjectile>(HitActor) == nullptr && Cast<AWeapon>(HitActor) == nullptr) return true;
		Params.AddIgnoredActor(HitActor);
	}
	return false;
}

float ULagCompensationComponent::NearHitSlack(const AShooterCharacter* Who, float Time) const
{
	const ULagCompensationComponent* Theirs = Who ? Who->GetLagCompansationComponent() : nullptr;
	if (Theirs == nullptr) return NearHitTolerance;
	// The way they really went in the moment before, there and back again counted both
	constexpr float Before = 0.15f;
	double Way = 0.0;
	const FFramePackage* Later = nullptr;
	for (const auto* Node = Theirs->FrameHistory.GetHead(); Node; Node = Node->GetNextNode())
	{
		const FFramePackage& Frame = Node->GetValue();
		if (Frame.Time > Time + 0.02f) continue;
		if (Later) Way += FVector::Dist(Frame.Middle, Later->Middle);
		Later = &Frame;
		if (Frame.Time < Time - Before) break;
	}
	return NearHitTolerance + FMath::Min((float)Way / Before * NearHitSeconds, 40.f);
}

bool ULagCompensationComponent::PassesThroughHull(const FFramePackage& Package, const AShooterCharacter* HitCharacter, const FVector& Start, const FVector& Way, FVector& OutAt) const
{
	if (HitCharacter == nullptr || Way.IsNearlyZero() || Package.Hull.X <= 0.) return false;
	const FVector Half(0., 0., FMath::Max(Package.Hull.Y - Package.Hull.X, 1.));
	FVector OnAxis;
	FMath::SegmentDistToSegmentSafe(Start, Start + Way.GetSafeNormal() * 100000.0, Package.Middle - Half, Package.Middle + Half, OutAt, OnAxis);
	const double Beside = FVector::Dist(OutAt, OnAxis) - Package.Hull.X;
	if (Beside <= 0.) return true;
	const float Slack = NearHitSlack(HitCharacter, Package.Time);
	UE_LOG(LogTemp, Verbose, TEXT("[Claim] %.0f cm beside the hull of %s, %.0f allowed"), Beside, *GetNameSafe(HitCharacter), Slack);
	return Beside <= Slack;
}

void ULagCompensationComponent::ProjectileServerScoreRequest_Implementation(AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize100& IntialVelocity, float HitTime, bool bHeadShotClaim)
{
	if (!IsValidHitCharacter(HitCharacter) || !ValidateScoreRequest(TraceStart, HitTime, MaxProjectileTraceStartDistance, true, false))
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Claim] refused: checks, age %.3f"), GetWorld()->GetTimeSeconds() - HitTime);
		return;
	}

	// Spend a credit matching the claim; rewind with the values the server actually fired, not the client's
	FProjectileCredit Credit;
	if (!ConsumeProjectileCredit(TraceStart, IntialVelocity, Credit))
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Claim] refused: no such shot, %d left"), ProjectileCredits.Num());
		return;
	}
	AWeapon* FiringWeapon = Credit.Weapon.Get();
	if (FiringWeapon == nullptr) return;

	// The client's bullet may start up to MaxShotOriginShift off the muzzle, on its aim line (GetShotOrigin), so the
	// server's own muzzle path can clip cover the real bullet cleared. Rewind along the client's path when it matched
	// this credit and starts where the shooter's server-side eye can reach; otherwise along the server's own shot.
	const bool bUseClaimedPath = FVector::Dist(TraceStart, Credit.TraceStart) <= FiringWeapon->MaxShotOriginShift + ClaimedOriginSlack
		&& Character && !IsOccludedByWorld(Character->GetPawnViewLocation(), TraceStart, Character);
	FServerSideRewindResult Confirm = ProjectileServerSideRewind(
		HitCharacter,
		FVector_NetQuantize(bUseClaimedPath ? FVector(TraceStart) : Credit.TraceStart),
		FVector_NetQuantize100(bUseClaimedPath ? FVector(IntialVelocity) : Credit.InitialVelocity),
		HitTime,
		bHeadShotClaim);
	UE_LOG(LogTemp, Verbose, TEXT("[Claim] %s, age %.3f, at %.0f, own path %d"), !Confirm.bHitConfirmed ? TEXT("refused: beside") : Confirm.bHeadShot ? TEXT("head") : TEXT("body"), GetWorld()->GetTimeSeconds() - HitTime, Confirm.HitDistance, bUseClaimedPath);

	if (Character && HitCharacter && Confirm.bHitConfirmed)
	{
		const float BaseDamage = Confirm.bHeadShot ? FiringWeapon->GetHeadShotDamage() : FiringWeapon->GetDamage();
		const float DamageToApply = FiringWeapon->CalculateDamageWithFalloff(Confirm.HitDistance, BaseDamage);
		UE_LOG(LogTemp, Verbose, TEXT("[Claim] pays %.1f"), DamageToApply);

		UGameplayStatics::ApplyDamage(
			HitCharacter,
			DamageToApply,
			Character->Controller,
			FiringWeapon,
			UHeadshotDamage::Type(Confirm.bHeadShot)
		);
	}
}


FShotgunServerSideRewindResult ULagCompensationComponent::ShotgunServerSideRewind(const TArray<AShooterCharacter*>& HitCharacters, const FVector_NetQuantize& TraceStart, const TArray<FVector_NetQuantize>& HitLocations, float HitTime, uint32 HeadPellets)
{
	TArray<FFramePackage> FramesToCheck;

	for (AShooterCharacter* HitCharacter : HitCharacters)
	{
		FramesToCheck.Add(GetFrameToCheck(HitCharacter, HitTime));
	}

	return ShotgunConfirmHit(FramesToCheck, TraceStart, HitLocations, HeadPellets);
}



FFramePackage ULagCompensationComponent::GetFrameToCheck(AShooterCharacter* HitCharacter, float HitTime)
{
	bool bReturn =
		HitCharacter == nullptr ||
		HitCharacter->GetLagCompansationComponent() == nullptr ||
		HitCharacter->GetLagCompansationComponent()->FrameHistory.GetHead() == nullptr ||
		HitCharacter->GetLagCompansationComponent()->FrameHistory.GetTail() == nullptr;
	if (bReturn) return FFramePackage();
	// Frame package that we check to verify a hit
	FFramePackage FrameToCheck;
	bool bShouldInterpolate = true;
	// Frame history of the HitCharacter
	const TDoubleLinkedList<FFramePackage>& History = HitCharacter->GetLagCompansationComponent()->FrameHistory;
	const float OldestHistoryTime = History.GetTail()->GetValue().Time;
	const float NewestHistoryTime = History.GetHead()->GetValue().Time;
	if (OldestHistoryTime > HitTime)
	{
		// too far back - too laggy to do SSR
		return FFramePackage();
	}
	if (OldestHistoryTime == HitTime)
	{
		FrameToCheck = History.GetTail()->GetValue();
		bShouldInterpolate = false;
	}
	if (NewestHistoryTime <= HitTime)
	{
		FrameToCheck = History.GetHead()->GetValue();
		bShouldInterpolate = false;
	}

	TDoubleLinkedList<FFramePackage>::TDoubleLinkedListNode* Younger = History.GetHead();
	TDoubleLinkedList<FFramePackage>::TDoubleLinkedListNode* Older = Younger;
	while (Older->GetValue().Time > HitTime) // is Older still younger than HitTime?
	{
		// March back until: OlderTime < HitTime < YoungerTime
		if (Older->GetNextNode() == nullptr) break;
		Older = Older->GetNextNode();
		if (Older->GetValue().Time > HitTime)
		{
			Younger = Older;
		}
	}
	if (Older->GetValue().Time == HitTime) // highly unlikely, but we found our frame to check
	{
		FrameToCheck = Older->GetValue();
		bShouldInterpolate = false;
	}
	if (bShouldInterpolate)
	{
		// Interpolate between Younger and Older
		FrameToCheck = InterpBetweenFrames(Older->GetValue(), Younger->GetValue(), HitTime);
	}
	FrameToCheck.Character = HitCharacter;
	return FrameToCheck;
}

void ULagCompensationComponent::ServerScoreRequest_Implementation(AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize& HitLocation, float HitTime, bool bHeadShotClaim)
{
	const bool bSameShot = IsSameShot(HitCharacter, TraceStart, HitLocation, HitTime);
	if (!IsValidHitCharacter(HitCharacter) || (!bSameShot && !ValidateScoreRequest(TraceStart, HitTime, MaxTraceStartDistance, false, false)))
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Claim] refused: checks, age %.3f"), GetWorld()->GetTimeSeconds() - HitTime);
		return;
	}
	if (!bSameShot) LastThrough = { TraceStart, (HitLocation - TraceStart).GetSafeNormal(), HitTime, {} };
	LastThrough.Hit.Add(HitCharacter);
	FServerSideRewindResult Confirm = ServerSideRewind(HitCharacter, TraceStart, HitLocation, HitTime, bHeadShotClaim);
	UE_LOG(LogTemp, Verbose, TEXT("[Claim] %s, age %.3f, at %.0f"), !Confirm.bHitConfirmed ? TEXT("refused: beside") : Confirm.bHeadShot ? TEXT("head") : TEXT("body"), GetWorld()->GetTimeSeconds() - HitTime, Confirm.HitDistance);

	if (Character && HitCharacter && Character->GetEqiuppedWeapon() && Confirm.bHitConfirmed)
	{
		const float BaseDamage = Confirm.bHeadShot ? Character->GetEqiuppedWeapon()->GetHeadShotDamage() : Character->GetEqiuppedWeapon()->GetDamage();
		const float DamageToApply = Character->GetEqiuppedWeapon()->CalculateDamageWithFalloff(Confirm.HitDistance, BaseDamage);
		UE_LOG(LogTemp, Verbose, TEXT("[Claim] pays %.1f"), DamageToApply);

		UGameplayStatics::ApplyDamage(
			HitCharacter,
			DamageToApply,
			Character->Controller,
			Character->GetEqiuppedWeapon(),
			UHeadshotDamage::Type(Confirm.bHeadShot)
		);
	}
}
void ULagCompensationComponent::ShotgunServerScoreRequest_Implementation(const TArray<AShooterCharacter*>& HitCharacters, const FVector_NetQuantize& TraceStart, const TArray<FVector_NetQuantize>& HitLocations, float HitTime, uint32 HeadPellets)
{
	AWeapon* ShooterWeapon = Character ? Character->GetEqiuppedWeapon() : nullptr;
	if (Character == nullptr || ShooterWeapon == nullptr) return;

	if (HitLocations.Num() == 0 || HitLocations.Num() > MaxShotgunScoreEntries || HitCharacters.Num() > MaxShotgunScoreEntries) return;
	// Drop null / self / eliminated targets (an honest client can still pellet a corpse); keep the rest
	TArray<AShooterCharacter*> ValidHitCharacters;
	for (AShooterCharacter* HitCharacter : HitCharacters)
	{
		if (IsValidHitCharacter(HitCharacter)) ValidHitCharacters.AddUnique(HitCharacter);
	}
	if (ValidHitCharacters.Num() == 0) return;
	if (!ValidateScoreRequest(TraceStart, HitTime, MaxTraceStartDistance, false, true))
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Claim] refused: checks, age %.3f"), GetWorld()->GetTimeSeconds() - HitTime);
		return;
	}

	// Never trace more pellets than the shooter's shotgun fires (NET-008)
	TArray<FVector_NetQuantize> PelletLocations = HitLocations;
	if (const Ashotgun* Shotgun = Cast<Ashotgun>(ShooterWeapon))
	{
		const int32 MaxPellets = static_cast<int32>(Shotgun->GetNumberOfPellets());
		if (PelletLocations.Num() > MaxPellets)
		{
			PelletLocations.SetNum(MaxPellets);
		}
	}

	FShotgunServerSideRewindResult Confirm = ShotgunServerSideRewind(ValidHitCharacters, TraceStart, PelletLocations, HitTime, HeadPellets);

	for (auto& HitCharacter : ValidHitCharacters)
	{
		if (HitCharacter == nullptr) continue;

		// Average confirmed impact distance of the pellets that hit this character
		float AverageDistance = 0.f;
		int32 HitCount = 0;

		if (Confirm.HeadShots.Contains(HitCharacter))
		{
			HitCount += Confirm.HeadShots[HitCharacter];
		}
		if (Confirm.BodyShots.Contains(HitCharacter))
		{
			HitCount += Confirm.BodyShots[HitCharacter];
		}

		if (HitCount > 0 && Confirm.HitDistanceSums.Contains(HitCharacter))
		{
			AverageDistance = Confirm.HitDistanceSums[HitCharacter] / HitCount;
		}

		float TotalDamage = 0.f;
		if (Confirm.HeadShots.Contains(HitCharacter))
		{
			float BaseDamagePerPellet = ShooterWeapon->GetHeadShotDamage();
			float DamagePerPellet = ShooterWeapon->CalculateDamageWithFalloff(AverageDistance, BaseDamagePerPellet);
			TotalDamage += Confirm.HeadShots[HitCharacter] * DamagePerPellet;
		}
		if (Confirm.BodyShots.Contains(HitCharacter))
		{
			float BaseDamagePerPellet = ShooterWeapon->GetDamage();
			float DamagePerPellet = ShooterWeapon->CalculateDamageWithFalloff(AverageDistance, BaseDamagePerPellet);
			TotalDamage += Confirm.BodyShots[HitCharacter] * DamagePerPellet;
		}
		UE_LOG(LogTemp, Verbose, TEXT("[Claim] %s, %d pellets, damage %.0f"), TotalDamage > 0.f ? TEXT("shell") : TEXT("refused: beside"), HitCount, TotalDamage);
		if (TotalDamage <= 0.f) continue;
		UGameplayStatics::ApplyDamage(
			HitCharacter,
			TotalDamage,
			Character->Controller,
			ShooterWeapon,
			UHeadshotDamage::Type(Confirm.HeadShots.Contains(HitCharacter))
		);
	}
}
FFramePackage ULagCompensationComponent::InterpBetweenFrames(const FFramePackage& OlderFrame, const FFramePackage& YoungerFrame, float HitTime)
{
	const float Distance = YoungerFrame.Time - OlderFrame.Time;
	const float InterpFraction = Distance > KINDA_SMALL_NUMBER ? FMath::Clamp((HitTime - OlderFrame.Time) / Distance, 0.f, 1.f) : 1.f;

	FFramePackage InterpFramePackage;
	InterpFramePackage.Time = HitTime;
	InterpFramePackage.Middle = FMath::Lerp(OlderFrame.Middle, YoungerFrame.Middle, (double)InterpFraction);
	InterpFramePackage.Seen = FMath::Lerp(OlderFrame.Seen, YoungerFrame.Seen, (double)InterpFraction);
	InterpFramePackage.Hull = YoungerFrame.Hull;

	for (auto& YoungerPair : YoungerFrame.HitBoxInfo)
	{
		const FName& BoxInfoName = YoungerPair.Key;

		const FBoxInformation* OlderBoxPtr = OlderFrame.HitBoxInfo.Find(BoxInfoName);
		if (OlderBoxPtr == nullptr) continue;
		const FBoxInformation& OlderBox = *OlderBoxPtr;
		const FBoxInformation& YoungerBox = YoungerPair.Value;

		FBoxInformation InterpBoxInformation;

		InterpBoxInformation.Location = FMath::VInterpTo(OlderBox.Location, YoungerBox.Location, 1.f, InterpFraction);
		InterpBoxInformation.Rotation = FMath::RInterpTo(OlderBox.Rotation, YoungerBox.Rotation, 1.f, InterpFraction);
		InterpBoxInformation.BoxExtent = YoungerBox.BoxExtent;

		InterpFramePackage.HitBoxInfo.Add(BoxInfoName, InterpBoxInformation);
	}
	return InterpFramePackage;
}

void ULagCompensationComponent::MoveBoxes(AShooterCharacter* HitCharacter, const FFramePackage& Package)
{
	if (HitCharacter == nullptr) return;
	for (auto& HitBoxPair : HitCharacter->HitCollisionBoxies)
	{
		if (HitBoxPair.Value != nullptr)
		{
			const FBoxInformation* BoxInfo = Package.HitBoxInfo.Find(HitBoxPair.Key);
			if (BoxInfo == nullptr) continue;
			HitBoxPair.Value->SetWorldLocation(BoxInfo->Location);
			HitBoxPair.Value->SetWorldRotation(BoxInfo->Rotation);
			// Never the size: the package holds it with the scale of the body in it, and setting that shrank every box a little more with each hit
		}
	}
}

void ULagCompensationComponent::ResetHitBoxes(AShooterCharacter* HitCharacter, const FFramePackage& Package)
{
	if (HitCharacter == nullptr) return;
	for (auto& HitBoxPair : HitCharacter->HitCollisionBoxies)
	{
		if (HitBoxPair.Value != nullptr)
		{
			const FBoxInformation* BoxInfo = Package.HitBoxInfo.Find(HitBoxPair.Key);
			if (BoxInfo != nullptr)
			{
				HitBoxPair.Value->SetWorldLocation(BoxInfo->Location);
				HitBoxPair.Value->SetWorldRotation(BoxInfo->Rotation);
			}
			HitBoxPair.Value->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}

void ULagCompensationComponent::EnableCharacterMeshCollision(AShooterCharacter* HitCharacter, ECollisionEnabled::Type CollisionEnabled)
{
	if (HitCharacter && HitCharacter->GetMesh())
	{
		HitCharacter->GetMesh()->SetCollisionEnabled(CollisionEnabled);
	}
}

void ULagCompensationComponent::CacheBoxPosition(AShooterCharacter* HitCharacter, FFramePackage& OutFramePackage)
{
	if (HitCharacter == nullptr) return;
	for (auto& HitBoxPair : HitCharacter->HitCollisionBoxies)
	{
		if (HitBoxPair.Value != nullptr)
		{
			FBoxInformation BoxInfo;
			BoxInfo.Location = HitBoxPair.Value->GetComponentLocation();
			BoxInfo.Rotation = HitBoxPair.Value->GetComponentRotation();
			BoxInfo.BoxExtent = HitBoxPair.Value->GetScaledBoxExtent();
			OutFramePackage.HitBoxInfo.Add(HitBoxPair.Key, BoxInfo);
		}
	}
}

FServerSideRewindResult ULagCompensationComponent::ConfirmHit(const FFramePackage& Package, AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize& HitLocation, bool bHeadShotClaim)
{
	// Empty / too-old frames (or a character without its hit boxes) are misses, never crashes
	if (HitCharacter == nullptr || Package.Character == nullptr || Package.HitBoxInfo.Num() == 0) return FServerSideRewindResult{ false, false, 0.f };
	UBoxComponent* const* HeadBoxPtr = HitCharacter->HitCollisionBoxies.Find(FName("head"));
	if (HeadBoxPtr == nullptr || *HeadBoxPtr == nullptr) return FServerSideRewindResult{ false, false, 0.f };

	FFramePackage CurrentFrame;
	CacheBoxPosition(HitCharacter, CurrentFrame);
	MoveBoxes(HitCharacter, Package);
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::NoCollision);

	//Enabling Collision for head First
	UBoxComponent* HeadBox = *HeadBoxPtr;
	HeadBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	HeadBox->SetCollisionResponseToChannel(ECC_HitBox, ECollisionResponse::ECR_Block);

	FHitResult ConfirmHitResult;
	const FVector TraceEnd = TraceStart + (HitLocation - TraceStart) * 1.25f;
	
	UWorld* World = GetWorld();
	if (World)
	{
		//Tracing against Head box
		World->LineTraceSingleByChannel(
			ConfirmHitResult,
			TraceStart,
			TraceEnd,
			ECC_HitBox
		);
		UE_LOG(LogTemp, Verbose, TEXT("got in function"));

		// The box is a good deal wider than the head: what the shooter saw decides whether it was one
		if (bHeadShotClaim && ConfirmHitResult.bBlockingHit && ConfirmHitResult.GetComponent() == HeadBox && !IsOccludedByWorld(TraceStart, ConfirmHitResult.ImpactPoint, HitCharacter))//Head hit return early
		{
			const float HitDistance = (ConfirmHitResult.ImpactPoint - TraceStart).Size();
			/*if (ConfirmHitResult.Component.IsValid())
			{
				UBoxComponent* Box = Cast<UBoxComponent>(ConfirmHitResult.Component);
				if (Box)
				{
					DrawDebugBox(GetWorld(), Box->GetComponentLocation(), Box->GetScaledBoxExtent(), FQuat(Box->GetComponentRotation()), FColor::Red, true, 0, 20.f);
				}
			}*/
			ResetHitBoxes(HitCharacter, CurrentFrame);
			EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
			return FServerSideRewindResult{ true, true, HitDistance };
		}
		else	//Did not hit the head Check all the body's boxes
		{
			for (auto& HitBoxPair : HitCharacter->HitCollisionBoxies)
			{
				if (HitBoxPair.Value != nullptr)
				{
					HitBoxPair.Value->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
					HitBoxPair.Value->SetCollisionResponseToChannel(ECC_HitBox, ECollisionResponse::ECR_Block);
				}
			}
			UE_LOG(LogTemp, Verbose, TEXT("got in function"));

			World->LineTraceSingleByChannel(
				ConfirmHitResult,
				TraceStart,
				TraceEnd,
				ECC_HitBox
			);
			// A finger's width beside the boxes: the shooter hit the body itself, which is not made of boxes
			if (!ConfirmHitResult.bBlockingHit) World->SweepSingleByChannel(ConfirmHitResult, TraceStart, TraceEnd, FQuat::Identity, ECC_HitBox, FCollisionShape::MakeSphere(NearHitSlack(HitCharacter, Package.Time)));
			if (ConfirmHitResult.bBlockingHit && !IsOccludedByWorld(TraceStart, ConfirmHitResult.ImpactPoint, HitCharacter))
			{
				const float HitDistance = (ConfirmHitResult.ImpactPoint - TraceStart).Size();
				/*if (ConfirmHitResult.Component.IsValid())
				{

					UBoxComponent* Box = Cast<UBoxComponent>(ConfirmHitResult.Component);
					if (Box)
					{
						DrawDebugBox(GetWorld(), Box->GetComponentLocation(), Box->GetScaledBoxExtent(), FQuat(Box->GetComponentRotation()), FColor::Blue, true, 0, 20.f);
					}
				}*/
				// Shooter saw a headshot and the body hit is right next to the (rewound) head box: count it
				bool bNearHead = false;
				if (bHeadShotClaim)
				{
					const FVector Local = HeadBox->GetComponentTransform().InverseTransformPositionNoScale(ConfirmHitResult.ImpactPoint);
					const FVector Ext = HeadBox->GetScaledBoxExtent() + FVector(HeadShotClaimTolerance);
					bNearHead = FMath::Abs(Local.X) <= Ext.X && FMath::Abs(Local.Y) <= Ext.Y && FMath::Abs(Local.Z) <= Ext.Z;
				}
				ResetHitBoxes(HitCharacter, CurrentFrame);
				EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
				return FServerSideRewindResult{ true, bNearHead, HitDistance };
			}
		}
	}
	ResetHitBoxes(HitCharacter, CurrentFrame);
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
	return FServerSideRewindResult{ false, false, 0.f };
}
FServerSideRewindResult ULagCompensationComponent::ProjectileConfirmHit(const FFramePackage& Package, AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize100& IntialVelocity, float HitTime, bool bHeadShotClaim)
{
	// Empty / too-old frames (or a character without its hit boxes) are misses, never crashes
	if (HitCharacter == nullptr || Package.Character == nullptr || Package.HitBoxInfo.Num() == 0) return FServerSideRewindResult{ false, false, 0.f };
	UBoxComponent* const* HeadBoxPtr = HitCharacter->HitCollisionBoxies.Find(FName("head"));
	if (HeadBoxPtr == nullptr || *HeadBoxPtr == nullptr) return FServerSideRewindResult{ false, false, 0.f };

	FFramePackage CurrentFrame;
	CacheBoxPosition(HitCharacter, CurrentFrame);
	MoveBoxes(HitCharacter, Package);
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::NoCollision);

	// Enable collision for the head first

	UBoxComponent* HeadBox = *HeadBoxPtr;
	HeadBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	HeadBox->SetCollisionResponseToChannel(ECC_HitBox, ECollisionResponse::ECR_Block);
	FPredictProjectilePathParams PathParams;
	PathParams.bTraceWithCollision = true;
	PathParams.MaxSimTime = FMath::Min(MaxRecordTime, 100000.f / FMath::Max((float)FVector(IntialVelocity).Size(), 1.f));   // a kilometre is enough
	PathParams.LaunchVelocity = IntialVelocity;
	PathParams.StartLocation = TraceStart;
	PathParams.SimFrequency = 15.f;
	PathParams.ProjectileRadius = 5.f;
	PathParams.TraceChannel = ECC_HitBox;
	PathParams.ActorsToIgnore.Add(GetOwner());
	PathParams.OverrideGravityZ = -0.001f;   // bullets have no drop (exactly 0 would mean world gravity)

	FPredictProjectilePathResult PathResult;
	UGameplayStatics::PredictProjectilePath(this, PathParams, PathResult);

	if (bHeadShotClaim && PathResult.HitResult.bBlockingHit && PathResult.HitResult.GetComponent() == HeadBox && !IsOccludedByWorld(TraceStart, PathResult.HitResult.ImpactPoint, HitCharacter)) // we hit head return early
	{
		const float HitDistance = (PathResult.HitResult.ImpactPoint - TraceStart).Size();
		/*if (PathResult.HitResult.Component.IsValid())
		{
			UBoxComponent* Box = Cast<UBoxComponent>(PathResult.HitResult.Component);
			if (Box)
			{
				DrawDebugBox(GetWorld(), Box->GetComponentLocation(), Box->GetScaledBoxExtent(), FQuat(Box->GetComponentRotation()), FColor::Red, true, 0, 20.f);
			}
		}*/
		ResetHitBoxes(HitCharacter, CurrentFrame);
		EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
		return FServerSideRewindResult{ true, true, HitDistance };
	}
	else // head Wasnt hit check all body
	{
		for (auto& HitBoxPair : HitCharacter->HitCollisionBoxies)
		{
			if (HitBoxPair.Value != nullptr)
			{
				HitBoxPair.Value->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
				HitBoxPair.Value->SetCollisionResponseToChannel(ECC_HitBox, ECollisionResponse::ECR_Block);
			}
		}
		PathParams.ProjectileRadius = NearHitSlack(HitCharacter, Package.Time);   // an elbow is never quite where the shooter saw it
		UGameplayStatics::PredictProjectilePath(this, PathParams, PathResult);
			if (PathResult.HitResult.bBlockingHit && !IsOccludedByWorld(TraceStart, PathResult.HitResult.ImpactPoint, HitCharacter))
			{
				const float HitDistance = (PathResult.HitResult.ImpactPoint - TraceStart).Size();
				/*if (PathResult.HitResult.Component.IsValid())
				{

					UBoxComponent* Box = Cast<UBoxComponent>(PathResult.HitResult.Component);
					if (Box)
					{
						DrawDebugBox(GetWorld(), Box->GetComponentLocation(), Box->GetScaledBoxExtent(), FQuat(Box->GetComponentRotation()), FColor::Blue, true, 0, 20.f);
					}
				}*/
				ResetHitBoxes(HitCharacter, CurrentFrame);
				EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
				return FServerSideRewindResult{ true, false, HitDistance };
			}
			// A bullet stops at the round hull of a soldier, on the shooter's screen and for the host's own shots alike. Hits between
			// that and the boxes were shown to the shooter and then refused here
			FVector At;
			if (PassesThroughHull(Package, HitCharacter, TraceStart, IntialVelocity, At) && !IsOccludedByWorld(TraceStart, At, HitCharacter))
			{
				ResetHitBoxes(HitCharacter, CurrentFrame);
				EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
				return FServerSideRewindResult{ true, false, (float)(At - TraceStart).Size() };
			}
	}
	ResetHitBoxes(HitCharacter, CurrentFrame);
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
	return FServerSideRewindResult{ false, false, 0.f };
}
FShotgunServerSideRewindResult ULagCompensationComponent::ShotgunConfirmHit(const TArray<FFramePackage>& FramePackages, const FVector_NetQuantize& TraceStart, const TArray<FVector_NetQuantize>& HitLocations, uint32 HeadPellets)
{
	for (auto& Frame : FramePackages)
	{
		if (Frame.Character == nullptr || Frame.HitBoxInfo.Num() == 0 || !Frame.Character->HitCollisionBoxies.Contains(FName("head")))
		{
			return FShotgunServerSideRewindResult();
		}
	}

	FShotgunServerSideRewindResult ShotgunResults;
	TArray<FFramePackage> CurrentFrames;

	for (auto& Frame : FramePackages)
	{
		FFramePackage CurrentFrame;
		CurrentFrame.Character = Frame.Character;
		CacheBoxPosition(Frame.Character, CurrentFrame);
		MoveBoxes(Frame.Character, Frame);
		EnableCharacterMeshCollision(Frame.Character, ECollisionEnabled::NoCollision);
		CurrentFrames.Add(CurrentFrame);
	}

	for (auto& Frame : FramePackages)
	{
		//Enabling Collision for head First
		UBoxComponent* HeadBox = Frame.Character->HitCollisionBoxies.FindRef(FName("head"));
		if (HeadBox == nullptr) continue;
		HeadBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		HeadBox->SetCollisionResponseToChannel(ECC_HitBox, ECollisionResponse::ECR_Block);
	}
	UWorld* World = GetWorld();
	TSet<int32> ConfirmedPellets;
	//check for head shots
	for (int32 PelletIndex = 0; PelletIndex < HitLocations.Num(); ++PelletIndex)
	{
		if (PelletIndex >= 32 || (HeadPellets & (1u << PelletIndex)) == 0) continue;   // not a head on the shooter's screen
		const FVector_NetQuantize& HitLocation = HitLocations[PelletIndex];
		FHitResult ConfirmHitResult;
		const FVector TraceEnd = TraceStart + (HitLocation - TraceStart) * 1.25f;

		if (World)
		{
			//Tracing against Head box
			World->LineTraceSingleByChannel(
				ConfirmHitResult,
				TraceStart,
				TraceEnd,
				ECC_HitBox
			);
			AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(ConfirmHitResult.GetActor());
			if (ShooterCharacter && !IsOccludedByWorld(TraceStart, ConfirmHitResult.ImpactPoint, ShooterCharacter))
			{

				/*if (ConfirmHitResult.Component.IsValid())
				{
					UBoxComponent* Box = Cast<UBoxComponent>(ConfirmHitResult.Component);
					if (Box)
					{
						DrawDebugBox(GetWorld(), Box->GetComponentLocation(), Box->GetScaledBoxExtent(), FQuat(Box->GetComponentRotation()), FColor::Red, true);
					}
				}*/
				ShotgunResults.HitDistanceSums.FindOrAdd(ShooterCharacter) += (ConfirmHitResult.ImpactPoint - TraceStart).Size();
				ConfirmedPellets.Add(PelletIndex);
				if (ShotgunResults.HeadShots.Contains(ShooterCharacter))
				{
					ShotgunResults.HeadShots[ShooterCharacter]++;
				}
				else
				{
					ShotgunResults.HeadShots.Emplace(ShooterCharacter, 1);
				}
			}

		}
	}
	//enabling Collision for all boxies, the head's as well: a pellet beside the head hit the body
	for (auto& Frame : FramePackages)
	{
		for (auto& HitBoxPair : Frame.Character->HitCollisionBoxies)
		{
			if (HitBoxPair.Value != nullptr)
			{
				HitBoxPair.Value->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
				HitBoxPair.Value->SetCollisionResponseToChannel(ECC_HitBox, ECollisionResponse::ECR_Block);
			}
		}
	}
	// checking for body shots
	for (int32 PelletIndex = 0; PelletIndex < HitLocations.Num(); ++PelletIndex)
	{
		if (ConfirmedPellets.Contains(PelletIndex)) continue;
		const FVector_NetQuantize& HitLocation = HitLocations[PelletIndex];
		FHitResult ConfirmHitResult;
		const FVector TraceEnd = TraceStart + (HitLocation - TraceStart) * 1.25f;

		if (World)
		{
			//Tracing against Head box
			World->LineTraceSingleByChannel(
				ConfirmHitResult,
				TraceStart,
				TraceEnd,
				ECC_HitBox
			);
			AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(ConfirmHitResult.GetActor());
			if (ShooterCharacter && !IsOccludedByWorld(TraceStart, ConfirmHitResult.ImpactPoint, ShooterCharacter))
			{
				/*if (ConfirmHitResult.Component.IsValid())
				{
					UBoxComponent* Box = Cast<UBoxComponent>(ConfirmHitResult.Component);
					if (Box)
					{
						DrawDebugBox(GetWorld(), Box->GetComponentLocation(), Box->GetScaledBoxExtent(), FQuat(Box->GetComponentRotation()), FColor::Blue, true);
					}
				}*/
				ShotgunResults.HitDistanceSums.FindOrAdd(ShooterCharacter) += (ConfirmHitResult.ImpactPoint - TraceStart).Size();
				if (ShotgunResults.BodyShots.Contains(ShooterCharacter))
				{
					ShotgunResults.BodyShots[ShooterCharacter]++;
				}
				else
				{
					ShotgunResults.BodyShots.Emplace(ShooterCharacter, 1);
				}
			}

		}
	}
	//reseting character collisions and hitboxes
	for (auto& Frame : CurrentFrames)
	{
		ResetHitBoxes(Frame.Character, Frame);
		EnableCharacterMeshCollision(Frame.Character, ECollisionEnabled::QueryAndPhysics);
	}

	return ShotgunResults;
}

