// Fill out your copyright notice in the Description page of Project Settings.

#include "ScoreboardRow.h"
#include "Components/TextBlock.h"

void UScoreboardRow::SetRowData(const FString& PlayerName, int32 Kills, int32 Deaths)
{
	if (PlayerNameText)
	{
		PlayerNameText->SetText(FText::FromString(PlayerName));
	}
	if (KillsText)
	{
		KillsText->SetText(FText::AsNumber(Kills));
	}
	if (DeathsText)
	{
		DeathsText->SetText(FText::AsNumber(Deaths));
	}
	if (KDRatioText)
	{
		float KD = Deaths > 0 ? static_cast<float>(Kills) / static_cast<float>(Deaths) : static_cast<float>(Kills);
		KDRatioText->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), KD)));
	}
}

#include "ShooterUITheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"

void UScoreboardRow::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	// Wrap the designer's row in a border so rows can be striped/highlighted
	if (WidgetTree && WidgetTree->RootWidget && !RowBackground)
	{
		UWidget* OldRoot = WidgetTree->RootWidget;
		RowBackground = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("RowBackground"));
		RowBackground->SetPadding(FMargin(12.f, 4.f));
		WidgetTree->RootWidget = RowBackground;
		RowBackground->SetContent(OldRoot);
	}
	FShooterUITheme::ApplyToTree(this);
}

void UScoreboardRow::SetRowStyle(int32 Index, bool bIsLocalPlayer)
{
	if (RowBackground)
	{
		const FLinearColor Fill = bIsLocalPlayer ? FShooterUITheme::AccentSoft
			: (Index % 2 == 0 ? FShooterUITheme::Glass : FLinearColor(0.04f, 0.045f, 0.05f, 0.7f));
		RowBackground->SetBrush(FShooterUITheme::MakePanelBrush(Fill, 2.f, bIsLocalPlayer ? 1.f : 0.f, FShooterUITheme::Accent));
	}
	if (PlayerNameText)
	{
		PlayerNameText->SetColorAndOpacity(FSlateColor(bIsLocalPlayer ? FShooterUITheme::Accent : FShooterUITheme::Text));
	}
}
