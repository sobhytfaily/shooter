// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterAnimInstance.h"
#include "Shooter/Search/Bomb.h"
#include "ShooterCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "Weapon.h"
#include "Shooter/CombatState.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Animation/AnimNotifies/AnimNotify_PlaySound.h"
#include "TwoBoneIK.h"
#include "Animation/AnimSequence.h"
#include "UObject/ConstructorHelpers.h"

bool UShooterAnimInstance::HandleNotify(const FAnimNotifyEvent& AnimNotifyEvent)
{
	const UAnimNotify_PlaySound* Play = Cast<UAnimNotify_PlaySound>(AnimNotifyEvent.Notify);
	const APawn* Pawn = TryGetPawnOwner();
	if (Play == nullptr || Play->Sound == nullptr || Pawn == nullptr) return Super::HandleNotify(AnimNotifyEvent);
	if (Play->Sound->GetName().StartsWith(TEXT("SCue_FS_")))
	{
		// Every foot on the ground goes through one place, which knows the surface, the pace and who is listening
		if (ShooterCharacter && ShooterCharacter->GetWorld() && ShooterCharacter->GetWorld()->IsGameWorld()) ShooterCharacter->PlayFootstep();
		return true;
	}
	// Bots are locally controlled on the host and must stay in 3D
	if (!Pawn->IsLocallyControlled() || !Pawn->IsPlayerControlled())
	{
		// Without a distance model the pins, clothes and magazines of everybody would be heard across the whole map
		UShooterAudioSubsystem* Audio = Play->Sound->GetAttenuationSettingsToApply() == nullptr ? UShooterAudioSubsystem::Get(Pawn) : nullptr;
		if (Audio == nullptr) return Super::HandleNotify(AnimNotifyEvent);
		UGameplayStatics::PlaySoundAtLocation(Pawn, Play->Sound, Pawn->GetActorLocation(), FRotator::ZeroRotator, Play->VolumeMultiplier, Play->PitchMultiplier, 0.f, Audio->GetBodyAttenuation());
		return true;
	}
	UGameplayStatics::PlaySound2D(Pawn, Play->Sound, Play->VolumeMultiplier * OwnSoundVolume, Play->PitchMultiplier);
	return true;
}

static constexpr float BombBend = 48.f;   // degrees, over the bomb

void FShooterAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UShooterAnimInstance* Shooter = Cast<UShooterAnimInstance>(InAnimInstance);
	HandsPush = Shooter ? Shooter->GetHandsPush() : FVector::ZeroVector;
	LoadingShare = Shooter ? Shooter->GetLoadingFist(LoadingFist) : 0.f;
	FingerCurl = Shooter ? Shooter->GetFingerCurl() : FVector4(0., 0., 0., 0.);
	StrideScale = Shooter ? Shooter->GetStrideScale() : 1.f;
	StrideDirection = Shooter ? Shooter->GetStrideDirection() : FVector::ForwardVector;
	LeanAngle = 0.f;
	if (Shooter) Rungs = Shooter->GetClimb();
	if (Shooter) Work = Shooter->GetBombWork();
	if (const AShooterCharacter* Character = InAnimInstance ? Cast<AShooterCharacter>(InAnimInstance->TryGetPawnOwner()) : nullptr)
	{
		LeanAngle = FMath::DegreesToRadians(32.f) * Character->GetLeanAlpha();
		LeanAxis = InAnimInstance->GetSkelMeshComponent()->GetComponentTransform().InverseTransformVectorNoScale(FRotator(0.f, Character->GetBaseAimRotation().Yaw, 0.f).Vector());
	}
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

