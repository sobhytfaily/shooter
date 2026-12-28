#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WeaponAttachment.generated.h"

class UStaticMesh;
class USoundBase;
class UTexture2D;

/** Where on a gun something goes. One thing per place */
UENUM(BlueprintType)
enum class EAttachSlot : uint8
{
	Optic, Magnifier, Muzzle, Grip, Bipod, Side, Canted, Extra, Magazine, Stock, Charm
};

/** One model of an attachment, in the attachment's own axes: X left, Y barrel, Z up, the origin where it sits on the gun */
USTRUCT(BlueprintType)
struct FAttachPiece
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "Attachment") TObjectPtr<UStaticMesh> Mesh;
	UPROPERTY(EditAnywhere, Category = "Attachment") FTransform At = FTransform::Identity;
	/** Lenses: seen by everybody else. The own eye looks through a clear window */
	UPROPERTY(EditAnywhere, Category = "Attachment") bool bGlass = false;
	/** On the gun itself when the rest rides on a part that moves: the front sight stays when the machine gun's cover opens */
	UPROPERTY(EditAnywhere, Category = "Attachment") bool bStays = false;
	/** Folds away to the left when the player looks past it: the magnifier on its hinge (AimViews.cpp) */
	UPROPERTY(EditAnywhere, Category = "Attachment") bool bFolds = false;
};

/** What aiming through it is like */
USTRUCT(BlueprintType)
struct FAttachSight
{
	GENERATED_BODY()
	/** The middle of the window. Not used by things that are no sight */
	UPROPERTY(EditAnywhere, Category = "Sight") bool bSight = false;
	UPROPERTY(EditAnywhere, Category = "Sight") FVector Middle = FVector::ZeroVector;
	/** A glowing dot in the window */
	UPROPERTY(EditAnywhere, Category = "Sight") bool bDot = true;
	/** Degrees it leans to the right of the gun: a second sight on the side. The gun is rolled by as much to look through it */
	UPROPERTY(EditAnywhere, Category = "Sight") float Lean = 0.f;
	/** Its design (HUD/SightReticle.cpp) and colour, set by docs/weapons/attachment_stats.py. None: a plain dot */
	UPROPERTY(EditAnywhere, Category = "Sight") FName Reticle;
	UPROPERTY(EditAnywhere, Category = "Sight") FLinearColor ReticleTone = FLinearColor(1.f, 0.03f, 0.015f, 1.f);
	/** Field of view of the world; 0 = the gun's own, no magnification */
	UPROPERTY(EditAnywhere, Category = "Sight") float Fov = 0.f;
	UPROPERTY(EditAnywhere, Category = "Sight") FString Label;
	/** Tube sights with a lit reticle on their glass: half the opening, cm. 0 = just a dot */
	UPROPERTY(EditAnywhere, Category = "Sight") float Opening = 0.f;
	/** Fills the screen like the sniper's; the mouse wheel goes through these magnifications */
	UPROPERTY(EditAnywhere, Category = "Sight") TArray<int32> ScopeTimes;
	UPROPERTY(EditAnywhere, Category = "Sight") TObjectPtr<USoundBase> InSound;
	UPROPERTY(EditAnywhere, Category = "Sight") TObjectPtr<USoundBase> OutSound;
};

/** How the left hand holds it, from the place it sits on the gun: cm in the hands, gun axes. See the same names in Weapon.h */
USTRUCT(BlueprintType)
struct FAttachHold
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "Hold") bool bHold = false;
	/** Not a grip of its own: the gun's own hold, moved this far (a launcher under the barrel) */
	UPROPERTY(EditAnywhere, Category = "Hold") FVector Shift = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "Hold") FVector Wrist = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "Hold") FVector Fingers = FVector(-0.58, 0.8, 0.14);
	UPROPERTY(EditAnywhere, Category = "Hold") FVector ThumbSide = FVector(0.05, -0.12, 1.);
	UPROPERTY(EditAnywhere, Category = "Hold") FVector4 FingerFit = FVector4(20., 28., 18., 4.);
	/** Seen from outside */
	UPROPERTY(EditAnywhere, Category = "Hold") FVector OuterWrist = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "Hold") FRotator OuterTurn = FRotator::ZeroRotator;
	UPROPERTY(EditAnywhere, Category = "Hold") FVector4 OuterCurl = FVector4(38., 52., 34., 6.);
	UPROPERTY(EditAnywhere, Category = "Hold") FVector OuterThumb = FVector(-0.45, 0.88, -0.15);
};

USTRUCT(BlueprintType)
struct FAttachShots
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "Sound") TArray<TObjectPtr<USoundBase>> Shots;
	UPROPERTY(EditAnywhere, Category = "Sound") float Volume = 1.f;
};

/**
 * Something that can be put on a gun: a sight, a silencer, a grip, a light. Made by docs/weapons/make_attachments.py in
 * /Game/BluePrints/Weapon/Attachments; which gun takes which, and where, is in the guns' Mounts. docs/systems/attachments.md
 */
