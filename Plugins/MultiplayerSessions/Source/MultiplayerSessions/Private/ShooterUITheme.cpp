#include "ShooterUITheme.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/ProgressBar.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"

const FLinearColor FShooterUITheme::Accent(1.f, 0.55f, 0.05f, 1.f);
const FLinearColor FShooterUITheme::AccentSoft(1.f, 0.55f, 0.05f, 0.28f);
const FLinearColor FShooterUITheme::Glass(0.012f, 0.014f, 0.018f, 0.78f);
const FLinearColor FShooterUITheme::GlassLight(1.f, 1.f, 1.f, 0.07f);
const FLinearColor FShooterUITheme::Text(0.93f, 0.91f, 0.86f, 1.f);
const FLinearColor FShooterUITheme::TextMuted(0.58f, 0.58f, 0.55f, 1.f);
const FLinearColor FShooterUITheme::Danger(1.f, 0.12f, 0.08f, 1.f);
const FLinearColor FShooterUITheme::Green(0.25f, 0.9f, 0.35f, 1.f);
const FLinearColor FShooterUITheme::Grey(0.7f, 0.74f, 0.8f, 1.f);

namespace
{
	constexpr int32 FadeWidth = 256;
	constexpr int32 TabWidth = 64;
	constexpr int32 TabBar = 4;   // amber edge bar, in texels (drawn unstretched via Box margins)

	float Smooth(float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); }

	FColor Pixel(const FLinearColor& C) { return C.ToFColor(false); }
}

UTexture2D* FShooterUITheme::GetTexture(ETex Which)
{
	static UTexture2D* Cache[(int32)ETex::Num] = {};
	UTexture2D*& Tex = Cache[(int32)Which];
	if (Tex && Tex->IsValidLowLevelFast()) return Tex;

	const bool bTab = Which >= ETex::TabNormal;
	const int32 W = bTab ? TabWidth : FadeWidth;
	TArray<FColor> Pixels;
	Pixels.SetNum(W);
	for (int32 X = 0; X < W; ++X)
	{
		const float U = (X + 0.5f) / W;
		FLinearColor C(0.f, 0.f, 0.f, 0.f);
		switch (Which)
		{
		case ETex::FadeLeft:   C = FLinearColor(0.f, 0.f, 0.f, Smooth(1.f - U)); break;
		case ETex::FadeRight:  C = FLinearColor(0.f, 0.f, 0.f, Smooth(U)); break;
		case ETex::FadeCenter: C = FLinearColor(0.f, 0.f, 0.f, Smooth(1.f - FMath::Abs(U - 0.5f) * 2.f)); break;
		case ETex::TabNormal:
			C = X < TabBar ? FLinearColor(1.f, 0.55f, 0.05f, 0.55f) : FLinearColor(0.f, 0.f, 0.f, FMath::Lerp(0.72f, 0.38f, U));
			break;
		case ETex::TabHover:
			C = X < TabBar ? FLinearColor(1.f, 0.55f, 0.05f, 1.f) : FLinearColor(0.55f, 0.28f, 0.02f, FMath::Lerp(0.75f, 0.35f, U));
			break;
		case ETex::TabPressed:
			C = X < TabBar ? FLinearColor(1.f, 0.7f, 0.2f, 1.f) : FLinearColor(0.8f, 0.42f, 0.03f, 0.85f);
			break;
		default: break;
		}
		Pixels[X] = Pixel(C);
	}

	Tex = UTexture2D::CreateTransient(W, 1, PF_B8G8R8A8);
	if (!Tex) return nullptr;
	Tex->SRGB = true;
	Tex->Filter = TF_Bilinear;
	Tex->AddressX = TA_Clamp;
	Tex->AddressY = TA_Clamp;
	Tex->LODGroup = TEXTUREGROUP_UI;
	FTexture2DMipMap& Mip = Tex->GetPlatformData()->Mips[0];
	void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
	Mip.BulkData.Unlock();
	Tex->UpdateResource();
	Tex->AddToRoot();   // shared by every widget for the whole session
	return Tex;
}

