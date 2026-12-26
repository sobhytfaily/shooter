// Fill out your copyright notice in the Description page of Project Settings.


#include "CharacterOverlay.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/Search/SpectateCamera.h"
#include "Shooter/ShooterCharacter.h"
#include "Styling/CoreStyle.h"
#include "Rendering/DrawElements.h"


#include "ShooterUITheme.h"
#include "MatchHudWidget.h"
#include "BloodOverlay.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/PanelWidget.h"
#include "Blueprint/WidgetTree.h"

namespace
{
	// Hides a replaced readout and the icons drawn next to it in the Blueprint layout. Walks up to the panel that
	// holds it, but stops before a panel that also holds something the new HUD does not replace.
	void HideReplaced(UWidget* Target, const TSet<UWidget*>& Keep)
	{
		if (Target == nullptr) return;
		Target->SetVisibility(ESlateVisibility::Collapsed);
		UPanelWidget* Parent = Target->GetParent();
		while (Parent && !Parent->IsA<UCanvasPanel>())
		{
			bool bHoldsKept = false;
			for (UWidget* K : Keep)
			{
				if (K && K->IsChildOf(Parent)) { bHoldsKept = true; break; }
			}
			if (bHoldsKept) break;
			UPanelWidget* Up = Parent->GetParent();
			if (Up == nullptr || Up->IsA<UCanvasPanel>())
			{
				Parent->SetVisibility(ESlateVisibility::Collapsed);
				return;
			}
			Parent = Up;
		}
		// Same panel as kept widgets (or directly on the canvas): hide only image siblings right next to it
		if (UPanelWidget* Direct = Target->GetParent())
		{
			if (!Direct->IsA<UCanvasPanel>())
			{
				for (int32 i = 0; i < Direct->GetChildrenCount(); ++i)
				{
					if (UImage* Img = Cast<UImage>(Direct->GetChildAt(i)); Img && !Keep.Contains(Img)) Img->SetVisibility(ESlateVisibility::Collapsed);
				}
			}
		}
	}
}

void UCharacterOverlay::ToggleMap()
{
	if (MatchHud) MatchHud->ToggleMap();
}

void UCharacterOverlay::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// The blood is the player's own: not over a teammate's shoulder
	if (LowHealth)
	{
		const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
		LowHealth->SetRenderOpacity(PC && IsValid(PC->Spectator) && !PC->Spectator->IsWithBody() ? 0.f : 1.f);
	}
	if (UCanvasPanelSlot* HudSlot = MatchHud ? Cast<UCanvasPanelSlot>(MatchHud->Slot) : nullptr)
	{
		const float Inset = SideInset(MyGeometry.GetLocalSize());
		if (!FMath::IsNearlyEqual(HudSlot->GetOffsets().Left, Inset, 0.5f)) HudSlot->SetOffsets(FMargin(Inset, 0.f, Inset, 0.f));
	}
}

int32 UCharacterOverlay::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	return Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
}

