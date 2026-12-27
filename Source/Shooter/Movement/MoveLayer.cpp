#include "MoveLayer.h"
#include "Animation/AnimClassInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_SaveCachedPose.h"
#include "Animation/AnimNode_StateMachine.h"
#include "Animation/AnimSequence.h"
#include "BonePose.h"
#include "TwoBoneIK.h"
#include "HAL/IConsoleManager.h"

namespace
{
#include "MoveClips.inl"

	constexpr float Rows = 30.f;
	constexpr int32 SprintClip = 48, IdleClip = 49, IdleAimClip = 50, IdleCrouchClip = 51;
	enum { Loop, Begin, Halt, Round };

	// How low, how far bent and how far ahead a body goes in each set, so head and chest stay where the soldiers always had them: cm, degrees, cm
	struct FCarry { float Low, Bow, Ahead; };
	const FCarry Carries[4][4] = {
		{ { 1.f, 0.f, 0.f }, { 4.f, 3.f, 0.f }, { 6.f, 9.f, 2.f }, { 4.5f, 2.f, 0.f } },
		{ { 2.f, 0.f, 7.f }, { 4.f, 2.f, 5.f }, { 6.f, 6.f, 8.f }, { 3.f, 2.f, 1.f } },
		{ { 9.f, 0.f, 8.f }, { 11.f, 0.f, 0.f }, { 4.f, 0.f, 2.f }, { 7.f, 0.f, 0.f } },
		{ { 0.f, 0.f, 0.f }, { 0.f, 0.f, 0.f }, { 0.f, 0.f, 0.f }, { 0.f, 0.f, 0.f } } };

	float Turned(float From, float To) { return FMath::FindDeltaAngleDegrees(From, To); }
	float Smooth(float Seconds, float DeltaTime) { return 1.f - FMath::Exp(-DeltaTime / Seconds); }
}

TConstArrayView<FMoveClip> FMoveLayer::GetClips() { return MoveClips; }

// ---------------------------------------------------------------------------------------------------- from pose to pose

FVector FMoveEase::Fade(const FVector& X, const FVector& V, float T, float Length)
{
	// From X on with speed V, and at rest at nothing after Length
	const double S = FMath::Clamp(T / Length, 0.f, 1.f), S3 = S * S * S;
	return X * (1. - S3 * (10. - S * (15. - S * 6.))) + V * (Length * (S - S3 * (6. - S * (8. - S * 3.))));
}

void FMoveEase::Start(const FCompactPose& New, const FCompactPose& NewBefore, float NewStep, float Seconds)
{
	Bones.Reset();
	if (!Knows(New)) return;
	const bool bMoving = Before.Num() == Last.Num() && LastStep > UE_KINDA_SMALL_NUMBER;
	const auto Way = [](const FQuat& To, const FQuat& From) { FQuat Q = To * From.Inverse(); Q.EnforceShortestArcWith(FQuat::Identity); return Q.ToRotationVector(); };
	Bones.SetNum(New.GetNumBones());
	for (const FCompactPoseBoneIndex Index : New.ForEachBoneIndex())
	{
		const int32 i = Index.GetInt();
		FBone& Bone = Bones[i];
		Bone.Off = Way(Last[i].GetRotation(), NewBefore[Index].GetRotation());
		if (bMoving) Bone.Speed = ((Way(Last[i].GetRotation(), Before[i].GetRotation()) / LastStep) - (Way(New[Index].GetRotation(), NewBefore[Index].GetRotation()) / NewStep)).GetClampedToMaxSize(9.);
	}
	const FCompactPoseBoneIndex Hip(1);
	HipOff = Last[1].GetTranslation() - NewBefore[Hip].GetTranslation();
	HipSpeed = bMoving ? ((Last[1].GetTranslation() - Before[1].GetTranslation()) / LastStep - (New[Hip].GetTranslation() - NewBefore[Hip].GetTranslation()) / NewStep).GetClampedToMaxSize(150.) : FVector::ZeroVector;
	Time = 0.f;
	Length = Seconds;
}

void FMoveEase::Apply(FCompactPose& Pose, float DeltaTime)
{
	if (Bones.Num() != Pose.GetNumBones()) { Bones.Reset(); return; }
	Time += DeltaTime;
	if (Time >= Length) { Bones.Reset(); return; }
	for (const FCompactPoseBoneIndex Index : Pose.ForEachBoneIndex())
	{
		const FBone& Bone = Bones[Index.GetInt()];
		const FVector Now = Fade(Bone.Off, Bone.Speed, Time, Length);
		if (Now.SizeSquared() > 1.e-7) Pose[Index].SetRotation((FQuat::MakeFromRotationVector(Now) * Pose[Index].GetRotation()).GetNormalized());
	}
	Pose[FCompactPoseBoneIndex(1)].AddToTranslation(Fade(HipOff, HipSpeed, Time, Length));
}

void FMoveEase::Remember(const FCompactPose& Pose, float DeltaTime)
{
	Swap(Last, Before);
	LastStep = DeltaTime;
	Last.SetNumUninitialized(Pose.GetNumBones());
	for (const FCompactPoseBoneIndex Index : Pose.ForEachBoneIndex()) Last[Index.GetInt()] = Pose[Index];
}

