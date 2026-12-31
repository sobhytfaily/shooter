#include "DeathFallComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/Weapon/WeaponTypes.h"
#include "UObject/ConstructorHelpers.h"

UDeathFallComponent::UDeathFallComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	static ConstructorHelpers::FObjectFinder<UPhysicsAsset> Found(TEXT("/Game/BluePrints/Characters/PA_SoldierFall"));
	Joints = Found.Object;
}

USkeletalMeshComponent* UDeathFallComponent::GetBody() const
{
	const ACharacter* Who = Cast<ACharacter>(GetOwner());
	return Who ? Who->GetMesh() : nullptr;
}

FVector UDeathFallComponent::PushOf(const AShooterCharacter& Victim, const AController* By, const AActor* Causer, uint8 Cause)
{
	if (Causer == nullptr || Causer == &Victim) return FVector::ZeroVector;   // a fall
	const FVector Chest = Victim.GetActorLocation() + FVector(0.f, 0.f, 25.f);
	const bool bBlast = By == nullptr || Cause == AShooterCharacter::CauseGrenade || Cause == (uint8)EWeaponType::EWT_RocketLuncher || Cause == (uint8)EWeaponType::EWT_GranadeLuncher;
	const AActor* From = !bBlast && By->GetPawn() ? static_cast<const AActor*>(By->GetPawn()) : Causer;
	FVector Way = Chest - From->GetActorLocation();
	const float Far = Way.Size();
	if (Causer->IsA<ABomb>())
	{
		const float Share = FMath::Clamp((Far - 250.f) / (ABomb::KillReach - 250.f), 0.f, 1.f);
		return Way.GetSafeNormal2D() * FMath::Lerp(1250.f, 580.f, FMath::Sqrt(Share)) + FVector(0.f, 0.f, FMath::Lerp(760.f, 430.f, FMath::Sqrt(Share)));
	}
	if (bBlast)
	{
		// Away from it and off the ground
		Way = Way.GetSafeNormal2D() + FVector(0.f, 0.f, 0.75f);
		return Way.GetSafeNormal() * FMath::GetMappedRangeValueClamped(FVector2f(120.f, 800.f), FVector2f(620.f, 260.f), Far);
	}
	float Speed = 285.f;
	switch (Cause)
	{
	case (uint8)EWeaponType::EWT_Pistol:
	case (uint8)EWeaponType::EWT_SMG: Speed = 230.f; break;
	case (uint8)EWeaponType::EWT_LMG: Speed = 330.f; break;
	case AShooterCharacter::CauseKnife: Speed = 190.f; break;
	case (uint8)EWeaponType::EWT_SniperRifle: Speed = 480.f; break;
	case (uint8)EWeaponType::EWT_Marksman: Speed = 380.f; break;
	case (uint8)EWeaponType::EWT_ShotGun: Speed = FMath::GetMappedRangeValueClamped(FVector2f(300.f, 1500.f), FVector2f(560.f, 280.f), Far); break;
	default: break;
	}
	Way = Way.GetSafeNormal();
	Way.Z = FMath::Clamp(Way.Z, -0.35f, 0.35f);
	return Way * Speed;
}