FSlateBrush FShooterUITheme::MakePanelBrush(const FLinearColor& Fill, float Radius, float OutlineWidth, const FLinearColor& Outline)
{
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.TintColor = FSlateColor(Fill);
	Brush.OutlineSettings = FSlateBrushOutlineSettings(FVector4(Radius, Radius, Radius, Radius), FSlateColor(Outline), OutlineWidth);
	return Brush;
}

FSlateBrush FShooterUITheme::MakeFadeBrush(EUIFade Fade, const FLinearColor& Tint)
{
	FSlateBrush Brush;
	Brush.SetResourceObject(GetTexture(Fade == EUIFade::FromLeft ? ETex::FadeLeft : Fade == EUIFade::FromRight ? ETex::FadeRight : ETex::FadeCenter));
	Brush.ImageSize = FVector2D(FadeWidth, 1.f);
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.Tiling = ESlateBrushTileType::NoTile;
	Brush.TintColor = FSlateColor(Tint);
	return Brush;
}

static FSlateBrush MakeTabBrush(UTexture2D* Tex)
{
	FSlateBrush Brush;
	Brush.SetResourceObject(Tex);
	Brush.ImageSize = FVector2D(TabWidth, 32.f);
	Brush.DrawAs = ESlateBrushDrawType::Box;
	Brush.Margin = FMargin((float)TabBar / TabWidth, 0.f, 0.f, 0.f);   // edge bar keeps its width
	Brush.TintColor = FSlateColor(FLinearColor::White);
	return Brush;
}

FButtonStyle FShooterUITheme::MakeButtonStyle(bool bPrimary)
{
	FButtonStyle Style;
	if (bPrimary)
	{
		Style.SetNormal(MakePanelBrush(Accent, 2.f));
		Style.SetHovered(MakePanelBrush(FLinearColor(1.f, 0.68f, 0.22f, 1.f), 2.f, 1.f, FLinearColor(1.f, 0.85f, 0.5f, 1.f)));
		Style.SetPressed(MakePanelBrush(FLinearColor(0.78f, 0.4f, 0.02f, 1.f), 2.f));
	}
	else
	{
		Style.SetNormal(MakeTabBrush(GetTexture(ETex::TabNormal)));
		Style.SetHovered(MakeTabBrush(GetTexture(ETex::TabHover)));
		Style.SetPressed(MakeTabBrush(GetTexture(ETex::TabPressed)));
	}
	Style.SetDisabled(MakePanelBrush(FLinearColor(0.08f, 0.08f, 0.08f, 0.5f), 2.f));
	Style.SetNormalPadding(FMargin(16.f, 4.f, 12.f, 4.f));
	Style.SetPressedPadding(FMargin(17.f, 5.f, 11.f, 3.f));
	return Style;
}

void FShooterUITheme::StyleText(UTextBlock* TextBlock, int32 OutlineSize)
{
	if (!TextBlock) return;
	FSlateFontInfo Font = TextBlock->GetFont();
	Font.OutlineSettings.OutlineSize = OutlineSize;
	Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.55f);
	TextBlock->SetFont(Font);
	TextBlock->SetShadowOffset(FVector2D(0.f, 2.f));
	TextBlock->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.45f));
	const FLinearColor Current = TextBlock->GetColorAndOpacity().GetSpecifiedColor();
	if (Current.R > 0.97f && Current.G > 0.97f && Current.B > 0.97f)
	{
		TextBlock->SetColorAndOpacity(FSlateColor(FLinearColor(Text.R, Text.G, Text.B, Current.A)));
	}
}