void FMoveArms::Smooth(FCompactPose& Pose, float DeltaTime)
{
	if (DeltaTime < 0.0005f) return;
	constexpr float Length = 0.2f;
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	static const TCHAR* Names[2][4] = { { TEXT("clavicle_l"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l") }, { TEXT("clavicle_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r") } };
	FCompactPoseBoneIndex Index[2][4] = { { FCompactPoseBoneIndex(0), FCompactPoseBoneIndex(0), FCompactPoseBoneIndex(0), FCompactPoseBoneIndex(0) }, { FCompactPoseBoneIndex(0), FCompactPoseBoneIndex(0), FCompactPoseBoneIndex(0), FCompactPoseBoneIndex(0) } };
	FQuat Raw[2][4], Chest = FQuat::Identity;
	bool bJump = false;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			const int32 At = Bones.GetPoseBoneIndexForBoneName(Names[Side][i]);
			if (At != INDEX_NONE) Index[Side][i] = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(At));
			if (At == INDEX_NONE || !Index[Side][i].IsValid()) { Forget(); return; }
		}
		// Seen from the whole body: the aim turns the chest against the arms, and only both together say whether the hand jumped
		FTransform Hand = FTransform::Identity;
		for (FCompactPoseBoneIndex Bone = Bones.GetParentBoneIndex(Index[Side][0]); Bone.IsValid(); Bone = Bones.GetParentBoneIndex(Bone)) Hand = Hand * Pose[Bone];
		Chest = Hand.GetRotation();
		FVector Elbow = FVector::ZeroVector;
		for (int32 i = 0; i < 4; ++i) { Hand = Pose[Index[Side][i]] * Hand; Raw[Side][i] = Hand.GetRotation(); if (i == 2) Elbow = Hand.GetLocation(); }
		FArm& Arm = Sides[Side];
		// What an arm can do in this time, and more than that is a jump. An elbow can turn over while the hand stays where it is
		if (Known > 1)
		{
			// (right after a jump the last way of the hand says nothing: it was the jump)
			const float Goes = bJumped ? 0.f : FMath::Min(DeltaTime / LastStep, 2.f), Most = 5.f + (bJumped ? 500.f * DeltaTime : 9000.f * DeltaTime * DeltaTime);
			bJump |= FVector::Dist(Hand.GetLocation(), Arm.Hand + (Arm.Hand - Arm.HandBefore) * Goes) > Most || FVector::Dist(Elbow, Arm.Elbow + (Arm.Elbow - Arm.ElbowBefore) * Goes) > Most
				|| Arm.Palm.AngularDistance(Hand.GetRotation()) > FMath::DegreesToRadians(22.f) + 14.f * DeltaTime;
		}
		Arm.ElbowBefore = Arm.Elbow;
		Arm.Elbow = Elbow;
		Arm.HandBefore = Arm.Hand;
		Arm.Hand = Hand.GetLocation();
		Arm.Palm = Hand.GetRotation();
	}
	Time += DeltaTime;
	const auto Way = [](const FQuat& To, const FQuat& From) { FQuat Q = To * From.Inverse(); Q.EnforceShortestArcWith(FQuat::Identity); return Q.ToRotationVector(); };
	if (bJump || bJumped)
	{
		// How fast the new movement is can only be told one picture later: then once more from there, with both speeds
		Time = DeltaTime;
		for (int32 Side = 0; Side < 2; ++Side)
			for (int32 i = 0; i < 4; ++i)
			{
				FArm& Arm = Sides[Side];
				Arm.Off[i] = Way(Arm.Out[i], bJump ? Raw[Side][i] : Arm.RawBefore[i]);
				Arm.Speed[i] = (Way(Arm.Out[i], Arm.OutBefore[i]) / LastStep).GetClampedToMaxSize(bJump ? 6. : 16.);
				if (!bJump) Arm.Speed[i] -= (Way(Raw[Side][i], Arm.RawBefore[i]) / DeltaTime).GetClampedToMaxSize(16.);
			}
	}
	bJumped = bJump;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FArm& Arm = Sides[Side];
		FQuat Above = Chest;
		for (int32 i = 0; i < 4; ++i)
		{
			const FQuat Now = Time < Length ? (FQuat::MakeFromRotationVector(FMoveEase::Fade(Arm.Off[i], Arm.Speed[i], Time, Length)) * Raw[Side][i]).GetNormalized() : Raw[Side][i];
			if (Time < Length) Pose[Index[Side][i]].SetRotation((Above.Inverse() * Now).GetNormalized());
			Above = Now;
			Arm.OutBefore[i] = Known > 0 ? Arm.Out[i] : Now;
			Arm.Out[i] = Now;
			Arm.RawBefore[i] = Raw[Side][i];
		}
	}
	++Known;
	LastStep = DeltaTime;
}

// ---------------------------------------------------------------------------------------------------- the clips

static float Between(int32 Clip, float Time, int32& Low, int32& High)
{
	const FMoveClip& C = MoveClips[Clip];
	const float At = FMath::Clamp(Time * Rows, 0.f, C.Num - 1.001f);
	Low = C.First + int32(At);
	High = Low + 1;
	return At - int32(At);
}

float FMoveLayer::GroundAt(int32 InClip, float InTime) const
{
	int32 A, B; const float F = Between(InClip, InTime, A, B);
	return FMath::Lerp(MoveRows[A].Ground, MoveRows[B].Ground, F);
}

float FMoveLayer::StepAt(int32 InClip, float InTime) const
{
	int32 A, B; const float F = Between(InClip, InTime, A, B);
	float To = MoveRows[B].Step;
	if (To < MoveRows[A].Step) To += 1.f;
	return FMath::Frac(FMath::Lerp(MoveRows[A].Step, To, F));
}

uint8 FMoveLayer::DownAt(int32 InClip, float InTime) const
{
	const FMoveClip& C = MoveClips[InClip];
	return MoveRows[C.First + FMath::Clamp(FMath::RoundToInt32(InTime * Rows), 0, C.Num - 1)].Down;
}

float FMoveLayer::TimeOfStep(int32 InClip, float Step) const
{
	const FMoveClip& C = MoveClips[InClip];
	for (int32 i = 0; i < C.Num - 1; ++i)
	{
		const float A = MoveRows[C.First + i].Step;
		const float Length = FMath::Frac(MoveRows[C.First + i + 1].Step - A + 1.f), To = FMath::Frac(Step - A + 1.f);
		if (To <= Length && Length > 0.f) return (i + To / Length) / Rows;
	}
	return 0.f;
}

float FMoveLayer::TimeOfGround(int32 InClip, float From, float Ground) const
{
	const FMoveClip& C = MoveClips[InClip];
	for (int32 i = FMath::Clamp(int32(From * Rows), 0, C.Num - 2); i < C.Num - 1; ++i)
	{
		const float A = MoveRows[C.First + i].Ground, B = MoveRows[C.First + i + 1].Ground;
		if (B >= Ground) return FMath::Max(From, (i + (B > A ? FMath::Clamp((Ground - A) / (B - A), 0.f, 1.f) : 0.f)) / Rows);
	}
	return (C.Num - 1) / Rows;
}

int32 FMoveLayer::Pick(int32 InWay, int32 Kind) const
{
	if (Set == 3) return Kind == Loop && InWay == 0 ? SprintClip : InWay * 4 + Kind;
	return Set * 16 + InWay * 4 + Kind;
}

