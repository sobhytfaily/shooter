// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ShooterHud.generated.h"



USTRUCT(BlueprintType)
struct FHUDPackage
{
	GENERATED_BODY()


public:
	class UTexture2D* CrosshairsCenter;
	 UTexture2D* CrosshairsRight;
	 UTexture2D* CrosshairsLeft;
	 UTexture2D* CrosshairsTop;
	 UTexture2D* CrosshairsBottom;
	 float CrosshairSpreadDeg = 0.f;   // shot cone half-angle; the HUD converts it to pixels with the camera FOV
	 float CrosshairKickPx = 0.f;
	 FLinearColor CrosshairColor;
	 // The shot from the gun would hit something before the crosshair target: where it lands (world space)
	 bool bShotBlocked = false;
	 bool bShowCrosshair = false;
	 bool bDotOnly = false;   // third-person aiming: just the aim point
	 uint8 WeaponType = 0;
	 float OpticAlpha = 0.f;   // glowing reticle inside a first-person optic
	 FVector BlockedLocation = FVector::ZeroVector;
};
/**
 * 
 */
UCLASS()
class SHOOTER_API AShooterHud : public AHUD
{
	GENERATED_BODY()


public:
	virtual void DrawHUD() override;
	
	UPROPERTY(EditAnywhere, Category = "Players Stats")
	TSubclassOf<class UUserWidget> CharacterOverlayClass;
	UPROPERTY()
	class UCharacterOverlay* CharaterOverlay;

	void AddCaracterOverlay();

	UPROPERTY(EditAnywhere, Category = "Announcement")
	TSubclassOf<UUserWidget> AnnouncmentClass;

	UPROPERTY()
	class UAnnouncement* AnnouncementWidget;
	void AddAnnouncement();

	void AddElimAnnouncement(FString AttackerName, FString VictimName, bool bLocalKill = false);
	// Plain line in the kill feed ("X joined the match")
	void AddFeedMessage(const FString& Message);
protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	class APlayerController* OwningPlayer;

	FHUDPackage HUDPackage;
	UPROPERTY(EditAnywhere)
	float CrosshairGapMaxPx = 260.f;   // pixel cap for the crosshair gap
	UPROPERTY(EditAnywhere)
	float CrosshairMinGap = 5.f;

	UPROPERTY(EditAnywhere)
	TSubclassOf<class UElimAnnouncement> ElimAnnoucementClass;

	UPROPERTY(EditAnywhere)
		float ElimAnnouncementTime = 4.f;


	UFUNCTION()
		void ElimAnnouncementTimerFinished(UElimAnnouncement* MsgToRemove);

	UPROPERTY()
	TArray<UElimAnnouncement*> ElimMessages;
public:
	float Deltatime = 0.f;
	const FHUDPackage& GetHUDPackage() const { return HUDPackage; }
	float GetCrosshairMinGap() const { return CrosshairMinGap; }
	float GetCrosshairMaxGap() const { return CrosshairGapMaxPx; }
	FORCEINLINE void setHUDPackage(const FHUDPackage& Package) { HUDPackage = Package; }
};