void FShooterUITheme::StyleButton(UButton* Button, bool bPrimary)
{
	if (!Button) return;
	Button->SetStyle(MakeButtonStyle(bPrimary));
	Button->SetBackgroundColor(FLinearColor::White);
	Button->SetColorAndOpacity(FLinearColor::White);
	if (UTextBlock* Label = Cast<UTextBlock>(Button->GetContent()))
	{
		StyleText(Label, bPrimary ? 0 : 1);
		Label->SetColorAndOpacity(FSlateColor(bPrimary ? FLinearColor(0.04f, 0.03f, 0.02f, 1.f) : Text));
		if (bPrimary) Label->SetShadowColorAndOpacity(FLinearColor::Transparent);
	}
}

void FShooterUITheme::ApplyToTree(UUserWidget* Widget)
{
	if (!Widget || !Widget->WidgetTree) return;
	Widget->WidgetTree->ForEachWidget([](UWidget* W)
	{
		if (!W) return;
		if (UButton* B = Cast<UButton>(W))
		{
			StyleButton(B);
		}
		else if (UTextBlock* T = Cast<UTextBlock>(W))
		{
			if (!Cast<UButton>(T->GetParent())) StyleText(T, 1);
		}
		else if (UCheckBox* C = Cast<UCheckBox>(W))
		{
			FCheckBoxStyle Style = C->GetWidgetStyle();
			FSlateBrush Off = MakePanelBrush(FLinearColor(0.f, 0.f, 0.f, 0.45f), 1.f, 1.5f, FLinearColor(1.f, 1.f, 1.f, 0.35f));
			FSlateBrush OffHover = MakePanelBrush(FLinearColor(0.f, 0.f, 0.f, 0.45f), 1.f, 1.5f, Accent);
			FSlateBrush On = MakePanelBrush(Accent, 1.f, 1.5f, Accent);
			for (FSlateBrush* Br : { &Off, &OffHover, &On }) Br->ImageSize = FVector2D(20.f, 20.f);
			Style.SetUncheckedImage(Off);
			Style.SetUncheckedHoveredImage(OffHover);
			Style.SetUncheckedPressedImage(OffHover);
			Style.SetCheckedImage(On);
			Style.SetCheckedHoveredImage(On);
			Style.SetCheckedPressedImage(On);
			Style.SetUndeterminedImage(Off);
			Style.CheckBoxType = ESlateCheckBoxType::CheckBox;
			C->SetWidgetStyle(Style);
		}
		else if (USlider* S = Cast<USlider>(W))
		{
			FSliderStyle Style = S->GetWidgetStyle();
			FSlateBrush Bar = MakePanelBrush(FLinearColor(1.f, 1.f, 1.f, 0.18f), 1.f);
			Bar.ImageSize = FVector2D(4.f, 3.f);
			Style.SetNormalBarImage(Bar);
			Style.SetHoveredBarImage(Bar);
			FSlateBrush Thumb = MakePanelBrush(Accent, 1.f);
			Thumb.ImageSize = FVector2D(8.f, 20.f);
			Style.SetNormalThumbImage(Thumb);
			Style.SetHoveredThumbImage(Thumb);
			S->SetWidgetStyle(Style);
			S->SetSliderBarColor(FLinearColor::White);
			S->SetSliderHandleColor(FLinearColor::White);
		}
		else if (UProgressBar* P = Cast<UProgressBar>(W))
		{
			P->SetFillColorAndOpacity(Accent);
		}
	});
}