void FShooterAnimInstanceProxy::CarryRocket(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	static const FName Names[] = { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("index_02_l"), TEXT("thumb_03_l") };
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);
	TArray<FCompactPoseBoneIndex, TInlineAllocator<5>> Index;
	FTransform Arm[5];
	for (int32 i = 0; i < 5; ++i)
	{
		const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Names[i]);
		if (PoseIndex == INDEX_NONE) return;
		Index.Add(Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex)));
		if (!Index[i].IsValid()) return;   // dropped at this level of detail
		Arm[i] = Pose.GetComponentSpaceTransform(Index[i]);
	}
	const FQuat HandRotation = Arm[2].GetRotation();
	const FVector Shoulder = Arm[0].GetLocation();
	FVector Target = Arm[2].GetLocation() + (LoadingFist - (Arm[3].GetLocation() + Arm[4].GetLocation()) * 0.5) * LoadingShare;
	const double Reach = 0.97 * (FVector::Dist(Shoulder, Arm[1].GetLocation()) + FVector::Dist(Arm[1].GetLocation(), Arm[2].GetLocation()));
	Target = Shoulder + (Target - Shoulder).GetClampedToMaxSize(Reach);
	AnimationCore::SolveTwoBoneIK(Arm[0], Arm[1], Arm[2], (Shoulder + Target) * 0.5 + FVector(20., 0., -60.), Target, false, 1., 1.);
	Arm[2].SetRotation(HandRotation);
	TArray<FBoneTransform> Moved;
	for (int32 i = 0; i < 3; ++i) Moved.Emplace(Index[i], Arm[i]);
	Moved.Sort(FCompareBoneTransformIndex());
	Pose.LocalBlendCSBoneTransforms(Moved, 1.f);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
}

void FShooterAnimInstanceProxy::CloseFingers(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	static const FName Names[4][3] = {
		{ TEXT("index_01_l"), TEXT("index_02_l"), TEXT("index_03_l") }, { TEXT("middle_01_l"), TEXT("middle_02_l"), TEXT("middle_03_l") },
		{ TEXT("ring_01_l"), TEXT("ring_02_l"), TEXT("ring_03_l") }, { TEXT("pinky_01_l"), TEXT("pinky_02_l"), TEXT("pinky_03_l") } };
	for (int32 Finger = 0; Finger < 4; ++Finger)
	{
		FCompactPoseBoneIndex Index[3] = { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) };
		bool bAll = true;
		for (int32 i = 0; i < 3 && bAll; ++i)
		{
			const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Names[Finger][i]);
			if (PoseIndex != INDEX_NONE) Index[i] = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex));
			bAll = Index[i].IsValid();
		}
		if (!bAll) continue;   // dropped at this level of detail
		// Everything in the space of the hand. The way the finger already bends is the way it closes
		const FTransform A = Output.Pose[Index[0]], B = Output.Pose[Index[1]] * A, C = Output.Pose[Index[2]] * B;
		const FVector Axis = FVector::CrossProduct((B.GetLocation() - A.GetLocation()).GetSafeNormal(), (C.GetLocation() - B.GetLocation()).GetSafeNormal()).GetSafeNormal(0.0025);
		if (Axis.IsZero()) continue;
		const double Bend[3] = { FingerCurl.X + (Finger == 0 ? FingerCurl.W : 0.), FingerCurl.Y, FingerCurl.Z };
		const FQuat Now[3] = { A.GetRotation(), B.GetRotation(), C.GetRotation() };
		for (int32 i = 0; i < 3; ++i)
		{
			const FQuat Turn(Now[i].UnrotateVector(Axis), FMath::DegreesToRadians(Bend[i]));
			Output.Pose[Index[i]].SetRotation((Output.Pose[Index[i]].GetRotation() * Turn).GetNormalized());
		}
	}
}

