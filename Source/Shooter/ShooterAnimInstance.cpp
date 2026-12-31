// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterAnimInstance.h"
#include "Shooter/Search/Bomb.h"
#include "ShooterCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Shooter/ShooterComponent/ShooterMovementComponent.h"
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
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include <atomic>
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Engine/HitResult.h"
#include "HAL/IConsoleManager.h"

namespace SeenHands
{
#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<int32> Switch(TEXT("anim.SeenHands"), 1, TEXT("Test: 0 = guns point as they did before (a bot's at its last shot), -1 = as other machines saw everybody then."));
	int32 Mode() { return Switch.GetValueOnGameThread(); }
#else
	constexpr int32 Mode() { return 1; }
#endif
}

bool UShooterAnimInstance::HandleNotify(const FAnimNotifyEvent& AnimNotifyEvent)
{
	const UAnimNotify_PlaySound* Play = Cast<UAnimNotify_PlaySound>(AnimNotifyEvent.Notify);
	const APawn* Pawn = TryGetPawnOwner();
	if (Play == nullptr || Play->Sound == nullptr || Pawn == nullptr) return Super::HandleNotify(AnimNotifyEvent);
	if (Play->Sound->GetName().StartsWith(TEXT("SCue_FS_")))
	{
		if (GetProxyOnGameThread<FShooterAnimInstanceProxy>().Moves.IsLeading()) return true;   // these clips run unseen: the feet that are seen have their own steps
		// Every foot on the ground goes through one place, which knows the surface, the pace and who is listening
		if (ShooterCharacter && ShooterCharacter->GetWorld() && ShooterCharacter->GetWorld()->IsGameWorld()) ShooterCharacter->PlayFootstep();
		return true;
	}
	if (Play->Sound->GetName().StartsWith(TEXT("SW_Grenade_")))
	{
		const FName Set = Play->Sound->GetName().EndsWith(TEXT("Pin")) ? TEXT("Pin") : TEXT("Throw");
		if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(Pawn); Audio && ShooterCharacter && Audio->HasSet(Set))
		{
			Audio->PlayBody(ShooterCharacter, Set, 0.7f, 0.55f, ECarry::Close);
			return true;
		}
	}
	if (AWeapon* Gun = ShooterCharacter ? ShooterCharacter->GetEqiuppedWeapon() : nullptr)
	{
		// The gun brings what is heard of its reload, and of being drawn
		if (Gun->ReloadSounds.Num() > 0 && ShooterCharacter->GetReloadMontage() && Montage_IsPlaying(ShooterCharacter->GetReloadMontage())) return true;
		if (ShooterCharacter->GetSwapMontage() && Montage_IsPlaying(ShooterCharacter->GetSwapMontage()))
		{
			UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(Pawn);
			if (Audio && Audio->PlayGun(ShooterCharacter, Gun, TEXT("Draw"), 0.7f, 0.6f)) return true;
		}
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

void FShooterAnimInstanceProxy::Initialize(UAnimInstance* InAnimInstance)
{
	FAnimInstanceProxy::Initialize(InAnimInstance);
	if (UShooterAnimInstance* Shooter = Cast<UShooterAnimInstance>(InAnimInstance)) Shooter->SetMovesHooked(Moves.Hook(InAnimInstance));
}

void FShooterAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	KnifeWaited += DeltaSeconds;
	Moves.Hands.Waited += DeltaSeconds;   // here and not in the layer: a slide covers that one, and it gets no time
	const UShooterAnimInstance* Shooter = Cast<UShooterAnimInstance>(InAnimInstance);
	HandsPush = Shooter ? Shooter->GetHandsPush() : FVector::ZeroVector;
	LoadingShare = Shooter ? Shooter->GetLoadingFist(LoadingFist) : 0.f;
	FingerCurl = Shooter ? Shooter->GetFingerCurl() : FVector4(0., 0., 0., 0.);
	ThumbWay = Shooter ? Shooter->GetThumbWay() : FVector::ZeroVector;
	ReachShare = Shooter ? Shooter->GetReach(LeftHold) : 0.f;
	StrideScale = Shooter ? Shooter->GetStrideScale() : 1.f;
	StrideDirection = Shooter ? Shooter->GetStrideDirection() : FVector::ForwardVector;
	LeanAngle = 0.f;
	if (Shooter) Rungs = Shooter->GetClimb();
	if (Shooter) Work = Shooter->GetBombWork();
	if (Shooter) Knife = Shooter->GetKnifeWork();
	if (Shooter) Bolt = Shooter->GetBoltWork();
	if (Shooter) Look = Shooter->GetInspectWork();
	if (Shooter) Room = Shooter->GetGunRoom();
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

void FShooterAnimInstanceProxy::BringGunIn(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	static const FName Names[2][3] = { { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l") }, { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r") } };
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);
	FCompactPoseBoneIndex Index[2][3] = { { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) }, { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) } };
	FTransform Arm[2][3];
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
	}
	const FVector Hold = Arm[1][2].TransformPosition(LeftHold), Shoulder = Arm[0][0].GetLocation();
	const double Reach = 0.975 * (FVector::Dist(Shoulder, Arm[0][1].GetLocation()) + FVector::Dist(Arm[0][1].GetLocation(), Arm[0][2].GetLocation()));
	const FVector Missing = (Shoulder + (Hold - Shoulder).GetClampedToMaxSize(Reach) - Hold) * ReachShare;
	// Far more than an arm can be short of is not a hold: a gun that has just changed hands
	if (Missing.SizeSquared() < FMath::Square(0.3) || Missing.SizeSquared() > FMath::Square(25.)) return;

	TArray<FBoneTransform> Moved;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FQuat HandRotation = Arm[Side][2].GetRotation();
		const FVector Target = Side == 0 ? FMath::Lerp(Arm[0][2].GetLocation(), Hold + Missing, (double)ReachShare) : Arm[1][2].GetLocation() + Missing;
		AnimationCore::SolveTwoBoneIK(Arm[Side][0], Arm[Side][1], Arm[Side][2], Arm[Side][1].GetLocation(), Target, false, 1., 1.);   // the elbows stay on the side they are on
		Arm[Side][2].SetRotation(HandRotation);
		for (int32 i = 0; i < 3; ++i) Moved.Emplace(Index[Side][i], Arm[Side][i]);
	}
	Moved.Sort(FCompareBoneTransformIndex());
	Pose.LocalBlendCSBoneTransforms(Moved, 1.f);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
}

