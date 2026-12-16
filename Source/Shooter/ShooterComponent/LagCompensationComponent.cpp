

#include "LagCompensationComponent.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Components/BoxComponent.h"
#include "Shooter/Weapon.h"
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
		FrameHistory.AddHead(ThisFrame);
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
		FrameHistory.AddHead(ThisFrame);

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
		for (auto BoxPair : Character->HitCollisionBoxies)
		{
			FBoxInformation BoxInformation;
			BoxInformation.Location = BoxPair.Value->GetComponentLocation();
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
FServerSideRewindResult ULagCompensationComponent::ServerSideRewind(AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize& HitLocation, float HitTime)
{
	FFramePackage FrameToCheck = GetFrameToCheck(HitCharacter, HitTime);
	return ConfirmHit(FrameToCheck, HitCharacter, TraceStart, HitLocation);
}
FServerSideRewindResult ULagCompensationComponent::ProjectileServerSideRewind(AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize100& IntialVelocity, float HitTime)
{
	FFramePackage FrameToCheck = GetFrameToCheck(HitCharacter, HitTime);
	return ProjectileConfirmHit(FrameToCheck, HitCharacter, TraceStart, IntialVelocity, HitTime);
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
	if (HitTime < Now - MaxRecordTime || HitTime > Now + MaxHitTimeFuture) return false;
	if (FVector::DistSquared(TraceStart, Character->GetActorLocation()) > FMath::Square(MaxStartDistance)) return false;

	if (bProjectile)
	{
		// Projectile hits arrive after flight time: each accepted ServerFire granted one credit
		return ConsumeProjectileCredit();
	}

	// Hitscan / shotgun: same gates as ServerFire (the honest client sends this RPC before ServerFire)
	UCombatComponent* Combat = Character->GetCombatComponent();
	AWeapon* Weapon = Character->GetEqiuppedWeapon();
	if (Combat == nullptr || Weapon == nullptr || !Combat->CanServerAcceptShot(bShotgun)) return false;

	// The listen-server host's own pawn is the authority; never rate-limit it
	if (Character->IsLocallyControlled()) return true;

	// Every score request must be followed by a real ServerFire, which spends server ammo.
	// Reject clients that send hits without firing (would otherwise never run out of ammo).
	if (UnmatchedScoreRequests > FMath::CeilToInt(BurstShots)) return false;

	// Leaky-bucket rate limit with a burst allowance so honest jittered/bunched requests still pass
	const float Cost = Weapon->FireDelay * MinRequestIntervalScale;
	const float Elapsed = static_cast<float>(FMath::Max(Now - LastScoreRequestTime, 0.0));
	const float NewDebt = FMath::Max(ScoreRequestDebt - Elapsed, 0.f) + Cost;
	if (NewDebt > Cost + FMath::Max(RequestJitterTolerance, BurstShots * Cost)) return false;
	ScoreRequestDebt = NewDebt;
	LastScoreRequestTime = Now;
	++UnmatchedScoreRequests;
	return true;
}

void ULagCompensationComponent::NoteServerShot()
{
	UnmatchedScoreRequests = FMath::Max(UnmatchedScoreRequests - 1, 0);
}

void ULagCompensationComponent::GrantProjectileCredit()
{
	if (GetWorld() == nullptr) return;
	const double Now = GetWorld()->GetTimeSeconds();
	while (ProjectileCredits.Num() > 0 && (ProjectileCredits[0] < Now - MaxRecordTime || ProjectileCredits.Num() >= MaxProjectileCredits))
	{
		ProjectileCredits.RemoveAt(0);
	}
	ProjectileCredits.Add(Now);
}

bool ULagCompensationComponent::ConsumeProjectileCredit()
{
	if (GetWorld() == nullptr) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	while (ProjectileCredits.Num() > 0 && ProjectileCredits[0] < Now - MaxRecordTime)
	{
		ProjectileCredits.RemoveAt(0);
	}
	if (ProjectileCredits.Num() == 0) return false;
	ProjectileCredits.RemoveAt(0);
	return true;
}

void ULagCompensationComponent::ProjectileServerScoreRequest_Implementation(AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize100& IntialVelocity, float HitTime)
{
	if (!IsValidHitCharacter(HitCharacter) || !ValidateScoreRequest(TraceStart, HitTime, MaxProjectileTraceStartDistance, true, false)) return;
	FServerSideRewindResult Confirm = ProjectileServerSideRewind(HitCharacter, TraceStart, IntialVelocity, HitTime);

	if (Character && HitCharacter && Confirm.bHitConfirmed && Character->GetEqiuppedWeapon())
	{
		const float BaseDamage = Confirm.bHeadShot ? Character->GetEqiuppedWeapon()->GetHeadShotDamage() : Character->GetEqiuppedWeapon()->GetDamage();
		const float DamageToApply = Character->GetEqiuppedWeapon()->CalculateDamageWithFalloff(Confirm.HitDistance, BaseDamage);

		UGameplayStatics::ApplyDamage(
			HitCharacter,
			DamageToApply,
			Character->Controller,
			Character->GetEqiuppedWeapon(),
			UDamageType::StaticClass()
		);
	}
}


FShotgunServerSideRewindResult ULagCompensationComponent::ShotgunServerSideRewind(const TArray<AShooterCharacter*>& HitCharacters, const FVector_NetQuantize& TraceStart, const TArray<FVector_NetQuantize>& HitLocations, float HitTime)
{
	TArray<FFramePackage> FramesToCheck;

	for (AShooterCharacter* HitCharacter : HitCharacters)
	{
		FramesToCheck.Add(GetFrameToCheck(HitCharacter, HitTime));
	}

	return ShotgunConfirmHit(FramesToCheck, TraceStart, HitLocations);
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

void ULagCompensationComponent::ServerScoreRequest_Implementation(AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize& HitLocation, float HitTime)
{
	if (!IsValidHitCharacter(HitCharacter) || !ValidateScoreRequest(TraceStart, HitTime, MaxTraceStartDistance, false, false)) return;
	FServerSideRewindResult Confirm = ServerSideRewind(HitCharacter, TraceStart, HitLocation, HitTime);

	if (Character && HitCharacter && Character->GetEqiuppedWeapon() && Confirm.bHitConfirmed)
	{
		const float BaseDamage = Confirm.bHeadShot ? Character->GetEqiuppedWeapon()->GetHeadShotDamage() : Character->GetEqiuppedWeapon()->GetDamage();
		const float DamageToApply = Character->GetEqiuppedWeapon()->CalculateDamageWithFalloff(Confirm.HitDistance, BaseDamage);

		UGameplayStatics::ApplyDamage(
			HitCharacter,
			DamageToApply,
			Character->Controller,
			Character->GetEqiuppedWeapon(),
			UDamageType::StaticClass()
		);
	}
}
void ULagCompensationComponent::ShotgunServerScoreRequest_Implementation(const TArray<AShooterCharacter*>& HitCharacters, const FVector_NetQuantize& TraceStart, const TArray<FVector_NetQuantize>& HitLocations, float HitTime)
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
	if (!ValidateScoreRequest(TraceStart, HitTime, MaxTraceStartDistance, false, true)) return;

	FShotgunServerSideRewindResult Confirm = ShotgunServerSideRewind(ValidHitCharacters, TraceStart, HitLocations, HitTime);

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
		if (TotalDamage <= 0.f) continue;
		UGameplayStatics::ApplyDamage(
			HitCharacter,
			TotalDamage,
			Character->Controller,
			ShooterWeapon,
			UDamageType::StaticClass()
		);
	}
}
FFramePackage ULagCompensationComponent::InterpBetweenFrames(const FFramePackage& OlderFrame, const FFramePackage& YoungerFrame, float HitTime)
{
	const float Distance = YoungerFrame.Time - OlderFrame.Time;
	const float InterpFraction = FMath::Clamp((HitTime - OlderFrame.Time) / Distance, 0.f, 1.f);

	FFramePackage InterpFramePackage;
	InterpFramePackage.Time = HitTime;

	for (auto& YoungerPair : YoungerFrame.HitBoxInfo)
	{
		const FName& BoxInfoName = YoungerPair.Key;

		const FBoxInformation& OlderBox = OlderFrame.HitBoxInfo[BoxInfoName];
		const FBoxInformation& YoungerBox = YoungerFrame.HitBoxInfo[BoxInfoName];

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
			HitBoxPair.Value->SetWorldLocation(Package.HitBoxInfo[HitBoxPair.Key].Location);
			HitBoxPair.Value->SetWorldRotation(Package.HitBoxInfo[HitBoxPair.Key].Rotation);
			HitBoxPair.Value->SetBoxExtent(Package.HitBoxInfo[HitBoxPair.Key].BoxExtent);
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
			HitBoxPair.Value->SetWorldLocation(Package.HitBoxInfo[HitBoxPair.Key].Location);
			HitBoxPair.Value->SetWorldRotation(Package.HitBoxInfo[HitBoxPair.Key].Rotation);
			HitBoxPair.Value->SetBoxExtent(Package.HitBoxInfo[HitBoxPair.Key].BoxExtent);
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

FServerSideRewindResult ULagCompensationComponent::ConfirmHit(const FFramePackage& Package, AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize& HitLocation)
{
	if(HitCharacter == nullptr) return FServerSideRewindResult();

	FFramePackage CurrentFrame;
	CacheBoxPosition(HitCharacter, CurrentFrame);
	MoveBoxes(HitCharacter, Package);
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::NoCollision);

	//Enabling Collision for head First
	UBoxComponent* HeadBox = HitCharacter->HitCollisionBoxies[FName("head")];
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

		if (ConfirmHitResult.bBlockingHit)//Head hit return early 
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
			if (ConfirmHitResult.bBlockingHit)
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
				ResetHitBoxes(HitCharacter, CurrentFrame);
				EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
				return FServerSideRewindResult{ true, false, HitDistance };
			}
		}
	}
	ResetHitBoxes(HitCharacter, CurrentFrame);
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
	return FServerSideRewindResult{ false, false, 0.f };
}
FServerSideRewindResult ULagCompensationComponent::ProjectileConfirmHit(const FFramePackage& Package, AShooterCharacter* HitCharacter, const FVector_NetQuantize& TraceStart, const FVector_NetQuantize100& IntialVelocity, float HitTime)
{
	FFramePackage CurrentFrame;
	CacheBoxPosition(HitCharacter, CurrentFrame);
	MoveBoxes(HitCharacter, Package);
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::NoCollision);

	// Enable collision for the head first

	UBoxComponent* HeadBox = HitCharacter->HitCollisionBoxies[FName("head")];
	HeadBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	HeadBox->SetCollisionResponseToChannel(ECC_HitBox, ECollisionResponse::ECR_Block);
	FPredictProjectilePathParams PathParams;
	PathParams.bTraceWithCollision = true;
	PathParams.MaxSimTime = MaxRecordTime;
	PathParams.LaunchVelocity = IntialVelocity;
	PathParams.StartLocation = TraceStart;
	PathParams.SimFrequency = 15.f;
	PathParams.ProjectileRadius = 5.f;
	PathParams.TraceChannel = ECC_HitBox;
	PathParams.ActorsToIgnore.Add(GetOwner());

	FPredictProjectilePathResult PathResult;
	UGameplayStatics::PredictProjectilePath(this, PathParams, PathResult);

	if (PathResult.HitResult.bBlockingHit) // we hit head return early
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
		UGameplayStatics::PredictProjectilePath(this, PathParams, PathResult);
			if (PathResult.HitResult.bBlockingHit)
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
	}
	ResetHitBoxes(HitCharacter, CurrentFrame);
	EnableCharacterMeshCollision(HitCharacter, ECollisionEnabled::QueryAndPhysics);
	return FServerSideRewindResult{ false, false, 0.f };
}
FShotgunServerSideRewindResult ULagCompensationComponent::ShotgunConfirmHit(const TArray<FFramePackage>& FramePackages, const FVector_NetQuantize& TraceStart, const TArray<FVector_NetQuantize>& HitLocations)
{
	for (auto& Frame : FramePackages)
	{
		if (Frame.Character == nullptr)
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
		UBoxComponent* HeadBox = Frame.Character->HitCollisionBoxies[FName("head")];
		HeadBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		HeadBox->SetCollisionResponseToChannel(ECC_HitBox, ECollisionResponse::ECR_Block);
	}
	UWorld* World = GetWorld();
	TSet<int32> ConfirmedPellets;
	//check for head shots
	for (int32 PelletIndex = 0; PelletIndex < HitLocations.Num(); ++PelletIndex)
	{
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
			if (ShooterCharacter)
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
	//enabling Collision for all boxies but the head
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
		UBoxComponent* HeadBox = Frame.Character->HitCollisionBoxies[FName("head")];
		HeadBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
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
			if (ShooterCharacter)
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