void FShooterAnimInstanceProxy::ScaleStride(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	static const FName Names[2][3] = { { TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l") }, { TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r") } };
	const int32 PelvisPose = Bones.GetPoseBoneIndexForBoneName(TEXT("pelvis"));
	if (PelvisPose == INDEX_NONE) return;
	const FCompactPoseBoneIndex Pelvis = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PelvisPose));
	if (!Pelvis.IsValid()) return;

	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);
	FTransform PelvisNow = Pose.GetComponentSpaceTransform(Pelvis);
	FCompactPoseBoneIndex Index[2][3] = { { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) }, { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) } };
	FTransform Leg[2][3];
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Names[Side][i]);
			if (PoseIndex == INDEX_NONE) return;
			Index[Side][i] = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex));
			if (!Index[Side][i].IsValid()) return;   // dropped at this level of detail
			Leg[Side][i] = Pose.GetComponentSpaceTransform(Index[Side][i]);
		}
	}
	const FVector Hips = (Leg[0][0].GetLocation() + Leg[1][0].GetLocation()) * 0.5;
	// Longer steps need lower hips. Steady over the whole step: following the legs frame by frame makes the body shake
	const FVector Lower(0., 0., -6.5 * FMath::Clamp((StrideScale - 1.f) / 0.4f, 0.f, 1.f));
	FVector Target[2];
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Hip = Leg[Side][0].GetLocation() + Lower, Foot = Leg[Side][2].GetLocation();
		Target[Side] = Foot + StrideDirection * FVector::DotProduct(Foot - Hips, StrideDirection) * (StrideScale - 1.f);
		// Nearly out of reach: ease towards the full length of the leg instead of snapping straight
		const double Length = FVector::Dist(Leg[Side][0].GetLocation(), Leg[Side][1].GetLocation()) + FVector::Dist(Leg[Side][1].GetLocation(), Foot);
		const FVector Way = Target[Side] - Hip;
		const double Far = Way.Size(), Soft = Length * 0.07, Free = Length * 0.995 - Soft;
		if (Far > Free) Target[Side] = Hip + Way / Far * (Free + Soft * (1. - FMath::Exp(-(Far - Free) / Soft)));
	}
	PelvisNow.AddToTranslation(Lower);
	TArray<FBoneTransform> Moved;
	Moved.Emplace(Pelvis, PelvisNow);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (FTransform& Bone : Leg[Side]) Bone.AddToTranslation(Lower);
		const FQuat FootRotation = Leg[Side][2].GetRotation();
		// The knee keeps bending the way it bends in the clip
		const FVector Middle = (Leg[Side][0].GetLocation() + Leg[Side][2].GetLocation()) * 0.5;
		FVector Knee = Leg[Side][1].GetLocation() - Middle;
		Knee += FVector::YAxisVector * 10.;   // knees point ahead; without this a straight leg has no direction and flips about
		AnimationCore::SolveTwoBoneIK(Leg[Side][0], Leg[Side][1], Leg[Side][2], Leg[Side][1].GetLocation() + Knee.GetSafeNormal() * 60., Target[Side], false, 1., 1.);
		Leg[Side][2].SetRotation(FootRotation);
		for (int32 i = 0; i < 3; ++i) Moved.Emplace(Index[Side][i], Leg[Side][i]);
	}
	Moved.Sort(FCompareBoneTransformIndex());
	Pose.LocalBlendCSBoneTransforms(Moved, 1.f);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
}

void FShooterAnimInstanceProxy::LeanSideways(FPoseContext& Output, const FVector& Axis, float Angle) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	static const FName Spine[] = { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03") };
	const FQuat Turn(Axis, -Angle / UE_ARRAY_COUNT(Spine));
	for (const FName& Name : Spine)
	{
		const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Name);
		if (PoseIndex == INDEX_NONE) continue;
		const FCompactPoseBoneIndex Joint = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex));
		if (!Joint.IsValid()) continue;
		FQuat Parent = FQuat::Identity;
		for (FCompactPoseBoneIndex Bone = Bones.GetParentBoneIndex(Joint); Bone.IsValid(); Bone = Bones.GetParentBoneIndex(Bone)) Parent = Output.Pose[Bone].GetRotation() * Parent;
		Output.Pose[Joint].SetRotation((Parent.Inverse() * Turn * Parent * Output.Pose[Joint].GetRotation()).GetNormalized());
	}
}

bool FShooterAnimInstanceProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	if (!FMath::IsNearlyEqual(StrideScale, 1.f, 0.01f)) ScaleStride(Output);
	if (!HandsPush.IsNearlyZero(0.05)) PushHands(Output);
	if (LoadingShare > 0.f) CarryRocket(Output);
	if (!FingerCurl.IsNearlyZero3(0.1)) CloseFingers(Output);
	if (FMath::Abs(LeanAngle) > 0.002f) LeanSideways(Output, LeanAxis, LeanAngle);
	if (Work.Alpha > 0.f) WorkOnBomb(Output);
	if (Rungs.Alpha > 0.f && Rungs.Clip) Climb(Output);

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

UShooterAnimInstance::UShooterAnimInstance()
{
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Clip(TEXT("/Game/BluePrints/Characters/Animation/Animations/climbingLadder"));
	ClimbClip = Clip.Object;
}