void FShooterAnimInstanceProxy::CloseFingers(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (!ThumbWay.IsNearlyZero(0.01))
	{
		// Round a grip that stands under the gun the thumb goes forward: straight up, as the clips have it, it came out at the top of the gun
		static const FName Thumb[3] = { TEXT("thumb_01_l"), TEXT("thumb_02_l"), TEXT("thumb_03_l") };
		FCompactPoseBoneIndex At[3] = { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) };
		bool bThere = true;
		for (int32 i = 0; i < 3 && bThere; ++i)
		{
			const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Thumb[i]);
			if (PoseIndex != INDEX_NONE) At[i] = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex));
			bThere = At[i].IsValid();
		}
		if (bThere)
		{
			const FTransform A = Output.Pose[At[0]], C = Output.Pose[At[2]] * Output.Pose[At[1]] * A;
			const FQuat Turn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(C.GetLocation() - A.GetLocation(), ThumbWay), FMath::Min(ThumbWay.Size(), 1.));
			Output.Pose[At[0]].SetRotation((Turn * A.GetRotation()).GetNormalized());
		}
	}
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

#if !UE_BUILD_SHIPPING
/** move.Cost 1: writes down what working out one body costs, every 1000 bodies */
static TAutoConsoleVariable<int32> MoveCost(TEXT("move.Cost"), 0, TEXT("Test: 1 = log the time a body's pose takes."));
struct FMoveCost
{
	const uint64 Start = FPlatformTime::Cycles64();
	~FMoveCost()
	{
		if (MoveCost.GetValueOnAnyThread() == 0) return;
		static std::atomic<uint64> Sum{ 0 };
		static std::atomic<int32> Count{ 0 };
		Sum += FPlatformTime::Cycles64() - Start;
		if (++Count == 1000) { UE_LOG(LogTemp, Display, TEXT("[Move] a body takes %.1f microseconds"), FPlatformTime::ToMilliseconds64(Sum.exchange(0))); Count = 0; }
	}
};
#endif

bool FShooterAnimInstanceProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
#if !UE_BUILD_SHIPPING
	const FMoveCost Cost;
#endif
	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	if (!FMath::IsNearlyEqual(StrideScale, 1.f, 0.01f)) ScaleStride(Output);
	if (!HandsPush.IsNearlyZero(0.05)) PushHands(Output);
	if (ReachShare > 0.01f) BringGunIn(Output);
	if (LoadingShare > 0.f) CarryRocket(Output);
	if (!FingerCurl.IsNearlyZero3(0.1)) CloseFingers(Output);
	if (FMath::Abs(LeanAngle) > 0.002f) LeanSideways(Output, LeanAxis, LeanAngle);
	Carrying = FTransform::Identity;
	RoomShift = Room.bOn ? MoveGun(Output, Room.GunOnHand, Room.Turn, Room.Move, true) : FTransform::Identity;
	if (Moves.In.bOn && !Moves.In.bEyes) Moves.Hands.Smooth(Output.Pose, Moves.Hands.Waited);
	else Moves.Hands.Forget();
	Moves.Hands.Waited = 0.f;
	if (Bolt.Alpha > 0.f) WorkBolt(Output);
	else if (Look.Alpha > 0.f) LookOver(Output);
	if (Knife.Alpha > 0.f) HoldKnife(Output);
	else bKnifeKnown = false;
	KnifeWaited = 0.f;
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
	static TArray<UAnimSequence*> Found;   // looked up once, for the class itself, which keeps them loaded
	if (Found.Num() == 0)
	{
		for (const FMoveClip& Move : FMoveLayer::GetClips())
		{
			ConstructorHelpers::FObjectFinder<UAnimSequence> One(*(FString(TEXT("/Game/BluePrints/Characters/Animation/")) + Move.Path));
			Found.Add(One.Object);
		}
	}
	MoveClips.Append(Found);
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
	// The fingers seen through the own eyes are shorter: on the case, not in front of it
	if (ShooterCharacter->IsLocallyControlled() && ShooterCharacter->IsPlayerControlled() && ShooterCharacter->IsInFirstPersonView())
	{
		Work.Hand[0] += Work.Ahead * 8.f;
		Work.Hand[1] += Work.Ahead * 11.f - FVector(0.f, 0.f, 1.5f);
	}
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

void UShooterAnimInstance::DropKnife()
{
	KnifeParts.Show(false);
	KnifeWork.Alpha = 0.f;
}

