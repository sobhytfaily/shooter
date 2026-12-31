// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapon/WeaponTypes.h"
#include "Weapon/WeaponAttachment.h"
#include "Shooter/Weapon/GunStats.h"
#include "Shooter/Team.h"
#include "Weapon.generated.h"
UENUM(BlueprintType)
enum class EWeaponState : uint8
{
	EWS_intial UMETA(DisplayName = "Intial State"),
	EWS_Equipped UMETA(DisplayName = "Equipped"),
	EWS_Dropped UMETA(DisplayName = "Dropped"),
	EWS_EquippedSecondary UMETA(DisplayName = "EquippedSecondary"),
	//EWS_Reloading UMETA(DisplayName = "Reloading"),
	EWS_MAX UMETA(DisplayName = "DefualtMAX")
};
UENUM(BlueprintType)
enum class EFireType : uint8
{
	EFT_HitScan UMETA(DisplayName = "Hit Scan Weapon"),
	EFT_Projectile UMETA(DisplayName = "Projectile Weapon"),
	EFT_Shotgun UMETA(DisplayName = "Shotgun"),
	EFT_MAX UMETA(DisplayName = "DefualtMAX")
};
/** Server: how fast a client may fire with one gun. Every shot costs its pause, the cost runs off in real time; some may pile up, packets come in bunches */
struct FFirePace
{
	float Debt = 0.f;
	double At = -1000.0;
	bool Take(double Now, float Cost, float Spare)
	{
		const float New = FMath::Max(Debt - static_cast<float>(FMath::Max(Now - At, 0.0)), 0.f) + Cost;
		if (New > Cost + Spare) return false;
		Debt = New;
		At = Now;
		return true;
	}
};
/** One way of aiming with a gun: where the eye goes and what is seen. AWeapon's fields of the same names always hold the one in use */
struct FAimView
{
	EAttachSlot Of = EAttachSlot::Optic;
	FVector Sight = FVector::ZeroVector;
	FRotator Turn = FRotator::ZeroRotator;
	float Distance = 24.f, OwnFov = 72.f, ZoomedFov = 30.f, ShoulderFov = 0.f, Opening = 0.f, Back = 0.f, Small = 1.f;
	FString Label;
	bool bDot = false, bScope = false;
	FName Reticle;
	FLinearColor Tone = FLinearColor::Red;
	class USoundBase* In = nullptr;
	class USoundBase* Out = nullptr;
	TArray<int32> Times;
};

UCLASS()
class SHOOTER_API AWeapon : public AActor
{
	GENERATED_BODY()
	
public:	
	AWeapon();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnRep_Owner() override;
	void SetHudAmmo();

	// The prompt itself is drawn by UMatchHudWidget
	void ShowPickUpWidget(bool BShowWidget);
	virtual void Fire(const FVector& HitTarget);
	/** The player's own shots play centred, everyone else's from where they stand */
	void PlayShotSound(class USoundBase* Sound, float Volume = 1.f, float Pitch = 1.f);
	/** What the hands do with the gun: right at the ear of who holds it, from the gun for everyone else */
	void PlayHandling(class USoundBase* Sound, float Volume = 1.f, float Pitch = 1.f);

	virtual void Dropped();
	/** Dropped before: it flies from there. Server */
	void Throw(const FVector& From, const FVector& Velocity, const FVector& Spin);
	UPROPERTY(EditAnywhere, Category = "Crosshairs")

		class UTexture2D* CrosshairsCenter;
	UPROPERTY(EditAnywhere, Category = "Crosshairs")

		class UTexture2D* CrosshairsLeft;
	UPROPERTY(EditAnywhere, Category = "Crosshairs")

		class UTexture2D* CrosshairsRight;
	UPROPERTY(EditAnywhere, Category = "Crosshairs")

		class UTexture2D* CrosshairsTop;
	UPROPERTY(EditAnywhere, Category = "Crosshairs")

		class UTexture2D* CrosshairsBottom;


	//Automatic fire
	UPROPERTY(EditAnywhere, Category = "Combat")
		float FireDelay = 0.5f;

	/** Share of the usual walking, running and aiming speed while this is in the hands: a heavy gun is slower to carry */
	UPROPERTY(EditAnywhere, Category = "Combat")
		float CarrySpeed = 1.f;
	/** How fast the reload is played: below 1 takes longer */
	UPROPERTY(EditAnywhere, Category = "Combat")
		float ReloadSpeed = 1.f;

