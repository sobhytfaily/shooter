// Fill out your copyright notice in the Description page of Project Settings.


#include "CharacterOverlay.h"


#include "ShooterUITheme.h"
#include "Components/TextBlock.h"

void UCharacterOverlay::NativeConstruct()
{
	Super::NativeConstruct();
	FShooterUITheme::ApplyToTree(this);
	// Bigger outline on the readouts you glance at mid-fight
	for (UTextBlock* T : { MatchCountDownText, WeaponAmmoAmount, CarriedWeaponAmmount })
	{
		FShooterUITheme::StyleText(T, 2);
	}
	if (GreenTeamScore) GreenTeamScore->SetColorAndOpacity(FSlateColor(FShooterUITheme::Green));
	if (GreyTeamScore) GreyTeamScore->SetColorAndOpacity(FSlateColor(FShooterUITheme::Grey));
	if (WeaponAmmoAmount) WeaponAmmoAmount->SetColorAndOpacity(FSlateColor(FShooterUITheme::Accent));

	FShooterUITheme::AddFadeBehind(this, { MatchCountDownText }, FMargin(90.f, 4.f, 90.f, 6.f), EUIFade::Center, true);
	FShooterUITheme::AddFadeBehind(this, { WeaponAmmoAmount, CarriedWeaponAmmount }, FMargin(120.f, 6.f, 30.f, 8.f), EUIFade::FromRight, true);
	FShooterUITheme::AddFadeBehind(this, { GernadeText, SmokeGernadeText }, FMargin(70.f, 4.f, 24.f, 4.f), EUIFade::FromRight, false);
	FShooterUITheme::AddFadeBehind(this, { ScoreAmount, DeathAmount }, FMargin(90.f, 6.f, 70.f, 6.f), EUIFade::FromRight, false);
}
