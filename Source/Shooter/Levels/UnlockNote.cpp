#include "UnlockNote.h"
#include "LevelGuns.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/HUD/HudPaint.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon/WeaponAttachment.h"
#include "Materials/MaterialInstanceDynamic.h"

void UUnlockNote::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

UTexture2D* UUnlockNote::PictureOf(const FString& Gun, const FOpened& What)
{
	if (!What.bCamo)
	{
		const UWeaponAttachment* Thing = LoadObject<UWeaponAttachment>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/Attachments/DA_%s.DA_%s"), *What.Id, *What.Id), nullptr, LOAD_NoWarn | LOAD_Quiet);
		return Thing ? Thing->Icon.Get() : nullptr;
	}
	if (UTexture2D* Piece = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/Camos/T_Camo_%s.T_Camo_%s"), *What.Id, *What.Id), nullptr, LOAD_NoWarn | LOAD_Quiet)) return Piece;
	const FString Icon = LevelGuns::Icon(Gun);
	return Icon.IsEmpty() ? nullptr : LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/HUD/WeaponIcons/%s.%s"), *Icon, *Icon), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

void UUnlockNote::Show(const FString& Gun, const FOpened& What, bool bBest)
{
	Waiting.Add({ Gun, What, bBest });
}

void UUnlockNote::ShowTask(const FString& Task, const FString& Gain)
{
	Waiting.Add({ FString(), { TEXT("TASK DONE   ") + Gain, Task, false } });
}

void UUnlockNote::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	Clock += GetWorld() ? GetWorld()->GetDeltaSeconds() : DeltaTime;
	if (Heard && Clock >= Since)   // together with the light that runs over it
	{
		if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(Heard, 0.8f);
		Heard = nullptr;
	}
	if (Waiting.Num() == 0 || Clock - Since < Seconds) return;
	// Not while shooting: nobody reads in a fight. After a few seconds it comes anyway
	if (Asked < 0.) Asked = Clock;
	const APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	if (Me && GetWorld() && GetWorld()->GetTimeSeconds() - Me->GetLastShotTime() < 1.4f && Clock - Asked < 6.) return;
	Asked = -1.;
	const FNote Next = Waiting[0];
	Waiting.RemoveAt(0);
	bTask = Next.Gun.IsEmpty();
	Word = bTask ? Next.What.Id : LevelGuns::Label(Next.Gun) + TEXT("  UNLOCKED");
	Name = Next.What.Name.ToUpper() + (Next.What.bCamo ? TEXT(" CAMO") : TEXT(""));
	Sized = bTask ? nullptr : PictureOf(Next.Gun, Next.What);
	Picture.SetResourceObject(Sized);
	// A camo is shown on the gun it was earned with
	bPainted = false;
	if (Next.What.bCamo && Sized)
	{
		UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BluePrints/HUD/WeaponIcons/M_UnlockCamo.M_UnlockCamo"));
		UTexture2D* Steel = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/HUD/WeaponIcons/T_Gun_%s.T_Gun_%s"), *Next.Gun, *Next.Gun), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Look && Steel)
		{
			UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Look, this);
			Paint->SetTextureParameterValue(TEXT("Gun"), Steel);
			Paint->SetTextureParameterValue(TEXT("Camo"), Sized);
			Sized = Steel;
			Picture.SetResourceObject(Paint);
			bPainted = true;
		}
	}
	Heard = bTask ? TEXT("SW_Unlock_Task") : !Next.What.bCamo ? TEXT("SW_Unlock_Part") : Next.bBest ? TEXT("SW_Unlock_Best") : TEXT("SW_Unlock_Camo");
	Since = Clock + After;
}

