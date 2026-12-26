#pragma once

#include "CoreMinimal.h"
#include "WeaponTypes.generated.h"

#define TRACE_LENGHT 1000000.f	

#define CUSTOM_DEPTH_PURPLE 250
#define CUSTOM_DEPTH_BLUE 251
#define CUSTOM_DEPTH_TAN 252

/** Loading a belt: where the left hand is at a share of the reload, in the gun's axes (X left, Y barrel, Z up). See docs/weapons/make_lmg_reload.py */
USTRUCT(BlueprintType)
struct FReloadKey
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float At = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") FVector Wrist = FVector::ZeroVector;
	/** Where the knuckles point, and which way the thumb side faces */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") FVector Fingers = FVector(0.f, 1.f, 0.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") FVector Thumb = FVector(0.f, 0.f, 1.f);
	/** Opens the fingers, degrees per joint. Below 0: closed on the slide, -1 = all the way */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float Open = 0.f;
	/** 1 = the hand has hold of the slide: Wrist is given for the closed slide and moves with the real one, so it never slips on it */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float Slide = 0.f;
};

/** A sound at a share of the reload */
USTRUCT(BlueprintType)
struct FReloadCue
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float At = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") TObjectPtr<class USoundBase> Sound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float Volume = 1.f;
	/** How hard the gun jolts in the hands with it */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float Jolt = 0.f;
	/** Only when the gun was shot empty: the bolt goes home */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") bool bEmptyOnly = false;
};

UENUM(BlueprintType)
enum class EFireMode : uint8
{
	Auto,
	Burst,
	Single
};

UENUM(BlueprintType)
enum class EWeaponType : uint8
{
	EWT_AssualtRifle UMETA(DisplayName = "Assualt Rifle"),
	EWT_RocketLuncher UMETA(DisplayName = "Rocket Luncher"),
	EWT_Pistol UMETA(DisplayName = "Pistol"),
	EWT_SMG UMETA(DisplayName = "SubMachineGun"),
	EWT_ShotGun UMETA(DisplayName = "ShotGun"),
	EWT_SniperRifle UMETA(DisplayName = "Sniper Rifle"),
	EWT_GranadeLuncher UMETA(DisplayName = "Granade Luncher"),
	EWT_Flag UMETA(DisplayName = "Flag"),
	EWT_LMG UMETA(DisplayName = "Light Machine Gun"),   // last, so the values saved before it stay what they are

	EWT_MAX UMETA(DisplayName = "DefualtMAX")
};