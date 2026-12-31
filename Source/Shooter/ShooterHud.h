// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Shooter/HUD/ElimAnnouncement.h"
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
	 float AirShare = 0.f;   // 1 in a jump
	 float CrosshairSpreadDeg = 0.f;   // shot cone half-angle; the HUD converts it to pixels with the camera FOV
	 float CrosshairKickPx = 0.f;
	 FLinearColor CrosshairColor;
	 // The shot from the gun would hit something before the crosshair target: where it lands (world space)
	 bool bShotBlocked = false;
	 bool bShowCrosshair = false;
	 bool bDotOnly = false;   // third-person aiming: just the aim point
	 uint8 WeaponType = 0;
	 FString OpticLabel;
	 FName Reticle;
	 FLinearColor ReticleTone = FLinearColor::Red;
	 float ReticleSize = 1.f;
	 float OpticAlpha = 0.f;   // glowing reticle inside a first-person optic
	 float ScopeAlpha = 0.f;   // looking through the sniper's scope
	 float ScopeRadius = 0.f;  // its opening, as a share of the screen height
	 float ScopeKick = 0.f;    // 0..1 right after a shot: the picture closes in a little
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
	/** About the next elimination line */
	bool NextElimHeadShot = false;
	uint8 NextElimCause = 255;
	EFeedSide NextKillerSide = EFeedSide::None;
	EFeedSide NextVictimSide = EFeedSide::None;
	/** The local player's kills of the last seconds, drawn beside the crosshair */
	struct FKill
	{
		FString Name;
		bool bHeadShot = false;
		bool bMate = false;    // shot one of their own
		int32 Chain = 1;       // how many without a break
		double Time = -100.0;
	};
	TArray<FKill> Kills;
	static constexpr float ChainSeconds = 4.5f;
	void AddKill(const FString& Name, bool bHeadShot, bool bMate);
	/** The local player's last hit, drawn round the aim point (UMatchHudWidget::PaintKill) */
	struct FHit { double Time = -100.0; bool bHead = false; } Hit;
	void AddHit(bool bHead);
	/** An enemy the local player had hurt fell to somebody else: a quiet word under the place of the kills */
	void AddAssist(const FString& Name);
	/** Widgets of our own blueprints whose sound stays and whose old picture is not wanted any more */
	void HidePictureOf(const TCHAR* Widget) const;
	// Plain line in the kill feed ("X joined the match")
	void AddFeedMessage(const FString& Message);
protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	class APlayerController* OwningPlayer;
	UPROPERTY()
	TObjectPtr<class UAssistNote> AssistNote;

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
