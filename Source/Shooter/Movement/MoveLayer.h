// How a soldier's whole body gets about: which clip, how far into it, and where the feet stand. Seen by everybody else; the own first-person view never uses it.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNodeBase.h"

class UAnimSequence;
class UAnimInstance;

struct FMoveRow { float Ground; float Step; uint8 Down; };   // cm covered since the start; left foot comes down at 0, right one at 0.5; 1 = left stands, 2 = right stands
struct FMoveClip { const TCHAR* Path; int32 First; int32 Num; int32 Turn; bool bLoop; };   // Turn: the row where a turn round stands still

/** What the game knows about the soldier in this frame. The same on every machine: nothing here is sent for it */
struct FMoveInput
{
	bool bOn = false;            // false: the clips of the animation graph, untouched
	bool bPlain = false;         // something the graph still does itself (jumps, turning on the spot): its pose goes in here
	bool bSlide = false;         // the slide has a clip of its own over all this
	bool bEyes = false;          // the own first person: its arms come from this body, nothing here may touch them
	bool bCrouch = false;
	bool bAim = false;
	bool bSprint = false;
	bool bFeetStay = false;      // the graph turns the body back by TurnedAway, because the feet stay where they are
	float TurnedAway = 0.f;      // degrees, to the right
	FVector Velocity = FVector::ZeroVector;
	float MaxSpeed = 450.f;
	bool bAir = false;
	float Falls = 0.f;           // cm/s downwards
	uint32 Seed = 0;             // who it is: the same number on every machine
	float Clock = 0.f;           // the server's time, for what changes over time
	const TArray<TObjectPtr<UAnimSequence>>* Clips = nullptr;
};

/** Carries the difference to the last pose over into the new clip and lets it die out: no pop, whatever is playing, and only one clip to work out */
struct FMoveEase
{
	void Start(const FCompactPose& New, const FCompactPose& NewBefore, float NewStep, float Seconds);
	void Apply(FCompactPose& Pose, float DeltaTime);
	void Remember(const FCompactPose& Pose, float DeltaTime);
	void Forget() { Last.Reset(); Before.Reset(); Bones.Reset(); }
	bool Knows(const FCompactPose& Pose) const { return Last.Num() == Pose.GetNumBones(); }

	static FVector Fade(const FVector& X, const FVector& V, float T, float Length);

private:
	struct FBone { FVector Off = FVector::ZeroVector, Speed = FVector::ZeroVector; };   // radians
	TArray<FBone> Bones;
	TArray<FTransform> Last, Before;
	FVector HipOff = FVector::ZeroVector, HipSpeed = FVector::ZeroVector;
	float Time = 0.f, Length = 0.f, LastStep = 0.f;
};

struct FMoveFoot
{
	FVector2D Stands = FVector2D::ZeroVector;    // in the world
	FVector2D Off = FVector2D::ZeroVector;       // from where the clip has it to where it is put
	FVector2D OffStart = FVector2D::ZeroVector;
	FVector2D OffSpeed = FVector2D::ZeroVector;
	FVector2D Was = FVector2D::ZeroVector;
	float Lift = 0.f;
	bool bStands = false;
	float Stepping = -1.f;                       // seconds into a small step of its own
};

/** Both arms at the very end: whatever makes a hand jump from one picture to the next (another gun, the end of a slide, a hand let go), it gets there in a fifth of a second instead */
struct FMoveArms
{
	void Smooth(FCompactPose& Pose, float DeltaTime);
	void Forget() { Known = 0; Time = 1.f; }
	float Waited = 0.f;

private:
	struct FArm { FQuat Out[4], OutBefore[4], RawBefore[4]; FVector Off[4], Speed[4]; FVector Hand, HandBefore, Elbow, ElbowBefore; FQuat Palm; };
	FArm Sides[2];
	int32 Known = 0;      // pictures seen in a row
	float Time = 1.f, LastStep = 0.f;
	bool bJumped = false;   // in the last picture
};

struct FMoveLayer : public FAnimNode_Base
{
	enum class EStage : uint8 { Idle, Start, Go, Stop, Turn };

	FPoseLink Source;
	FMoveInput In;

