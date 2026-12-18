// Fill out your copyright notice in the Description page of Project Settings.


#include "ElimAnnouncement.h"
#include "CharacterOverlay.h"
#include "ShooterUITheme.h"
#include "Components/TextBlock.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"

namespace ElimFeed
{
	const FLinearColor Amber(1.f, 0.62f, 0.15f, 1.f);
	const FLinearColor Red(0.95f, 0.30f, 0.29f, 1.f);
	const FLinearColor White(1.f, 0.97f, 0.92f, 1.f);
	const FLinearColor Grey(0.72f, 0.72f, 0.72f, 1.f);
	constexpr float NameGap = 15.f;
	constexpr float MarkerW = 20.f;
	constexpr float PadX = 12.f;
	constexpr float SlideIn = 0.18f;
	constexpr float FadeOut = 0.45f;
}

static FString UpperName(const FString& In)
{
	return In.ToUpper();
}

void UElimAnnouncement::SetElimAnnouncementText(FString AttackerName, FString VictimName)
{
	bIsKill = true;
	bLocalKiller = AttackerName.Equals(TEXT("You"), ESearchCase::IgnoreCase);
	bLocalVictim = VictimName.Equals(TEXT("you"), ESearchCase::IgnoreCase) || VictimName.Equals(TEXT("yourself"), ESearchCase::IgnoreCase);
	Killer = UpperName(AttackerName);
	Victim = UpperName(VictimName);
	if (AnnouncementText)
	{
		// Only used for the row's size; the visible row is painted
		AnnouncementText->SetText(FText::FromString(FString::Printf(TEXT("%s      %s"), *Killer, *Victim)));
	}
}

void UElimAnnouncement::SetMessageText(const FString& Message)
{
	bIsKill = false;
	FreeText = Message;
	if (AnnouncementText)
	{
		AnnouncementText->SetText(FText::FromString(Message));
	}
}

void UElimAnnouncement::NativeConstruct()
{
	Super::NativeConstruct();
	FShooterUITheme::ApplyToTree(this);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	SpawnTime = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCurrentTime() : 0.0;

	// Kill feed sits flush with the right edge, under the kills / deaths cards of the match HUD, newest on top
	if (UCanvasPanelSlot* BoxSlot = AnnouncementBox ? UWidgetLayoutLibrary::SlotAsCanvasSlot(AnnouncementBox) : nullptr)
	{
		BoxSlot->SetAnchors(FAnchors(1.f, 0.f));
		BoxSlot->SetAlignment(FVector2D(1.f, 0.f));
		BoxSlot->SetAutoSize(true);
		const FVector2D Screen = UWidgetLayoutLibrary::GetViewportSize(this) / FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), 0.01f);
		BoxSlot->SetPosition(FVector2D(-FeedRightMargin - UCharacterOverlay::SideInset(Screen), FeedTop));
	}
	if (AnnouncementText)
	{
		RowFont = AnnouncementText->GetFont();
		RowFont.Size = 13;
		RowFont.OutlineSettings.OutlineSize = 1;
		RowFont.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.7f);
		AnnouncementText->SetFont(RowFont);
		AnnouncementText->SetJustification(ETextJustify::Right);
		AnnouncementText->SetRenderOpacity(0.f);   // sizing only
	}
	else
	{
		RowFont = FCoreStyle::GetDefaultFontStyle("Bold", 13);
	}
}