	// ---------------- A gun with a reload of its own: parts, hand and sounds, all led by how far the reload is (0..1)
	/** The gun's moving parts over the whole reload: cover, box and belt, or magazine and slide */
	UPROPERTY(EditAnywhere, Category = "Reload") TObjectPtr<class UAnimSequence> ReloadMotion;
	UPROPERTY(EditAnywhere, Category = "Reload") TArray<FReloadKey> ReloadHand;
	UPROPERTY(EditAnywhere, Category = "Reload") TArray<FReloadCue> ReloadCues;
	bool HasOwnReload() const { return ReloadMotion != nullptr && ReloadHand.Num() > 1; }
	bool LoadsBelt() const { return HasOwnReload() && WeaponType == EWeaponType::EWT_LMG; }
	/** Shell by shell: the reload goes from its first "Shell" notify to its second one again and again until the tube is full */
	bool LoadsShells() const { return HasOwnReload() && WeaponType == EWeaponType::EWT_ShotGun; }
	FName GetReloadSection() const { return LoadsBelt() ? FName("LMG") : LoadsShells() ? FName("M4") : FName("Glock"); }
	/** Shares of the reload in which a shell is in the hand: from X to Y. It is pushed in at the end of each */
	UPROPERTY(EditAnywhere, Category = "Reload") TArray<FVector2D> ReloadShells;
	/** Where the shell is in the gun once it is in, in the gun's axes */
	UPROPERTY(EditAnywhere, Category = "Reload") FVector ReloadShellHome = FVector(0.f, 18.f, 7.5f);
	/** 0 = no shell in the hand, 1 = held; OutIn goes to 1 as it slides into the gun */
	bool HasShellInHand(float Load, float& OutIn) const;
	/** Seen from outside only the shots are counted, not the shells: one more in the tube */
	void CountShell() { Ammo = FMath::Min(Ammo + 1, MagCapacity); }
	/** The slide stays open on an empty magazine: the last shot, the reload that starts from there, and the click as it catches */
	UPROPERTY(EditAnywhere, Category = "Reload") TObjectPtr<class UAnimSequence> LastFireAnimation;
	UPROPERTY(EditAnywhere, Category = "Reload") TObjectPtr<class UAnimSequence> ReloadMotionEmpty;
	UPROPERTY(EditAnywhere, Category = "Reload") TObjectPtr<class USoundBase> SlideOpenSound;
	bool bEmptyReload = false;
	/** Loose metal on a run, one hit with every step. Very quiet: felt more than heard. docs/weapons/make_handling.py */
	UPROPERTY(EditAnywhere, Category = "Handling") TArray<TObjectPtr<class USoundBase>> RattleRun;
	UPROPERTY(EditAnywhere, Category = "Handling") TArray<TObjectPtr<class USoundBase>> RattleWalk;
	UPROPERTY(EditAnywhere, Category = "Handling") float RattleVolume = 0.2f;
	/** The gun settling in the hands after a jump or a drop */
	UPROPERTY(EditAnywhere, Category = "Handling") TObjectPtr<class USoundBase> LandRattle;
	/** Something in the gun that moves on by itself after a shot: a drum that turns, a tube that rings */
	UPROPERTY(EditAnywhere, Category = "Handling") TObjectPtr<class USoundBase> AfterShotSound;
	UPROPERTY(EditAnywhere, Category = "Handling") float AfterShotDelay = 0.2f;
	/** Looking the gun over: At is in seconds. The second list belongs to the look with the gun rolled over */
	UPROPERTY(EditAnywhere, Category = "Handling") TArray<FReloadCue> InspectCues;
	UPROPERTY(EditAnywhere, Category = "Handling") TArray<FReloadCue> InspectCuesOver;
	/** The gun's own parts and the left hand while it is looked over (the Glock's slide), At in seconds. docs/weapons/make_inspect.py */
	UPROPERTY(EditAnywhere, Category = "Handling") TObjectPtr<class UAnimSequence> InspectMotion;
	UPROPERTY(EditAnywhere, Category = "Handling") TObjectPtr<class UAnimSequence> InspectMotionOver;
	UPROPERTY(EditAnywhere, Category = "Handling") TArray<FReloadKey> InspectHand;
	UPROPERTY(EditAnywhere, Category = "Handling") TArray<FReloadKey> InspectHandOver;
	/** Not with an empty magazine: the slide stands open already */
	bool HasInspectParts(bool bOver) const { return (bOver ? InspectMotionOver : InspectMotion) != nullptr && (bOver ? InspectHandOver : InspectHand).Num() > 1 && !IsEmpty(); }
	/** Shows the parts at this second of the look; below 0: it is over */
	void ShowInspect(float Time, bool bOver);
	/** Where the left hand is, and how far it has left its grip (0..1). Broken off, it goes back within a moment */
	float GetInspectHand(FReloadKey& Key) const;
	float InspectShown = -1.f;
	bool bInspectShownOver = false;
	double InspectEndedAt = -10.0;
	FReloadKey InspectLast;
	FTimerHandle AfterShotTimer;
	void PlayAfterShot();
	class UAnimSequence* GetReloadMotion() const { return bEmptyReload && ReloadMotionEmpty ? ReloadMotionEmpty.Get() : ReloadMotion.Get(); }
	/** Shows the parts at this share of the reload and plays what is due; below 0: not reloading. Returns the jolt of this moment */
	float ShowReload(float Load);
	/** The SMG's strap hangs on physics. Left behind by a gun that is carried on, it is stretched across the picture: put back at once */
	void KeepStrap(float Swing);
	double StrapFreedAt = -100.;
	int32 StrapFreed = 0;
	FReloadKey GetReloadHand(float Load) const;
	/** The hand goes where the slide is in this very picture */
	FReloadKey OnSlide(FReloadKey Key) const;
	/** How far the slide stands from where it is shut, cm in the gun's axes */
	FVector GetSlideShift() const;
	static FReloadKey HandAt(const TArray<FReloadKey>& Hand, float Load);
	float ReloadShown = -1.f;
	/** Seconds into the shared clip at which an empty gun is really ready: the bolt pulled or let go. 0: the clip's own mark is late enough */
	float GetRackDone() const;
	/** How heavy it feels in the hands, an assault rifle is 1: how slowly it follows them, how far it swings on, how much it sinks on one hand */
	float GetHeft() const;
	/** A laser under the barrel, from the mesh's "Laser" socket. The switch is the player's: UCombatComponent::bLaserOn */
	UPROPERTY(EditAnywhere, Category = "Combat") bool bInspectMagazine = false;   // looked over with the magazine to the eyes (AK)
	UPROPERTY(EditAnywhere, Category = "Combat") bool bHasLaser = false;
	/** With the laser on, the cone from the hip is this much of the usual one. The price: everybody sees the beam */
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Hip Fire") float LaserSpread = 0.6f;
	/** Its colour: that of the attachment it comes from, else the gun's own red one */
	UPROPERTY(EditAnywhere, Category = "Combat") FLinearColor LaserTone = FLinearColor(1.f, 0.004f, 0.012f);
	bool bLaserDot = false;   // the player's own laser is on something: its dot stands in for the crosshair's
	/** Rings out after the last shot of a burst */
	UPROPERTY(EditAnywhere, Category = "Combat") TObjectPtr<class USoundBase> BurstTail;
	FTimerHandle TailTimer;
	void PlayTail();
	/** The trigger on an empty magazine. Only the player hears it */
	void PlayDryClick();
	UPROPERTY(EditAnywhere, Category = "Combat") TObjectPtr<class USoundBase> DryClick;
	double DryClickedAt = -10.0;
	/** Field of view when aiming over the shoulder, for a gun whose own zoom belongs to its scope; 0 = ZoomedFov there as well */
	UPROPERTY(EditAnywhere, Category = "Zoom") float ShoulderZoomFov = 0.f;
	/** Tube sight with its own reticle: half its opening and how far its back end is ahead of the grip, cm. 0 = none */
	UPROPERTY(EditAnywhere, Category = "First Person") float OpticOpening = 0.f;
	UPROPERTY(EditAnywhere, Category = "First Person") float OpticBack = 0.f;
	UPROPERTY(EditAnywhere, Category = "First Person") FString OpticLabel;