int32 FMoveLayer::PickSet(float Speed) const
{
	if (In.bCrouch) return 2;
	if (In.bSprint && Speed > 480.f) return 3;
	return Speed < (Set == 1 ? 370.f : 320.f) && In.MaxSpeed < 400.f ? 1 : 0;
}

int32 FMoveLayer::WayOf(float Angle) const
{
	// Ahead and back carry the diagonals, the sideways steps are only for straight sideways: so nobody ever runs with the hips turned away from where they go
	const float Off = FMath::Abs(FMath::UnwindDegrees(Angle));
	if (In.bSprint && Set == 3) return 0;   // a sprint always runs where it goes, the hips bring the legs there
	if (Off < (Way == 0 ? 73.f : 62.f)) return 0;
	if (Off > (Way == 2 ? 107.f : 118.f)) return 2;
	return FMath::UnwindDegrees(Angle) > 0.f ? 1 : 3;
}

// ---------------------------------------------------------------------------------------------------- the node

bool FMoveLayer::Hook(UAnimInstance* Instance)
{
	const IAnimClassInterface* Class = Instance ? IAnimClassInterface::GetFromClass(Instance->GetClass()) : nullptr;
	if (Class == nullptr) return false;
	const TArray<FStructProperty*>& Nodes = Class->GetAnimNodeProperties();
	for (const FStructProperty* Save : Nodes)
	{
		if (Save->Struct != FAnimNode_SaveCachedPose::StaticStruct()) continue;
		FAnimNode_SaveCachedPose* Node = Save->ContainerPtrToValuePtr<FAnimNode_SaveCachedPose>(Instance);
		if (Node->Pose.GetLinkNode() == this) return true;
		if (!Nodes.IsValidIndex(Node->Pose.LinkID) || Nodes[Node->Pose.LinkID]->Struct != FAnimNode_StateMachine::StaticStruct()) continue;
		const FAnimNode_StateMachine* Machine = Nodes[Node->Pose.LinkID]->ContainerPtrToValuePtr<FAnimNode_StateMachine>(Instance);
		const TArray<FBakedAnimationStateMachine>& Baked = Class->GetBakedStateMachines();
		if (!Baked.IsValidIndex(Machine->StateMachineIndexInClass) || Baked[Machine->StateMachineIndexInClass].MachineName != TEXT("Equipped")) continue;
		Source.SetLinkNode(const_cast<FAnimNode_StateMachine*>(Machine));
		Node->Pose.SetLinkNode(this);
		return true;
	}
	return false;
}

void FMoveLayer::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	Source.Initialize(Context);
	Ease.Forget();
	bFresh = true;
}

void FMoveLayer::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
}

void FMoveLayer::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	// The graph's own movement goes on underneath, so it can take over at any moment
	Source.Update(Context);
	const float DeltaTime = Context.GetDeltaTime();
	Waited += DeltaTime;
	if (In.bOn) Think(DeltaTime, Context.AnimInstanceProxy->GetComponentTransform());
	else { Clip = INDEX_NONE; bFresh = true; Freed = 0.f; }
}

void FMoveLayer::Play(int32 NewClip, float NewTime, float Seconds)
{
	Clip = NewClip;
	Time = NewTime;
	Pace = 1.f;
	Late = 0.f;
	EaseNext = FMath::Max(EaseNext, Seconds);
}

float FMoveLayer::Wander(int32 What, float Seconds) const
{
	const float At = In.Clock / Seconds + (Mine(What) + 1.f) * 50.f, Slot = FMath::FloorToFloat(At);
	const auto Place = [&](float S) { return float(HashCombineFast(GetTypeHash(In.Seed), GetTypeHash(int32(S) * 131 + What)) & 0xffff) / 32767.5f - 1.f; };
	return FMath::Lerp(Place(Slot), Place(Slot + 1.f), FMath::SmoothStep(0.55f, 1.f, At - Slot));
}

