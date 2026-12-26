#pragma once

#include "CoreMinimal.h"
#include "KnifeComponent.h"
#include "KnifeLook.h"

class AShooterCharacter;
class UPoseableMeshComponent;
struct FReferenceSkeleton;

/** Everything a move says about one moment. The names are the ones used in KnifeMoves.inl */
namespace KnifeChannel
{
	enum Type : uint8 { AtX, AtY, AtZ, TurnP, TurnY, TurnR, FingX, FingY, FingZ, ThumX, ThumY, ThumZ, ViewP, ViewY, ViewR,
		LeftX, LeftY, LeftZ, LFingX, LFingY, LFingZ, LThumX, LThumY, LThumZ, LCurl1, LCurl2, LCurl3, LCurl4, LTipX, LTipY, LTipZ, LWide, Num };
}
/** How the hand has the knife: where it is in the hand and what every finger does. Planned with the real shapes of both (docs/weapons/knives/hands), so that no finger is in the steel.
 *  Hand axes: X along the fingers, Y to the thumb side, Z out of the palm, the wrist at 0 */
struct FKnifeGrasp
{
	FVector At = FVector(8.7, 0.2, 3.);
	FQuat Turn = FQuat::Identity;
	float Joints[2] = {};                   // of butterfly and stiletto, degrees
	float Curl[4][4] = {};                  // first finger to little finger: three joints and how far aside, degrees
	FVector Thumb = FVector(10., 4., 6.);   // where its tip goes
	bool bFree = false;                     // in the air
	static FKnifeGrasp Between(const FKnifeGrasp& A, const FKnifeGrasp& B, float Share);
	/** From B to C, with the speed that comes from A and goes on to D: no kink at a row, however many pictures there are between two of them */
	static FKnifeGrasp Along(const FKnifeGrasp& A, const FKnifeGrasp& B, const FKnifeGrasp& C, const FKnifeGrasp& D, float Share);
};
struct FKnifeMoment { float V[KnifeChannel::Num] = {}; FKnifeGrasp Grasp; };

/** The moves of all knives, read from KnifeMoves.inl. With a development build the file is read again whenever it was changed */
class FKnifeMoves
{
public:
	struct FKey { float Time; float Value; float Slope = 0.f; };
	struct FCue { float Time; FName Sound; float Volume; };
	/** Arm, Wrist: how quickly the hand follows, beats a second. 0: as always */
	struct FMove { float Length = 1.f; float Arm = 0.f, Wrist = 0.f; bool bSmooth = false; TArray<FKey> Keys[KnifeChannel::Num]; TArray<FCue> Cues; };
	struct FHold { FVector At = FVector(38., 9., -12.), Fingers = FVector(0.6, -0.7, 0.2), Thumb = FVector(0.3, 0., 1.); float Lean = 16.f; FVector InHand = FVector::ZeroVector; float Twist = 0.f; float Size = 1.f; float Slim = 1.f;
		/** The left hand as it waits: the middle of its palm, where stretched fingers and thumb side point, how far each finger is closed (0..1), its thumb's tip (z out of the palm), how far the fingers are apart */
		FVector LeftAt = FVector(47., -9., -10.8), LeftFingers = FVector(0.68, 0.62, 0.30), LeftThumb = FVector(-0.25, 0.72, -0.34), LeftTip = FVector(9.2, 7.2, 3.8); float LeftCurl[4] = { 0.10f, 0.17f, 0.25f, 0.33f }; float LeftWide = 1.1f; };
	static const FKnifeMoves& Get();
	/** Variant: a slash or stab may have more than one way (slash_left2, slash_left3 ...) */
	const FMove* Find(FName Knife, EKnifeMove Move, int32 Variant = 0) const;
	int32 NumVariants(FName Knife, EKnifeMove Move) const;
	const FHold& GetHold(FName Knife) const;
	/** The closed hand */
	const FKnifeGrasp& GetGrasp(FName Knife) const;
	FKnifeMoment At(FName Knife, EKnifeMove Move, float Time, int32 Variant = 0) const;
	static int32 GetVersion();
#if !UE_BUILD_SHIPPING
	/** For comparing: other versions of both files in Saved/Knives/sets/<name>. Empty: the ones of the game */
	static void UseSet(const FString& Name);
	static FString GetSet();
#endif

private:
	void Read(const FString& Text);
	void ReadTracks(TConstArrayView<int16> Numbers);
	TMap<FName, TMap<FName, FMove>> Moves;
	TMap<FName, FHold> Holds;
	struct FTracks { FKnifeGrasp Held; TMap<int32, TArray<FKnifeGrasp>> Moves; };   // move + 8 * variant
	TMap<FName, FTracks> Tracks;
};