	/** Worked by hand after every shot. The bolt itself moves in the fire animation, see docs/props/make_bolt.py */
	/** The Desert Eagle: a pistol by its place, but as heavy as a small rifle */
	/** A reload with the shared clips has come this far: a slide the last shot left open goes home when the hand lets it go */
	void ShutSlide(float Time);
	/** Seconds into that reload: the "part" lines of HandShapes.inl */
	float SlideHome() const { return IsHandCannon() ? 2.07f : 2.505f; }
	/** How fast the hands go on once the shared clip is over: heavy ones take their time */
	float GetWorkPace() const { return IsHandCannon() ? 0.92f : WeaponType == EWeaponType::EWT_Marksman ? 1.f : 1.2f; }
	bool IsHandCannon() const { return Voice == FName(TEXT("Deagle")); }
	bool HasBolt() const { return WeaponType == EWeaponType::EWT_SniperRifle; }
	/** The bullet goes on through a body and hits who is behind it, as hard as the first. Walls stop it */
	bool GoesThroughBodies() const { return WeaponType == EWeaponType::EWT_SniperRifle; }
	static constexpr int32 MostBodies = 5;   // in one shot
	/** Seconds since the shot while the bolt is being worked, else -1 */
	float GetBoltAge() const;
	/** Where the knob of the bolt is now (world) */
	FVector GetBoltKnob() const;
	/** The same knob with the bolt shut, in the gun's own axes */
	FVector GetBoltKnobAtRest() const { return LoadsBelt() ? FVector(-4.4, 18.3, 11.4) : FVector(-4.25, 5.35, 10.7); }
	void EjectShell();
	/** The bolt starts back: its sound, and the case right after */
	void PullBolt();
	/** The last round of a bolt gun: nobody works the bolt on an empty magazine. The case stays in until the reload pulls it */
	bool bSpentInside = false;
	void KeepSpent();
	/** Every machine, while the shared reload clip runs: the pull at its end throws that case out */
	void ReloadPulls(float Time);
	/** One clip for back and home again, as long as the hand takes for it */
	UPROPERTY(EditAnywhere, Category = "Combat")
	class USoundBase* BoltSound = nullptr;
	UPROPERTY(EditAnywhere, Category = "Combat")
	float BoltVolume = 0.7f;
	float FiredAt = -100.f;
	FTimerHandle ShellTimer;
	/** Server: each gun has a pace of its own, or the bolt of the sniper held back the rifle drawn after it. Shots, and the hits claimed for them */
	FFirePace ShotPace, ClaimPace;

	// How this gun sits in the right hand with the Lyra poses: offset in the gun's own axes (X left, Y barrel, Z up), in cm
	UPROPERTY(EditAnywhere, Category = "Grip")
		FTransform GripOffset = FTransform::Identity;
	// Moves the left hand from the mesh's LeftHandSocket, in the gun's own axes, in cm
	UPROPERTY(EditAnywhere, Category = "Grip")
		FVector LeftHandOffset = FVector::ZeroVector;
	// Left wrist angle relative to the gun, so the palm stays wrapped whatever the body animation does
	UPROPERTY(EditAnywhere, Category = "Grip")
		FRotator LeftHandRotation = FRotator(-25.f, 132.f, 128.f);
	// Closes the left fingers round the gun (third person): extra bend in degrees at the knuckle (X), the middle joint (Y) and
	// the last one (Z); W comes on top at the knuckle of the index finger. The thumb stays as it is
	UPROPERTY(EditAnywhere, Category = "Grip")
		FVector4 LeftFingerCurl = FVector4(0.f, 0.f, 0.f, 0.f);
	// Where the thumb of that hand points, in the gun's axes (X left, Y barrel, Z up). Zero leaves it as the clips have it
	UPROPERTY(EditAnywhere, Category = "Grip")
		FVector LeftThumb = FVector::ZeroVector;