void FMoveLayer::Think(float DeltaTime, const FTransform& NewMesh)
{
	const FVector Here = NewMesh.GetLocation();
	const FVector Velocity(In.Velocity.X, In.Velocity.Y, 0.);
	const float Speed = float(Velocity.Size());
	double Went = FVector::Dist2D(Here, LastPlace);
	if (bFresh || Went > 150. + Speed * DeltaTime * 2.f)
	{
		// New here, or put somewhere else
		bFresh = false;
		Ease.Forget();
		for (FMoveFoot& Foot : Feet) Foot = FMoveFoot();
		Hips = HipsSpeed = HipsWanted = Freed = 0.f;
		Slip = FVector::ZeroVector;
		Push = FVector::ZeroVector;
		LastVelocity = Velocity;
		LastTurned = In.TurnedAway;
		bLastStay = In.bFeetStay;
		LastSpeed = Peak = Speed;
		Went = Speed * DeltaTime;
		Clip = INDEX_NONE;
		Stage = EStage::Idle;
	}
	LastPlace = Here;
	Mesh = NewMesh;
	StageTime += DeltaTime;

	// Where to, seen from the soldier: 0 ahead, 90 right
	const FVector Local = Mesh.InverseTransformVectorNoScale(Velocity);
	const float Angle = Speed > 5.f ? FMath::RadiansToDegrees(FMath::Atan2(float(-Local.X), float(Local.Y))) : 0.f;
	const bool bMoves = Speed > 15.f;
	Going = Angle;

	// The graph stops turning the body against the look: the hips take that over and come round by themselves
	if (bLastStay && !In.bFeetStay) { Hips -= LastTurned; Freed += LastTurned; }
	else if (!bLastStay && In.bFeetStay) Hips += In.TurnedAway;
	bLastStay = In.bFeetStay;
	LastTurned = In.TurnedAway;

	if (In.bSlide)
	{
		// Under the slide's own clip a crouch waits: from there it goes on, whatever comes after
		if (!bAway) { bAway = true; Play(IdleCrouchClip, 0.f, 0.25f); }
		Stage = EStage::Idle;
		StageTime = 0.f;
		HipsWanted = 0.f;
	}
	else if (In.bPlain)
	{
		bAway = false;
		if (Clip != INDEX_NONE) Play(INDEX_NONE, 0.f, 0.2f);
		Stage = EStage::Idle;
		StageTime = 0.f;
		HipsWanted = 0.f;
	}
	else
	{
		const int32 Rest = In.bCrouch ? IdleCrouchClip : In.bAim ? IdleAimClip : IdleClip;
		const int32 WasSet = Set;
		const auto Breath = [&](int32 Of) { return (Mine(1) * 0.5f + 0.5f) * 0.9f * (MoveClips[Of].Num - 1) / Rows; };   // nobody breathes in step with the next
		Peak = FMath::Max(Speed, FMath::Lerp(Peak, Speed, Smooth(0.12f, DeltaTime)));
		const bool bBrakes = !bMoves || (Speed < LastSpeed - 5.f && Speed < Peak * 0.75f && Speed < In.MaxSpeed * 0.72f);
		const bool bGains = bMoves && (Speed > LastSpeed + 2.f || Slow > 0.12f);
		Slow = bMoves && !bBrakes ? Slow + DeltaTime : 0.f;
		const int32 Nearest = WayOf(Angle);
		const auto Begins = [&]
		{
			Set = PickSet(Speed);
			// Straight back the way it came: the foot is planted, the weight goes over it, off the other way
			const bool bRound = LastWay.SizeSquared() > 0.5 && FVector::DotProduct(LastWay, Velocity / Speed) < -0.75 && Stage == EStage::Stop && StageTime < 0.3f;
			if (bRound && Way == ((Nearest + 2) & 3))
			{
				const int32 Turn = Pick(Way, Round);
				Way = Nearest;
				Play(Turn, MoveClips[Turn].Turn / Rows, 0.22f);
				Stage = EStage::Turn;
			}
			else if (Speed < 260.f)
			{
				Way = Nearest;
				Play(Pick(Way, Begin), 1.f / Rows, 0.2f);
				Stage = EStage::Start;
			}
			else
			{
				Way = Nearest;
				Play(Pick(Way, Loop), TimeOfStep(Pick(Way, Loop), 0.4f), 0.25f);
				Stage = EStage::Go;
			}
			StageTime = 0.f;
		};

		if (Clip == INDEX_NONE || bAway)
		{
			bAway = false;
			// Back from the graph: a jump, a turn on the spot
			if (bMoves)
			{
				Set = PickSet(Speed);
				Way = Nearest;
				Play(Pick(Way, Loop), TimeOfStep(Pick(Way, Loop), 0.4f), 0.25f);
				Stage = EStage::Go;
			}
			else
			{
				Play(Rest, Breath(Rest), 0.25f);
				Stage = EStage::Idle;
			}
			StageTime = 0.f;
		}
		else if (Stage == EStage::Idle || Stage == EStage::Stop)
		{
			if (bMoves && bGains) Begins();
			else if (Stage == EStage::Stop)
			{
				Time += DeltaTime * 1.1f;
				if (Time >= (MoveClips[Clip].Num - 1) / Rows || (Rest != IdleClip && StageTime > 0.25f)) { Stage = EStage::Idle; Play(Rest, Breath(Rest), 0.35f); StageTime = 0.f; }
			}
			else if (Clip != Rest) Play(Rest, Breath(Rest), 0.25f);
			else Time = FMath::Fmod(Time + DeltaTime, (MoveClips[Clip].Num - 1) / Rows);
		}
		else if (bBrakes)
		{
			if (Set == 3) Set = 0;
			const int32 Stop = Pick(Way, Halt);
			const FMoveClip& C = MoveClips[Stop];
			const float Left = FMath::Clamp(Speed * 0.035f, 2.f, 14.f);
			Play(Stop, TimeOfGround(Stop, 0.f, MoveRows[C.First + C.Num - 1].Ground - Left), 0.28f);
			Stage = EStage::Stop;
			StageTime = 0.f;
		}
		else
		{
			// On the way. Another direction, another pace: the same moment of the step in another clip
			const int32 NewSet = PickSet(Speed);
			const bool bOther = Nearest != Way;
			if (bOther || NewSet != WasSet)
			{
				const float Step = StepAt(Clip, Time);
				const int32 OldWay = Way;
				if (bOther) Way = Nearest;
				Set = NewSet;
				if (Stage == EStage::Start && StageTime < 0.1f) Play(Pick(Way, Begin), Time, 0.2f);
				else
				{
					Stage = EStage::Go;
					StageTime = 0.f;
					Play(Pick(Way, Loop), TimeOfStep(Pick(Way, Loop), Step), bOther && ((OldWay ^ Way) & 1) == 0 ? 0.3f : 0.25f);
				}
			}

			// The clip goes as far as the soldier went. What that alone would make too quick or too slow, longer or shorter steps take over
			const FMoveClip& C = MoveClips[Clip];
			const float Whole = MoveRows[C.First + C.Num - 1].Ground, End = (C.Num - 1) / Rows;
			const float Own = C.bLoop ? Whole / End : Set == 0 || Set == 3 ? 548.f : 274.f;
			const float Ratio = FMath::Clamp(Speed / Own, 0.3f, 2.5f);
			Reach = FMath::FInterpTo(Reach, Stage == EStage::Go ? FMath::Clamp(FMath::Pow(Ratio, 0.3f) * (1.f + 0.035f * Mine(2)), 0.82f, 1.18f) : 1.f, DeltaTime, 8.f);
			const float Ground = GroundAt(Clip, Time) + float(FMath::Min(Went, Speed * DeltaTime * 1.5f + 1.f)) / Reach + (C.bLoop ? 0.f : Late);
			const float Was = Time;
			uint8 Down = DownAt(Clip, Was);
			if (C.bLoop && Ground >= Whole) Time = TimeOfGround(Clip, 0.f, Ground - Whole);
			else
			{
				// A start or a turn round picks up its pace: jumping to where it should be would throw the arms about
				Pace = FMath::Clamp((TimeOfGround(Clip, Time, Ground) - Time) / FMath::Max(DeltaTime, 0.001f), FMath::Max(0.25f, Pace - 14.f * DeltaTime), FMath::Min(Stage == EStage::Turn ? 1.7f : 2.2f, Pace + 14.f * DeltaTime));
				Time = FMath::Min(Time + Pace * DeltaTime, End);
				Late = FMath::Clamp(Ground - GroundAt(Clip, Time), -10.f, 25.f);
			}
			for (float T = Was; T < Time || (Time < Was && T < End); T += 1.f / Rows)
			{
				const uint8 Now = DownAt(Clip, FMath::Min(T + 1.f / Rows, Time < Was ? End : Time));
				if (Now & ~Down && Stage != EStage::Start) ++Steps;
				else if (Now & ~Down && StageTime > 0.12f) ++Steps;
				Down = Now;
			}
			if (!C.bLoop && Time >= End - 0.5f / Rows)
			{
				Stage = EStage::Go;
				StageTime = 0.f;
				Play(Pick(Way, Loop), 0.f, 0.15f);
			}
		}
		if (bMoves && Stage != EStage::Stop && Stage != EStage::Idle)
		{
			LastWay = Velocity / Speed;
			HipsWanted = FMath::Clamp(Turned(Way * 90.f, Angle), -90.f, 90.f);
		}
		else if (Stage == EStage::Idle || StageTime > 0.15f) HipsWanted = 0.f;
	}

	// Hips: soft and without going past
	{
		constexpr float Stiff = 16.f;
		const float Gap = Hips - HipsWanted, Fall = FMath::Exp(-Stiff * DeltaTime), Pull = HipsSpeed + Stiff * Gap;
		Hips = HipsWanted + (Gap + Pull * DeltaTime) * Fall;
		HipsSpeed = (HipsSpeed - Stiff * Pull * DeltaTime) * Fall;
	}

	// Weight: into the start, back in the stop, into the bend
	if (DeltaTime > UE_KINDA_SMALL_NUMBER) Push = FMath::Lerp(Push, ((Velocity - LastVelocity) / DeltaTime).GetClampedToMaxSize(2200.), Smooth(0.09f, DeltaTime));
	LastVelocity = Velocity;
	LastSpeed = Speed;

	const FVector2D Course(Local.X, Local.Y);
	if (bMoves) ReachWay = FMath::Lerp(ReachWay, Course.GetSafeNormal(), Smooth(0.08f, DeltaTime)).GetSafeNormal();
	const bool bCarries = Clip != INDEX_NONE && Stage != EStage::Idle && Stage != EStage::Stop;
	FCarry Want = bCarries ? Carries[Set][Way] : FCarry{ 0.f, 0.f, 0.f };
	if (Stage == EStage::Turn) Want = FCarry{ 0.f, 0.f, 0.f };   // goes down far enough by itself
	if (bCarries)
	{
		// Every man has his own way of doing it, by a little
		Want.Low += 0.8f * Mine(3);
		Want.Bow += 1.2f * Mine(4) + 0.8f * Wander(5, 2.3f);
	}
	Rests = FMath::FInterpTo(Rests, Clip != INDEX_NONE && !bCarries && Stage == EStage::Idle && StageTime > 0.5f && !In.bSlide ? (In.bAim || In.bCrouch ? 0.4f : 1.f) : 0.f, DeltaTime, bCarries ? 9.f : 2.f);
	// The knees take the landing
	if (In.bAir) Fell = FMath::Max(Fell * FMath::Exp(-DeltaTime * 4.f), In.Falls);
	else if (bWasAir) { DipSpeed += FMath::Clamp((Fell - 120.f) * 0.65f, 0.f, 340.f); Fell = 0.f; }
	bWasAir = In.bAir;
	{
		constexpr float Stiff = 15.f;
		const float Pull = DipSpeed + Stiff * Dip, Fall = FMath::Exp(-Stiff * DeltaTime);
		Dip = (Dip + Pull * DeltaTime) * Fall;
		DipSpeed = (DipSpeed - Stiff * Pull * DeltaTime) * Fall;
	}
	const float Soft = Smooth(0.1f, DeltaTime);
	Low = FMath::Lerp(Low, Want.Low, Soft);
	Bow = FMath::Lerp(Bow, Want.Bow, Soft);
	Ahead = FMath::Lerp(Ahead, Want.Ahead, Soft);
	// How quiet chest and gun are, and how far the chest leans forward with that
	static const float Leans[3][4] = { { 13.f, 6.f, 3.f, 6.f }, { 7.f, 4.f, 2.f, 4.f }, { 2.f, 0.f, 0.f, 0.f } };
	const bool bRuns = Clip != INDEX_NONE && Set != 3 && Stage != EStage::Idle;
	Calm = FMath::FInterpTo(Calm, !bRuns ? 0.f : In.bAim ? 0.9f : 0.75f, DeltaTime, bRuns ? 9.f : 6.f);
	Forward = FMath::FInterpTo(Forward, !bRuns || Stage == EStage::Stop ? 0.f : FMath::Lerp(Leans[Set][Way], Set == 0 ? 7.f : 3.f, FMath::Min(FMath::Abs(Hips) / 90.f, 1.f)) * (In.bAim ? 0.6f : 1.f), DeltaTime, 9.f);
	// How far the back may lean over the hips, ahead and to the side
	static const float Most[4] = { 26.f, 18.f, 28.f, 36.f };
	LeanMost = FMath::Lerp(LeanMost, Most[Set], Soft);
	Straight = FMath::Lerp(Straight, !bCarries ? 0.f : 1.f, Soft);
	Swing = FMath::Lerp(Swing, Set == 3 && bCarries ? 0.65f : 1.f, Soft);
	if (!bCarries) Reach = FMath::FInterpTo(Reach, 1.f, DeltaTime, 8.f);
}

