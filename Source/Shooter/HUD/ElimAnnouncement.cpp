// Fill out your copyright notice in the Description page of Project Settings.


#include "ElimAnnouncement.h"
#include "CharacterOverlay.h"
#include "HudPaint.h"
#include "MatchBoardWidget.h"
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
#include "Engine/Texture2D.h"
#include "Misc/PackageName.h"
#include "Shooter/ShooterCharacter.h"

namespace ElimFeed
{
	const FLinearColor Amber(1.f, 0.62f, 0.15f, 1.f);
	const FLinearColor Red(0.95f, 0.30f, 0.29f, 1.f);
	const FLinearColor White(1.f, 0.97f, 0.92f, 1.f);
	const FLinearColor Grey(0.72f, 0.72f, 0.72f, 1.f);

	FLinearColor Side(EFeedSide In, const FLinearColor& Otherwise)
	{
		return In == EFeedSide::Friend ? HudColor::Friend : In == EFeedSide::Enemy ? FLinearColor(1.f, 0.16f, 0.12f, 1.f) : Otherwise;
	}
	constexpr float NameGap = 12.f;
	constexpr float KnifeW = 46.f, KnifeH = 15.f;
	constexpr float PadX = 12.f;
	constexpr float SlideIn = 0.18f;
	constexpr float FadeOut = 0.45f;
}

void UElimAnnouncement::SetCause(uint8 Cause)
{
	bKnife = Cause == AShooterCharacter::CauseKnife;
	const TCHAR* const Package = TEXT("/Game/BluePrints/HUD/WeaponIcons/T_Gun_Knife_Field");
	if (bKnife && FPackageName::DoesPackageExist(Package)) KnifePicture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/BluePrints/HUD/WeaponIcons/T_Gun_Knife_Field.T_Gun_Knife_Field"));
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
	const FGeometry& BoxGeo = AnnouncementBox->GetPaintSpaceGeometry();   // the cached one is off by the window's place on the desktop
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
	const FSlateFontInfo HeadFont = FHudPaint::Plain(9);
	const float HeadW = bHeadShot ? (float)M->Measure(FString(TEXT("HEADSHOT")), HeadFont).X : 0.f;
	const float MarkerW = bKnife ? KnifeW : 16.f + (bHeadShot ? 6.f + HeadW : 0.f);
	// While the leaderboard is open, long names are cut so that the row stays beside it
	const float BoardEnd = UMatchBoardWidget::RightEdge();
	const float Room = BoardEnd > 0.f ? FMath::Max(BoxTL.X + BoxSize.X - PadX - 3.f - BoardEnd - 8.f - (bIsKill ? NameGap * 2.f + MarkerW : 0.f), 60.f) : MAX_flt;
	FString KillerText = bIsKill ? Killer : FreeText, VictimText = bIsKill ? Victim : FString();
	while (Measure(KillerText).X + Measure(VictimText).X > Room)
	{
		FString& Longer = KillerText.Len() > VictimText.Len() ? KillerText : VictimText;
		if (Longer.Len() < 4) break;
		Longer.LeftChopInline(Longer.EndsWith(TEXT("..")) ? 3 : 1);
		Longer += TEXT("..");
	}
	if (bIsKill)
	{
		KS = Measure(KillerText);
		VS = Measure(VictimText);
		ContentW = KS.X + NameGap + MarkerW + NameGap + VS.X;
		RowH = FMath::Max(KS.Y, VS.Y) + 6.f;
	}
	else
	{
		KS = Measure(KillerText);
		ContentW = KS.X;
		RowH = KS.Y + 6.f;
	}

	// Accent colour: amber for your kills, red for your deaths, otherwise the killer's side
	const FLinearColor Accent = bLocalVictim ? Red : (bLocalKiller ? Amber : Side(KillerSide, FLinearColor(1.f, 1.f, 1.f, 0.35f)));

	// Background strip: fades in from the left, solid towards the right edge
	const float StripW = ContentW + PadX * 2.f + 30.f;
	const float StripL = Right - StripW;
	{
		FHudPaint P(AllottedGeometry, OutDrawElements, RowFont);
		P.Alpha = Alpha;
		P.Fade(LBack, FVector2f(StripL, Top), FVector2f(30.f, RowH), FLinearColor(0.03f, 0.03f, 0.045f, 0.55f), { 0.f, 1.f });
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
		Text(LText, FVector2f(X - KS.X, TextY), KillerText, Grey);
		return LText;
	}

	// Victim (right), marker, killer (left)
	X -= VS.X;
	Text(LText, FVector2f(X, TextY), VictimText, bLocalVictim ? (VictimSide == EFeedSide::None ? Red : Amber) : Side(VictimSide, Grey));
	X -= NameGap + MarkerW;

	// Skull between the names; a headshot turns it red and says so
	{
		FHudPaint P(AllottedGeometry, OutDrawElements, RowFont);
		P.Alpha = Alpha;
		const FLinearColor C = bHeadShot ? HudColor::Red : bLocalKiller ? Amber : ElimFeed::White;
		const float Middle = Top + RowH * 0.5f;
		if (bKnife && KnifePicture)
		{
			// As big as the space allows, in its own shape
			const FVector2f Of((float)KnifePicture->GetSizeX(), (float)KnifePicture->GetSizeY());
			const FVector2f Size = Of * FMath::Min(KnifeW / FMath::Max(Of.X, 1.f), KnifeH / FMath::Max(Of.Y, 1.f));
			FSlateBrush Brush;
			Brush.SetResourceObject(KnifePicture);
			Brush.DrawAs = ESlateBrushDrawType::Image;
			FSlateDrawElement::MakeBox(OutDrawElements, LMark, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2f(X + (KnifeW - Size.X) * 0.5f, Middle - Size.Y * 0.5f))), &Brush, ESlateDrawEffect::None, A(C));
		}
		else if (bKnife)
		{
			// A plain blade: handle, guard, edge that runs out to a point
			static const FSlateRoundedBoxBrush Grip(FLinearColor::White, FVector4(2.5f, 1.f, 1.f, 2.5f));
			static const FSlateRoundedBoxBrush Blade(FLinearColor::White, FVector4(1.f, 1.f, 6.f, 0.f));
			P.Box(LMark, FVector2f(X + 3.f, Middle - 2.5f), FVector2f(14.f, 5.f), C * FLinearColor(0.7f, 0.7f, 0.7f, 1.f), &Grip);
			P.Box(LMark, FVector2f(X + 17.f, Middle - 4.5f), FVector2f(2.f, 9.f), C);
			P.Box(LMark, FVector2f(X + 19.f, Middle - 3.f), FVector2f(24.f, 6.f), C, &Blade);
		}
		else P.Skull(LMark, FVector2f(X, Top + (RowH - 17.f) * 0.5f), 17.f, C);
		if (bHeadShot) P.Text(LText, FVector2f(X + 22.f, Top + RowH * 0.5f), TEXT("HEADSHOT"), HeadFont, FLinearColor(1.f, 0.35f, 0.3f), 0.f, 0.5f);
	}

	X -= NameGap + KS.X;
	Text(LText, FVector2f(X, TextY), KillerText, bLocalKiller ? Amber : Side(KillerSide, ElimFeed::White));
	return LText;
}