	/** Puts itself in front of the graph's movement for armed soldiers. False when the graph has no such place */
	bool Hook(UAnimInstance* Instance);

	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;

	/** Feet put down since the start; whoever plays the steps compares it with what it heard */
	int32 Steps = 0;
	FMoveArms Hands;
	bool IsLeading() const { return In.bOn && Clip != INDEX_NONE; }
	static TConstArrayView<FMoveClip> GetClips();
	/** For the tests: clip, set, way, stage, hips, where it goes, time */
	FString Tell() const { return FString::Printf(TEXT("%d %d %d %d %.1f %.1f %.3f"), In.bOn ? Clip : -2, Set, Way, int32(Stage), Hips, Going, Time); }

private:
	void Think(float DeltaTime, const FTransform& Mesh);
	void Play(int32 NewClip, float NewTime, float Ease);
	void Steady(FPoseContext& Output, float DeltaTime);
	int32 WayOf(float Angle) const;
	void Place(FPoseContext& Output, float DeltaTime);
	float StepAt(int32 InClip, float InTime) const;
	float TimeOfStep(int32 InClip, float Step) const;
	float GroundAt(int32 InClip, float InTime) const;
	float TimeOfGround(int32 InClip, float From, float Ground) const;
	uint8 DownAt(int32 InClip, float InTime) const;
	int32 Pick(int32 Way, int32 Kind) const;
	int32 PickSet(float Speed) const;

	EStage Stage = EStage::Idle;
	int32 Clip = INDEX_NONE;
	float Time = 0.f;
	float Pace = 1.f;              // of a start or turn round, 1 = as it was made
	float Late = 0.f;              // cm the clip is behind the soldier
	int32 Way = 0;                 // 0 ahead, 1 right, 2 back, 3 left
	int32 Set = 0;                 // 0 run, 1 walk, 2 crouched, 3 sprint
	float Peak = 0.f, LastSpeed = 0.f, Slow = 0.f, StageTime = 0.f;
	FVector LastWay = FVector::ZeroVector, LastVelocity = FVector::ZeroVector, Push = FVector::ZeroVector;   // in the world
	float Hips = 0.f, HipsSpeed = 0.f, HipsWanted = 0.f;   // degrees, to the right
	float Reach = 1.f;             // length of the steps
	FVector2D ReachWay = FVector2D(0., 1.);
	float Low = 0.f, Bow = 0.f, Ahead = 0.f;
	float Dip = 0.f, DipSpeed = 0.f, Fell = 0.f;   // the knees take a landing
	bool bWasAir = false;
	float Rests = 0.f;             // how much the weight goes from one leg to the other
	/** How this one differs from the next: -1 to 1, a different number for every What */
	float Mine(int32 What) const { return float(HashCombineFast(GetTypeHash(In.Seed), GetTypeHash(What * 7919 + 13)) & 0xffff) / 32767.5f - 1.f; }
	/** Wanders between -1 and 1, stays a while, goes on. The same on every machine */
	float Wander(int32 What, float Seconds) const;
	float Calm = 0.f, Forward = 0.f, LeanMost = 26.f, Straight = 0.f, Swing = 1.f;
	struct FHold { TArray<FQuat> Turns; FQuat Chest = FQuat::Identity; } Holds[3];   // at rest: standing, aiming, crouched
	FQuat HeldChest = FQuat::Identity;
	TArray<FQuat> Held;
	TArray<int32> Arms;
	int32 HeldKind = 0;
	float HeldFor = 1.f;
	float Going = 0.f;
	float LastTurned = 0.f;
	bool bLastStay = false;
	float Freed = 0.f;             // the graph just stopped turning the body back by this much
	FVector Slip = FVector::ZeroVector;   // that turned it around the feet and not around the hips: the way between fades out
	bool bAway = false;            // in a slide
	bool bFresh = true;
	FTransform Mesh = FTransform::Identity;
	FVector LastPlace = FVector::ZeroVector;
	FMoveFoot Feet[2];
	FMoveEase Ease;
	float EaseNext = -1.f;
	float Waited = 0.f;            // since the last pose was worked out
};