UBorder* FShooterUITheme::AddFadeBehind(UUserWidget* Owner, const TArray<UWidget*>& Targets, const FMargin& Padding, EUIFade Fade, bool bAccentLine)
{
	if (!Owner || !Owner->WidgetTree || Targets.Num() == 0) return nullptr;

	UCanvasPanel* Canvas = nullptr;
	FAnchors Anchors;
	FBox2D Bounds(ForceInit);
	int32 MinZ = MAX_int32;
	for (int32 i = 0; i < Targets.Num(); ++i)
	{
		UWidget* T = Targets[i];
		UCanvasPanelSlot* Slot = T ? Cast<UCanvasPanelSlot>(T->Slot) : nullptr;
		if (!Slot) return nullptr;
		UCanvasPanel* ThisCanvas = Cast<UCanvasPanel>(Slot->Parent);
		const FAnchors A = Slot->GetAnchors();
		if (i == 0) { Canvas = ThisCanvas; Anchors = A; }
		if (ThisCanvas != Canvas || A.Minimum != Anchors.Minimum || A.Maximum != Anchors.Maximum || A.Minimum != A.Maximum) return nullptr;

		T->ForceLayoutPrepass();
		const FVector2D Size = Slot->GetAutoSize() ? T->GetDesiredSize() : Slot->GetSize();
		const FVector2D TopLeft = Slot->GetPosition() - Slot->GetAlignment() * Size;
		Bounds += TopLeft;
		Bounds += TopLeft + Size;
		MinZ = FMath::Min(MinZ, Slot->GetZOrder());
	}
	if (!Canvas || !Bounds.bIsValid) return nullptr;

	const FVector2D Pos = Bounds.Min - FVector2D(Padding.Left, Padding.Top);
	const FVector2D Size = Bounds.GetSize() + FVector2D(Padding.Left + Padding.Right, Padding.Top + Padding.Bottom);

	auto AddLayer = [&](const FSlateBrush& Brush, const FVector2D& P, const FVector2D& S, int32 Z)
	{
		UBorder* B = Owner->WidgetTree->ConstructWidget<UBorder>();
		B->SetBrush(Brush);
		B->SetPadding(FMargin(0.f));
		B->SetVisibility(ESlateVisibility::HitTestInvisible);
		UCanvasPanelSlot* BS = Canvas->AddChildToCanvas(B);
		BS->SetAnchors(Anchors);
		BS->SetAlignment(FVector2D::ZeroVector);
		BS->SetAutoSize(false);
		BS->SetPosition(P);
		BS->SetSize(S);
		BS->SetZOrder(Z);
		return B;
	};

	UBorder* Plate = AddLayer(MakeFadeBrush(Fade, FLinearColor(1.f, 1.f, 1.f, 0.62f)), Pos, Size, MinZ - 1);
	if (bAccentLine)
	{
		// Hairline under the group, fading the same way, plus a short solid amber tick on the solid side
		AddLayer(MakeFadeBrush(Fade, FLinearColor(Accent.R, Accent.G, Accent.B, 0.9f)) , FVector2D(Pos.X, Pos.Y + Size.Y - 2.f), FVector2D(Size.X, 2.f), MinZ - 1);
		const float TickW = 28.f;
		const float TickX = Fade == EUIFade::FromLeft ? Pos.X : Fade == EUIFade::FromRight ? Pos.X + Size.X - TickW : Pos.X + (Size.X - TickW) * 0.5f;
		FSlateBrush Tick;
		Tick.DrawAs = ESlateBrushDrawType::Box;
		Tick.TintColor = FSlateColor(Accent);
		AddLayer(Tick, FVector2D(TickX, Pos.Y + Size.Y - 3.f), FVector2D(TickW, 3.f), MinZ - 1);
	}
	return Plate;
}

UBorder* FShooterUITheme::AddBackdrop(UUserWidget* Owner, const FLinearColor& Color)
{
	if (!Owner || !Owner->WidgetTree) return nullptr;
	UCanvasPanel* Canvas = Cast<UCanvasPanel>(Owner->WidgetTree->RootWidget);
	if (!Canvas) return nullptr;
	UBorder* Back = Owner->WidgetTree->ConstructWidget<UBorder>();
	Back->SetBrushColor(Color);
	Back->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Back);
	Slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	Slot->SetOffsets(FMargin(0.f));
	Slot->SetZOrder(-100);
	return Back;
}