void UShooterAnimInstance::UpdateClimb(float DeltaTime)
{
	const FLadder& Ladder = ShooterCharacter->GetLadder();
	const bool bOn = ShooterCharacter->IsClimbing() && Ladder.bValid && GetSkelMeshComponent();
	Rungs.Alpha = FMath::FInterpConstantTo(Rungs.Alpha, bOn ? 1.f : 0.f, DeltaTime, bOn ? 6.f : 8.f);
	Rungs.Clip = ClimbClip;
	if (!bOn) return;

	const FTransform& Mesh = GetSkelMeshComponent()->GetComponentTransform();
	const FVector Out = Ladder.Out, Up = FVector::UpVector, Right = FVector::CrossProduct(Up, -Out);   // as the climber sees it
	const float Step = FMath::Max(Ladder.Step, 10.f), Feet = Mesh.GetLocation().Z;
	const float Speed = ShooterCharacter->GetVelocity().Z;
	ClimbRest = FMath::FInterpConstantTo(ClimbRest, FMath::Abs(Speed) < 15.f ? 1.f : 0.f, DeltaTime, 6.f);

	// The height alone decides which rung each hand and foot is on: up, down and stopping all come out right.
	// Over two rungs of climbing every limb holds on for one and reaches past the other for the next. Left hand goes with right foot.
	const float Cycle = (Feet - Ladder.Rung.Z) / (2.f * Step);
	const int32 HandRung = FMath::Max(FMath::FloorToInt32(184.f / Step), 2);
	for (int32 i = 0; i < 4; ++i)
	{
		const bool bHand = i < 2, bLeft = i == 0 || i == 2;
		const float Offset = i == 0 || i == 3 ? 0.f : 0.5f;
		const float C = Cycle + Offset, Whole = FMath::FloorToFloat(C);
		float Reach = FMath::Clamp((C - Whole - 0.5f) / 0.5f, 0.f, 1.f);
		Reach = FMath::Lerp(Reach, Reach < 0.5f ? 0.f : 1.f, FMath::SmoothStep(0.f, 1.f, ClimbRest));
		const float Rung = 2.f * (Whole - Offset) + (bHand ? HandRung : 1) + 2.f * FMath::SmoothStep(0.f, 1.f, Reach);
		// Below the first rung stands the ground, above the last one is nothing to hold
		const float Z = FMath::Clamp(Ladder.Rung.Z + Rung * Step, Ladder.Rung.Z - 8.f, bHand ? Ladder.Top : Ladder.Top + 60.f);
		const float Away = FMath::Sin(UE_PI * Reach);
		const FVector Point = FVector(Ladder.Rung.X, Ladder.Rung.Y, Z) + Right * (bLeft ? -1.f : 1.f) * (bHand ? 17.f : 12.f)
			+ Out * (bHand ? 7.f + 7.f * Away : 15.f + 9.f * Away) + Up * (bHand ? -4.f : 10.f);
		Rungs.Limb[i] = Mesh.InverseTransformPosition(Point);
	}
	const float Beat = Cycle - FMath::FloorToFloat(Cycle);
	Rungs.Time = Beat;
	// The weight goes over the foot that stands
	const FVector Body = FVector(Ladder.Rung.X, Ladder.Rung.Y, Feet + 93.f) + Out * 47.f + Right * 3.f * FMath::Sin(UE_TWO_PI * Beat) * (1.f - ClimbRest);
	Rungs.Pelvis = Mesh.InverseTransformPosition(Body);
	Rungs.Out = Mesh.InverseTransformVectorNoScale(Out);
	Rungs.Turn = FQuat(FVector::UpVector, FMath::Atan2(Rungs.Out.Y, Rungs.Out.X) - UE_HALF_PI);   // the clip has its ladder at -Y

	const int32 Now = FMath::FloorToInt32(Cycle * 2.f);
	if (Now != ClimbStep && Rungs.Alpha > 0.5f) ShooterCharacter->PlayFootstep();
	ClimbStep = Now;
}