	// First-person view, camera axes (X forward, Y right, Z up), cm. Where the grip sits when firing from the hip
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonHipOffset = FVector(30.f, 11.f, -15.f);
	UPROPERTY(EditAnywhere, Category = "First Person")
		FRotator FirstPersonHipRotation = FRotator::ZeroRotator;
	// The point on the gun that goes on the crosshair when aiming, in gun axes (X left, Y barrel, Z up), cm
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonSight = FVector(0.f, 0.f, 14.f);
	UPROPERTY(EditAnywhere, Category = "First Person")
		FRotator FirstPersonAimRotation = FRotator::ZeroRotator;
	// How far in front of the eye that point is
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonAimDistance = 24.f;
	// Size of the gun while somebody carries it, on top of the body's own scale: being put in a hand resets the scale of the blueprint
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (ClampMin = "0.5"))
		float CarriedSize = 1.f;
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonRecoil = 1.f;
	// How much of the muzzle flash the shooter sees on this gun, on top of the sizes in the first-person rig; fast guns need less
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (ClampMin = "0"))
		float FirstPersonFlash = 1.f;
	// The same while aiming: a bulky gun hides more of it
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (ClampMin = "0"))
		float FirstPersonFlashAiming = 1.f;
	// A variant of a weapon type (the AK is an assault rifle): its own name and picture on the HUD. Empty: the type's
	UPROPERTY(EditAnywhere, Category = "HUD")
		FString HudName;
	UPROPERTY(EditAnywhere, Category = "HUD")
		TObjectPtr<class UTexture2D> HudIcon;
	// The gun carries an optic: show a glowing reticle in it when aiming in first person
	UPROPERTY(EditAnywhere, Category = "First Person")
		bool bOpticReticle = false;
	// Which of the designs glows in it (HUD/SightReticle.cpp), and its colour. None: a plain dot
	UPROPERTY(EditAnywhere, Category = "First Person")
		FName Reticle;
	UPROPERTY(EditAnywhere, Category = "First Person")
		FLinearColor ReticleTone = FLinearColor(1.f, 0.03f, 0.015f, 1.f);
	// Rifles: the shape of the magazine on the HUD, drawn on a picture of its body (scratch tool: mags.py). Lean of its top and how
	// much it bends on the way down (degrees, negative = to the left like the rest of the HUD), from where on it bends, width and length
	UPROPERTY(EditAnywhere, Category = "HUD")
		TObjectPtr<class UTexture2D> HudMagPicture;
	UPROPERTY(EditAnywhere, Category = "HUD")
		float HudMagLean = -9.f;
	UPROPERTY(EditAnywhere, Category = "HUD")
		float HudMagBend = -13.f;
	UPROPERTY(EditAnywhere, Category = "HUD")
		float HudMagStraight = 0.38f;
	UPROPERTY(EditAnywhere, Category = "HUD")
		FVector2D HudMagSize = FVector2D(36., 90.);
	// Aimed through a scope: the gun goes out of sight and the HUD draws the picture in the scope
	UPROPERTY(EditAnywhere, Category = "First Person")
		bool bThroughScope = false;
	// Field of view the gun itself is drawn with while aiming
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonAimFov = 72.f;
	UPROPERTY(EditAnywhere, Category = "First Person")
		TObjectPtr<class USoundBase> ScopeInSound;
	UPROPERTY(EditAnywhere, Category = "First Person")
		TObjectPtr<class USoundBase> ScopeOutSound;
	// Extra bend per joint of the left fingers, degrees
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonFingerCurl = 24.f;
	// And on top of that, joint by joint: knuckle (X), middle joint (Y), last one (Z), and W once more at the knuckle of the index finger
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector4 FirstPersonFingerFit = FVector4(0.f, 0.f, 0.f, 0.f);
	// Where the left thumb points, in gun space (X left, Y barrel, Z up)
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonThumbDirection = FVector(0.15f, 1.f, -0.25f);
	// How far the right thumb sits out to the left, in cm, so it rests on the gun's side instead of inside it
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonThumbOut = 1.f;
	// Size of both thumbs on this gun
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonThumbSize = 0.75f;
	// Moves both hands on the gun, in gun space (X left, Y barrel, Z up), cm
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonHandsOffset = FVector::ZeroVector;
	// First person: turns the left hand further round under the barrel, so the wrist comes in from below in line with the arm
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonLeftHandRoll = 40.f;
	// First person: and moves it, in the gun's axes
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonLeftHandOffset = FVector::ZeroVector;
	// First person: the round held in the left hand while loading one by one
	UPROPERTY(EditAnywhere, Category = "First Person")
		TObjectPtr<class UStaticMesh> FirstPersonShell;
	// First person, guns held at the grip with both hands: the left hand's own hold, in the gun's axes (X left, Y barrel, Z up)
	UPROPERTY(EditAnywhere, Category = "First Person")
		bool bFirstPersonTwoHandGrip = false;
	// First person, long guns: the left hand lies under the handguard, fingers up round the far side, thumb along the near one.
	// Uses the three values below; the arm still comes in from the side
	UPROPERTY(EditAnywhere, Category = "First Person")
		bool bFirstPersonHandguardGrip = false;
	// The thumb of that hand; seen from behind it is the part that shows the hold
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (EditCondition = "bFirstPersonHandguardGrip"))
		float FirstPersonLeftThumbSize = 0.85f;
	// Where the left arm comes from, camera axes (X forward, Y right, Z up), cm: the shoulder, and what the elbow points at
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonLeftShoulder = FVector(-2.f, -36.f, -29.f);
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonLeftElbow = FVector(-10.f, -110.f, -80.f);
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (EditCondition = "bFirstPersonTwoHandGrip"))
		FVector FirstPersonGripWrist = FVector(6.f, -4.f, 3.5f);
	// Where the knuckles point, and which way the thumb side faces
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (EditCondition = "bFirstPersonTwoHandGrip"))
		FVector FirstPersonGripFingers = FVector(-0.3f, 0.95f, -0.25f);
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (EditCondition = "bFirstPersonTwoHandGrip"))
		FVector FirstPersonGripThumbSide = FVector(0.f, 0.25f, 0.95f);
	UPROPERTY(EditAnywhere, Category = "Combat")
		bool bAutomatic = true;
	/** Rifles have a switch: auto, bursts of three, single shots. Whoever holds the gun sets it; the server only checks the pace */
	bool HasFireModes() const { return bAutomatic && WeaponType == EWeaponType::EWT_AssualtRifle; }
	EFireMode FireMode = EFireMode::Auto;
	double FireModeChanged = -100.0;   // for the HUD
	UPROPERTY(EditAnywhere, Category = "Combat")
	class USoundBase* EquipeSound;

	UPROPERTY(EditAnywhere, Category = "Combat")
		class USoundBase* HitMarker;

	bool bDestroyWeapon = false;
	/** Server: a gun carried into a new round, made again as it was. Nobody dresses it */
	bool bKeepsLook = false;
	/** Server: it came with a weapon class. It is dressed as that class says, and once let go it does not lie around for ever */
	bool bFromClass = false;
	/** Dropped by somebody, not waiting at its place in the map */
	bool IsLeftBehind() const { return WeaponState == EWeaponState::EWS_Dropped && GetOwner() == nullptr; }

	// Map-placed weapons: the server spawns a fresh copy at the original spot this long after it is first picked up
	UPROPERTY(EditAnywhere, Category = "Respawn")
	bool bRespawnAfterPickup = true;
	UPROPERTY(EditAnywhere, Category = "Respawn", meta = (EditCondition = "bRespawnAfterPickup", ClampMin = "0.1"))
	float RespawnDelay = 60.f;

	UPROPERTY(EditAnywhere)
	EFireType FireType;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter")
	bool bUseScatter = false;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Hip Fire")
	bool bHipFireScatter = true;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Hip Fire", meta = (EditCondition = "bHipFireScatter", EditConditionHides))
	float HipFireDistanceToSphere = 80.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Hip Fire", meta = (EditCondition = "bHipFireScatter", EditConditionHides))
	float HipFireSphereRadius = 80.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Aiming")
	bool bAimingScatter = false;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Aiming", meta = (EditCondition = "bAimingScatter", EditConditionHides))
	float AimingDistanceToSphere = 40.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Aiming", meta = (EditCondition = "bAimingScatter", EditConditionHides))
	float AimingSphereRadius = 40.f;

	FVector TraceEndWithScatter(const FVector& HitTarget, bool bIsAiming);

	// ---------------- Spray bloom: one spread cone (degrees) drives both the bullets and the crosshair.
	// Base cone comes from the scatter sphere above (atan(Radius / Distance)); each shot adds bloom that recovers after
	// you stop firing. Negative bloom values = use the default for this weapon type (see GetBloomTuning).
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BloomPerShotDeg = -1.f;
	// Extra cone on bots' aimed shots, so exact sights for players don't make bots deadlier
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BotAimedSpreadDeg = 0.f;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BloomMaxDeg = -1.f;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BloomRecoveryDegPerSec = -1.f;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BloomRecoveryDelay = -1.f;
	// Bloom and movement penalties are scaled by this while aiming down sights
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float AimedPenaltyScale = 0.4f;
	// Extra cone at full move speed / in the air (hip fire; scaled by AimedPenaltyScale when aiming)
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float MoveSpreadDeg = 2.5f;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float AirSpreadDeg = 6.f;

	// ---------------- Recoil: every shot pushes the player's own view up and to the side; holding the trigger climbs, then
	// sways. Degrees per shot from the hip; negative = the default for this weapon type (see GetRecoilTuning).
	UPROPERTY(EditAnywhere, Category = "Recoil") float RecoilUpDeg = -1.f;
	UPROPERTY(EditAnywhere, Category = "Recoil") float RecoilSideDeg = -1.f;
	// The share of the kick that comes back by itself after the last shot
	UPROPERTY(EditAnywhere, Category = "Recoil") float RecoilReturn = -1.f;
	// Automatic fire climbs for this many shots; after that it mostly sways
	UPROPERTY(EditAnywhere, Category = "Recoil") int32 RecoilClimbShots = 9;
	/** The kick of the shot being fired now (X to the right, Y up, degrees), and the share that comes back */
	FVector2D TakeRecoil(float Now, float& OutReturn);

	/** The part of AirSpreadDeg that stays with the sights up. The sniper keeps all of it: nobody hits with a jump shot through a scope */
	float GetAimedAirShare() const { return WeaponType == EWeaponType::EWT_SniperRifle ? 1.f : WeaponType == EWeaponType::EWT_Marksman ? 1.4f : 0.8f; }
	/** Seconds from the landing until the gun is steady again */
	float GetLandingTime() const { return WeaponType == EWeaponType::EWT_SniperRifle ? 0.5f : WeaponType == EWeaponType::EWT_Marksman ? 0.35f : WeaponType == EWeaponType::EWT_LMG ? 0.3f : 0.2f; }
	float GetBaseSpreadDeg(bool bIsAiming) const;
	float GetBloomDeg(float Now) const;
	void AddShotBloom(float Now);
	void ResetBloom() { Bloom = 0.f; }
	// Trace end inside a cone of HalfAngleDeg around the aim (center-weighted, like the old sphere scatter)
	FVector TraceEndWithSpread(const FVector& HitTarget, float HalfAngleDeg, float Even = 0.f) const;
	static FVector RandomDirInCone(const FVector& Dir, float HalfAngleDeg, float Even = 0.f);
	FVector GetMuzzleLocation() const;
	/** Where the left wrist belongs on the gun (world, no scale) */
	FTransform GetLeftHandGrip(float OffsetAlpha = 1.f) const;
	/** Where a muzzle or ejection effect should spawn: on the first-person gun when that is what the player sees */
	FTransform GetEffectTransform(const FTransform& GunPoint) const;

	// Where shots start. For the local player this is the muzzle pulled up to MaxShotOriginShift toward the
	// camera's aim line (if nothing is in the way), so bullets follow the crosshair instead of clipping cover
	// the crosshair can see past. Everyone else (server copies, other players) uses the muzzle.
	FVector GetShotOrigin() const;
	/** The barrel reaches through a thin wall, the shot does not: the point, or the place in front of what stands between it and the holder's eyes */
	FVector KeepOnOwnSide(const FVector& Point) const;
	/** The same with somebody standing at the barrel: a shot that started inside them, or behind them, hurt nobody. It starts at the eye then */
	FVector KeepBeforeBodies(const FVector& Point, const FVector* From = nullptr) const;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter")
	float MaxShotOriginShift = 45.f;