void FMoveLayer::Evaluate_AnyThread(FPoseContext& Output)
{
	const float DeltaTime = Waited;
	Waited = 0.f;
	UAnimSequence* Sequence = In.bOn && In.Clips && In.Clips->IsValidIndex(Clip) ? (*In.Clips)[Clip].Get() : nullptr;
	if (Sequence == nullptr) Source.Evaluate(Output);
	else
	{
		Output.ResetToRefPose();
		FAnimationPoseData Data(Output);
		Sequence->GetAnimationPose(Data, FAnimExtractContext(double(FMath::Min(Time, Sequence->GetPlayLength())), false));
	}
	if (!In.bOn) { EaseNext = -1.f; return; }
	if (EaseNext > 0.f && Ease.Knows(Output.Pose))
	{
		// The new clip a moment earlier as well: only so the speeds fit together
		FPoseContext Earlier(Output);
		if (Sequence)
		{
			Earlier.ResetToRefPose();
			FAnimationPoseData Data(Earlier);
			Sequence->GetAnimationPose(Data, FAnimExtractContext(double(FMath::Clamp(Time - DeltaTime, 0.f, Sequence->GetPlayLength())), false));
		}
		else Earlier.Pose = Output.Pose;
		Ease.Start(Output.Pose, Earlier.Pose, FMath::Max(DeltaTime, 0.001f), EaseNext);
	}
	EaseNext = -1.f;
	Ease.Apply(Output.Pose, DeltaTime);
	Ease.Remember(Output.Pose, DeltaTime);
	if (Calm > 0.01f) Steady(Output, DeltaTime);
	Place(Output, DeltaTime);
}

