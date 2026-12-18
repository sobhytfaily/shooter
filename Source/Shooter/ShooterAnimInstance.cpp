// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterAnimInstance.h"
#include "ShooterCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "Weapon.h"
#include "Shooter/CombatState.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Animation/AnimNotifies/AnimNotify_PlaySound.h"
#include "TwoBoneIK.h"

bool UShooterAnimInstance::HandleNotify(const FAnimNotifyEvent& AnimNotifyEvent)
{
	const UAnimNotify_PlaySound* Play = Cast<UAnimNotify_PlaySound>(AnimNotifyEvent.Notify);
	const APawn* Pawn = TryGetPawnOwner();
	// Bots are locally controlled on the host and must stay in 3D
	if (Play == nullptr || Play->Sound == nullptr || Pawn == nullptr || !Pawn->IsLocallyControlled() || !Pawn->IsPlayerControlled())
	{
		return Super::HandleNotify(AnimNotifyEvent);
	}
	UGameplayStatics::PlaySound2D(Pawn, Play->Sound, Play->VolumeMultiplier * OwnSoundVolume, Play->PitchMultiplier);
	return true;
}

void FShooterAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UShooterAnimInstance* Shooter = Cast<UShooterAnimInstance>(InAnimInstance);
	HandsPush = Shooter ? Shooter->GetHandsPush() : FVector::ZeroVector;
}

void FShooterAnimInstanceProxy::PushHands(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	static const FName Names[2][3] = { { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l") }, { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r") } };

	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);
	FCompactPoseBoneIndex Index[2][3] = { { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) }, { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) } };
	FTransform Arm[2][3];
	double Share = 1.;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Names[Side][i]);
			if (PoseIndex == INDEX_NONE) return;
			Index[Side][i] = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex));
			if (!Index[Side][i].IsValid()) return;   // dropped at this level of detail
			Arm[Side][i] = Pose.GetComponentSpaceTransform(Index[Side][i]);
		}
		// Neither elbow may lock: both hands stop where the shorter reach ends, or they would come off the gun
		const double Reach = 0.95 * (FVector::Dist(Arm[Side][0].GetLocation(), Arm[Side][1].GetLocation()) + FVector::Dist(Arm[Side][1].GetLocation(), Arm[Side][2].GetLocation()));
		const FVector Shoulder = Arm[Side][0].GetLocation();
		while (Share > 0. && FVector::Dist(Shoulder, Arm[Side][2].GetLocation() + HandsPush * Share) > Reach) Share -= 0.05;
	}
	if (Share <= 0.) return;

	TArray<FBoneTransform> Moved;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FQuat HandRotation = Arm[Side][2].GetRotation();
		const FVector Target = Arm[Side][2].GetLocation() + HandsPush * Share;
		// Elbows point down and a little out
		const FVector Pole = (Arm[Side][0].GetLocation() + Target) * 0.5 + FVector(Side == 0 ? 12. : -12., 0., -60.);
		AnimationCore::SolveTwoBoneIK(Arm[Side][0], Arm[Side][1], Arm[Side][2], Pole, Target, false, 1., 1.);
		Arm[Side][2].SetRotation(HandRotation);
		for (int32 i = 0; i < 3; ++i) Moved.Emplace(Index[Side][i], Arm[Side][i]);
	}
	Moved.Sort(FCompareBoneTransformIndex());
	Pose.LocalBlendCSBoneTransforms(Moved, 1.f);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
}