UCLASS(BlueprintType)
class SHOOTER_API UWeaponAttachment : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Attachment") FString Label;
	/** White silhouette from the side, trimmed */
	UPROPERTY(EditAnywhere, Category = "Attachment") TObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere, Category = "Attachment") EAttachSlot Slot = EAttachSlot::Optic;
	UPROPERTY(EditAnywhere, Category = "Attachment") TArray<FAttachPiece> Pieces;
	UPROPERTY(EditAnywhere, Category = "Attachment") FAttachSight Sight;
	UPROPERTY(EditAnywhere, Category = "Attachment") FAttachHold Hold;

	/** Muzzle devices: how far along Y the shot comes out */
	UPROPERTY(EditAnywhere, Category = "Muzzle") float MuzzleEnd = 0.f;
	/** Share of the muzzle flash that is left; 0 = none */
	UPROPERTY(EditAnywhere, Category = "Muzzle") float Flash = 1.f;
	/** Silencers: the shots by the gun's voice (AR, AK, Sniper...), else by its family (Rifle, Small, Big) */
	UPROPERTY(EditAnywhere, Category = "Muzzle") TMap<FName, FAttachShots> SilentShots;
	/** How loud a shot is for bots, against one without a silencer */
	UPROPERTY(EditAnywhere, Category = "Muzzle") float Heard = 1.f;

	/** The laser or the light comes out here, along the barrel */
	UPROPERTY(EditAnywhere, Category = "Light") bool bLaser = false;
	UPROPERTY(EditAnywhere, Category = "Light") bool bLight = false;
	/** Colour of beam, dot and glint. "tone" in docs/weapons/attachments.js */
	UPROPERTY(EditAnywhere, Category = "Light") FLinearColor LaserTone = FLinearColor(1.f, 0.004f, 0.012f);
	UPROPERTY(EditAnywhere, Category = "Light") FVector Lens = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Sound") TObjectPtr<USoundBase> OnSound;
	UPROPERTY(EditAnywhere, Category = "Sound") TObjectPtr<USoundBase> OffSound;

	/** What it is for, in a few plain words. Weapons page */
	UPROPERTY(EditAnywhere, Category = "Balance") FString Note;
	/** What it does to the gun's numbers, as shares of the gun's own; 1 = nothing. Set by docs/weapons/attachment_stats.py.
	 *  Less is better: recoil upwards, recoil to the sides, both again while crouched (bipods), spread while aiming, spread from the hip.
	 *  More is better: speed of aiming, of walking and running, distance before damage falls, speed of reloading, rounds in the magazine */
	UPROPERTY(EditAnywhere, Category = "Balance") float Recoil = 1.f;
	UPROPERTY(EditAnywhere, Category = "Balance") float SideRecoil = 1.f;
	UPROPERTY(EditAnywhere, Category = "Balance") float CrouchRecoil = 1.f;
	UPROPERTY(EditAnywhere, Category = "Balance") float Spread = 1.f;
	UPROPERTY(EditAnywhere, Category = "Balance") float Hip = 1.f;
	UPROPERTY(EditAnywhere, Category = "Balance") float Aim = 1.f;
	UPROPERTY(EditAnywhere, Category = "Balance") float Move = 1.f;
	UPROPERTY(EditAnywhere, Category = "Balance") float Reach = 1.f;
	UPROPERTY(EditAnywhere, Category = "Balance") float Reload = 1.f;
	UPROPERTY(EditAnywhere, Category = "Balance") float Rounds = 1.f;
};

/** One thing that fits a mount, and how it has to be moved, turned or sized on this gun */
USTRUCT(BlueprintType)
struct FAttachFit
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "Attachment") TObjectPtr<UWeaponAttachment> What;
	UPROPERTY(EditAnywhere, Category = "Attachment") FTransform Nudge = FTransform::Identity;
	/** What it needs under it on this gun, a rail or a riser: placed on the gun's mesh, at rest */
	UPROPERTY(EditAnywhere, Category = "Attachment") TArray<FAttachPiece> Base;
};

/** A place on a gun */
USTRUCT(BlueprintType)
struct FAttachMount
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "Attachment") EAttachSlot Slot = EAttachSlot::Optic;
	/** On the gun's mesh, at rest */
	UPROPERTY(EditAnywhere, Category = "Attachment") FTransform At = FTransform::Identity;
	/** The part of the gun it moves with; empty = the gun */
	UPROPERTY(EditAnywhere, Category = "Attachment") FName Bone;
	/** The gun's own parts that make room for it, by component name */
	UPROPERTY(EditAnywhere, Category = "Attachment") TArray<FName> Replaces;
	/** The same for a part that belongs to the gun's mesh: the name of its material slot (the stock) */
	UPROPERTY(EditAnywhere, Category = "Attachment") FName ReplacesSlot;
	UPROPERTY(EditAnywhere, Category = "Attachment") TArray<FAttachFit> Fits;
};