void UShooterAnimInstance::UpdateKnife(float DeltaTime)
{
	using namespace KnifeChannel;
	const UKnifeComponent* Knife = ShooterCharacter->GetKnife();
	const USkeletalMeshComponent* Body = GetSkelMeshComponent();
	const bool bOwnFirstPerson = ShooterCharacter->inFirst && ShooterCharacter->IsLocallyControlled() && ShooterCharacter->IsPlayerControlled();   // has its own arms
	const bool bOn = Knife && Knife->IsOut() && Body && !bElimed && !bHoldingTheFlag && !ShooterCharacter->IsClimbing() && !ShooterCharacter->IsUsingBomb();
	KnifeWork.Alpha = FMath::FInterpConstantTo(KnifeWork.Alpha, bOn ? 1.f : 0.f, DeltaTime, bOn ? 7.f : 6.f);
	if (bOwnFirstPerson && !bOn) KnifeWork.Alpha = 0.f;
	const bool bSeen = bOn && !bOwnFirstPerson && KnifeWork.Alpha > 0.25f && Body->IsVisible();
	if (!bOn)
	{
		KnifeParts.Show(false);
		KnifeShown = EKnifeMove::None;
		if (KnifeWork.Alpha <= 0.f) return;
	}
	const FKnifeMoves& Moves = FKnifeMoves::Get();
	const FName Kind = Knife ? Knife->GetKnife() : NAME_None;
	const EKnifeMove Asked = bOn ? Knife->GetMove() : EKnifeMove::None;
	const FKnifeMoves::FMove* Playing = Moves.Find(Kind, KnifeShown);
	// As in the player's own hands: a move that is longer than the rules need plays out while nothing else is asked for
	if (Asked != EKnifeMove::None) { KnifeShown = Asked; KnifeTime = Knife->GetMoveTime(); }
	else if (KnifeShown != EKnifeMove::None) { KnifeTime += DeltaTime * (KnifeShown == EKnifeMove::Draw ? KnifeRules::DrawPace : 1.f); if (Playing == nullptr || KnifeTime >= Playing->Length) KnifeShown = EKnifeMove::None; }
	Playing = Moves.Find(Kind, KnifeShown);
	const FKnifeMoment Goal = Moves.At(Kind, KnifeShown, KnifeTime);
	const float Follow = 1.f - FMath::Exp(-DeltaTime * 32.f);
	for (int32 i = 0; i < Num; ++i) KnifeNow.V[i] = FMath::Lerp(KnifeNow.V[i], Goal.V[i], Follow);
	KnifeNow.Grasp = FKnifeGrasp::Between(KnifeNow.Grasp, Goal.Grasp, FMath::Max(Follow, 0.7f));

	if (bSeen)
	{
		KnifeParts.Take(ShooterCharacter, Kind, Knife->GetFinish(), [Body](UStaticMeshComponent* Piece) { Piece->SetOwnerNoSee(Body->bOwnerNoSee); });
	}
	KnifeParts.Show(bSeen);

	const FKnifeMoves::FHold& Hold = Moves.GetHold(Kind);
	const float* V = KnifeNow.V;
	const bool bRuns = bIsSprinting && !IsInAir;
	FRotator Aim = ShooterCharacter->GetSeenAimRotation();
	Aim.Pitch = FMath::ClampAngle(Aim.Pitch, -60.f, 55.f) * 0.8f;
	Aim.Roll = 0.f;
	KnifeWork.View = Body ? Body->GetComponentQuat().Inverse() * Aim.Quaternion() : FQuat::Identity;
	const float Busy = FMath::Clamp(FVector(V[AtX], V[AtY], V[AtZ]).Size() / 6.f, 0.f, 1.f);
	KnifeWork.Pump = FMath::FInterpTo(KnifeWork.Pump, bRuns ? 1.f - Busy : 0.f, DeltaTime, 8.f);
	// From the eyes to the neck: lower and closer, and with the reach of a whole arm
	KnifeWork.At[0] = FVector(36.f, 18.f, -18.f) + FVector(V[AtX] * 1.25f, V[AtY] * 1.45f, V[AtZ] * 1.3f) + FVector(-6.f, 3.f, -13.f) * KnifeWork.Pump;
	KnifeWork.Fingers[0] = Hold.Fingers + FVector(V[FingX], V[FingY], V[FingZ]);
	KnifeWork.Thumb[0] = Hold.Thumb + FVector(V[ThumX], V[ThumY], V[ThumZ]);
	KnifeWork.At[1] = FVector(28.f, -14.f - V[AtY] * 0.2f, -19.f) + FVector(-6.f, -4.f, -12.f) * KnifeWork.Pump;
	KnifeWork.Fingers[1] = FVector(0.62f, 0.38f, 0.68f);
	KnifeWork.Thumb[1] = FVector(-0.62f, 0.2f, 0.75f);
	KnifeWork.Twist = FMath::DegreesToRadians(FMath::Clamp(V[AtY] * 0.9f, -24.f, 18.f));
	KnifeWork.Bend = FMath::DegreesToRadians(FMath::Clamp(V[AtX] * 0.7f, -6.f, 12.f));
}