private:
	friend struct FGunStats;
	struct FBloomTuning { float PerShot; float Max; float Recovery; float Delay; };
	FBloomTuning GetBloomTuning() const;
	float Bloom = 0.f;
	float LastBloomShotTime = -100.f;
	int32 ShotsInRow = 0;
	float LastRecoilShot = -100.f;
	float RecoilPhase = 0.f;
public:

	float CalculateDamageWithFalloff(float Distance, float BaseDamage) const;

protected:

	virtual void BeginPlay() override;
	virtual void OnWeaponStateSet();
	virtual void OnWeaponEquipped();
	virtual void OnWeaponDropped();
	/** A dropped gun flies freely, but where it comes down it stays: the first touch of the ground takes its speed and spin */
	void WatchFall();
	double FallAt = 0., FallSpeed = 0.;
	void SetGrip(bool bLanded);
	UPROPERTY(Transient) class UPhysicalMaterial* Grip = nullptr;
	bool bHasLanded = false;
	/** Some guns never came to rest on their own and trembled on the floor: lying in one place, they are put to sleep */
	void ComeToRest();
	/** Something solid at or right under it */
	bool TouchesSomething() const;
	FTimerHandle RestTimer;
	FVector RestAt = FVector::ZeroVector;
	virtual void OnEquippedSecondary();

	UFUNCTION()
	virtual void OnSphereOverlap(
			UPrimitiveComponent* OverlappedComponent,
			AActor* OtherActor,
			UPrimitiveComponent* OtherComp,
			int32 OtherBodyIndex,
			bool bFromSweep,
			const FHitResult& SweepResult
	);
	UFUNCTION()
		void OnSphereEndOverlap(UPrimitiveComponent* OverlappedComponent,
			AActor* OtherActor,
			UPrimitiveComponent* OtherComp,
			int32 OtherBodyIndex);

	UPROPERTY(EditAnywhere, Category = "Weapon Damage")
		float Damage = 20.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Damage")
		float HeadShotDamage = 40.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Damage|Falloff")
		bool bUseDamageFalloff = false;

	UPROPERTY(EditAnywhere, Category = "Weapon Damage|Falloff", meta = (EditCondition = "bUseDamageFalloff", EditConditionHides))
		float MinDamageDistance = 500.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Damage|Falloff", meta = (EditCondition = "bUseDamageFalloff", EditConditionHides))
		float MaxDamageDistance = 5000.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Damage|Falloff", meta = (EditCondition = "bUseDamageFalloff", EditConditionHides, ClampMin = "0.0", ClampMax = "1.0"))
		float MinDamageMultiplier = 0.5f;

	UPROPERTY(Replicated ,EditAnywhere)
		bool bUseServerSideRewind = false;

	UPROPERTY()
		class AShooterCharacter* PlayerCharacter;
	UPROPERTY()
		class AShooterPlayerController* PlayerController;

	UFUNCTION()
	void OnPingTooHigh(bool bPingTooHigh);