void FShooterAnimInstanceProxy::Climb(FPoseContext& Output)
{
	FPoseContext Clip(Output);
	{
		FAnimationPoseData Data(Clip);
		Rungs.Clip->GetAnimationPose(Data, FAnimExtractContext(double(Rungs.Time * Rungs.Clip->GetPlayLength()), false));
	}
	const FBoneContainer& Bones = Clip.Pose.GetBoneContainer();
	auto Find = [&](const FName& Name)
	{
		const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Name);
		return PoseIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex));
	};
	const FCompactPoseBoneIndex Pelvis = Find(TEXT("pelvis"));
	if (!Pelvis.IsValid()) return;
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Clip.Pose);
	TArray<FBoneTransform> Moved;
	FTransform Hips = Pose.GetComponentSpaceTransform(Pelvis);
	Hips.SetRotation((Rungs.Turn * Hips.GetRotation()).GetNormalized());
	Hips.SetLocation(Rungs.Pelvis);
	Moved.Emplace(Pelvis, Hips);
	Pose.LocalBlendCSBoneTransforms(Moved, 1.f);

	static const FName Names[4][3] = { { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l") }, { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r") },
		{ TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l") }, { TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r") } };
	const FVector Right = FVector::CrossProduct(FVector::UpVector, -Rungs.Out);
	Moved.Reset();
	for (int32 i = 0; i < 4; ++i)
	{
		FCompactPoseBoneIndex Index[3] = { Find(Names[i][0]), Find(Names[i][1]), Find(Names[i][2]) };
		if (!Index[0].IsValid() || !Index[1].IsValid() || !Index[2].IsValid()) return;   // dropped at this level of detail
		FTransform Part[3];
		for (int32 k = 0; k < 3; ++k) Part[k] = Pose.GetComponentSpaceTransform(Index[k]);
		const FQuat End = Part[2].GetRotation();
		const float Side = i == 0 || i == 2 ? -1.f : 1.f;
		const FVector Middle = (Part[0].GetLocation() + Rungs.Limb[i]) * 0.5;
		// Elbows hang down and out, knees go out past the rungs
		const FVector Pole = i < 2 ? Middle + Right * Side * 32.f + Rungs.Out * 14.f - FVector::UpVector * 40.f : Middle - Rungs.Out * 34.f + Right * Side * 34.f;
		AnimationCore::SolveTwoBoneIK(Part[0], Part[1], Part[2], Pole, Rungs.Limb[i], false, 1., 1.);
		Part[2].SetRotation(End);
		for (int32 k = 0; k < 3; ++k) Moved.Emplace(Index[k], Part[k]);
	}
	Moved.Sort(FCompareBoneTransformIndex());
	Pose.LocalBlendCSBoneTransforms(Moved, 1.f);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Clip.Pose);
	const float Alpha = FMath::SmoothStep(0.f, 1.f, Rungs.Alpha);
	for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
	{
		const FTransform From = Output.Pose[Bone];
		Output.Pose[Bone].Blend(From, Clip.Pose[Bone], Alpha);
	}
}

void UShooterAnimInstance::UpdateBombWork(float DeltaTime)
{
	const bool bOn = ShooterCharacter->IsUsingBomb() && !bElimed && GetSkelMeshComponent();
	Work.Alpha = FMath::FInterpConstantTo(Work.Alpha, bOn ? 1.f : 0.f, DeltaTime, bOn ? 3.2f : 5.f);
	if (!bOn) return;
	const FTransform& Mesh = GetSkelMeshComponent()->GetComponentTransform();
	// Not on the ground yet on this machine: where it is going to be
	FVector At = FVector(0.f, 38.f, 0.f);
	float Top = 20.f;
	if (const ABomb* Bomb = ABomb::Get(this); Bomb && Bomb->GetAttachParentActor() == nullptr)
	{
		At = Mesh.InverseTransformPosition(Bomb->GetActorLocation());
		Top = Mesh.InverseTransformPosition(Bomb->GetComponentsBoundingBox(true).GetCenter()).Z * 2.f - At.Z;
	}
	Work.Ahead = At.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::YAxisVector);
	const float Far = FMath::Clamp(At.Size2D(), 34.f, 58.f);
	const FVector Left(Work.Ahead.Y, -Work.Ahead.X, 0.f);   // the mesh looks along +Y and has its left at +X
	const FVector Middle = Work.Ahead * Far + FVector(0.f, 0.f, FMath::Clamp(Top, 5.f, 60.f));
	// The left hand holds it, the right one types: a few quick taps, then a short look
	const float T = GetWorld()->GetTimeSeconds() + ShooterCharacter->GetUniqueID() % 10;
	const float Beat = FMath::Fmod(T, 1.9f);
	Work.Tap = Beat < 1.25f ? FMath::Max(0.f, FMath::Sin(Beat * UE_TWO_PI * 4.f)) : 0.f;
	const float Key = FMath::Floor(T * 4.f);
	const FVector Drift = Left * FMath::Sin(Key * 2.4f) * 3.f + Work.Ahead * FMath::Cos(Key * 1.7f) * 2.f;
	TypeAt = FMath::VInterpTo(TypeAt, Drift, DeltaTime, 14.f);
	Work.Hand[0] = Middle + Left * (13.f + FMath::Sin(T * 1.3f)) - Work.Ahead * 9.f + FVector(0.f, 0.f, 4.f);
	Work.Hand[1] = Middle - Left * 6.f - Work.Ahead * 13.f + FVector(0.f, 0.f, 8.f - 3.f * Work.Tap) + TypeAt;
}

