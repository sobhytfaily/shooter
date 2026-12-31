#pragma once

#include "CoreMinimal.h"

struct FReferenceSkeleton;

/** What the free hand's fingers do: closed round a magazine, a shell between the tips, flat on a cover (HandShapes.inl).
 *  A shape names a simple body in the hand and the fingers close on it, joint by joint. With a development build the file is read again whenever it was changed */
class FHandShapes
{
public:
	/** One gun's reload: which shape at which moment, and where the magazine is held */
	struct FTrack { TArray<TPair<float, FName>> Keys; };
	struct FMag { FVector At = FVector(0., 0., -8.), Fingers = FVector(-0.66, 0.70, 0.25), Thumb = FVector(0.12, -0.10, 1.); FName Shape = TEXT("mag"); };

	/** The free hand through a reload that takes the magazine out and brings a new one, in seconds of the clip (HandShapes.inl) */
	struct FKey { float At = 0.f; FName Shape; int32 Kind = 0; int32 Only = 0; FVector Place = FVector::ZeroVector, Turn = FVector::ZeroVector, Fingers = FVector::ZeroVector, Thumb = FVector::ZeroVector; };   // Kind: 0 its grip, 1 on the magazine, 2 free
	struct FBeat { float At = 0.f; int32 Only = 0; FVector Move = FVector::ZeroVector, Turn = FVector::ZeroVector; };   // how the gun answers: cm forward, right, up; pitch, yaw, roll
	struct FPart { FName Bone; int32 Only = 0; TArray<FVector> Steps; };   // a bolt or slide: time, cm along the barrel, degrees round it
	struct FWork { TArray<FKey> Keys; TArray<FBeat> Beats; TArray<FPart> Parts; float Out = 0.f, In = 0.f, Take = -1.f; FVector4 Rack = FVector4(-1., 0., 0., 0.); FVector2f RackTime = FVector2f(-1.f, -1.f); bool bRackEmpty = true; float End() const { return Keys.Num() ? Keys.Last().At : 0.f; } };
	struct FNow { FTransform Hand; FName From, To; float Share = 0.f, Free = 0.f; };
	/** A bolt is pulled back between finger and thumb and sent home with the open palm. When the hand changes over: in the reload, and after a shot. Place, fingers, thumb: against the knob at rest */
	struct FPush { FVector4f Time = FVector4f(-1.f, -1.f, -1.f, -1.f); FName Shape; FVector Knob = FVector::ZeroVector; double Share = 1.; FVector Palm = FVector::ZeroVector, Fingers = FVector::ForwardVector, Thumb = FVector::RightVector, Shut = FVector::ZeroVector; };
	const FPush* FindPush(const FString& Gun) const { return Pushes.Find(Gun); }
	/** The hand bone with the middle of the palm here */
	FTransform AtPalm(const FReferenceSkeleton& Own, int32 Side, const FVector& Palm, const FVector& Fingers, const FVector& Thumb);
	const FWork* FindWork(const FString& Gun) const { return Works.Find(Gun); }
	/** Gun: the gun's axes in cm. Seat: the magazine's bone in them. Size: of the body the hands belong to */
	bool WorkAt(const FString& Gun, const FReferenceSkeleton& Own, float Size, const FVector& Seat, const FTransform& Grip, float Time, bool bEmpty, FNow& Now);
	/** The hand on the seated magazine */
	FTransform OnMag(const FString& Gun, const FReferenceSkeleton& Own, float Size, const FVector& Seat);
	/** How far a part is from its place: cm along the barrel, degrees round it */
	static FVector2D PartAt(const FPart& Part, float Time);
	static void BeatAt(const FWork& Work, float Time, bool bEmpty, FVector& Move, FVector& Turn);

	/** Turns the fingers of one hand to a shape. Pose: component space; Own: the skeleton of the arms, whose fingers have their own length */
	void Lay(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, int32 Side, FName Shape, float Alpha);
	/** The same between two shapes */
	void Lay(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, int32 Side, FName From, FName To, float Share, float Alpha);
	/** Where the body in the hand is, against the hand bone (component space, no scale) */
	FTransform Held(const FReferenceSkeleton& Own, int32 Side, FName Shape);
	/** The hand bone's turn for fingers and thumb side given in some axes */
	FQuat Turn(const FReferenceSkeleton& Own, int32 Side, const FVector& Fingers, const FVector& Thumb);
	/** Another turn of the hand for one of the guns' own reloads, about the point it holds */
	void TurnHand(const FString& Gun, float Time, struct FReloadKey& Key, const FVector& Slide = FVector::ZeroVector) const;
	const FTrack* FindTrack(const FString& Gun);
	const FMag* FindMag(const FString& Gun);
	/** Shapes at one moment of a reload */
	static void At(const FTrack& Track, float Time, FName& From, FName& To, float& Share);

private:
	struct FShape { int32 Kind = 0; FVector Middle = FVector(8.6, 0., 3.), Half = FVector(1.4, 8., 1.4); float Lean = 0.f, Tilt = 0.f, Roll = 0.f; FVector Thumb = FVector(9., 2.5, 5.); float Curl[4][3] = {}; bool bFixed = false; float Spread = 0.f, Fans[4] = {}; };
	struct FHand { FTransform Frame; int32 Hand = INDEX_NONE; int32 Joints[5][3]; FVector Axis[5]; double PalmSign = 1.; };
	struct FSolved { FQuat Turn[5][3]; };
	void Refresh(const FReferenceSkeleton& Own);
	void Read(const FString& Text);
	const FSolved* Solve(int32 Side, FName Shape);

	TMap<FName, FShape> Shapes;
	TMap<FString, FTrack> Tracks;
	TMap<FString, FMag> Mags;
	TMap<FString, FPush> Pushes;
	TMap<FString, FWork> Works;
	struct FTurn { float At = 0.f; bool bOwn = false; bool bAt = false; bool bRides = false; FVector Fingers = FVector::ZeroVector, Thumb = FVector::ZeroVector, Move = FVector::ZeroVector; };
	TMap<FString, TArray<FTurn>> Turns;
	TMap<TPair<int32, FName>, FSolved> Solved;
	TArray<FTransform> Rest;
	FHand Hands[2];                 // right, left
	const FReferenceSkeleton* LearnedFrom = nullptr;
	int32 LearnedBones = 0;
	bool bRead = false;
};