/** First person: arms and knife, from the reference pose up. Nothing of the body's animation goes into it.
 *  A hand is described by where its fingers point (stretched out), where its thumb side points and where the middle of the handle is */
class FKnifeHands
{
public:
	/** Poses the arms and places the knife for this picture. Camera: where the set is placed for */
	void Tick(AShooterCharacter& Character, UPoseableMeshComponent& Arms, const UKnifeComponent& Knife, const FTransform& Eyes, float DeltaTime, TFunctionRef<void(UStaticMeshComponent*)> Setup);
	void Hide();
	/** The knife in a closed right fist: X along the fingers, Y to the thumb side, Z out of the palm, the wrist at 0 */
	static FTransform GetInFist(FName Knife);
	/** The blade met something: it is held back for a moment. The rest of the way comes a little later */
	void Met(bool bBody, bool bStab);
	/** Small steel in a move, spins and catches: what was passed since the last picture */
	TFunction<void(FName, float)> OnCue;
	/** What the move does to the view, degrees */
	FRotator GetView() const { return FRotator(Now.V[KnifeChannel::ViewP] + Nod.X, Now.V[KnifeChannel::ViewY] + Nod.Y, Now.V[KnifeChannel::ViewR] + Nod.Z); }
	/** For tests: how far the right wrist is bent against the forearm, degrees */
#if !UE_BUILD_SHIPPING
	/** For looking at one moment of one move, from any side (Shooter.KnifePoses) */
	struct FPosed { bool bOn = false; FName Move; float Time = 0.f; FRotator From = FRotator::ZeroRotator; float Near = 0.f; };
	static FPosed Posed;
#endif
	float WristBend = 0.f, WristWas = 0.f;
	EKnifeMove GetShown() const { return Shown; }
	float GetShownTime() const { return ShownTime; }
	FKnifeParts Parts;

private:
	struct FHand
	{
		FTransform Frame;                       // in the reference pose: X along the fingers, Y to the thumb side, Z out of the palm; the wrist at 0
		int32 Upper = INDEX_NONE, Lower = INDEX_NONE, Hand = INDEX_NONE, Joints[5][3];   // thumb last
		FVector Axis[5];                        // fingers close about this
	};
	void Learn(const FReferenceSkeleton& Skeleton);
	void PoseArm(TArray<FTransform>& Pose, const FReferenceSkeleton& Skeleton, int32 Side, const FTransform& Hand, const float (&Curl)[4][4], const FVector& ThumbTip, float Slim = 1.f);
	FTransform Sway(const AShooterCharacter& Character, float DeltaTime);

	TWeakObjectPtr<const UObject> LearnedFrom;
	TArray<FTransform> Rest;
	FHand Hands[2];                             // right, left
	/** What the hand does on its way to where the move wants it: it has weight, starts and stops like something held, and the wrist comes after the arm.
	 *  A new move starts from the speed the hand has now, so nothing jumps */
	struct FWeight
	{
		FVector At = FVector::ZeroVector, Speed = FVector::ZeroVector, Goal = FVector::ZeroVector, Spin = FVector::ZeroVector;
		FQuat Turn = FQuat::Identity, TurnGoal = FQuat::Identity;
		bool bRests = false;
		double Arm = 9., Wrist = 6.2;           // beats a second
		void Follow(const FVector& NewGoal, const FQuat& NewTurn, float DeltaTime);
	} Weight, LeftWeight;
	FKnifeGrasp Steel;                          // at the last picture
	FVector SteelTurns = FVector::ZeroVector;   // how fast it turned in the hand, degrees a second
	FKnifeMoment Now, Then, From;               // shown; at the change of moves; and how far apart both were
	EKnifeMove Shown = EKnifeMove::None;
	float ShownTime = 0.f, Since = 1.f, Over = 0.1f;
	int32 Variant = 0, Played[8] = {};
	float MetAgo = 10.f, MetHard = 0.f;
	FVector2D Trail = FVector2D::ZeroVector, Lag = FVector2D::ZeroVector;
	FRotator LastView = FRotator::ZeroRotator;
	FVector Nod = FVector::ZeroVector;          // drawing it and looking it over goes a little into the head too: pitch, yaw, roll
	float Phase = 0.f, Steps = 0.f, Air = 0.f, Low = 0.f, Run = 0.f, Fall = 0.f, Dip = 0.f, DipSpeed = 0.f;
};