bool UDeathFallComponent::Begin(const FVector& Push, const FVector& Moving, bool bHead)
{
	USkeletalMeshComponent* Body = GetBody();
	if (Body == nullptr || Joints == nullptr || Body->GetSkeletalMeshAsset() == nullptr || GetNetMode() == NM_DedicatedServer || IsFalling()) return false;
	Age = 0.f;

	if (const AShooterCharacter* Who = Cast<AShooterCharacter>(GetOwner()); Who && Who->GetKnife()) Who->GetKnife()->ShowGloves();   // the player's own body is seen from now on
	Body->bPauseAnims = true;   // the pose of this moment is what the muscles hold on to
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->SetPhysicsAsset(Joints, true);
	// Falls on the ground, walls and props; in nobody's way: not players, not bullets, not the guns on the ground
	Body->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Body->SetCollisionObjectType(ECC_Pawn);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	for (const ECollisionChannel Each : { ECC_WorldStatic, ECC_WorldDynamic, ECC_PhysicsBody, ECC_Destructible }) Body->SetCollisionResponseToChannel(Each, ECR_Block);
	Body->SetAllBodiesSimulatePhysics(true);
	Body->SetAllBodiesPhysicsBlendWeight(1.f);
	Body->SetAllUseCCD(true);
	// Looser shoulders than the mannequin has, or an arm stays up in the air
	for (const TCHAR* Arm : { TEXT("upperarm_l"), TEXT("upperarm_r") }) Body->SetAngularLimits(Arm, 100.f, 50.f, 65.f);

	Body->bUpdateJointsFromAnimation = true;
	Body->SetAllMotorsAngularPositionDrive(true, true);
	Body->SetAllMotorsAngularVelocityDrive(true, true);
	Hold(1.f);
	Body->UpdateRBJointMotors();

	if (Push.SizeSquared() > FMath::Square(Flung))
	{
		Fling(Push, Moving);
		Body->WakeAllRigidBodies();
		SetComponentTickEnabled(true);
		return true;
	}
	// On with the speed it had, then the hit: most of it where it struck, so the body turns and folds
	Body->SetAllPhysicsLinearVelocity(Moving.GetClampedToMaxSize(900.f));
	if (!Push.IsNearlyZero())
	{
		// A headshot snaps the head back and the rest drops where it stands
		Body->AddImpulseToAllBodiesBelow(Push * (bHead ? 0.3f : 0.45f), TEXT("pelvis"), true, true);
		Body->AddImpulse(Push * (bHead ? 0.2f : 0.7f), TEXT("spine_02"), true);
		if (bHead) Body->AddImpulse(Push * 1.4f, TEXT("head"), true);
		else Body->AddImpulse(Push * 0.6f, FMath::RandBool() ? TEXT("upperarm_l") : TEXT("upperarm_r"), true);
	}
	// The knees give way, one before the other
	const FVector Ahead = GetOwner()->GetActorForwardVector() * Knees;
	const float First = FMath::RandBool() ? 1.f : 0.55f, Second = 1.55f - First;
	Body->AddImpulseAtLocation(Ahead * First * Body->GetBoneMass(TEXT("thigh_l")), Body->GetBoneLocation(TEXT("calf_l")), TEXT("thigh_l"));
	Body->AddImpulseAtLocation(Ahead * Second * Body->GetBoneMass(TEXT("thigh_r")), Body->GetBoneLocation(TEXT("calf_r")), TEXT("thigh_r"));
	Body->WakeAllRigidBodies();
	SetComponentTickEnabled(true);
	return true;
}

/** Off the ground as one, head first away from the bomb, arms and legs loose. The dice come from the push, so every machine throws the same */
void UDeathFallComponent::Fling(const FVector& Push, const FVector& Moving)
{
	USkeletalMeshComponent* Body = GetBody();
	const FVector Out = Push.GetSafeNormal2D();
	FRandomStream Dice(HashCombine(GetTypeHash(FMath::RoundToInt32(Push.X)), GetTypeHash(FMath::RoundToInt32(Push.Y))));
	const FVector Turn = FVector::CrossProduct(FVector::UpVector, Out) * Dice.FRandRange(2.8f, 5.6f) + FVector::UpVector * Dice.FRandRange(-2.2f, 2.2f) + Out * Dice.FRandRange(-1.8f, 1.8f);
	const FVector Middle = Body->GetBoneLocation(TEXT("pelvis")), Along = Moving.GetClampedToMaxSize(500.f) * 0.4f + Push;
	for (FBodyInstance* Each : Body->Bodies)
	{
		if (Each == nullptr || !Each->IsValidBodyInstance()) continue;
		const FVector Loose(Dice.FRandRange(-70.f, 70.f), Dice.FRandRange(-70.f, 70.f), Dice.FRandRange(-50.f, 90.f));
		Each->SetLinearVelocity(Along + FVector::CrossProduct(Turn, Each->GetCOMPosition() - Middle) + Loose, false);
		Each->SetAngularVelocityInRadians(Turn, false);
	}
}

void UDeathFallComponent::Hold(float Share)
{
	if (USkeletalMeshComponent* Body = GetBody()) Body->SetAllMotorsAngularDriveParams(Grip * Share, FMath::Lerp(Drag, Grip * 0.1f, Share), 0.f);
}

void UDeathFallComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Age += DeltaTime;
	const float Left = FMath::Clamp(1.f - Age / GripSeconds, 0.f, 1.f);
	if (Left > 0.f || Age - DeltaTime < GripSeconds) Hold(Left * Left);
	// Heard once, when the ground takes the fall away from the hips
	USkeletalMeshComponent* Body = DownSpeed >= 0.f && Age > 0.12f ? GetBody() : nullptr;
	if (Body && Body->IsSimulatingPhysics())
	{
		const float Down = -Body->GetPhysicsLinearVelocity().Z;
		if (DownSpeed > 120.f && Down < DownSpeed * 0.45f)
		{
			UShooterAudioSubsystem* Audio = GetNetMode() != NM_DedicatedServer ? UShooterAudioSubsystem::Get(this) : nullptr;
			if (Audio) Audio->PlayDown(Body->Bounds.Origin, FMath::GetMappedRangeValueClamped(FVector2D(120.f, 600.f), FVector2D(0.55f, 1.f), DownSpeed));
			DownSpeed = -1.f;
		}
		else DownSpeed = FMath::Max(DownSpeed, Down);
	}
	if (Left <= 0.f && (DownSpeed < 0.f || Age > HearSeconds)) SetComponentTickEnabled(false);
}
