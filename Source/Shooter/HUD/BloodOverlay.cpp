#include "BloodOverlay.h"
#include "Engine/Texture2D.h"
#include "Rendering/DrawElements.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/Search/SpectateCamera.h"
#include "Shooter/ShooterCharacter.h"

namespace BloodPictures
{
	// Pictures are made once and kept for the whole game
	UTexture2D* Make(int32 W, int32 H, const TArray<FColor>& Pixels)
	{
		UTexture2D* T = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
		if (T == nullptr) return nullptr;
		T->SRGB = true;
		T->Filter = TF_Bilinear;
		T->AddressX = T->AddressY = TA_Clamp;
		FTexture2DMipMap& Mip = T->GetPlatformData()->Mips[0];
		FMemory::Memcpy(Mip.BulkData.Lock(LOCK_READ_WRITE), Pixels.GetData(), Pixels.Num() * sizeof(FColor));
		Mip.BulkData.Unlock();
		T->UpdateResource();
		T->AddToRoot();
		return T;
	}

	float Smooth(float A, float B, float X) { const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); }

	// The red edge: ragged, darker the farther out
	UTexture2D* EdgePicture()
	{
		constexpr int32 N = 256;
		TArray<FColor> Out;
		Out.SetNumUninitialized(N * N);
		for (int32 Y = 0; Y < N; ++Y)
			for (int32 X = 0; X < N; ++X)
			{
				const FVector2f P((X + 0.5f) / N * 2.f - 1.f, (Y + 0.5f) / N * 2.f - 1.f);
				const float A = FMath::Atan2(P.Y, P.X);
				// Squarish, so the corners are reached as well as the sides
				const float D = FMath::Pow(FMath::Pow(FMath::Abs(P.X), 3.f) + FMath::Pow(FMath::Abs(P.Y), 3.f), 1.f / 3.f);
				const float Rag = 0.06f * FMath::Sin(7.f * A + 1.f) + 0.04f * FMath::Sin(13.f * A + 2.3f) + 0.025f * FMath::Sin(29.f * A + 0.7f);
				const float Cover = Smooth(0.50f, 1.08f, D + Rag);
				FLinearColor C = FLinearColor::LerpUsingHSV(FLinearColor(0.42f, 0.01f, 0.01f), FLinearColor(0.12f, 0.f, 0.005f), Smooth(0.7f, 1.1f, D));
				C.A = Cover * 0.92f;
				Out[Y * N + X] = C.ToFColor(true);
			}
		return Make(N, N, Out);
	}

	UTexture2D* Get()
	{
		static UTexture2D* Edge = nullptr;
		if (Edge == nullptr) Edge = EdgePicture();
		return Edge;
	}

	void Fill(FSlateBrush& B, UTexture2D* T)
	{
		B.SetResourceObject(T);
		B.DrawAs = ESlateBrushDrawType::Image;
		B.Tiling = ESlateBrushTileType::NoTile;
		if (T) B.ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
	}
}

void UBloodOverlay::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	BloodPictures::Fill(EdgeBrush, BloodPictures::Get());
}

void UBloodOverlay::Reset()
{
	Shown = Flash = 0.f;
}

void UBloodOverlay::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	// The blood is the player's own: not over a teammate's shoulder
	Hidden = PC && IsValid(PC->Spectator) && !PC->Spectator->IsWithBody() ? 1.f : 0.f;

	const AShooterCharacter* Me = Cast<AShooterCharacter>(GetOwningPlayerPawn());
	if (Me != Owner.Get()) { Owner = const_cast<AShooterCharacter*>(Me); Reset(); LastHealth = -1.f; }
	const float Max = Me ? FMath::Max(Me->getMaxHealth(), 1.f) : 100.f;
	const float Health = Me ? (Me->IsElimed() ? 0.f : Me->getHealth()) : Max;
	const float Share = FMath::Clamp(Health / Max, 0.f, 1.f);

	if (LastHealth >= 0.f && Health < LastHealth - 0.5f && Me && !Me->IsElimed())
	{
		Flash = FMath::Min(1.f, Flash + 0.5f + (LastHealth - Health) / 60.f);
	}
	if (Health >= Max - 0.5f && LastHealth < Max - 0.5f && LastHealth >= 0.f) Beat = 0.f;
	LastHealth = Health;
	Close = Me ? Me->GetNearMiss() : 0.f;
	if (Me && Close > 0.f) CloseSide = FVector2f(Me->GetNearMissSide());

	// The edge follows health, quick to come and slow to go
	const float Want = FMath::Clamp((1.f - Share) * 1.3f, 0.f, 1.f);
	Shown = FMath::FInterpTo(Shown, Want, InDeltaTime, Want > Shown ? 8.f : 1.5f);
	Flash = FMath::FInterpTo(Flash, 0.f, InDeltaTime, 2.5f);
	// Faster as it gets worse
	Beat += InDeltaTime / FMath::Lerp(0.62f, 1.05f, FMath::Clamp(Share / FMath::Max(LowHealth, 0.01f), 0.f, 1.f));
	if (Beat > 1.f) Beat -= FMath::FloorToFloat(Beat);
}

int32 UBloodOverlay::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (Hidden > 0.5f) return Layer;
	const FVector2f Screen = FVector2f(AllottedGeometry.GetLocalSize());
	if (Screen.X < 2.f || Screen.Y < 2.f) return Layer;
	const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;

	// The red edge, with the heart in it when low
	const float Share = Owner.IsValid() ? FMath::Clamp(LastHealth / FMath::Max(Cast<AShooterCharacter>(Owner.Get())->getMaxHealth(), 1.f), 0.f, 1.f) : 1.f;
	float Pulse = 0.f;
	if (Share < LowHealth && Share > 0.f)
	{
		const auto Bump = [](float T, float At) { return FMath::Exp(-FMath::Square(T - At) / 0.0025f); };
		Pulse = (Bump(Beat, 0.08f) + 0.6f * Bump(Beat, 0.27f)) * (1.f - Share / LowHealth);
	}
	const float Edge = FMath::Clamp(Shown * 0.9f + Flash * 0.55f + Pulse * 0.3f, 0.f, 1.f);
	if (Edge > 0.01f)
	{
		// Wider than the screen on the long side so the ragged rim shows on every side
		const float Grow = 1.f + 0.12f * (1.f - Edge) + 0.03f * Pulse;
		const FVector2f Size = Screen * Grow;
		FSlateDrawElement::MakeBox(OutDrawElements, Layer + 1, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform((Screen - Size) * 0.5f)),
			&EdgeBrush, ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, Edge * Opacity));
	}

	// Close call: a cold dark rim pressed in from the side the bullet went by. Barely there, gone in a moment
	if (Close > 0.01f)
	{
		const float Ease = FMath::SmoothStep(0.f, 1.f, Close);
		const FVector2f Size = Screen * (1.14f - 0.04f * Ease);   // room to lean without showing its outside edge
		const FVector2f Lean = CloseSide * Screen * 0.06f * Ease;
		FSlateDrawElement::MakeBox(OutDrawElements, Layer + 1, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform((Screen - Size) * 0.5f - Lean)),
			&EdgeBrush, ESlateDrawEffect::None, FLinearColor(0.06f, 0.08f, 0.12f, 0.3f * Ease * Opacity));
	}
	return Layer + 1;
}