void FShooterAnimInstanceProxy::WorkOnBomb(FPoseContext& Output) const
{
	const float Alpha = FMath::SmoothStep(0.f, 1.f, Work.Alpha);
	const FVector Left(Work.Ahead.Y, -Work.Ahead.X, 0.f);
	LeanSideways(Output, -Left, FMath::DegreesToRadians(-BombBend) * Alpha);

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	auto Find = [&](const FName& Name)
	{
		const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Name);
		return PoseIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex));
	};
	static const FName Names[2][4] = { { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("index_01_l") }, { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("index_01_r") } };
	FCompactPose Wanted;
	Wanted.CopyBonesFrom(Output.Pose);
	// Open fingers instead of a fist round a grip that is not there
	for (const FCompactPoseBoneIndex Bone : Wanted.ForEachBoneIndex())
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FCompactPoseBoneIndex Hand = Find(Names[Side][2]);
			if (Hand.IsValid() && Bone != Hand && Bones.BoneIsChildOf(Bone, Hand)) Wanted[Bone] = Bones.GetRefPoseTransform(Bone);
		}
	}
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Wanted);
	TArray<FBoneTransform> Moved;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FCompactPoseBoneIndex Index[3] = { Find(Names[Side][0]), Find(Names[Side][1]), Find(Names[Side][2]) };
		if (!Index[0].IsValid() || !Index[1].IsValid() || !Index[2].IsValid()) return;   // dropped at this level of detail
		FTransform Part[3];
		for (int32 k = 0; k < 3; ++k) Part[k] = Pose.GetComponentSpaceTransform(Index[k]);
		// At rest the fingers hang down the arm with the thumb to the front: turned over, so that the palm lies on the case
		FTransform Rest = Bones.GetRefPoseTransform(Index[2]);
		for (FCompactPoseBoneIndex Bone = Bones.GetParentBoneIndex(Index[2]); Bone.IsValid(); Bone = Bones.GetParentBoneIndex(Bone)) Rest = Rest * Bones.GetRefPoseTransform(Bone);
		const FCompactPoseBoneIndex Finger = Find(Names[Side][3]);
		const FVector Fingers = Finger.IsValid() ? Rest.TransformVectorNoScale(Bones.GetRefPoseTransform(Finger).GetTranslation()).GetSafeNormal() : -FVector::UpVector;
		const FVector In = Left * (Side == 0 ? -1.f : 1.f);
		const FVector Along = (Work.Ahead + In * 0.35f - FVector::UpVector * (Side == 0 ? 0.35f : 0.45f + 0.15f * Work.Tap)).GetSafeNormal();
		const FQuat Turn = FRotationMatrix::MakeFromXY(Along, In).ToQuat() * FRotationMatrix::MakeFromXY(Fingers, FVector::YAxisVector).ToQuat().Inverse();
		const FVector Pole = (Part[0].GetLocation() + Work.Hand[Side]) * 0.5 - In * 40.f - Work.Ahead * 12.f;
		AnimationCore::SolveTwoBoneIK(Part[0], Part[1], Part[2], Pole, Work.Hand[Side], false, 1., 1.);
		Part[2].SetRotation((Turn * Rest.GetRotation()).GetNormalized());
		for (int32 k = 0; k < 3; ++k) Moved.Emplace(Index[k], Part[k]);
	}
	Moved.Sort(FCompareBoneTransformIndex());
	Pose.LocalBlendCSBoneTransforms(Moved, 1.f);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Wanted);
	for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
	{
		const FTransform From = Output.Pose[Bone];
		Output.Pose[Bone].Blend(From, Wanted[Bone], Alpha);
	}
}

