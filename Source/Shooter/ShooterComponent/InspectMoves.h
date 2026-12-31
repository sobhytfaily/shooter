#pragma once

#include "CoreMinimal.h"

class AWeapon;
class FHandShapes;
class UPoseableMeshComponent;
class USkeletalMeshComponent;
class USoundBase;
struct FReferenceSkeleton;

/** One way to look a gun over (InspectMoves.inl): where the gun goes, what the hands do with it, how far its slide or bolt is pulled and what is heard. Times in seconds */
struct FInspectLook
{
	enum class EOn : uint8 { Grip, Gun, Part, Eye };   // what a place of the hand goes by: its own grip, the gun, the part that moves, the eyes
	struct FBeat { double At = 0.; double Is[6] = {}; };   // cm ahead, right, up; degrees of pitch, yaw, roll
	struct FKey { double At = 0.; FName Shape; EOn On = EOn::Grip; FVector Palm = FVector::ZeroVector, Fingers = FVector::ForwardVector, Thumb = FVector::RightVector; };   // middle of the palm, where fingers and thumb side point
	struct FStep { double At = 0., Back = 0., Turn = 0.; };   // cm of the gun's own drawing, degrees about a line along the barrel
	struct FGrip { double At = 0., Open = 0., Is[2] = {}; };   // the trigger hand takes its hold anew: its fingers open so many degrees, one after the other, and the gun lies turned a little in it (about its barrel, about its width)
	struct FCue { float At = 0.f; FName Sound; float Volume = 1.f, Jolt = 0.f, From = 0.f, For = 0.f; };   // From, For: only this part of the sound, seconds; 0: to its end

	TArray<FBeat> Beats;
	TArray<FKey> Keys[2];          // the trigger hand when it leaves its grip, the left hand
	TArray<FStep> Steps;
	TArray<FGrip> Grips;
	TArray<FGrip> Eases;           // the left hand on its grip does the same, only its fingers
	TArray<FCue> Cues;
	FName Part;                    // the bone that is pulled
	FVector PartAxis = FVector::ZeroVector;   // and what it turns about, cm
	FVector PartHeld = FVector::ZeroVector;   // its knob, cm: a hand that holds it turns about that
	double PartShare = 1.;         // as far as this share of the part's own turn
	FName Sling;                   // the first bone of what hangs from the gun
	double SlingKeep[2] = {};      // cm along the barrel it stays before: the trigger guard, a grip mounted there
	FVector Trigger[3];            // the trigger finger off the trigger: where its three joints point, in the gun's axes (X left, Y barrel, Z up)
	bool bTrigger = false;
	FName Closed;                  // middle, ring and little finger of the trigger hand as they lie on this gun's grip, seen from the side
	FVector4 Nearer = FVector4(0., 0., 0., 0.);   // and where the hand is against the hold: cm lower on the grip, cm nearer to the gun's right side; the thumb pressed on, degrees; cm further ahead
	double Live = 1.;              // how much it sways while it is shown; a heavy gun in both hands less
	double UpFrom = 0., UpTo = 0.; // a folded magnifier is in the way of the left hand: it pushes it up at UpFrom and back at UpTo
	double End = 0.;
};

/** The looks of all guns, read from InspectMoves.inl. With a development build the file is read again whenever it was changed. Guns that are not in it keep the older moves
 *  (ShooterCharacter.cpp, Inspecting) */
class FInspectMoves
{
public:
	/** The two looks of a gun take turns, the first one of the file is shown first. nullptr: it has none here */
	static const FInspectLook* Find(const AWeapon& Gun, bool bFirst);
	/** Development: the file again if it was changed. The looks are other ones afterwards, so only between two uses */
	static void Refresh();
	/** The trigger hand at the handle at the end of a reload with keys of its own: only its keys, in seconds of the reload. nullptr: none */
	static const FInspectLook* FindRack(const AWeapon& Gun);
	/** Where the gun is, never quite still. Size: a look is never quite as large as the one before */
	static void GunAt(const FInspectLook& Look, double Time, double Size, FVector& Move, FVector& Turn);
	/** How far the part is back, and turned */
	static FVector2D PartAt(const FInspectLook& Look, double Time);
	/** From the lists of sounds of the gun itself, so it is loaded with it */
	static USoundBase* FindSound(const AWeapon& Gun, FName Name);
	/** The shapes of the hand this file brings along, for FHandShapes: its lines, and when they were last changed */
	static void AddShapes(TArray<FString>& Lines);
	static FDateTime Changed();
};