int32 UUnlockNote::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	const int32 L = Super::NativePaint(Args, Geometry, Culling, Out, Layer, Style, bEnabled) + 1;
	const float Age = float(Clock - Since);
	if (!FSlateApplication::IsInitialized() || Age < 0.f || Age >= Seconds) return L;
	using namespace HudColor;
	Out.PushPixelSnappingMethod(EWidgetPixelSnapping::Disabled);
	const FVector2f S(Geometry.GetLocalSize());
	FHudPaint P(Geometry, Out, FHudPaint::Plain(12), true);
	auto Ease = [](float T) { return 1.f - FMath::Pow(1.f - FMath::Clamp(T, 0.f, 1.f), 3.f); };
	auto Thin = [](FLinearColor C, float A) { C.A *= A; return C; };
	const float Off = FMath::SmoothStep(float(Seconds) - 0.55f, float(Seconds), Age);
	const FVector2f Box(150.f, 62.f);
	const FVector2f At(64.f - 44.f * (1.f - Ease(Age / 0.6f)) - 14.f * Off * Off, S.Y * 0.185f);   // free in every mode, and near enough to be seen
	P.Alpha = 1.f - Off;

	// A breath of shade without an edge, so it reads on sand and snow
	const FLinearColor Dark(0.f, 0.f, 0.f, 0.46f * Ease(Age / 0.5f)), None(0.f, 0.f, 0.f, 0.f);
	const float Rows[4] = { -40.f, 26.f, 92.f, 158.f }, Deep[4] = { 0.f, 1.f, 1.f, 0.f };
	for (int32 i = 0; i < 3; ++i)
		P.Quad(L, { FVector2f(0.f, At.Y + Rows[i]), FVector2f(380.f, At.Y + Rows[i]), FVector2f(0.f, At.Y + Rows[i + 1]), FVector2f(380.f, At.Y + Rows[i + 1]) }, { Thin(Dark, Deep[i]), None, Thin(Dark, Deep[i + 1]), None });

	// It comes in with a soft breath of light: seen from the corner of the eye, gone in a second
	const float Flash = FMath::SmoothStep(0.f, 0.12f, Age) * (1.f - FMath::SmoothStep(0.15f, 1.1f, Age)), Reach = 240.f + 260.f * Ease(Age / 0.7f), Belly = At.Y + Box.Y * 0.62f;
	const FLinearColor Glow = Thin(Amber, 0.42f * Flash);
	P.Quad(L, { FVector2f(0.f, Belly - 90.f), FVector2f(Reach, Belly - 90.f), FVector2f(0.f, Belly), FVector2f(Reach, Belly) }, { None, None, Glow, None });
	P.Quad(L, { FVector2f(0.f, Belly), FVector2f(Reach, Belly), FVector2f(0.f, Belly + 90.f), FVector2f(Reach, Belly + 90.f) }, { Glow, None, None, None });

	// A hairline under it, drawn from the left, with a spark at its tip while it runs
	const float Long = 200.f * Ease((Age - 0.2f) / 0.8f), Under = At.Y + Box.Y + 10.f;
	const FLinearColor Tone = Thin(Amber, 0.9f);
	P.Quad(L + 1, { FVector2f(At.X, Under), FVector2f(At.X + Long, Under), FVector2f(At.X, Under + 1.3f), FVector2f(At.X + Long, Under + 1.3f) }, { Tone, Thin(Tone, 0.f), Tone, Thin(Tone, 0.f) });
	const float Spark = FMath::Clamp((Age - 0.2f) / 0.15f, 0.f, 1.f) * (1.f - FMath::SmoothStep(0.5f, 0.95f, Age));
	const FLinearColor Hot = Thin(White, Spark);
	P.Quad(L + 1, { FVector2f(At.X + Long - 34.f, Under - 0.2f), FVector2f(At.X + Long, Under - 0.2f), FVector2f(At.X + Long - 34.f, Under + 1.5f), FVector2f(At.X + Long, Under + 1.5f) }, { Thin(Hot, 0.f), Hot, Thin(Hot, 0.f), Hot });

	// The silhouette is drawn by a leaning edge of light that runs over it, and later once more as a glint
	if (Picture.GetResourceObject() && Sized)
	{
		// Measured each time: right after loading a picture can still be a tiny stand-in of itself
		const FVector2f Shape(FMath::Max(1, Sized->GetSizeX()), FMath::Max(1, Sized->GetSizeY())), Room = bPainted ? FVector2f(250.f, 96.f) : Box;
		const float Fit = FMath::Min(Room.X / Shape.X, Room.Y / Shape.Y);
		const FVector2f Size = Shape * Fit, From = At + FVector2f(0.f, Box.Y - Size.Y);   // they stand on the line

		// Its own soft shadow, then a warm glow that comes up as the light passes and calms down again
		const FVector2f Whole[4] = { { 0.f, 0.f }, { 1.f, 0.f }, { 0.f, 1.f }, { 1.f, 1.f } };
		auto Halo = [&](float Wide, FVector2f Shift, const FLinearColor& C)
		{
			for (int32 i = 0; i < 8; ++i)
			{
				const FVector2f O = From + Shift + FVector2f(FMath::Cos(i * UE_PI / 4.f), FMath::Sin(i * UE_PI / 4.f)) * Wide;
				P.Quad(L + 1, { O, O + FVector2f(Size.X, 0.f), O + FVector2f(0.f, Size.Y), O + Size }, { C, C, C, C }, &Picture, Whole);
			}
		};
		const float Shown = FMath::SmoothStep(0.25f, 0.85f, Age), Warm = Shown * (0.35f + 0.65f * (1.f - FMath::SmoothStep(0.85f, 1.9f, Age)));
		Halo(2.f, FVector2f(0.f, 1.5f), FLinearColor(0.f, 0.f, 0.f, 0.055f * Shown));
		Halo(3.5f, FVector2f::ZeroVector, Thin(Amber, 0.045f * Warm));
		Halo(6.5f, FVector2f::ZeroVector, Thin(Amber, 0.022f * Warm));
		const float Lean = 0.16f;
		auto Slice = [&](float A, float B, const FLinearColor& Left, const FLinearColor& Right)
		{
			const float X[4] = { FMath::Clamp(A + Lean, 0.f, 1.f), FMath::Clamp(B + Lean, 0.f, 1.f), FMath::Clamp(A, 0.f, 1.f), FMath::Clamp(B, 0.f, 1.f) };
			if (X[1] <= X[0] && X[3] <= X[2]) return;
			const FVector2f UV[4] = { { X[0], 0.f }, { X[1], 0.f }, { X[2], 1.f }, { X[3], 1.f } };
			// White above, warm and a little see-through below, like metal in the evening sun
			auto Low = [this](FLinearColor C) { if (bPainted) return C; C.G *= 0.80f; C.B *= 0.56f; C.A *= 0.72f; return C; };
			P.Quad(L + 2, { From + Size * UV[0], From + Size * UV[1], From + Size * UV[2], From + Size * UV[3] }, { Left, Right, Low(Left), Low(Right) }, &Picture, UV);
		};
		const float Edge = FMath::Lerp(-0.4f, 1.3f, FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((Age - 0.12f) / 0.7f, 0.f, 1.f), 2.f)), Soft = 0.24f;
		const float Glint = FMath::Lerp(-0.6f, 1.2f, FMath::Clamp((Age - 1.25f) / 0.75f, 0.f, 1.f));
		Slice(-Lean - 0.01f, Edge - Soft, White, White);
		Slice(Edge - Soft, Edge, White, Amber);
		Slice(Edge, Edge + 0.1f, Amber, Thin(Amber, 0.f));
		if (Glint > -0.6f && Glint < 1.2f)
		{
			Slice(Glint, Glint + 0.13f, Thin(Amber, 0.f), Thin(Amber, 0.85f));
			Slice(Glint + 0.13f, Glint + 0.26f, Thin(Amber, 0.85f), Thin(Amber, 0.f));
		}
	}

	// A task has no silhouette: a tick, drawn in one stroke
	if (bTask)
	{
		const FVector2f A = At + FVector2f(1.f, Box.Y - 17.f), B = At + FVector2f(13.f, Box.Y - 5.f), C = At + FVector2f(38.f, Box.Y - 33.f);
		const float Go = Ease((Age - 0.15f) / 0.55f) * 1.0f, First = FMath::Min(1.f, Go / 0.32f), Then = FMath::Clamp((Go - 0.32f) / 0.68f, 0.f, 1.f);
		TArray<FVector2f> Way = { A, FMath::Lerp(A, B, First) };
		if (Then > 0.f) Way.Add(FMath::Lerp(B, C, Then));
		const float Warm = 1.f - FMath::SmoothStep(0.7f, 1.8f, Age);
		for (const float Wide : { 11.f, 7.f }) P.Line(L + 1, Way, Thin(Amber, 0.05f + 0.08f * Warm), Wide);
		P.Line(L + 2, Way, FMath::Lerp(White, Amber, 0.75f * Warm), 2.6f);
	}

	// Letter by letter, like the name of whom one shot
	auto Letters = [](int32 Size, int32 Spacing)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(TEXT("BoldCondensed"), Size);
		F.LetterSpacing = Spacing;
		F.OutlineSettings.OutlineSize = 1;
		F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.35f);
		return F;
	};
	const TSharedRef<FSlateFontMeasure> Ruler = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const float Fine = FMath::Max(0.1f, Geometry.Scale);
	auto Run = [&](FVector2f Pos, const FString& Text, const FSlateFontInfo& F, const FLinearColor& C, float Old, float Step)
	{
		for (int32 i = 0; i < Text.Len(); ++i)
		{
			const float In = Ease((Old - Step * i) / 0.26f);
			if (In <= 0.f) break;
			const float X = i == 0 ? 0.f : float(Ruler->Measure(Text.Left(i), F, Fine).X) / Fine;
			P.Text(L + 3, Pos + FVector2f(X - 10.f * (1.f - In), 0.f), Text.Mid(i, 1), F, Thin(C, In));
		}
	};
	Run(At + FVector2f(0.f, Box.Y + 18.f), Word, Letters(11, 240), Amber, Age - 0.45f, 0.008f);
	Run(At + FVector2f(0.f, Box.Y + 36.f), Name, bTask ? Letters(18, 70) : Letters(22, 100), White, Age - 0.55f, 0.013f);
	Out.PopPixelSnappingMethod();
	return L + 4;
}