void FShooterAnimInstanceProxy::HoldKnife(FPoseContext& Output)
{
	const float Alpha = FMath::SmoothStep(0.f, 1.f, Knife.Alpha);
	LeanSideways(Output, FVector::UpVector, -Knife.Twist * Alpha);
	LeanSideways(Output, Knife.View.GetAxisY(), -Knife.Bend * Alpha);

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	auto Find = [&](const FName& Name)
	{
		const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Name);
		return PoseIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex));
	};
	static const FName Names[2][4] = { { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("index_01_r") }, { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("index_01_l") } };
	static const FName Feet[2] = { TEXT("foot_r"), TEXT("foot_l") };
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);
	const FCompactPoseBoneIndex Neck = Find(TEXT("neck_01")), Foot[2] = { Find(Feet[0]), Find(Feet[1]) };
	if (!Neck.IsValid()) return;
	const FVector NeckNow = Pose.GetComponentSpaceTransform(Neck).GetLocation();
	// The body goes up and down with every step, and the arms take most of that up: stiff on the neck, both fists shook
	if (!bKnifeKnown || FVector::DistSquared(KnifeNeck, NeckNow) > 60. * 60.) KnifeNeck = NeckNow;
	else KnifeNeck = FMath::Lerp(KnifeNeck, NeckNow, 1. - FMath::Exp(-KnifeWaited / 0.15));
	const FVector From = KnifeNeck;
	// Running, each arm goes with the other side's leg
	double Step = 0.;
	if (Knife.Pump > 0.f && Foot[0].IsValid() && Foot[1].IsValid())
		Step = FMath::Tanh(((Pose.GetComponentSpaceTransform(Foot[1]).GetLocation() - Pose.GetComponentSpaceTransform(Foot[0]).GetLocation()) | Knife.View.GetAxisX().GetSafeNormal2D()) / 60.) * 1.1 * Knife.Pump;
	// An arm is heavier than a foot: it swings through where the foot is set down hard
	KnifeSwing = bKnifeKnown ? FMath::Lerp(KnifeSwing, Step, 1. - FMath::Exp(-KnifeWaited / 0.06)) : Step;
	Step = KnifeSwing;
	bKnifeKnown = true;
	FQuat InHand[2];   // each fist's axes as the hand bone has them
	TArray<FBoneTransform> Moved;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FCompactPoseBoneIndex Index[3] = { Find(Names[Side][0]), Find(Names[Side][1]), Find(Names[Side][2]) }, Finger = Find(Names[Side][3]);
		if (!Index[0].IsValid() || !Index[1].IsValid() || !Index[2].IsValid()) return;   // dropped at this level of detail
		FTransform Part[3], Rest = Bones.GetRefPoseTransform(Index[2]);
		for (int32 k = 0; k < 3; ++k) Part[k] = Pose.GetComponentSpaceTransform(Index[k]);
		for (FCompactPoseBoneIndex Bone = Bones.GetParentBoneIndex(Index[2]); Bone.IsValid(); Bone = Bones.GetParentBoneIndex(Bone)) Rest = Rest * Bones.GetRefPoseTransform(Bone);
		const FVector Along = Finger.IsValid() ? Rest.TransformVectorNoScale(Bones.GetRefPoseTransform(Finger).GetTranslation()).GetSafeNormal() : -FVector::UpVector;
		const FQuat Own = FRotationMatrix::MakeFromXY(Along, FVector::YAxisVector).ToQuat();   // at rest the thumb is to the front
		FQuat Fist = Knife.View * FRotationMatrix::MakeFromXY(Knife.Fingers[Side], Knife.Thumb[Side]).ToQuat();
		const double Out = Side == 0 ? 1. : -1., Palm = Side == 0 ? 2.75 : -2.75;
		const FVector Middle = From + Knife.View.RotateVector(Knife.At[Side] + FVector(15., -3. * Out, 7.) * (Step * -Out) * FVector(1., 1., 0.7 + 0.3 * FMath::Tanh(-Out * Step * 3.)));
		const FVector Wrist = Middle - Fist.RotateVector(FVector(8.7, 0., Palm));
		const FVector Shoulder = Part[0].GetLocation(), Pole = (Shoulder + Wrist) * 0.5 + Knife.View.GetAxisY() * (26. * Out) - FVector::UpVector * 40. - Knife.View.GetAxisX() * 8.;
		AnimationCore::SolveTwoBoneIK(Part[0], Part[1], Part[2], Pole, Wrist, false, 1., 1.);
		// No hard angle at the wrist: here the shoulder cannot give way, so the hand does
		const FVector Forearm = (Part[2].GetLocation() - Part[1].GetLocation()).GetSafeNormal(), Way = Fist.GetAxisX();
		if (const double Angle = FMath::Acos(FMath::Clamp(Forearm | Way, -1., 1.)), Most = FMath::DegreesToRadians(35.); Angle > Most)
			Fist = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Way, Forearm), (Angle - Most) / Angle) * Fist;
		const FTransform Was = Pose.GetComponentSpaceTransform(Index[2]);
		Part[2].SetRotation((Fist * Own.Inverse() * Rest.GetRotation()).GetNormalized());
		InHand[Side] = Rest.GetRotation().Inverse() * Own;
		if (Side == 0) KnifeFist = FTransform(FQuat::Slerp(Was.GetRotation() * Rest.GetRotation().Inverse() * Own, Fist, Alpha), FMath::Lerp(Was.GetLocation(), Part[2].GetLocation(), (double)Alpha));
		for (int32 k = 0; k < 3; ++k) Moved.Emplace(Index[k], Part[k]);
	}
	Moved.Sort(FCompareBoneTransformIndex());
	Pose.LocalBlendCSBoneTransforms(Moved, Alpha);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);

	// The pose below is made for a pistol: trigger finger out, thumb up. Round a knife both hands are fists.
	// Where each part of a finger points, in the fist's axes: ahead, to the thumb's side, to the palm
	static const TCHAR* const Fingers[] = { TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
	static const FVector Ways[2][3] = { { FVector(0.6, -0.05, 0.8), FVector(0.6, -0.68, 0.42), FVector(0.3, -0.95, 0.05) }, { FVector(0.5, 0., 0.86), FVector(-0.84, 0., 0.54), FVector(-0.8, 0., -0.6) } };
	static const TArray<FName> Joints = []()
	{
		TArray<FName> All;
		for (const TCHAR* Side : { TEXT("r"), TEXT("l") }) for (const TCHAR* Finger : Fingers) for (int32 k = 1; k <= 3; ++k) All.Add(*FString::Printf(TEXT("%s_0%d_%s"), Finger, k, Side));
		return All;
	}();
	for (int32 i = 0; i < Joints.Num(); i += 3)
	{
		const int32 Side = i / 15, Kind = i % 15 == 0 ? 0 : 1;
		const FCompactPoseBoneIndex Part[3] = { Find(Joints[i]), Find(Joints[i + 1]), Find(Joints[i + 2]) };
		if (!Part[0].IsValid() || !Part[1].IsValid() || !Part[2].IsValid()) continue;
		FQuat Before = FQuat::Identity;
		for (int32 k = 0; k < 3; ++k)
		{
			FTransform& Bone = Output.Pose[Part[k]];
			const FVector Along = Output.Pose[Part[FMath::Min(k + 1, 2)]].GetTranslation().GetSafeNormal();   // the last part goes on like the one before it
			const FVector Way = InHand[Side].RotateVector((Ways[Kind][k] * FVector(1., 1., Side == 0 ? 1. : -1.)).GetSafeNormal());
			const FQuat Now = Before * Bone.GetRotation();
			const FQuat Then = FQuat::FindBetweenNormals(Now.RotateVector(Along), Way) * Now;
			Bone.SetRotation(FQuat::Slerp(Bone.GetRotation(), Before.Inverse() * Then, Alpha).GetNormalized());
			Before = Before * Bone.GetRotation();
		}
	}
}

void UShooterAnimInstance::UpdateBolt(float DeltaTime)
{
	Bolt.Alpha = 0.f;
	AWeapon* Gun = EquippedWeapon;
	const float Age = Gun ? Gun->GetBoltAge() : -1.f;
	const bool bOwnFirstPerson = ShooterCharacter->inFirst && ShooterCharacter->IsLocallyControlled() && ShooterCharacter->IsPlayerControlled();   // has its own arms
	const bool bCan = Age >= 0.f && !bOwnFirstPerson && !bElimed && !bHoldingTheFlag && !ShooterCharacter->IsClimbing() && !ShooterCharacter->IsUsingBomb()
		&& ShooterCharacter->GetCombatState() == ECombatState::ECS_Unoccupied && !ShooterCharacter->IsPlayingHandsAction();
	BoltAllowed = Age < 0.f || bOwnFirstPerson ? 0.f : FMath::FInterpConstantTo(BoltAllowed, bCan ? 1.f : 0.f, DeltaTime, 8.f);
	if (BoltAllowed <= 0.f || !ShooterCharacter->GetGunOnHand(Gun, Bolt.GunOnHand)) return;
	// The times of the bolt in the fire animation (docs/props/make_bolt.py), as in first person
	Bolt.Alpha = BoltAllowed * FMath::SmoothStep(0.22f, 0.45f, Age) * (1.f - FMath::SmoothStep(1.09f, 1.36f, Age));
	Bolt.Pulled = FMath::SmoothStep(0.57f, 0.73f, Age) * (1.f - FMath::SmoothStep(0.81f, 0.96f, Age));
	Bolt.Knob = Gun->GetActorTransform().InverseTransformPosition(Gun->GetBoltKnob());
}