bool FShooterAnimInstanceProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	if (!HandsPush.IsNearlyZero(0.05)) PushHands(Output);

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const FVector Up = GetComponentTransform().InverseTransformVectorNoScale(FVector::UpVector);
	static const FName Toes[] = { TEXT("ball_l"), TEXT("ball_r") };
	for (const FName& Name : Toes)
	{
		const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Name);
		if (PoseIndex == INDEX_NONE) continue;
		const FCompactPoseBoneIndex Toe = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex));
		if (!Toe.IsValid()) continue;   // dropped at this level of detail

		const FCompactPoseBoneIndex Foot = Bones.GetParentBoneIndex(Toe);
		FQuat FootNow = FQuat::Identity, FootRest = FQuat::Identity;
		for (FCompactPoseBoneIndex Bone = Foot; Bone.IsValid(); Bone = Bones.GetParentBoneIndex(Bone))
		{
			FootNow = Output.Pose[Bone].GetRotation() * FootNow;
			FootRest = Bones.GetRefPoseTransform(Bone).GetRotation() * FootRest;
		}
		// At rest the mesh stands upright facing +Y. With the heel up, the toe bends back toward flat.
		const FVector Forward = FootNow.RotateVector(FootRest.UnrotateVector(FVector::YAxisVector));
		const double HeelUp = FMath::Asin(FMath::Clamp(-FVector::DotProduct(Forward, Up), -1., 1.));
		const FQuat Bend(FootRest.UnrotateVector(FVector::XAxisVector), FMath::Clamp(HeelUp * 0.8, 0., FMath::DegreesToRadians(32.)));
		const FTransform& Rest = Bones.GetRefPoseTransform(Toe);
		Output.Pose[Toe] = FTransform((Bend * Rest.GetRotation()).GetNormalized(), Rest.GetTranslation(), Rest.GetScale3D());
	}
	return true;
}

void UShooterAnimInstance::UpdateHandsPush(float DeltaTime)
{
	// First person draws its own arms from this pose and already has its own pistol hold
	const bool bOwnFirstPerson = ShooterCharacter->inFirst && ShooterCharacter->IsLocallyControlled() && ShooterCharacter->IsPlayerControlled();
	const bool bPistol = EquippedWeapon && EquippedWeapon->GetWeaponType() == EWeaponType::EWT_Pistol;
	const bool bHold = bPistol && !bOwnFirstPerson && !bElimed && !bIsSprinting && !bHoldingTheFlag;
	PistolAlpha = bOwnFirstPerson ? 0.f : FMath::FInterpTo(PistolAlpha, bHold ? 1.f : 0.f, DeltaTime, 12.f);
	PistolOffset = FMath::VInterpTo(PistolOffset, bAiming ? PistolAimOffset : PistolHoldOffset, DeltaTime, 12.f);
	const FVector World = ShooterCharacter->GetSeenAimRotation().RotateVector(PistolOffset * PistolAlpha * ShooterCharacter->GetLyraGripAlpha());
	HandsPush = GetSkelMeshComponent() ? GetSkelMeshComponent()->GetComponentTransform().InverseTransformVectorNoScale(World) : FVector::ZeroVector;
}

void UShooterAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	ShooterCharacter = Cast<AShooterCharacter>(TryGetPawnOwner());
}
void UShooterAnimInstance::NativeUpdateAnimation(float DeltaTime)
{
	Super::NativeUpdateAnimation(DeltaTime);
	if (ShooterCharacter == nullptr)
	{
		ShooterCharacter = Cast<AShooterCharacter>(TryGetPawnOwner());
	}
	if (ShooterCharacter == nullptr) return;

	// Set sprint animation play rate
	bIsSprinting = ShooterCharacter->IsSprinting();
	SprintAnimPlayRate = bIsSprinting ? ShooterCharacter->SprintAnimationPlayRate : 1.0f;

	// DON'T use GlobalAnimRateScale - it affects montages (fire, reload) and causes jitter!
	// Instead, the sprint play rate should be applied in the AnimBP to ONLY the locomotion blend space
	// Leave this commented out:
	// if (USkeletalMeshComponent* SkelMesh = ShooterCharacter->GetMesh())
	// {
	// 	SkelMesh->GlobalAnimRateScale = SprintAnimPlayRate;
	// }

		FVector Velocity = ShooterCharacter->GetVelocity();
		Velocity.Z = 0.f;
		speed = Velocity.Size();
		IsInAir = ShooterCharacter->GetCharacterMovement()->IsFalling();
		isAccerlating = ShooterCharacter->GetCharacterMovement()->GetCurrentAcceleration().Size() > 0.f ? true : false;
		// Bots: AI movement can report no acceleration while moving; never leave them in the idle pose while gliding
		if (!isAccerlating && speed > 20.f && !ShooterCharacter->IsPlayerControlled())
		{
			isAccerlating = true;
		}
		bWeaponEquipped = ShooterCharacter->IsWeaponEquipped();
		EquippedWeapon = ShooterCharacter->GetEqiuppedWeapon();
		bIsCrouched = ShooterCharacter->bIsCrouched;
		bAiming = ShooterCharacter->IsAiming();
		TurningInPlace = ShooterCharacter->GetTurningInPlace();
		bRotateRootBone = ShooterCharacter->ShouldRotateRootBone();
		bElimed = ShooterCharacter->IsElimed();
		bHoldingTheFlag = ShooterCharacter->IsHoldingTheFlag();

		// Sprint animation (ground only: jumping / falling plays the normal jump states)
		bIsSprinting = ShooterCharacter->IsSprinting() && !IsInAir;
		SprintAnimPlayRate = bIsSprinting ? ShooterCharacter->SprintAnimationPlayRate : 1.0f;

		//Offset Yaw for Strafing
		FRotator AimRotation = ShooterCharacter->GetSeenAimRotation();
		FRotator MovementRotation = UKismetMathLibrary::MakeRotFromX(ShooterCharacter->GetVelocity());
		FRotator DeltaRot = UKismetMathLibrary::NormalizedDeltaRotator(MovementRotation, AimRotation);
		// Nearly stopped there is no direction: keep the last one instead of swinging to world north
		if (speed > 20.f) DeltaRotation = FMath::RInterpTo(DeltaRotation, DeltaRot, DeltaTime, 12.f);
		YawOffset = DeltaRotation.Yaw;

		// Directional sprint warp (lower body toward velocity, spine back toward aim)
		{
			float TargetWarp = 0.f;
			if (bIsSprinting && speed > 50.f)
			{
				const float VelYaw = Velocity.Rotation().Yaw;
				TargetWarp = FMath::Clamp(FMath::FindDeltaAngleDegrees(ShooterCharacter->GetActorRotation().Yaw, VelYaw), -90.f, 90.f);
			}
			SprintWarpYaw = FMath::FInterpTo(SprintWarpYaw, TargetWarp, DeltaTime, 10.f);
			SprintSpineYaw = -SprintWarpYaw / 3.f;
		}
		//Offset Lean
		CharacterRotationLastFrame = CharacterRotation;
		CharacterRotation = ShooterCharacter->GetActorRotation();
		const FRotator Delta = UKismetMathLibrary::NormalizedDeltaRotator(CharacterRotation, CharacterRotationLastFrame);
		const float target = DeltaTime > SMALL_NUMBER ? Delta.Yaw / DeltaTime : 0.f;
		const float Interp = FMath::FInterpTo(Lean, target, DeltaTime, 6.f);
		Lean = FMath::Clamp(Interp, -90.f, 90.f);
		AO_Yaw = ShooterCharacter->GetAO_Yaw();
		AO_Pitch = ShooterCharacter->GetAO_Pitch();


		if (bWeaponEquipped && EquippedWeapon && EquippedWeapon->GetWeaponMesh() && ShooterCharacter->GetMesh())
		{
			LeftHandTransform = EquippedWeapon->GetLeftHandGrip(ShooterCharacter->GetLyraGripAlpha());
			FVector OutPosition;
			FRotator OutRotation;
			ShooterCharacter->GetMesh()->TransformToBoneSpace(FName("hand_r"), LeftHandTransform.GetLocation(), LeftHandTransform.Rotator(), OutPosition, OutRotation);
			LeftHandTransform.SetLocation(OutPosition);
			LeftHandTransform.SetRotation(FQuat(OutRotation));
			if (ShooterCharacter->IsLocallyControlled())
			{
				bLocallyControlled = true;
				FRotator LookAtRotation;
				if (ShooterCharacter->UsesLyraGrip())
				{
					// Absolute solve: barrel on the target and the gun upright, then whatever hand rotation gives that.
					// (Nudging last frame's hand instead leaves the roll free, and the gun slowly ends up on its side.)
					USkeletalMeshComponent* WMesh = EquippedWeapon->GetWeaponMesh();
					const FQuat Hand = ShooterCharacter->GetMesh()->GetSocketQuaternion(FName("hand_r"));
					const FQuat HandToGun = Hand.Inverse() * WMesh->GetComponentQuat();
					const FVector Aim = ShooterCharacter->GetBaseAimRotation().Vector();
					FVector ToTarget = ShooterCharacter->GetHitTarget() - WMesh->GetSocketLocation(FName("MuzzleFlash"));
					// Very close or behind-the-muzzle targets would fold the wrist: fall back to the aim direction
					const float Dist = ToTarget.Size();
					ToTarget = Dist > 1.f ? ToTarget / Dist : Aim;
					if ((ToTarget | Aim) < 0.9f) ToTarget = Aim;
					else ToTarget = FMath::Lerp(Aim, ToTarget, FMath::GetMappedRangeValueClamped(FVector2D(100.f, 300.f), FVector2D(0.f, 1.f), Dist)).GetSafeNormal();
					// The point under the crosshair jumps between near and far things: ease across, but never lag behind the view itself
					const FQuat View = ShooterCharacter->GetBaseAimRotation().Quaternion();
					AimInView = FMath::VInterpTo(AimInView, View.UnrotateVector(ToTarget), DeltaTime, 9.f);
					ToTarget = View.RotateVector(AimInView).GetSafeNormal();
					const FQuat Gun = FRotationMatrix::MakeFromYZ(ToTarget, FVector::UpVector).ToQuat();   // gun meshes: +Y barrel, +Z up
					LookAtRotation = (Gun * HandToGun.Inverse()).Rotator();
				}
				else
				{
					FTransform RightHandTransform = EquippedWeapon->GetWeaponMesh()->GetSocketTransform(FName("Hand_R"), ERelativeTransformSpace::RTS_World);
					LookAtRotation = UKismetMathLibrary::FindLookAtRotation(RightHandTransform.GetLocation(), RightHandTransform.GetLocation() + (RightHandTransform.GetLocation() - ShooterCharacter->GetHitTarget()));
				}
				RightHandRotation = FMath::RInterpTo(RightHandRotation, LookAtRotation, DeltaTime, 100.f);
			}
		}

		UpdateHandsPush(DeltaTime);

		// Safe checks for Combat component access
		ECombatState CombatState = ShooterCharacter->GetCombatState();
		bUseFabrick = CombatState == ECombatState::ECS_Unoccupied;
		bool bFabrickOverride =
			ShooterCharacter->IsLocallyControlled() &&
			CombatState != ECombatState::ECS_ThrowingGernade &&
			ShooterCharacter->bFinishedSwaping;
		if (bFabrickOverride)
		{
			bUseFabrick = !ShooterCharacter->IsLocallyReloading();
		}
			bUseAimOffsets = CombatState == ECombatState::ECS_Unoccupied && !ShooterCharacter->getDisabledGameplay();
			bTransformRightHand = CombatState == ECombatState::ECS_Unoccupied && !ShooterCharacter->getDisabledGameplay();
			if (bIsSprinting)
			{
				// Weapon in the run-carry pose: no aim offset / hand-to-target rotation while sprinting
				bUseAimOffsets = false;
				bTransformRightHand = false;
			}
		}