/** Both hands and the moving part while a gun is looked over, for the own eyes. A look that is broken off ends softly: the hands go back from wherever they are */
class FInspectHands
{
public:
	/** Look: nullptr when there is none (any more). GunInView, BodyInView: gun and pose in axes of the eye (X ahead, Y right, Z up), Ahead: how far before the real eye these begin.
	 *  Sway: what a hand that holds nothing gives to steps and turns, cm. Pose: component space */
	void PoseHands(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, FHandShapes& Shapes, const FInspectLook* Look, double Time, const FTransform& GunInView, const FTransform& BodyInView,
		double Ahead, double GunSize, const FVector& Sway, float DeltaTime);
	/** Copy shows the gun with the part where it is now and its sling hanging down. False: all is in its place, or it cannot be shown. Once for each picture, after PoseHands */
	bool PosePart(const USkeletalMeshComponent& Gun, UPoseableMeshComponent& Copy);
	void Reset() { *this = FInspectHands(); }

	FName Part;           // the bone that moves in this look, none without one
	double Back = 0.;     // how far it is pulled from where the gun itself has it, cm of the gun's own drawing

private:
	/** What one hand does: 0 the trigger hand, 1 the left one */
	struct FHand
	{
		FTransform Last = FTransform::Identity;   // on the gun, as it was last
		FName From, To;
		float Share[5] = {};                      // index finger to little finger, thumb
		double Off = 0.;                          // 1 = away from its grip
	};
	/** Moves a hand along its keys. Grip: where it is without all this, before the eyes like the result */
	FTransform Reach(int32 Side, const FInspectLook& Look, double Time, const FReferenceSkeleton& Own, FHandShapes& Shapes, const FTransform& Grip, double BodySize, double Ahead, const FVector& Sway);
	void PoseHand(int32 Side, TArray<FTransform>& Pose, const FReferenceSkeleton& Own, FHandShapes& Shapes, const FInspectLook* Look, double Time, const FTransform& BodyInView, double Ahead, const FVector& Sway, float Soft);
	/** Finger after finger opens and closes again on the grip */
	void Settle(int32 Side, TArray<FTransform>& Pose, const FReferenceSkeleton& Own, float Soft) const;
	/** The hold is made for the eyes behind the gun. Seen from the side its fingers ran past the front of the grip and their tips hung in the air: here they lie on it, and so does the thumb. Gun: its turn in the pose */
	void Close(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, FHandShapes& Shapes, const FQuat& Gun, float Much) const;
	/** The grip of the trigger hand: it leads the gun, settles, and its finger is off the trigger */
	void PoseGrip(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, FHandShapes& Shapes, const FQuat& Gun, const FQuat& Body, float Soft) const;
	void Hang(const USkeletalMeshComponent& Gun, const FReferenceSkeleton& Bones, TArray<FTransform>& Pose);

	FHand Hands[2];
	float Straight = 0.f;                     // the trigger finger
	float Beside = 0.f;                       // the other fingers closed on the grip
	FName Closed;                             // their shape, and how the hand lies for it: cm lower on the grip, cm to the left, and the thumb pressed on, degrees
	FVector4 Nearer = FVector4(0., 0., 0., 0.);
	FVector Trigger[3];
	FQuat Lies = FQuat::Identity;             // how the gun lies in the trigger hand, in its own axes
	double Open[2][5] = {};                   // little to index finger and the thumb of either hand, degrees
	FQuat GunWas = FQuat::Identity;           // a moment ago, before the eyes
	FVector Lead = FVector::ZeroVector;       // the trigger hand is a little before the gun in a turn: radians about an axis before the eyes
	bool bGunKnown = false;
	float Left = 0.f;                         // 1 = in the look, then down to 0

	FTransform GunNow = FTransform::Identity; // before the eyes, no scale
	double Size = 1., Passed = 0.;            // cm for one of the gun's own drawing; seconds since the picture before
	double Turned = 0., Stands = 0.;          // the part: degrees; how far the gun itself has it back (an empty magazine leaves the slide open)
	FVector PartAxis = FVector::ZeroVector, PartHeld = FVector::ZeroVector;
	double PartShare = 1.;
	FName Sling;
	double SlingKeep[2] = {}, SlingShare = 0., RopeStep = 1. / 120.;
	TArray<int32> Chain;                      // its bones
	TArray<FVector> Rope, RopeWas;            // and where they are before the eyes, now and one step ago
};