void UShooterAnimInstance::UpdateStride(float DeltaTime, const FVector& Velocity)
{
	const bool bOwnFirstPerson = ShooterCharacter->inFirst && ShooterCharacter->IsLocallyControlled() && ShooterCharacter->IsPlayerControlled();
	const bool bWalks = bWeaponEquipped && isAccerlating && !IsInAir && !bIsSprinting && !bElimed && !bHoldingTheFlag && !bOwnFirstPerson && speed > 20.f;
	float Wanted = 1.f;
	if (bWalks)
	{
		const float ClipSpeed = bIsCrouched ? (bAiming ? CrouchAimClipSpeed : CrouchClipSpeed) : (bAiming ? AimWalkClipSpeed : JogClipSpeed);
		Wanted = FMath::Clamp(speed / FMath::Max(ClipSpeed, 1.f), 0.4f, 1.45f);
		if (GetSkelMeshComponent())
		{
			const FVector Local = GetSkelMeshComponent()->GetComponentTransform().InverseTransformVectorNoScale(Velocity).GetSafeNormal2D();
			if (!Local.IsNearlyZero()) StrideDirection = FMath::VInterpTo(StrideDirection, Local, DeltaTime, 12.f).GetSafeNormal(UE_SMALL_NUMBER, Local);
		}
	}
	StrideScale = FMath::FInterpTo(StrideScale, Wanted, DeltaTime, 12.f);
}

void UShooterAnimInstance::UpdateHandsPush(float DeltaTime)
{
	// First person draws its own arms from this pose and already has its own pistol hold
	const bool bOwnFirstPerson = ShooterCharacter->inFirst && ShooterCharacter->IsLocallyControlled() && ShooterCharacter->IsPlayerControlled();
	const bool bPistol = EquippedWeapon && EquippedWeapon->GetWeaponType() == EWeaponType::EWT_Pistol;
	// Not while reloading: the reload takes the free hand to the belt, and pushed forward as well the arm went out straight
	const bool bReloading = ShooterCharacter->GetCombatState() == ECombatState::ECS_Reloading;
	// Back only once the free hand is on the gun again: during the reload's last moments it reached out straight
	const bool bHold = bPistol && !bOwnFirstPerson && !bElimed && !bIsSprinting && !bHoldingTheFlag && !bReloading && bUseFabrick;
	PistolAlpha = bOwnFirstPerson ? 0.f : FMath::FInterpTo(PistolAlpha, bHold ? 1.f : 0.f, DeltaTime, bReloading ? 25.f : 12.f);
	PistolOffset = FMath::VInterpTo(PistolOffset, bAiming ? PistolAimOffset : PistolHoldOffset, DeltaTime, 12.f);
	const FVector World = ShooterCharacter->GetSeenAimRotation().RotateVector(PistolOffset * PistolAlpha * ShooterCharacter->GetLyraGripAlpha());
	HandsPush = GetSkelMeshComponent() ? GetSkelMeshComponent()->GetComponentTransform().InverseTransformVectorNoScale(World) : FVector::ZeroVector;
	// The hand is on the gun exactly when the pose puts it there
	const bool bOnGun = !bOwnFirstPerson && !bElimed && bUseFabrick && EquippedWeapon;
	FingerAlpha = bOwnFirstPerson ? 0.f : FMath::FInterpTo(FingerAlpha, bOnGun ? 1.f : 0.f, DeltaTime, 12.f);
	FingerCurl = EquippedWeapon ? EquippedWeapon->LeftFingerCurl * FingerAlpha : FVector4(0., 0., 0., 0.);
	LoadingShare = 0.f;
	FVector Fist;
	float Share;
	if (!bOwnFirstPerson && !bElimed && EquippedWeapon && EquippedWeapon->GetWeaponMesh() && GetSkelMeshComponent() && ShooterCharacter->GetLoadingFist(Fist, Share))
	{
		const FTransform& Gun = EquippedWeapon->GetWeaponMesh()->GetComponentTransform();
		LoadingFist = GetSkelMeshComponent()->GetComponentTransform().InverseTransformPosition(FTransform(Gun.GetRotation(), Gun.GetLocation()).TransformPositionNoScale(Fist));
		LoadingShare = Share;
	}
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

		UpdateStride(DeltaTime, Velocity);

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
		UpdateClimb(DeltaTime);
		UpdateBombWork(DeltaTime);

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
			// Laying in a belt: the gun stays up, the left hand goes from part to part
			if (ShooterCharacter->GetBeltLoad() >= 0.f) bUseFabrick = bUseAimOffsets = bTransformRightHand = true;
			if (ShooterCharacter->IsUsingBomb())
			{
				bUseFabrick = false;
				bUseAimOffsets = false;
				bTransformRightHand = false;
			}
			if (bIsSprinting)
			{
				// Weapon in the run-carry pose: no aim offset / hand-to-target rotation while sprinting
				bUseAimOffsets = false;
				bTransformRightHand = false;
			}
		}