private:
	UPROPERTY(EditAnywhere)
		float DestroyWeaponTime = 50.f;
	FTimerHandle DestroyWeaponTimer;

	void DestroyWeapon();

	/** Its size on a rack or on the floor, as it was put there: a gun scaled by hand in the map keeps that. Hands and backs give it another one, which would stay on when it is let go */
	UPROPERTY(Replicated)
	FVector WorldSize = FVector::ZeroVector;
	void TakeWorldSize();

	// BP-configured value of bUseServerSideRewind; high ping can only turn SSR off within this
	bool bWantsServerSideRewind = false;
	/** Only beyond this ping (ms) does the server judge alone. The warning on the screen comes much earlier */
	static constexpr float MaxRewindPing = 300.f;

	// Respawn-at-origin (server only)
	FTransform SpawnTransform;
	bool bPlacedInWorld = false;
	bool bRespawnScheduled = false;
	void ScheduleRespawn();


	UPROPERTY(VisibleAnywhere, Category = "Weapon Properties")
	class USkeletalMeshComponent* WeaponMesh;

	UPROPERTY(VisibleAnywhere, Category = "Weapon Properties")
	class USphereComponent* AreaSphere;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponState,VisibleAnywhere, Category = "Weapon Properties")
	EWeaponState WeaponState;
 	
	UFUNCTION()
	void OnRep_WeaponState();


	UPROPERTY(VisibleAnywhere, Category = "Weapon Properties")
	class UWidgetComponent* PickupWidget;
	UPROPERTY(EditAnywhere, Category = "Weapon Properties")

	class UAnimationAsset* FireAnimation;
	/** One is picked per shot. Empty: the shot sound comes from the fire animation or the weapon's own FireSound. */
	UPROPERTY(EditAnywhere, Category = "Weapon Properties|Sound")
	TArray<TObjectPtr<class USoundBase>> ShotSounds;
	UPROPERTY(EditAnywhere, Category = "Weapon Properties|Sound")
	float ShotVolume = 1.f;
	UPROPERTY(EditAnywhere, Category = "Weapon Properties|Sound")
	float ShotPitch = 1.f;
	int32 LastShotSound = INDEX_NONE;
public:
	/** Which of the sounds in /Game/Sound/Pro are its own: SW_Far_<Voice>_1 and so on. Empty: named after its type. docs/sound/README.md */
	UPROPERTY(EditAnywhere, Category = "Weapon Properties|Sound") FName Voice;
	FName GetVoice() const;
	const TCHAR* GetVoiceFamily() const;
	TWeakObjectPtr<class UAudioComponent> Echo;   // what the place still answers to the last shot
	/** The hands during the reload of the shared clip, At in seconds from its start. With any of these the clip's own sounds are silent */
	UPROPERTY(EditAnywhere, Category = "Reload") TArray<FReloadCue> ReloadSounds;
	float ReloadHeard = -1.f;