void FShooterAnimInstanceProxy::WorkBolt(FPoseContext& Output)
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	static const FName Names[2][3] = { { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l") }, { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r") } };
	auto Find = [&](const FName& Name)
	{
		const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Name);
		return PoseIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex));
	};
	const FCompactPoseBoneIndex Finger = Find(TEXT("index_02_r")), Thumb = Find(TEXT("thumb_03_r"));
	if (!Finger.IsValid() || !Thumb.IsValid()) return;   // dropped at this level of detail: too far away to see
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);
	FCompactPoseBoneIndex Index[2][3] = { { Find(Names[0][0]), Find(Names[0][1]), Find(Names[0][2]) }, { Find(Names[1][0]), Find(Names[1][1]), Find(Names[1][2]) } };
	FTransform Arm[2][3];
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			if (!Index[Side][i].IsValid()) return;
			Arm[Side][i] = Pose.GetComponentSpaceTransform(Index[Side][i]);
		}
	}
	const double A = Bolt.Alpha;
	const FTransform Gun = Bolt.GunOnHand * Arm[1][2];
	const FVector Barrel = Gun.GetRotation().RotateVector(FVector::YAxisVector), GunRight = -Gun.GetRotation().RotateVector(FVector::XAxisVector);

	// The gun leans over so that the bolt comes up to the hand, and gives a little with the pull. The left hand goes with it
	const FVector About = Gun.TransformPosition(FVector(0., 0., 8.));
	const FQuat Cant(Barrel, FMath::DegreesToRadians(9. * A));
	const FTransform Shift(Cant, About - Cant.RotateVector(About) - Barrel * 1.4 * Bolt.Pulled * A - FVector::UpVector * 0.8 * A);
	const FTransform Carrier = Arm[1][2] * Shift;
	const FVector Knob = Shift.TransformPosition(Gun.TransformPosition(Bolt.Knob));

	// Between thumb and finger, palm turned over to the knob, on a small bow round the trigger guard
	const FVector Pinch = Shift.TransformPosition((Pose.GetComponentSpaceTransform(Finger).GetLocation() + Pose.GetComponentSpaceTransform(Thumb).GetLocation()) * 0.5);
	const FQuat Roll(Cant.RotateVector(Barrel), FMath::DegreesToRadians(52. * A));
	const FVector To = FMath::Lerp(Pinch, Knob, A) + GunRight * 14. * A * (1. - A);
	const FVector HandAt[2] = { Shift.TransformPosition(Arm[0][2].GetLocation()), To + Roll.RotateVector(Carrier.GetLocation() - Pinch) };
	const FQuat HandTurn[2] = { Cant * Arm[0][2].GetRotation(), Roll * Carrier.GetRotation() };

	TArray<FBoneTransform> Moved;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Shoulder = Arm[Side][0].GetLocation(), Middle = (Shoulder + HandAt[Side]) * 0.5;
		// The left elbow stays as it is, the right one comes up and out behind the pull (the mesh looks along +Y, its right is -X)
		FVector Way = (Arm[Side][1].GetLocation() - (Shoulder + Arm[Side][2].GetLocation()) * 0.5).GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
		if (Side == 1) Way = FMath::Lerp(Way, FVector(-0.9, -0.35 - 0.2 * Bolt.Pulled, 0.05), 0.85 * A).GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
		const double Reach = 0.985 * (FVector::Dist(Shoulder, Arm[Side][1].GetLocation()) + FVector::Dist(Arm[Side][1].GetLocation(), Arm[Side][2].GetLocation()));
		const FVector Target = Shoulder + (HandAt[Side] - Shoulder).GetClampedToMaxSize(Reach);
		AnimationCore::SolveTwoBoneIK(Arm[Side][0], Arm[Side][1], Arm[Side][2], Middle + Way * 60., Target, false, 1., 1.);
		Arm[Side][2].SetRotation(HandTurn[Side].GetNormalized());
		for (int32 i = 0; i < 3; ++i) Moved.Emplace(Index[Side][i], Arm[Side][i]);
	}
	Carrying = Carrier.GetRelativeTransform(Arm[1][2]);
	Moved.Sort(FCompareBoneTransformIndex());
	Pose.LocalBlendCSBoneTransforms(Moved, 1.f);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
}

void UShooterAnimInstance::UpdateInspect(float DeltaTime)
{
	const bool bOwnFirstPerson = ShooterCharacter->inFirst && ShooterCharacter->IsLocallyControlled() && ShooterCharacter->IsPlayerControlled();
	FVector Move, Turn;
	// Cut short, the hands go back from wherever they are
	const bool bLook = !bOwnFirstPerson && ShooterCharacter->GetInspect(Move, Turn, true);
	if (bLook) { Look.Move = Move; Look.Turn = Turn; }
	Look.Alpha = bOwnFirstPerson ? 0.f : FMath::FInterpConstantTo(Look.Alpha, bLook ? 1.f : 0.f, DeltaTime, 7.f);
	if (!ShooterCharacter->GetGunOnHand(EquippedWeapon, Look.GunOnHand)) Look.Alpha = 0.f;
}

void FShooterAnimInstanceProxy::LookOver(FPoseContext& Output) const
{
	// The way the holder sees it: the mesh looks along +Y, its right is -X. Nearer to the chest than in front of the eyes
	const FQuat View(FVector::ZAxisVector, UE_HALF_PI);
	const FVector Turned = Look.Turn * Look.Alpha * 0.85;
	MoveGun(Output, Look.GunOnHand, View * FRotator(Turned.X, Turned.Y, Turned.Z).Quaternion() * View.Inverse(), View.RotateVector(Look.Move * FVector(0.4, 0.8, 0.6)) * Look.Alpha);
}

FTransform FShooterAnimInstanceProxy::MoveGun(FPoseContext& Output, const FTransform& GunOnHand, const FQuat& Turn, const FVector& Move, bool bAboutHand) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	static const FName Names[2][3] = { { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l") }, { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r") } };
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);
	TArray<FCompactPoseBoneIndex> Index;
	FTransform Arm[2][3];
	for (int32 i = 0; i < 6; ++i)
	{
		const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Names[i / 3][i % 3]);
		Index.Add(PoseIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex)));
		if (!Index[i].IsValid()) return FTransform::Identity;
		Arm[i / 3][i % 3] = Pose.GetComponentSpaceTransform(Index[i]);
	}
	const FVector Held = Arm[1][2].GetLocation(), Pivot = bAboutHand ? Held : (GunOnHand * Arm[1][2]).GetLocation();
	const FTransform Shift(Turn, Pivot + Move - Turn.RotateVector(Pivot));

	TArray<FBoneTransform> Moved;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Shoulder = Arm[Side][0].GetLocation(), Elbow = Arm[Side][1].GetLocation(), Wrist = Arm[Side][2].GetLocation();
		const FQuat Hand = Turn * Arm[Side][2].GetRotation();
		const FVector Way = (Elbow - (Shoulder + Wrist) * 0.5).GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
		const double Reach = 0.985 * (FVector::Dist(Shoulder, Elbow) + FVector::Dist(Elbow, Wrist));
		const FVector Target = Shoulder + (Shift.TransformPosition(Wrist) - Shoulder).GetClampedToMaxSize(Reach);
		AnimationCore::SolveTwoBoneIK(Arm[Side][0], Arm[Side][1], Arm[Side][2], (Shoulder + Target) * 0.5 + Way * 60., Target, false, 1., 1.);
		Arm[Side][2].SetRotation(Hand.GetNormalized());
		for (int32 i = 0; i < 3; ++i) Moved.Emplace(Index[Side * 3 + i], Arm[Side][i]);
	}
	Moved.Sort(FCompareBoneTransformIndex());
	Pose.LocalBlendCSBoneTransforms(Moved, 1.f);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);
	// Where the gun really went: an arm at its end does not get there
	return bAboutHand ? FTransform(Turn, Arm[1][2].GetLocation() - Turn.RotateVector(Held)) : Shift;
}