void UCharacterOverlay::NativeConstruct()
{
	Super::NativeConstruct();
	FShooterUITheme::ApplyToTree(this);
	FShooterUITheme::StyleText(MatchCountDownText, 2);
	if (GreenTeamScore) GreenTeamScore->SetColorAndOpacity(FSlateColor(FShooterUITheme::Green));
	if (GreyTeamScore) GreyTeamScore->SetColorAndOpacity(FSlateColor(FShooterUITheme::Grey));

	// Time and team scores are painted by the match HUD
	for (UTextBlock* Old : { MatchCountDownText, GreenTeamScore, GreyTeamScore, ScoreSpacerText }) { if (Old) Old->SetVisibility(ESlateVisibility::Collapsed); }

	if (DamageIndicator) DamageIndicator->SetVisibility(ESlateVisibility::Collapsed);   // HUD/HitDirection.cpp

	// The code-drawn HUD (magazine, weapon, grenades, kills / deaths) replaces these readouts. They stay bound and keep
	// being updated by the controller, just hidden.
	const TSet<UWidget*> Keep = { MatchCountDownText, GreenTeamScore, GreyTeamScore, ScoreSpacerText, HighPingImage, LowHealth, DamageIndicator };
	for (UWidget* Old : TArray<UWidget*>{ WeaponAmmoAmount, CarriedWeaponAmmount, GernadeText, SmokeGernadeText, ScoreAmount, DeathAmount })
	{
		HideReplaced(Old, Keep);
	}
	// Icons placed straight on the canvas next to the old readouts (weapon logo, grenade, skull...): any image that
	// is not one of the kept ones and sits in the bottom-right or top-right corner
	if (WidgetTree)
	{
		// Unbound captions of the old readouts ("Kills", "Deaths"...)
		WidgetTree->ForEachWidget([&](UWidget* W)
		{
			UTextBlock* T = Cast<UTextBlock>(W);
			if (T == nullptr || Keep.Contains(T)) return;
			const FString Str = T->GetText().ToString().TrimStartAndEnd();
			if (Str.Equals(TEXT("Kills"), ESearchCase::IgnoreCase) || Str.Equals(TEXT("Deaths"), ESearchCase::IgnoreCase)
				|| Str.Equals(TEXT("Death"), ESearchCase::IgnoreCase) || Str.Equals(TEXT("Kill"), ESearchCase::IgnoreCase)
				|| Str == TEXT("/"))   // old "mag / reserve" separator
			{
				T->SetVisibility(ESlateVisibility::Collapsed);
			}
		});
		WidgetTree->ForEachWidget([&](UWidget* W)
		{
			UImage* Img = Cast<UImage>(W);
			if (Img == nullptr || Keep.Contains(Img)) return;
			if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(Img->Slot))
			{
				const FAnchors A = Slot->GetAnchors();
				const bool bRight = A.Minimum.X >= 0.9f;
				if (bRight)
				{
					UE_LOG(LogTemp, Log, TEXT("[HUD] hiding old corner icon %s"), *Img->GetName());
					Img->SetVisibility(ESlateVisibility::Collapsed);
				}
			}
		});
	}

	// The blood overlay covers the whole screen at any aspect ratio, behind the rest of the HUD
	UCanvasPanel* Root = WidgetTree ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
	if (Root && LowHealth)
	{
		LowHealth->RemoveFromParent();
		if (UCanvasPanelSlot* Full = Root->AddChildToCanvas(LowHealth))
		{
			Full->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
			Full->SetOffsets(FMargin(0.f));
			Full->SetAlignment(FVector2D::ZeroVector);
			Full->SetZOrder(-100);
		}
		LowHealth->SetRenderTransform(FWidgetTransform());
		// The old picture is replaced by splashes and a red edge drawn in code; it stays bound, just hidden
		LowHealth->SetVisibility(ESlateVisibility::Collapsed);
		if (!Blood) Blood = CreateWidget<UBloodOverlay>(this, UBloodOverlay::StaticClass());
		if (Blood && !Blood->GetParent())
		{
			if (UCanvasPanelSlot* Full = Root->AddChildToCanvas(Blood))
			{
				Full->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
				Full->SetOffsets(FMargin(0.f));
				Full->SetZOrder(-100);
			}
		}
	}

	if (!MatchHud)
	{
		MatchHud = CreateWidget<UMatchHudWidget>(this, UMatchHudWidget::StaticClass());
	}
	if (MatchHud && WeaponAmmoAmount)
	{
		MatchHud->SetBaseFont(WeaponAmmoAmount->GetFont());
	}
	if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(GetRootWidget()))
	{
		if (MatchHud && !MatchHud->GetParent())
		{
			if (UCanvasPanelSlot* HudSlot = Canvas->AddChildToCanvas(MatchHud))
			{
				HudSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
				HudSlot->SetOffsets(FMargin(0.f));
			}
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[HUD] CharacterOverlay root is not a canvas panel: new HUD not added"));
	}
}