private:
	UPROPERTY(EditAnywhere)
	TSubclassOf<class ABulletShell> BulletShellClass;

	//WeaponCrossHairs
	

	// Zoom FOV while Aiming
	UPROPERTY(EditAnywhere, Category = "Crosshairs")
	float ZoomedFov = 30.f;
	UPROPERTY(EditAnywhere, Category = "Crosshairs")
	float ZoomInterpSpeed = 20.f;

	UPROPERTY(ReplicatedUsing = OnRep_Ammo, EditAnywhere, Category = "Ammo")
	int32 Ammo;
	UFUNCTION()
	void OnRep_Ammo();
	UFUNCTION(Client, Reliable)
	void ClientUpdateAmmo(int32 ServerAmmo);
	UFUNCTION(Client, Reliable)
	void ClientAddAmmo(int32 ServerAmmo);
	UPROPERTY(EditAnywhere, Category = "Ammo")
	int32 MagCapacity;

	//number of unprocessed server requests
	//incremented in spend round and decremented in Client Update Ammo
	int32 Sequence = 0.f;
	double PredictedAt = -100.0;
	/** Owning client: what the server says, less the shots it has not heard of yet */
	void SetAmmoFromServer(int32 ServerAmmo);
	
	void SpendRound();


	UPROPERTY(EditAnywhere)
		EWeaponType WeaponType;

	UPROPERTY(EditAnywhere)
		ETeam Team;

public:
	/*
	Enable or disable Custom Depth
	*/
	void EnableCustomDepth(bool bEnable);
	// Owner-no-see for the gun and every attachment mesh (scope, silencer...) added in the Blueprint
	void SetWeaponOwnerNoSee(bool bNoSee);
	// Attachment meshes added in the Blueprint (everything rendered besides WeaponMesh)
	void GetAttachmentMeshes(TArray<UMeshComponent*>& Out) const;

	// ---------------- Things put on the gun while the game runs: WeaponAttachments.cpp, docs/systems/attachments.md
	/** The places on this gun and what fits there. Made by docs/weapons/make_attachments.py */
	UPROPERTY(EditAnywhere, Category = "Attachments") TArray<FAttachMount> Mounts;
	/** What the gun has as long as nothing else is in that place: its iron sights. Costs and gives nothing */
	UPROPERTY(EditAnywhere, Category = "Attachments") TArray<TObjectPtr<UWeaponAttachment>> Bare;
	/** What is put on takes this look, so it belongs to the gun. Empty = black, as made */
	UPROPERTY(EditAnywhere, Category = "Attachments") TObjectPtr<UMaterialInterface> AttachSkin;
	/** Server: puts it on, in place of whatever is there. False: does not fit this gun, or is on already */
	bool Attach(UWeaponAttachment* What);
	/** Server: takes off what is in this place; the gun has its own part back */
	bool Detach(EAttachSlot Slot);
	/** Server: exactly these and nothing else, without a sound: the gun was always like this. What does not fit is left out */
	void Dress(const TArray<UWeaponAttachment*>& Things);
	/** Server: its paint, by name (docs/weapons/camos). None: as it was made */
	void SetCamo(FName New, const FString& Of = FString());
	FName GetCamo() const { return Camo; }
	/** Whose it is, by their name on the levels server. It stays theirs when somebody else picks the gun up */
	const FString& GetCamoOf() const { return CamoOf; }
	/** The levels server has said who has what: shows the paint, or takes it off again */
	void CamoAnswered();
	/** On the server: what this gun has just taken from an enemy. All the living camos change with it, none with kills. Counted until the gun is let go */
	void CountCamoDamage(float Dealt) { CamoDamage = (uint16)FMath::Min(65000, CamoDamage + FMath::Max(1, FMath::RoundToInt(Dealt))); }
	uint16 GetCamoDamage() const { return CamoDamage; }
	UPROPERTY(Transient) TObjectPtr<class UGunPaint> Paint;
	UPROPERTY(Transient) TObjectPtr<class UCharmSwing> Charm;
	/** Whose own build this gun has: taken fresh from a rack or handed out. Picked up from the floor it stays what it was */
	TWeakObjectPtr<AActor> FreshFor;
	/** Where it would be, a box for each of its pieces, on the gun's mesh at rest */
	void GetBoxes(const UWeaponAttachment* What, TArray<FBox>& Out) const;
	bool IsAttachedPart(const UPrimitiveComponent* Part) const;
	bool CanAttach(const UWeaponAttachment* What) const { return FindMount(What) != nullptr; }
	UWeaponAttachment* GetAttached(EAttachSlot Slot) const;
	const TArray<TObjectPtr<UWeaponAttachment>>& GetAttachedAll() const { return Attached; }
	/** Where the shot comes out with whatever is on the barrel (world). Only for what is seen: bullets start at the gun's own muzzle */
	FTransform GetMuzzleTip() const;
	/** Where the laser or the light comes out (world) */
	FVector GetLens() const;
	bool IsSilenced() const { return SilentShots.Shots.Num() > 0; }
	float GetHeardShare() const { return HeardShare; }
	float GetFlashShare() const { return FlashShare; }
	float GetAttachSpread(bool bIsAiming) const { return bIsAiming ? Sum.Spread : Sum.Hip; }
	/** Of walking and running with it: its own weight and what is on it */
	float GetMoveSpeed() const { return CarrySpeed * Sum.Move; }
	/** How quickly somebody leans with it: a part of mobility, felt a little more than in walking. M249 0.69, a big drum about 0.9, a light stock 1.1 */
	float GetLeanPace() const { return FMath::Pow(GetMoveSpeed(), 2.5f); }
	/** How high a jump goes with it, as a share of the plain one. Kept small: every crate that is jumped onto must stay within reach. Bare M249 0.90 */
	float GetJumpHeight() const { return FMath::Pow(GetMoveSpeed(), 0.7f); }
	/** The push a slide starts with. Bare M249 0.69, everything light 1.16 */
	float GetSlidePush() const { return FMath::Pow(GetMoveSpeed(), 2.5f); }
	/** Of aiming: camera, arms and how soon a shot is as true as the sights. A heavy gun comes up slower (the power is the one of the weapons page's bar, GunStats.cpp) */
	float GetAimSpeed() const { return Sum.Aim * FMath::Pow(CarrySpeed, 2.5f / 1.4f); }
	/** Of its kind or its own: up and sideways in degrees, share that comes back */
	FVector GetRecoilTuning() const;
	bool bHasLight = false;
	/** The ways to look over this gun while aiming, the closest picture first: its sight or scope (through the magnifier, if there is one),
	 *  the dot with the magnifier folded away, the second sight on the side. Empty on a bare gun. Weapon/AimViews.cpp */
	TArray<FAimView> AimViews;
	uint8 GetAimView() const { return AimView; }
	/** Takes another one of them: at once on this machine, and for everybody if this is the server */
	void SetAimView(uint8 New);
	double AimViewAt = -100.;   // when it changed, World time
	/** Size of the reticle: a small second sight has a small one */
	float ReticleSize = 1.f;
	/** Magnifications of the scope that is on, for the wheel. Empty: the sniper's own */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon Properties|First Person") TArray<int32> ScopeTimes;
	/** What the left hand holds in place of the gun's own grip; none = the gun's own */
	FName HoldKind;