#if UE_BUILD_SHIPPING
constexpr bool bGunRoom = true;
#else
static bool bGunRoom = true;
static FAutoConsoleVariableRef CVarGunRoom(TEXT("shooter.GunRoom"), bGunRoom, TEXT("Guns come in when something solid is in front of the barrel (0 to compare)"));
#endif

void UShooterAnimInstance::UpdateGunRoom(float DeltaTime)
{
	const USkeletalMeshComponent* Body = GetSkelMeshComponent();
	const UWorld* World = GetWorld();
	const bool bOwnFirstPerson = ShooterCharacter->inFirst && ShooterCharacter->IsLocallyControlled() && ShooterCharacter->IsPlayerControlled();
	const bool bHeld = Body && World && bGunRoom && !bOwnFirstPerson && !bElimed && !bHoldingTheFlag && !(bIsSprinting && speed > 100.f) && Rungs.Alpha <= 0.f && Work.Alpha <= 0.f && Look.Alpha <= 0.f
		&& EquippedWeapon && ShooterCharacter->GetGunOnHand(EquippedWeapon, Room.GunOnHand);
	float Tilt = 0.f, Pull = 0.f;
	const FRotator Aim = ShooterCharacter->GetSeenAimRotation().GetNormalized();
	const FVector Way = Aim.Vector();
	if (bHeld)
	{
		// Where the hand and the gun would be if there was no wall. The hand itself may already be on the far side
		const FVector Grip = WithoutWall(Body->GetSocketLocation(TEXT("hand_r"))), Barrel = WithoutWall(EquippedWeapon->GetMuzzleTip().GetLocation()) - Grip
			+ Way * (FMath::Clamp(float(ShooterCharacter->GetVelocity() | Way), 0.f, 600.f) * 0.05f);   // whoever runs at a wall lifts it a moment earlier
		const FVector Middle(ShooterCharacter->GetActorLocation().X, ShooterCharacter->GetActorLocation().Y, Grip.Z);
		const FQuat Yaw = FRotator(0.f, Aim.Yaw, 0.f).Quaternion();
		FCollisionResponseParams Solid;
		Solid.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		Solid.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Ignore);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(GunRoom), true, ShooterCharacter);
		Params.AddIgnoredActor(EquippedWeapon);
		// How much of a way is free: 1 all of it
		const auto Free = [&](const FVector& From, const FVector& To)
		{
			FHitResult Hit;
			if (World->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(3.f), Params, Solid) && !Hit.bStartPenetrating) return Hit.Time;
			return World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params, Solid) ? Hit.Time : 1.f;
		};
		const auto Turned = [&](float Degrees) { return (Yaw * FRotator(Degrees, 0.f, 0.f).Quaternion() * Yaw.Inverse()).RotateVector(Barrel); };
		const float ToGrip = Free(Middle, Grip), AlongBarrel = ToGrip < 1.f ? 0.f : Free(Grip, Grip + Barrel);
		if (AlongBarrel < 1.f)
		{
			const float Hold = FMath::Clamp(float((Grip - Middle) | Way), 10.f, 60.f);
			Pull = FMath::Clamp((1.f - AlongBarrel) * float(Barrel.Size()) + (1.f - ToGrip) * float((Grip - Middle).Size()), 0.f, FMath::Clamp(Hold - 14.f, 0.f, 16.f));
			FVector Hand = Grip - Way * Pull;
			if (const float Reach = Free(Middle, Hand); Reach < 1.f) Hand = Middle + (Hand - Middle) * FMath::Max(Reach - 0.08f, 0.f);
			// As little as it takes, in front of the shoulder. Down when that way is shut, or the barrel points up already
			const auto Least = [&](float Sign, float Most)
			{
				constexpr float Step = 9.f;
				float Enough = -1.f;
				for (float Try = 0.f; Try < Most + Step && Enough < 0.f; Try += Step) if (Free(Hand, Hand + Turned(Sign * FMath::Min(Try, Most))) >= 1.f) Enough = FMath::Min(Try, Most);
				if (Enough <= 0.f) return Enough;
				float Short = FMath::Max(Enough - Step, 0.f);
				for (int32 i = 0; i < 3; ++i) { const float Half = (Short + Enough) * 0.5f; if (Free(Hand, Hand + Turned(Sign * Half)) >= 1.f) Enough = Half; else Short = Half; }
				return Enough;
			};
			const float MostUp = FMath::Clamp(86.f - float(Aim.Pitch), 0.f, 110.f), MostDown = FMath::Clamp(80.f + float(Aim.Pitch), 0.f, 110.f);
			const bool bWasDown = bRoomDown, bFresh = FMath::Abs(RoomTilt) < 4.f;
			const bool bDownFirst = bFresh ? Aim.Pitch > 40.f : bWasDown;
			Tilt = Least(bDownFirst ? -1.f : 1.f, bDownFirst ? MostDown : MostUp);
			bRoomDown = bDownFirst;
			if (Tilt < 0.f) if (const float Other = Least(bDownFirst ? 1.f : -1.f, bDownFirst ? MostUp : MostDown); Other >= 0.f) { Tilt = Other; bRoomDown = !bDownFirst; }
			if (Tilt < 0.f) Tilt = bRoomDown ? MostDown : MostUp;
			if (bRoomDown) Tilt = -Tilt;
		}
	}
	const bool bIn = FMath::Abs(Tilt) + Pull > FMath::Abs(RoomTilt) + RoomPull;
	RoomTilt = bOwnFirstPerson ? 0.f : FMath::FInterpTo(RoomTilt, Tilt, DeltaTime, bIn ? 22.f : 9.f);
	RoomPull = bOwnFirstPerson ? 0.f : FMath::FInterpTo(RoomPull, Pull, DeltaTime, bIn ? 22.f : 9.f);
	Room.bOn = Body && (FMath::Abs(RoomTilt) > 0.2f || RoomPull > 0.1f) && EquippedWeapon && ShooterCharacter->GetGunOnHand(EquippedWeapon, Room.GunOnHand);
	if (!Room.bOn) return;
	const FQuat Mesh = Body->GetComponentQuat(), Yaw = FRotator(0.f, Aim.Yaw, 0.f).Quaternion();
	Room.Turn = Mesh.Inverse() * Yaw * FRotator(RoomTilt, 0.f, 0.f).Quaternion() * Yaw.Inverse() * Mesh;
	Room.Move = Mesh.UnrotateVector(-Way * RoomPull);
}