void FMoveLayer::Steady(FPoseContext& Output, float DeltaTime)
{
	FCompactPose& Pose = Output.Pose;
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const auto Find = [&](const TCHAR* Name)
	{
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	};
	const FCompactPoseBoneIndex Chest = Find(TEXT("spine_03")), Neck = Find(TEXT("neck_01")), Head = Find(TEXT("head"));
	const int32 Rest = In.bCrouch ? IdleCrouchClip : In.bAim ? IdleAimClip : IdleClip;
	UAnimSequence* Sequence = In.Clips->IsValidIndex(Rest) ? (*In.Clips)[Rest].Get() : nullptr;
	if (!Chest.IsValid() || !Head.IsValid() || Sequence == nullptr) return;
	const auto Facing = [&Bones](const auto& Of, FCompactPoseBoneIndex Bone)
	{
		FQuat Q = FQuat::Identity;
		for (; Bone.IsValid(); Bone = Bones.GetParentBoneIndex(Bone)) Q = Of[Bone].GetRotation() * Q;
		return Q.GetNormalized();
	};
	const int32 Kind = In.bCrouch ? 2 : In.bAim ? 1 : 0;
	FHold& Hold = Holds[Kind];
	if (Hold.Turns.Num() != Pose.GetNumBones())
	{
		// How the gun is held at rest: one picture of it, worked out once
		FPoseContext Still(Output);
		Still.ResetToRefPose();
		FAnimationPoseData Data(Still);
		Sequence->GetAnimationPose(Data, FAnimExtractContext(0., false));
		Hold.Chest = Facing(Still.Pose, Chest);
		Hold.Turns.SetNum(Pose.GetNumBones());
		Arms.Reset();
		TArray<bool> Under;
		Under.Init(false, Pose.GetNumBones());
		const FCompactPoseBoneIndex Shoulders[] = { Find(TEXT("clavicle_l")), Find(TEXT("clavicle_r")) };
		for (const FCompactPoseBoneIndex Bone : Pose.ForEachBoneIndex())
		{
			const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(Bone);
			Under[Bone.GetInt()] = Bone == Shoulders[0] || Bone == Shoulders[1] || (Parent.IsValid() && Under[Parent.GetInt()]);
			if (Under[Bone.GetInt()]) Arms.Add(Bone.GetInt());
			Hold.Turns[Bone.GetInt()] = Still.Pose[Bone].GetRotation();
		}
	}
	if (Held.Num() != Hold.Turns.Num()) { Held = Hold.Turns; HeldChest = Hold.Chest; HeldKind = Kind; HeldFor = 1.f; }
	if (HeldKind != Kind) { HeldKind = Kind; HeldFor = 0.f; }
	if (HeldFor < 1.f)
	{
		// From one hold into the other, not in one jump
		const float Part = (HeldFor += DeltaTime) < 1.f ? Smooth(0.09f, DeltaTime) : 1.f;
		for (const int32 i : Arms) Held[i] = FQuat::Slerp(Held[i], Hold.Turns[i], Part);
		HeldChest = FQuat::Slerp(HeldChest, Hold.Chest, Part);
	}
	// The legs work, chest and gun stay on the target
	const FQuat Looks = Facing(Pose, Head), Was = Facing(Pose, Chest);
	const FQuat Wanted = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Forward)) * HeldChest;
	FQuat Off = FQuat::Slerp(Was, Wanted, Calm * 0.75f) * Was.Inverse();
	Off.EnforceShortestArcWith(FQuat::Identity);
	const FQuat By = FQuat::MakeFromRotationVector(Off.ToRotationVector() / 3.);
	static const TCHAR* Spine[] = { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03") };
	for (const TCHAR* Name : Spine)
	{
		const FCompactPoseBoneIndex Joint = Find(Name);
		if (!Joint.IsValid()) continue;
		const FQuat Parent = Facing(Pose, Bones.GetParentBoneIndex(Joint));
		Pose[Joint].SetRotation((Parent.Inverse() * By * Parent * Pose[Joint].GetRotation()).GetNormalized());
	}
	for (const int32 i : Arms)
	{
		FTransform& Bone = Pose[FCompactPoseBoneIndex(i)];
		Bone.SetRotation(FQuat::Slerp(Bone.GetRotation(), Held[i], Calm));
	}
	// The head keeps looking where it looked
	if (Neck.IsValid())
	{
		const FQuat Parent = Facing(Pose, Bones.GetParentBoneIndex(Neck));
		const FQuat Back = FQuat::Slerp(FQuat::Identity, Looks * Facing(Pose, Head).Inverse(), 0.5f);
		Pose[Neck].SetRotation((Parent.Inverse() * Back * Parent * Pose[Neck].GetRotation()).GetNormalized());
	}
	Pose[Head].SetRotation((Facing(Pose, Bones.GetParentBoneIndex(Head)).Inverse() * Looks).GetNormalized());
}