private:
	UPROPERTY(ReplicatedUsing = OnRep_Attached) TArray<TObjectPtr<UWeaponAttachment>> Attached;
	UFUNCTION() void OnRep_Attached();
	UPROPERTY(ReplicatedUsing = OnRep_Camo) FName Camo;
	UPROPERTY(ReplicatedUsing = OnRep_Camo) FString CamoOf;
	UFUNCTION() void OnRep_Camo();
	UPROPERTY(Replicated) uint16 CamoDamage = 0;
	TArray<TWeakObjectPtr<UWeaponAttachment>> AttachedShown;   // what the gun looks like now
	const FAttachMount* FindMount(const UWeaponAttachment* What, const FAttachFit** OutFit = nullptr) const;
	void ApplyAttachments();
	void TidyFlash(float Until);
	UPROPERTY(ReplicatedUsing = OnRep_AimView) uint8 AimView = 0;
	UFUNCTION() void OnRep_AimView();
	FAimView GetView(EAttachSlot Of) const;      // what the gun is set to now
	void UseView(const FAimView& View);          // and set to this
	void Fold();                                 // the magnifier on its way to the side or back, a step each frame
	void FoldOn(float Dt);
	struct FFolding { TWeakObjectPtr<class UStaticMeshComponent> Part; FTransform At, Place, Rest; };
	TArray<FFolding> Folding;
	float Folded = 0.f;                          // 0 up, 1 at the side
	bool bFoldTicks = false;
	bool bPushedUp = false;                      // a hand has it out of its way
	double HeldSince = -100.;
	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> AttachedParts;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> PartsAway;
	void HideSlots(const TArray<FName>& Slots);   // of the gun's own mesh; what is not named is shown
	bool bAttachmentsChangedIt = false;
	UPROPERTY(Transient) FAttachShots SilentShots;
	FVector MuzzleShift = FVector::ZeroVector;   // mesh space
	float FlashShare = 1.f, HeardShare = 1.f;
	FAttachSum Sum;
	TWeakObjectPtr<class UStaticMeshComponent> LensPart;
	FVector LensAt = FVector::ZeroVector;
	TWeakObjectPtr<class ALaserBeam> LaserOn;
	TWeakObjectPtr<class AGunLight> LightOn;
public:
	void SetWeaponState(EWeaponState State);
	void AddAmmo(int32 AmmoToAdd);
	// Server: send the owning client the authoritative ammo (reconciles a rejected predicted shot)
	void ResyncOwnerAmmo() { ClientUpdateAmmo(Ammo); }
	// The same without a shot behind it: a reload the server cut short
	void TellOwnerAmmo() { ClientAddAmmo(Ammo); }
	/** Owning client: the magazine is in, the server says so a moment later */
	void PredictAmmo(int32 Rounds);
	FORCEINLINE USphereComponent* GetAreaSphere() const { return AreaSphere; }
	FORCEINLINE USkeletalMeshComponent* GetWeaponMesh() const { return WeaponMesh; }
	EWeaponState GetWeaponState() const { return WeaponState; }
	FORCEINLINE UWidgetComponent* GetPickUpWidget() const { return PickupWidget; }
	FORCEINLINE float GetZoomedFov() const { return ZoomedFov; }
	/** The magnifier: 0 behind the dot, 1 at the side */
	FORCEINLINE float GetFolded() const { return Folded; }
	/** A hand that needs the place where it hangs pushes it up, and flicks it back when it leaves. True: it moves now */
	bool PushMagnifierUp(bool bUp);
	FORCEINLINE float GetZoomInterpSpeed() { return ZoomInterpSpeed; }
	FORCEINLINE bool IsEmpty() const { return Ammo <= 0; }
	FORCEINLINE bool IsFull() { return Ammo == MagCapacity; }
	FORCEINLINE EWeaponType GetWeaponType() const { return WeaponType; }
	FORCEINLINE EWeaponType GetWeaponTypeConst() const { return WeaponType; }
	FORCEINLINE int32 GetAmmo() { return Ammo; }
	FORCEINLINE int32 GetMagCapacity() { return MagCapacity; }
	FORCEINLINE float GetDamage() { return Damage; }
	/** Distance at which a hit has lost all it can lose; 0 = never loses anything */
	FORCEINLINE float GetFalloffEnd() const { return bUseDamageFalloff ? MaxDamageDistance : 0.f; }
	FORCEINLINE float GetHeadShotDamage() { return HeadShotDamage; }
	FORCEINLINE ETeam GetTeam() { return Team; }
	FORCEINLINE bool UsesServerSideRewind() const { return bUseServerSideRewind; }


};