FVector UShooterAnimInstance::WithoutWall(const FVector& Point) const
{
	const USkeletalMeshComponent* Body = GetSkelMeshComponent();
	if (Body == nullptr || RoomShift.Equals(FTransform::Identity)) return Point;
	const FTransform Mesh(Body->GetComponentQuat(), Body->GetComponentLocation());
	return Mesh.TransformPositionNoScale(RoomShift.InverseTransformPositionNoScale(Mesh.InverseTransformPositionNoScale(Point)));
}

void UShooterAnimInstance::NativePostEvaluateAnimation()
{
	Super::NativePostEvaluateAnimation();
	RoomShift = GetProxyOnGameThread<FShooterAnimInstanceProxy>().RoomShift;
	if (KnifeWork.Alpha > 0.f && KnifeParts.Pieces.Num() > 0 && GetSkelMeshComponent())
	{
		// The same way through the hand as in first person, from where this body's fist has it
		const FKnifeGrasp& Grasp = KnifeNow.Grasp;
		const FKnifeGrasp& Held = FKnifeMoves::Get().GetGrasp(KnifeParts.Knife);
		const FTransform InMesh = FTransform(Grasp.Turn, Grasp.At) * FTransform(Held.Turn, Held.At).Inverse() * FKnifeHands::GetInFist(KnifeParts.Knife) * GetProxyOnGameThread<FShooterAnimInstanceProxy>().KnifeFist;
		KnifeParts.Place(InMesh * GetSkelMeshComponent()->GetComponentTransform(), Grasp.Joints);
	}
	const FTransform& Now = GetProxyOnGameThread<FShooterAnimInstanceProxy>().Carrying;
	if (Now.Equals(FTransform::Identity) && Carrying.Equals(FTransform::Identity)) return;
	Carrying = Now;
	// Before the new pose goes to everything attached to it, so gun and hand change in the same frame
	if (ShooterCharacter) ShooterCharacter->SeatGun();
}

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> NewMoves(TEXT("move.New"), 1, TEXT("Test: 0 = the bodies move as they did before."));
#endif

FString UShooterAnimInstance::TellMoves() { return GetProxyOnGameThread<FShooterAnimInstanceProxy>().Moves.Tell(); }

void UShooterAnimInstance::UpdateMoves(const FVector& Velocity)
{
	// The own arms in first person are taken from this body: there everything stays as it was
	const bool bOwnFirstPerson = ShooterCharacter->inFirst && ShooterCharacter->IsLocallyControlled() && ShooterCharacter->IsPlayerControlled();
	MoveInput.bOn = bMovesHooked && bWeaponEquipped && !bElimed && !bHoldingTheFlag && !bOwnFirstPerson && Rungs.Alpha <= 0.f && MoveClips.Num() == FMoveLayer::GetClips().Num();
#if !UE_BUILD_SHIPPING
	// Trying it out: F6 changes between the old and the new movement
	static uint64 Pressed = 0;
	const APlayerController* Player = ShooterCharacter->IsLocallyControlled() ? Cast<APlayerController>(ShooterCharacter->GetController()) : nullptr;
	if (Player && Player->WasInputKeyJustPressed(EKeys::F6) && Pressed != GFrameCounter)
	{
		Pressed = GFrameCounter;
		const bool bNew = NewMoves.GetValueOnGameThread() == 0;
		NewMoves->Set(bNew ? 1 : 0, ECVF_SetByConsole);
		UE_LOG(LogTemp, Display, TEXT("[Move] %s"), bNew ? TEXT("new") : TEXT("old"));
		if (GEngine) GEngine->AddOnScreenDebugMessage(8106, 6.f, bNew ? FColor::Green : FColor::Orange, bNew ? TEXT("NEW movement (F6 changes)") : TEXT("OLD movement (F6 changes)"), true, FVector2D(2.f));
	}
	MoveInput.bOn &= NewMoves.GetValueOnGameThread() != 0;
#endif
	const UShooterMovementComponent* Legs = ShooterCharacter->GetShooterMovement();
	MoveInput.bPlain = IsInAir || TurningInPlace != ETurningInPlace::ETIP_NotTurning;
	MoveInput.bSlide = Legs && Legs->IsSliding();
	MoveInput.bAir = IsInAir;
	MoveInput.Falls = IsInAir ? FMath::Max(0.f, -float(ShooterCharacter->GetVelocity().Z)) : 0.f;
	const APlayerState* Who = ShooterCharacter->GetPlayerState();
	MoveInput.Seed = Who ? uint32(Who->GetPlayerId()) : GetTypeHash(ShooterCharacter->GetName());
	const AGameStateBase* Game = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	MoveInput.Clock = Game ? float(FMath::Fmod(Game->GetServerWorldTimeSeconds(), 7200.)) : 0.f;
	MoveInput.bEyes = bOwnFirstPerson;
	MoveInput.bCrouch = bIsCrouched;
	MoveInput.bAim = bAiming;
	MoveInput.bSprint = bIsSprinting;
	MoveInput.bFeetStay = bRotateRootBone;
	MoveInput.TurnedAway = bRotateRootBone ? AO_Yaw : 0.f;
	MoveInput.Velocity = speed > 0.f ? Velocity : FVector::ZeroVector;
	MoveInput.MaxSpeed = ShooterCharacter->GetCharacterMovement()->GetMaxSpeed();
	MoveInput.Clips = &MoveClips;

	// Straight into the graph: by way of PreUpdate it came one picture late, and the body jerked when the feet let go of the ground
	FMoveLayer& Layer = GetProxyOnGameThread<FShooterAnimInstanceProxy>().Moves;
	Layer.In = MoveInput;
	if (Layer.Steps != StepsHeard && Layer.IsLeading() && !MoveInput.bSlide && GetWorld() && GetWorld()->IsGameWorld()) ShooterCharacter->PlayFootstep();
	StepsHeard = Layer.Steps;
}

