// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterHud.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CanvasPanelSlot.h"
#include "Shooter/HUD/CharacterOverlay.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/HUD/ElimAnnouncement.h"
#include "BluePrint/WidgetLayoutLibrary.h"
#include "Components/HorizontalBox.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/HUD/Announcement.h"
void AShooterHud::BeginPlay()
{
	Super::BeginPlay();
}

void AShooterHud::AddCaracterOverlay()
{
	 APlayerController* playerController = GetOwningPlayerController();
	 if (CharaterOverlay)
	 {
		 // Already created: just make sure it is on screen (e.g. after cooldown removed it)
		 if (!CharaterOverlay->IsInViewport())
		 {
			 CharaterOverlay->AddToViewport();
		 }
		 return;
	 }
	 if (playerController && CharacterOverlayClass)
	 {
		 CharaterOverlay = CreateWidget<UCharacterOverlay>(playerController, CharacterOverlayClass);
		 if (CharaterOverlay)
		 {
			 CharaterOverlay->AddToViewport();
		 }
	 }
}
void AShooterHud::AddAnnouncement()
{
	APlayerController* playerController = GetOwningPlayerController();
	if (AnnouncementWidget)
	{
		if (!AnnouncementWidget->IsInViewport())
		{
			AnnouncementWidget->AddToViewport();
		}
		return;
	}
	if (playerController && AnnouncmentClass)
	{
		AnnouncementWidget = CreateWidget<UAnnouncement>(playerController, AnnouncmentClass);
		if (AnnouncementWidget)
		{
			AnnouncementWidget->AddToViewport();
		}
	}
}
void AShooterHud::AddFeedMessage(const FString& Message)
{
	// Same feed as kills: reuse the elim path with the text swapped in afterwards
	const int32 Before = ElimMessages.Num();
	AddElimAnnouncement(TEXT(""), TEXT(""), false);
	if (ElimMessages.Num() > Before && ElimMessages.Last())
	{
		ElimMessages.Last()->SetMessageText(Message);
	}
}

void AShooterHud::SetLastKill(const FString& Name, bool bHeadShot, bool bMate)
{
	LastKillName = Name;
	bLastKillHeadShot = bHeadShot;
	bLastKillMate = bMate;
	LastKillTime = FPlatformTime::Seconds();
}

void AShooterHud::AddElimAnnouncement(FString AttackerName, FString VictimName, bool bLocalKill)
{
	OwningPlayer = OwningPlayer == nullptr ? GetOwningPlayerController() : OwningPlayer;
	if (OwningPlayer && ElimAnnoucementClass)
	{
		UElimAnnouncement* ElimAnnouncementWidget = CreateWidget<UElimAnnouncement>(OwningPlayer, ElimAnnoucementClass);
		if (ElimAnnouncementWidget)
		{
			ElimAnnouncementWidget->SetElimAnnouncementText(AttackerName, VictimName);
			ElimAnnouncementWidget->SetHeadShot(NextElimHeadShot);
			NextElimHeadShot = false;
			ElimAnnouncementWidget->SetSides(NextKillerSide, NextVictimSide);
			NextKillerSide = NextVictimSide = EFeedSide::None;
			ElimAnnouncementWidget->SetLifetime(ElimAnnouncementTime);
			ElimAnnouncementWidget->AddToViewport();
			AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(OwningPlayer->GetPawn());
			if (ShooterCharacter && bLocalKill)
			{
				ShooterCharacter->ShowKillMarker();
			}
			for (UElimAnnouncement* msg : ElimMessages)
			{
				if (msg && msg->AnnouncementBox)
				{
					UCanvasPanelSlot* CanvasSlot = UWidgetLayoutLibrary::SlotAsCanvasSlot(msg->AnnouncementBox);
					if (CanvasSlot)
					{
						// Newest message takes the top row; older ones step down
						const FVector2D Position = CanvasSlot->GetPosition();
						CanvasSlot->SetPosition(FVector2D(Position.X, Position.Y + UElimAnnouncement::FeedRowStep));

					}
					
				}
			}
			ElimMessages.Add(ElimAnnouncementWidget);

			FTimerHandle ElimMsgTimer;
			FTimerDelegate ElimMsgDelegate;

			ElimMsgDelegate.BindUFunction(this, FName("ElimAnnouncementTimerFinished"), ElimAnnouncementWidget);
			GetWorldTimerManager().SetTimer(ElimMsgTimer, ElimMsgDelegate, ElimAnnouncementTime, false);
		}
	}
}
void AShooterHud::ElimAnnouncementTimerFinished(UElimAnnouncement* MsgToRemove)
{
	if (MsgToRemove)
	{
		MsgToRemove->RemoveFromParent();
		ElimMessages.Remove(MsgToRemove);
	}
}
void AShooterHud::DrawHUD()
{
	Super::DrawHUD();
	FVector2D ViewportSize(0.f, 0.f);

	if (GEngine)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
		const FVector2D ViewportCenter(ViewportSize.X / 2.f, ViewportSize.Y / 2.f);

		// The crosshair itself is drawn by UMatchHudWidget
		if (OwningPlayer == nullptr) OwningPlayer = GetOwningPlayerController();

		// Shot blocked by something in front of the gun: mark where the bullet will actually land
		if (HUDPackage.bShotBlocked && HUDPackage.bShowCrosshair && OwningPlayer && OwningPlayer->GetViewTarget() == OwningPlayer->GetPawn())
		{
			FVector2D Screen;
			if (OwningPlayer->ProjectWorldLocationToScreen(HUDPackage.BlockedLocation, Screen, true))
			{
				const float S = FMath::Max(6.f, ViewportSize.Y * 0.009f);
				const FLinearColor Mark(1.f, 0.25f, 0.2f, 0.95f);
				DrawLine(Screen.X - S, Screen.Y - S, Screen.X + S, Screen.Y + S, Mark, 2.f);
				DrawLine(Screen.X - S, Screen.Y + S, Screen.X + S, Screen.Y - S, Mark, 2.f);
				// Faint line from the crosshair to the mark so it reads as "your shot goes here"
				DrawLine(ViewportCenter.X, ViewportCenter.Y, Screen.X, Screen.Y, FLinearColor(1.f, 0.25f, 0.2f, 0.35f), 1.f);
			}
		}
	}
}