int32 UElimAnnouncement::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Base = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (!AnnouncementBox || !FSlateApplication::IsInitialized()) return Base;
	using namespace ElimFeed;

	const double Now = FSlateApplication::Get().GetCurrentTime();
	const float Age = float(Now - SpawnTime);
	const float In = FMath::Clamp(Age / SlideIn, 0.f, 1.f);
	const float Ease = 1.f - FMath::Square(1.f - In);
	const float Out = FMath::Clamp((Lifetime - Age) / FadeOut, 0.f, 1.f);
	const float Alpha = Ease * Out;
	if (Alpha <= 0.f) return Base;

	// Row anchor: right edge / top of the (invisible) announcement box, in this widget's local space
	const FGeometry& BoxGeo = AnnouncementBox->GetCachedGeometry();
	const FVector2f BoxTL = FVector2f(AllottedGeometry.AbsoluteToLocal(BoxGeo.GetAbsolutePosition()));
	const FVector2f BoxSize = FVector2f(BoxGeo.GetLocalSize());
	const float Right = BoxTL.X + BoxSize.X + (1.f - Ease) * 40.f;   // slides in from the right
	const float Top = BoxTL.Y;

	const TSharedRef<FSlateFontMeasure> M = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	auto Measure = [&](const FString& S) { return FVector2f(M->Measure(S, RowFont)); };
	const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
	auto A = [&](FLinearColor C) { C.A *= Alpha; return C; };
	auto Box = [&](int32 L, FVector2f Pos, FVector2f Size, const FLinearColor& C)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, L, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), Solid, ESlateDrawEffect::None, A(C));
	};
	auto Text = [&](int32 L, FVector2f Pos, const FString& S, const FLinearColor& C)
	{
		FSlateDrawElement::MakeText(OutDrawElements, L, AllottedGeometry.ToPaintGeometry(FVector2f(1000.f, 40.f), FSlateLayoutTransform(Pos)), S, RowFont, ESlateDrawEffect::None, A(C));
	};

	const int32 LBack = Base + 1, LMark = Base + 2, LText = Base + 3;

	// Content width
	float ContentW;
	float RowH;
	FVector2f KS, VS;
	if (bIsKill)
	{
		KS = Measure(Killer);
		VS = Measure(Victim);
		ContentW = KS.X + NameGap + MarkerW + NameGap + VS.X;
		RowH = FMath::Max(KS.Y, VS.Y) + 6.f;
	}
	else
	{
		KS = Measure(FreeText);
		ContentW = KS.X;
		RowH = KS.Y + 6.f;
	}

	// Accent colour: amber for your kills, red for your deaths, grey otherwise
	const FLinearColor Accent = bLocalVictim ? Red : (bLocalKiller ? Amber : FLinearColor(1.f, 1.f, 1.f, 0.35f));

	// Background strip: fades in from the left, solid towards the right edge
	const float StripW = ContentW + PadX * 2.f + 30.f;
	const float StripL = Right - StripW;
	const int32 Steps = 6;
	for (int32 i = 0; i < Steps; ++i)
	{
		const float T = float(i) / Steps;
		const float SegW = 30.f / Steps;
		Box(LBack, FVector2f(StripL + i * SegW, Top), FVector2f(SegW + 0.5f, RowH), FLinearColor(0.03f, 0.03f, 0.045f, 0.55f * T));
	}
	Box(LBack, FVector2f(StripL + 30.f, Top), FVector2f(StripW - 30.f, RowH), FLinearColor(0.03f, 0.03f, 0.045f, 0.55f));
	if (bLocalKiller || bLocalVictim)
	{
		Box(LBack, FVector2f(StripL + 30.f, Top), FVector2f(StripW - 30.f, RowH), Accent * FLinearColor(1.f, 1.f, 1.f, 0.10f));
	}
	Box(LMark, FVector2f(Right - 3.f, Top), FVector2f(3.f, RowH), Accent);

	float X = Right - PadX - 3.f;
	const float TextY = Top + 3.f;
	if (!bIsKill)
	{
		Text(LText, FVector2f(X - KS.X, TextY), FreeText, Grey);
		return LText;
	}

	// Victim (right), marker, killer (left)
	X -= VS.X;
	Text(LText, FVector2f(X, TextY), Victim, bLocalVictim ? Red : Grey);
	X -= NameGap + MarkerW;

	// Skull between the names
	{
		const FLinearColor SkullC = Amber;
		const FLinearColor Hole(0.03f, 0.03f, 0.045f, 0.95f);
		const float SH = FMath::Min(RowH - 6.f, 16.f);
		const float SW = SH * 0.9f;
		const FVector2f O(X + (MarkerW - SW) * 0.5f, Top + (RowH - SH) * 0.5f);
		FSlateRoundedBoxBrush Cranium(FLinearColor::White, SW * 0.45f);
		FSlateRoundedBoxBrush Round(FLinearColor::White, 2.f);
		auto RBox = [&](int32 L, FVector2f Pos, FVector2f Size, const FLinearColor& C, const FSlateBrush* B)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, L, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), B, ESlateDrawEffect::None, A(C));
		};
		RBox(LMark, O, FVector2f(SW, SH * 0.72f), SkullC, &Cranium);                                         // cranium
		RBox(LMark, O + FVector2f(SW * 0.22f, SH * 0.58f), FVector2f(SW * 0.56f, SH * 0.42f), SkullC, &Round);  // jaw
		const float EyeS = SW * 0.27f;
		RBox(LText, O + FVector2f(SW * 0.17f, SH * 0.30f), FVector2f(EyeS, EyeS), Hole, &Round);               // eyes
		RBox(LText, O + FVector2f(SW * 0.83f - EyeS, SH * 0.30f), FVector2f(EyeS, EyeS), Hole, &Round);
		RBox(LText, O + FVector2f(SW * 0.5f - 1.f, SH * 0.56f), FVector2f(2.f, SH * 0.12f), Hole, &Round);     // nose
		for (int32 t = 1; t < 3; ++t)                                                                           // teeth
		{
			RBox(LText, O + FVector2f(SW * 0.22f + SW * 0.56f * t / 3.f - 0.5f, SH * 0.80f), FVector2f(1.f, SH * 0.20f), Hole, Solid);
		}
	}

	X -= NameGap + KS.X;
	Text(LText, FVector2f(X, TextY), Killer, bLocalKiller ? Amber : ElimFeed::White);
	return LText;
}