void UShooterAnimInstance::UpdateStride(float DeltaTime, const FVector& Velocity)
{
	const bool bOwnFirstPerson = ShooterCharacter->inFirst && ShooterCharacter->IsLocallyControlled() && ShooterCharacter->IsPlayerControlled();
	const bool bWalks = bWeaponEquipped && isAccerlating && !IsInAir && !bIsSprinting && !bElimed && !bHoldingTheFlag && !bOwnFirstPerson && speed > 20.f;
	float Wanted = 1.f;
	if (bWalks && !(MoveInput.bOn && !MoveInput.bPlain))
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
	// Round a pistol the free hand's fingers lie on the other fist. The pose leaves them hanging open under the grip
	if (bPistol) FingerCurl = FVector4(45., 30., 25., 0.) * (PistolAlpha * ShooterCharacter->GetLyraGripAlpha());
	ThumbWay = EquippedWeapon ? EquippedWeapon->LeftHandRotation.UnrotateVector(EquippedWeapon->LeftThumb.GetSafeNormal()) * FingerAlpha : FVector::ZeroVector;
	// Only while both hands just hold it
	const bool bHolds = bOnGun && !bPistol && !bReloading && !bIsSprinting && !bHoldingTheFlag;
	ReachShare = bOwnFirstPerson ? 0.f : FMath::FInterpTo(ReachShare, bHolds ? 1.f : 0.f, DeltaTime, bReloading ? 25.f : 8.f);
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

FVector UShooterAnimInstance::GetSeenTarget(float DeltaTime)
{
	FVector Start, Way;
	ShooterCharacter->GetSeenAimLine(Start, Way);
	// How far away it is changes slowly enough for a look every tenth of a second; the direction is new in every picture
	SeenRangeWait -= DeltaTime;
	if (SeenRangeWait <= 0.f && GetWorld())
	{
		SeenRangeWait = FMath::FRandRange(0.08f, 0.12f);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SeenTarget), true, ShooterCharacter);
		if (EquippedWeapon) Params.AddIgnoredActor(EquippedWeapon);
		FHitResult Hit;
		SeenRange = GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Way * 10000., ECC_Visibility, Params) ? Hit.Distance : 10000.f;
	}
	return Start + Way * SeenRange;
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
		// The back against a wall and still going backwards: it stands, instead of running on the spot with its feet in the wall
		// (measured by the ground it covers: blocked by a wall, the speed can still read as a full run)
		const FVector Here = ShooterCharacter->GetActorLocation();
		const bool bPushes = isAccerlating && !IsInAir && ShooterCharacter->GetWallShift() > 5.f && FVector::DistSquared2D(Here, StuckAt) < FMath::Square(4.f);
		StuckFor = bPushes ? StuckFor + DeltaTime : 0.f;
		if (!bPushes) StuckAt = Here;
		if (StuckFor > 0.15f)
		{
			isAccerlating = false;
			speed = 0.f;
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
			// Everything about the gun is measured from the hand that carries it, also while the real one is at the bolt
			const FTransform Carrier = Carrying * ShooterCharacter->GetMesh()->GetSocketTransform(FName("hand_r"));
			OutPosition = Carrier.InverseTransformPosition(LeftHandTransform.GetLocation());
			OutRotation = Carrier.InverseTransformRotation(LeftHandTransform.GetRotation()).Rotator();
			LeftHandTransform.SetLocation(OutPosition);
			LeftHandTransform.SetRotation(FQuat(OutRotation));
			// Everybody's gun is turned onto what he aims at, not only the own one: the clips are made for a rifle and only roughly point there
			const int32 SeenMode = SeenHands::Mode();
			const bool bHuman = ShooterCharacter->IsLocallyControlled() && ShooterCharacter->IsPlayerControlled();
			if (SeenMode < 1 && !bHuman) bLocallyControlled = false;
			if (SeenMode > 0 ? ShooterCharacter->IsLocallyControlled() || ShooterCharacter->UsesLyraGrip() : bHuman || (SeenMode == 0 && ShooterCharacter->IsLocallyControlled()))
			{
				bLocallyControlled = true;   // all the graph takes from it: the right hand follows RightHandRotation
				FRotator LookAtRotation;
				if (ShooterCharacter->UsesLyraGrip())
				{
					// Absolute solve: barrel on the target and the gun upright, then whatever hand rotation gives that.
					// (Nudging last frame's hand instead leaves the roll free, and the gun slowly ends up on its side.)
					USkeletalMeshComponent* WMesh = EquippedWeapon->GetWeaponMesh();
					const FQuat Hand = Carrier.GetRotation();
					const FQuat HandToGun = Hand.Inverse() * WMesh->GetComponentQuat();
					// Only the player at this machine has a crosshair point for every picture. A bot's is from its last shot, other people's never gets here
					const bool bOwnPlayer = bHuman || SeenMode == 0;
					const FQuat View = ShooterCharacter->GetSeenAimRotation().Quaternion();   // the exact view for the own player
					const FVector Aim = View.GetForwardVector();
					FVector ToTarget = (bOwnPlayer ? ShooterCharacter->GetHitTarget() : GetSeenTarget(DeltaTime)) - EquippedWeapon->GetMuzzleLocation();
					// Very close or behind-the-muzzle targets would fold the wrist: fall back to the aim direction
					const float Dist = ToTarget.Size();
					ToTarget = Dist > 1.f ? ToTarget / Dist : Aim;
					if ((ToTarget | Aim) < 0.9f) ToTarget = Aim;
					else ToTarget = FMath::Lerp(Aim, ToTarget, FMath::GetMappedRangeValueClamped(FVector2D(100.f, 300.f), FVector2D(0.f, 1.f), Dist)).GetSafeNormal();
					// The point under the crosshair jumps between near and far things: ease across, but never lag behind the view itself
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

		UpdateMoves(Velocity);
		UpdateHandsPush(DeltaTime);
		UpdateClimb(DeltaTime);
		UpdateBombWork(DeltaTime);
		UpdateKnife(DeltaTime);
		UpdateBolt(DeltaTime);
		UpdateInspect(DeltaTime);
		UpdateGunRoom(DeltaTime);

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
			if (ShooterCharacter->GetOwnReload() >= 0.f) bUseFabrick = bUseAimOffsets = bTransformRightHand = true;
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