void FMoveLayer::Place(FPoseContext& Output, float DeltaTime)
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const auto Find = [&](const TCHAR* Name)
	{
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	};
	static const TCHAR* LegNames[2][4] = { { TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l") }, { TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r") } };
	const FCompactPoseBoneIndex Pelvis = Find(TEXT("pelvis"));
	if (!Pelvis.IsValid()) return;
	FCompactPose& Pose = Output.Pose;
	FTransform Root = FTransform::Identity;
	for (FCompactPoseBoneIndex Bone = Bones.GetParentBoneIndex(Pelvis); Bone.IsValid(); Bone = Bones.GetParentBoneIndex(Bone)) Root = Root * Pose[Bone];

	// Where the clip has the legs, turned with the hips. The soldier faces +Y in here, his right is -X
	const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(Hips));
	FTransform Clipped = Pose[Pelvis] * Root;
	if (Freed != 0.f)
	{
		const FVector At(Clipped.GetLocation().X, Clipped.GetLocation().Y, 0.);
		Slip += FQuat(FVector::UpVector, FMath::DegreesToRadians(-Freed)).RotateVector(At) - At;
		Freed = 0.f;
	}
	const FVector Slipped = Slip;
	Clipped.AddToTranslation(Slip);
	Slip *= FMath::Exp(-DeltaTime / 0.09f);
	// They turn under the body, around the pelvis: around the middle of the soldier would carry the whole body to the side
	FTransform Hip = Clipped * FTransform(Turn);
	Hip.SetLocation(Clipped.GetLocation());
	FCompactPoseBoneIndex Index[2][4] = { { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) }, { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) } };
	FTransform Leg[2][3];
	FVector Ball[2];
	bool bLegs = true;
	for (int32 Side = 0; Side < 2 && bLegs; ++Side)
	{
		FTransform Above = Hip;
		for (int32 i = 0; i < 4 && bLegs; ++i)
		{
			Index[Side][i] = Find(LegNames[Side][i]);
			if (!Index[Side][i].IsValid()) { bLegs = i == 3; Ball[Side] = Above.GetLocation(); break; }
			Above = Pose[Index[Side][i]] * Above;
			if (i < 3) Leg[Side][i] = Above; else Ball[Side] = Above.GetLocation();
		}
	}

	// Weight and carriage
	const FVector Pushed = Mesh.InverseTransformVectorNoScale(Push);
	const float Hard = FMath::Min(float(Pushed.Size2D()) / 2000.f, 1.f);
	const FVector TiltAxis = Hard > 0.01f ? FVector::CrossProduct(FVector::UpVector, Pushed.GetSafeNormal2D()) : FVector::XAxisVector;
	const FQuat Tilt(TiltAxis, FMath::DegreesToRadians(4.5f * Hard));
	const float Shift = Rests * 1.8f * Wander(6, 4.7f);   // the weight goes from one leg to the other, the chest stays
	const FVector Down(Shift, Ahead, -Low - Dip - FMath::Abs(Shift) * 0.25f);
	FTransform Seat = Hip;
	Seat.SetRotation((Tilt * Hip.GetRotation()).GetNormalized());
	Seat.AddToTranslation(Down);
	Pose[Pelvis] = Seat.GetRelativeTransform(Root);

	// The back turns against the hips, bows, and takes half of the tilt back
	{
		static const TCHAR* Spine[] = { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03") };
		const float Back[] = { 0.3f, 0.35f, 0.35f }, Bows[] = { 1.f, 0.f, -0.5f }, Sways[] = { 2.4f, 0.f, -2.4f };
		for (int32 i = 0; i < 3; ++i)
		{
			const FCompactPoseBoneIndex Joint = Find(Spine[i]);
			if (!Joint.IsValid()) continue;
			const FQuat By = FQuat(FVector::UpVector, FMath::DegreesToRadians(-Hips * Back[i] * Swing)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-(Bow + Dip * 0.9f) * Bows[i])) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(-Shift * Sways[i])) * FQuat(TiltAxis, FMath::DegreesToRadians(-4.5f * Hard * 0.25f));
			FQuat Parent = FQuat::Identity;
			for (FCompactPoseBoneIndex Bone = Bones.GetParentBoneIndex(Joint); Bone.IsValid(); Bone = Bones.GetParentBoneIndex(Bone)) Parent = Pose[Bone].GetRotation() * Parent;
			Pose[Joint].SetRotation((Parent.Inverse() * By * Parent * Pose[Joint].GetRotation()).GetNormalized());
		}
	}
	// The back stays over the hips: hips that turn would lay it over to the side, a crouch folds it up. The chest itself keeps its direction
	const FCompactPoseBoneIndex Low1 = Find(TEXT("spine_01")), Chest = Find(TEXT("spine_03")), Neck = Find(TEXT("neck_01"));
	if ((Straight > 0.01f || Slipped.SizeSquared() > 0.05) && Low1.IsValid() && Chest.IsValid())
	{
		const auto World = [&](FCompactPoseBoneIndex Bone) { FTransform T = FTransform::Identity; for (; Bone.IsValid(); Bone = Bones.GetParentBoneIndex(Bone)) T = T * Pose[Bone]; return T; };
		const auto TurnBy = [&](FCompactPoseBoneIndex Bone, const FQuat& By)
		{
			const FQuat Parent = World(Bones.GetParentBoneIndex(Bone)).GetRotation();
			Pose[Bone].SetRotation((Parent.Inverse() * By * Parent * Pose[Bone].GetRotation()).GetNormalized());
		};
		FVector Is = World(Chest).GetLocation() - World(Low1).GetLocation();
		if (Slipped.SizeSquared() > 0.05)
		{
			// Only the hips were moved: the chest stays where it is
			const FQuat Over = FQuat::FindBetweenVectors(Is, Is - Slipped * 0.7);
			TurnBy(Low1, Over);
			TurnBy(Chest, Over.Inverse());
			Is = Over.RotateVector(Is);
		}
		Is.Normalize();
		const float Side = FMath::RadiansToDegrees(FMath::Atan2(float(Is.X), float(Is.Z))), Front = FMath::RadiansToDegrees(FMath::Atan2(float(Is.Y), float(Is.Z)));
		const float NewSide = Side * (Set == 3 ? 0.6f : 0.35f), NewFront = Front > LeanMost ? LeanMost + (Front - LeanMost) * 0.25f : Front;
		const FVector Should = FVector(FMath::Tan(FMath::DegreesToRadians(NewSide)), FMath::Tan(FMath::DegreesToRadians(NewFront)), 1.).GetSafeNormal();
		const FQuat By = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Is, Should), Straight);
		TurnBy(Low1, By);
		TurnBy(Chest, By.Inverse());
		// A sprint turns the chest along a little: the head still looks where the soldier looks
		if (Neck.IsValid() && Swing < 0.99f) TurnBy(Neck, FQuat(FVector::UpVector, FMath::DegreesToRadians(-Hips * (1.f - Swing))));
	}
	if (!bLegs) return;

	// Feet: what stands on the ground stays there
	const bool bLead = Clip != INDEX_NONE;
	const uint8 Stand = bLead ? DownAt(Clip, Time) : 0;
	const bool bRests = bLead && (Stage == EStage::Idle || (Stage == EStage::Stop && StageTime > 0.06f));
	FTransform Ground = Mesh;
	if (In.bFeetStay) Ground.SetRotation(Mesh.GetRotation() * FQuat(FVector::UpVector, FMath::DegreesToRadians(-In.TurnedAway)));
	const FVector2D Middle((Hip.GetLocation().X), (Hip.GetLocation().Y));
	FVector Target[2];
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FMoveFoot& Foot = Feet[Side];
		FMoveFoot& Other = Feet[1 - Side];
		const FVector2D OffWas = Foot.Off;
		const bool bStood = Foot.bStands;
		FVector At = Leg[Side][2].GetLocation();
		const FVector2D Stretch = ReachWay * (FVector2D::DotProduct(FVector2D(At.X, At.Y) - Middle, ReachWay) * (Reach - 1.f));
		At.X += Stretch.X; At.Y += Stretch.Y;
		const FVector World = Ground.TransformPosition(Ball[Side] + FVector(Stretch.X, Stretch.Y, 0.));
		const FVector2D Wants(World.X, World.Y);
		double Lift = 0.;
		// After a stop one foot catches the weight at once. The other gets to where it will stand, then comes down
		const bool bGlides = (Stage == EStage::Stop || Stage == EStage::Idle) && FVector2D::Distance(Wants, Foot.Was) > 140. * DeltaTime;
		const bool bRushes = bGlides && !Foot.bStands && (Other.bStands || Ball[Side].Z > Ball[1 - Side].Z);
		Foot.Was = Wants;
		if (Foot.Stepping >= 0.f)
		{
			// A small step of its own: both feet back under the body after a stop
			constexpr float Takes = 0.24f;
			Foot.Stepping += DeltaTime;
			const float Done = FMath::Min(Foot.Stepping / Takes, 1.f);
			Foot.Off = Foot.OffStart * (1.f - FMath::SmoothStep(0.f, 1.f, Done));
			Lift = FMath::Sin(Done * UE_PI) * (3. + 0.17 * Foot.OffStart.Size());
			if (Done >= 1.f) { Foot.Stepping = -1.f; Foot.bStands = false; ++Steps; }
			if (!bRests) Foot.Stepping = -1.f;
		}
		else if ((Stand & (1 << Side)) && !bRushes && (Foot.bStands || Ball[Side].Z < 6.))
		{
			if (!Foot.bStands) { Foot.bStands = true; Foot.Stands = Wants + Foot.Off; }
			Foot.Off = Foot.Stands - Wants;
			const double Far = Foot.Off.Size(), Most = bRests ? 45. : 22.;
			if (Far > Most)
			{
				Foot.Off *= (Most + (Far - Most) * FMath::Exp(-DeltaTime / 0.05f)) / Far;
				Foot.Stands = Wants + Foot.Off;
			}
			if (bRests && !bGlides && Far > 7. && Other.Stepping < 0.f && (Far >= Other.Off.Size() || !Other.bStands)) { Foot.Stepping = 0.f; Foot.OffStart = Foot.Off; Foot.bStands = false; }
		}
		else
		{
			Foot.bStands = false;
			// Lets go of the ground without a jerk: on from the speed it had
			constexpr float Stiff = 24.f;
			const FVector2D Pull = Foot.OffSpeed + Foot.Off * Stiff;
			const float Fall = FMath::Exp(-Stiff * DeltaTime);
			Foot.Off = (Foot.Off + Pull * DeltaTime) * Fall;
			Foot.OffSpeed = (Foot.OffSpeed - Pull * (Stiff * DeltaTime)) * Fall;
			if (bRushes) Lift = FMath::Max(0., 6. - Ball[Side].Z);
		}
		if (bStood && Foot.bStands && DeltaTime > UE_KINDA_SMALL_NUMBER) Foot.OffSpeed = ((Foot.Off - OffWas) / DeltaTime).GetClampedToMaxSize(550.);
		else if (Foot.bStands || Foot.Stepping >= 0.f) Foot.OffSpeed = FVector2D::ZeroVector;
		if (Foot.Stepping < 0.f) Lift = Foot.Lift = FMath::Lerp(Foot.Lift, float(Lift), Smooth(0.035f, DeltaTime));
		else Foot.Lift = float(Lift);
		const FVector Off = Ground.InverseTransformVectorNoScale(FVector(Foot.Off.X, Foot.Off.Y, 0.));
		Target[Side] = At + FVector(Off.X, Off.Y, FMath::Max(Lift, 1. - Ball[Side].Z));   // never into the ground
	}

	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FTransform Old[3] = { Leg[Side][0], Leg[Side][1], Leg[Side][2] };
		FTransform Upper = Pose[Index[Side][0]] * Seat, Lower = Pose[Index[Side][1]] * Upper, Foot = Pose[Index[Side][2]] * Lower;
		const double Length = FVector::Dist(Upper.GetLocation(), Lower.GetLocation()) + FVector::Dist(Lower.GetLocation(), Foot.GetLocation());
		const FVector To = Target[Side] - Upper.GetLocation();
		const double Far = To.Size(), Soft = Length * 0.05, Free = Length * 0.995 - Soft;
		if (Far > Free) Target[Side] = Upper.GetLocation() + To / Far * (Free + Soft * (1. - FMath::Exp(-(Far - Free) / Soft)));
		// The knee keeps pointing where the clip points it
		const FVector Half = (Old[0].GetLocation() + Old[2].GetLocation()) * 0.5;
		const FVector Knee = Old[1].GetLocation() - Half + Turn.RotateVector(FVector::YAxisVector) * 10.;
		AnimationCore::SolveTwoBoneIK(Upper, Lower, Foot, (Upper.GetLocation() + Target[Side]) * 0.5 + Knee.GetSafeNormal() * 60., Target[Side], false, 1., 1.);
		Foot.SetRotation(Old[2].GetRotation());
		Pose[Index[Side][0]] = Upper.GetRelativeTransform(Seat);
		Pose[Index[Side][1]] = Lower.GetRelativeTransform(Upper);
		Pose[Index[Side][2]] = Foot.GetRelativeTransform(Lower);
	}
}
