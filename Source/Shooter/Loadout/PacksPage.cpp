#include "PacksPage.h"
#include "GunPaint.h"
#include "GunSetups.h"
#include "GunStage.h"
#include "PackBrass.h"
#include "PackCase.h"
#include "PackShapes.h"
#include "PackSparks.h"
#include "Components/AudioComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/HUD/HudPaint.h"
#include "Shooter/Levels/LevelGuns.h"
#include "Shooter/Weapon.h"

namespace PacksPage
{
	constexpr float Left = 120.f;
	const FLinearColor DeepRed(0.62f, 0.004f, 0.014f);   // light in a room: the plain red of the letters goes pink there
	constexpr float HoldFor = 1.35f, LastRung = 0.42f, FlashAt = 0.14f, BreathFor = 0.30f;   // the sounds are cut to these times: SourceAudio/Pro/pack.py
	const TCHAR* const SoundNames[] = { TEXT("Hold"), TEXT("Latch_1"), TEXT("Latch_2"), TEXT("Rung_0"), TEXT("Rung_1"), TEXT("Rung_2"), TEXT("Rung_3"), TEXT("Breath"), TEXT("Wait_2"), TEXT("Wait_3"), TEXT("Open_0"), TEXT("Open_1"), TEXT("Open_2"), TEXT("Open_3"), TEXT("Rung_4"), TEXT("Wait_4"), TEXT("Open_4"), TEXT("PutOn"),
		TEXT("Scoop"), TEXT("Handful_1"), TEXT("Handful_2"), TEXT("Handful_3"), TEXT("Switch_0"), TEXT("Switch_1"), TEXT("Switch_2"), TEXT("Gun_1"), TEXT("Gun_2"), TEXT("Gun_3"), TEXT("No") };
	constexpr int32 NumBrass = 10;   // SW_Pack_Brass_1 and so on: one piece that lands
	// Purple keeps the gun back for a moment, gold even longer: the case beats like a heart, faster and faster (seconds after the colour)
	constexpr float Nearest = 1.8f;   // a little closer, to look at the camo; the weapons page goes further
	/** When each colour begins: purple may stay a little on the way up, gold longer still */
	constexpr float RungAt[] = { 0.f, 0.46f, 0.92f, 1.67f, 2.77f };
	constexpr float WaitFrom = 0.45f, WaitFor[] = { 0.f, 0.f, 1.15f, 2.25f, 5.17f };
	const TArray<float> Beats[] = { {}, {}, { 0.50f, 0.95f, 1.32f }, { 0.50f, 0.98f, 1.41f, 1.78f, 2.09f, 2.34f, 2.53f }, { 1.28f, 2.12f, 2.87f, 3.53f, 4.07f, 4.51f, 4.87f, 5.16f, 5.41f, 5.62f, 5.80f, 5.95f } };   // red: with each beat the shadow of another knife
	float ShownFor(int32 Rarity) { return LastRung + 0.12f * Rarity + WaitFor[FMath::Clamp(Rarity, 0, 4)]; }   // how long the last colour stays, before the breath
	const FLinearColor Soft(0.82f, 0.80f, 0.77f, 1.f), Dark(0.f, 0.f, 0.f, 1.f);
	const TCHAR* const Rarities[] = { TEXT("COMMON"), TEXT("RARE"), TEXT("EPIC"), TEXT("LEGENDARY"), TEXT("MYTHIC") };
	const FVector2f Buttons[] = { FVector2f(830.f, 958.f), FVector2f(1090.f, 958.f) };
	constexpr float CountAt = 50.f;    // minus and plus, this far from the number between them
	const FVector2f OpenAt(819.f, 942.f), CountMid(1101.f, 996.f), PlateAt(1101.f, 942.f), PlateSize(252.f, 54.f), CardSize(292.f, 372.f);
	constexpr float NameAt = 772.f, CardsAt = 560.f, CardStep = 316.f, GunsAt = 300.f, GunNear = 285.f, GunNext = 165.f;
	float Ease(float T) { T = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - T * T * T; }
	FLinearColor With(FLinearColor C, float Share) { C.A *= Share; return C; }
	FSlateFontInfo Face(const TCHAR* Cut, float Size, int32 Spacing)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(Cut, FMath::Max(1, FMath::RoundToInt(Size)));
		F.LetterSpacing = Spacing;
		F.OutlineSettings.OutlineSize = 0;
		return F;
	}
}

UPacksPage* UPacksPage::Open(APlayerController* PC)
{
	UPacksPage* Page = PC ? CreateWidget<UPacksPage>(PC) : nullptr;
	if (Page) Page->AddToViewport(50);
	return Page;
}

ULevelSubsystem* UPacksPage::Levels() const { return GetGameInstance()->GetSubsystem<ULevelSubsystem>(); }

TSharedPtr<FStreamableHandle> UPacksPage::Prepare()
{
	TArray<FSoftObjectPath> All;
	for (const TCHAR* Each : PacksPage::SoundNames) All.Emplace(FString::Printf(TEXT("/Game/Sound/Pack/SW_Pack_%s.SW_Pack_%s"), Each, Each));
	for (int32 i = 1; i <= PacksPage::NumBrass; ++i) All.Emplace(FString::Printf(TEXT("/Game/Sound/Pack/SW_Pack_Brass_%d.SW_Pack_Brass_%d"), i, i));
	for (const FGunOnPage& Each : GunSetup::All())
	{
		All.Emplace(FString::Printf(TEXT("/Game/BluePrints/HUD/WeaponIcons/T_Gun_%s.T_Gun_%s"), Each.Key, Each.Key));
		All.Emplace(FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), Each.Blueprint, Each.Blueprint));
	}
	KnifeLook::AddMeshes(All);   // their shadows stand behind a red case
	All.Emplace(TEXT("/Game/BluePrints/Weapon/Camos/DA_GunPaint.DA_GunPaint"));
	return UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(All));
}

void UPacksPage::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
	Cover = 0.f;
	Levels()->Refresh();
	if (APlayerController* PC = GetOwningPlayer()) SetUserFocus(PC);
}

void UPacksPage::NativeDestruct()
{
	if (APlayerController* PC = GetOwningPlayer(); PC && MenuCamera && Stage) PC->SetViewTarget(MenuCamera);
	Levels()->bPageOpen = false;
	if (Humming) Humming->FadeOut(0.2f, 0.f);
	Hush(false);
	if (Case) Case->Destroy();
	if (Sparks) Sparks->Destroy();
	if (Shapes) Shapes->Destroy();
	if (Pieces) Pieces->Destroy();
	if (Stage) Stage->Destroy();
	Stage = nullptr;
	Super::NativeDestruct();
}

// ---------------------------------------------------------------- doing things

void UPacksPage::Go(EStep New)
{
	Step = New;
	Since = 0.f;
}

void UPacksPage::Main(bool bNow, bool bByKey)
{
	bDown = bNow;
	if (!bNow || Stage == nullptr) return;
	if (Step == EStep::Shut && bByKey) { bDown = false; bAuto = true; return; }
	if (Step == EStep::Climbing) { Rung = Prize.Rarity; bBreath = true; Since = FMath::Max(Since, PacksPage::RungAt[FMath::Clamp(Rung, 0, 4)] + PacksPage::ShownFor(Rung) + PacksPage::BreathFor * 0.6f); }   // seen it often enough
	else if (Step == EStep::Shown && Since > 0.9f) Next();
}

void UPacksPage::Next()
{
	Stage->Clear();
	Stage->Rim(FLinearColor::White, 0.f);
	Case->Close();
	Hush(false);
	Sparks->Clear();
	Pieces->Clear();
	Prize.Brass = 0;
	Charge = 0.f;
	Rung = 0;
	Note.Reset();
	Go(EStep::Shut);
	// None of this kind left, but one of the other
	const TArray<FCrate>& All = Levels()->GetPacks().Crates;
	const int32 Other = All.IndexOfByPredicate([](const FCrate& Each) { return Each.Have > 0; });
	if (Other != INDEX_NONE && All.IsValidIndex(Kind) && All[Kind].Have < 1) Choose(Other, 1.f);
}

void UPacksPage::Wear()
{
	if (Step != EStep::Shown || bWorn || Prize.Brass > 0) return;
	bWorn = true;
	Sound(TEXT("PutOn"));
	UGunSetups::Get(this)->PutCamo(Prize.Gun, *Prize.Id);
}

bool UPacksPage::HasGun(int32 Which) const
{
	return Chosen() && GunSetup::All().IsValidIndex(Which) && Chosen()->Guns.Contains(GunSetup::All()[Which].Key);
}

float UPacksPage::GunFar(int32 Which) const
{
	const float Guns = GunSetup::All().Num(), Far = FMath::Fmod(Which - GunAt + 1.5f * Guns, Guns) - 0.5f * Guns;
	return Far;
}

void UPacksPage::PickGun(int32 Way)
{
	const int32 Guns = GunSetup::All().Num();
	if (Step != EStep::Shut || Charge > 0.f || Chosen() == nullptr || !Chosen()->bPick) return;
	const int32 Was = GunPick;
	if (FMath::Abs(Way) > 1 && HasGun((GunPick + Way + Guns) % Guns)) GunPick = (GunPick + Way + Guns) % Guns;
	else for (int32 i = 1; i <= Guns; ++i) if (const int32 Next = (GunPick + (Way < 0 ? Guns - i : i)) % Guns; HasGun(Next)) { GunPick = Next; break; }
	if (GunPick != Was) Sound(*FString::Printf(TEXT("Gun_%d"), FMath::RandRange(1, 3)));
}

const FCrate* UPacksPage::Chosen() const
{
	const TArray<FCrate>& All = Levels()->GetPacks().Crates;
	return All.IsValidIndex(Kind) ? &All[Kind] : nullptr;
}

void UPacksPage::Choose(int32 New, float Way)
{
	const int32 All = Levels()->GetPacks().Crates.Num();
	if (Step != EStep::Shut || Charge > 0.f || Flight >= 0.f || All < 2) return;
	Kind = (New + All) % All;
	Many = 1;
	Note.Reset();
	if (Case) Case->SetGrade(Kind, Way);
	if (Way != 0.f) Sound(*FString::Printf(TEXT("Switch_%d"), FMath::Clamp(Kind, 0, 2)));
}

void UPacksPage::Count(int32 Way)
{
	if (Step != EStep::Shut || bShop || bBuying || Charge > 0.f || Flight >= 0.f || Chosen() == nullptr) return;
	const int32 New = FMath::Clamp(Many + Way, 1, FMath::Max(1, Levels()->GetPacks().MostOf(*Chosen())));
	if (New == Many) return;
	Many = New;
	Beat = 1.f;
	Sound(*FString::Printf(TEXT("Brass_%d"), FMath::RandRange(1, PacksPage::NumBrass - 1)), 0.45f);
}

void UPacksPage::Buy()
{
	const FCrate* What = Chosen();
	if (Step == EStep::Shut && What && Charge <= 0.f && Flight < 0.f && !bBuying && !Levels()->GetPacks().CanBuy(*What)) Sound(TEXT("No"));
	if (Step != EStep::Shut || bBuying || Charge > 0.f || Flight >= 0.f || What == nullptr || !Levels()->GetPacks().CanBuy(*What) || !Levels()->IsOnline()) return;
	bBuying = true;
	Sold = FMath::Clamp(Many, 1, Levels()->GetPacks().MostOf(*What));
	Levels()->BuyPack(What->Id, Sold, [Here = TWeakObjectPtr<UPacksPage>(this)](bool bSold)
	{
		if (!Here.IsValid()) return;
		Here->bBuying = false;
		if (bSold) { Here->Flight = 0.f; Here->bGain = Here->bLanded = false; Here->Before = FMath::Max(Here->Brass, 0.f); Here->Note.Reset(); if (Here->Case) Here->Case->Feed(true); return; }   // only now, with the server's word, anything moves
		Here->Note = TEXT("No answer. Paid brass arrives in a moment");
		Here->NoteAt = FPlatformTime::Seconds();
	});
}

void UPacksPage::OpenShop(bool bNow)
{
	if (bNow && (Step != EStep::Shut || Charge > 0.f || Flight >= 0.f || Levels()->GetPacks().Shop.Num() == 0)) return;
	bShop = bNow;
	bAuto = false;
	Armed = INDEX_NONE;
	if (bNow) Sound(TEXT("Handful_2"), 0.4f);
	bDown = false;
	Waiting.Reset();
	Note.Reset();
	Pick = FMath::Min(1, Levels()->GetPacks().Shop.Num() - 1);
}

void UPacksPage::Order(int32 Which)
{
	const TArray<FOffer>& All = Levels()->GetPacks().Shop;
	if (!bShop || bBuying || !Waiting.IsEmpty() || !All.IsValidIndex(Which)) return;
	Pick = Which;
	// The first press chooses it, the second one buys: nobody orders something with one slip
	if (Armed != Which)
	{
		Armed = Which;
		Note.Reset();
		Sound(TEXT("Handful_1"), 0.5f);
		return;
	}
	Armed = INDEX_NONE;
	bBuying = true;
	Note.Reset();
	Levels()->OrderBrass(All[Which], [Here = TWeakObjectPtr<UPacksPage>(this)](const FString& Number)
	{
		if (!Here.IsValid()) return;
		Here->bBuying = false;
		Here->Waiting = Number;
		Here->AskedSince = FPlatformTime::Seconds();
		Here->AskAt = Here->AskedSince + 2.5;
		if (!Number.IsEmpty()) return;
		Here->Note = TEXT("Steam is not available. Nothing was paid");
		Here->NoteAt = FPlatformTime::Seconds();
	});
}

void UPacksPage::Press(int32 Which)
{
	switch (Which)
	{
	case ButtonWear: Wear(); break;
	case ButtonNext: Next(); break;
	case ButtonOpen: bAuto = Step == EStep::Shut; break;
	case ButtonBuy: Buy(); break;
	case ButtonLess: Count(-1); break;
	case ButtonMore: Count(1); break;
	case ButtonLeft: Choose(Kind - 1, -1.f); break;
	case ButtonRight: Choose(Kind + 1, 1.f); break;
	case ButtonShop: OpenShop(true); break;
	default:
		if (Which >= ButtonGuns) { PickGun(Which - ButtonGuns - 2); }
		else if (Which >= ButtonOffers) Order(Which - ButtonOffers);
	}
}

UAudioComponent* UPacksPage::Sound(const TCHAR* Name, float Volume)
{
	const TObjectPtr<USoundBase>* What = Sounds.Find(Name);
	if ((What == nullptr || !*What) && FString(Name).EndsWith(TEXT("_4"))) What = Sounds.Find(*(FString(Name).LeftChop(1) + TEXT("3")));
	return What && *What ? UGameplayStatics::SpawnSound2D(this, *What, Volume) : nullptr;
}

void UPacksPage::Hush(bool bNow)
{
	if (bHushed == bNow) return;
	bHushed = bNow;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->DuckMusic(bNow ? 0.12f : 1.f, bNow ? 0.5f : 2.2f);
}

// ---------------------------------------------------------------- hands

FVector2f UPacksPage::Spot(const FVector2f& Screen, const FVector2f& On1920) const { return Screen * 0.5f + (On1920 - FVector2f(960.f, 540.f)) * Scale(Screen); }

bool UPacksPage::Place(int32 Which, const FVector2f& Screen, FVector2f& Mid, FVector2f& Half) const
{
	using namespace PacksPage;
	const float F = Scale(Screen);
	const FPacks& Packs = Levels()->GetPacks();
	const bool bShut = Step == EStep::Shut && Charge <= 0.f && !bShop;
	switch (Which)
	{
	case ButtonWear: case ButtonNext:
		Mid = Spot(Screen, Prize.Brass > 0 ? FVector2f(960.f, Buttons[Which].Y) : Buttons[Which]);
		Half = FVector2f(118.f, 28.f) * F;
		return Step == EStep::Shown && Since >= 0.9f && (Which == ButtonNext || Prize.Brass == 0);
	case ButtonOpen:
		Mid = Spot(Screen, OpenAt);
		Half = PlateSize * 0.5f * F;
		return bShut && Levels()->IsOnline() && Chosen() && Chosen()->Have > 0 && (!Chosen()->bPick || HasGun(GunPick));
	case ButtonBuy:
		Mid = Spot(Screen, PlateAt);
		Half = PlateSize * 0.5f * F;
		return bShut && Levels()->IsOnline() && Chosen() && Packs.CanBuy(*Chosen());
	case ButtonLess: case ButtonMore:
		Mid = Spot(Screen, CountMid + FVector2f(Which == ButtonLess ? -CountAt : CountAt, 0.f));
		Half = FVector2f(30.f, 22.f) * F;
		return bShut && Levels()->IsOnline() && Chosen() && Packs.MostOf(*Chosen()) > 1;
	case ButtonLeft: case ButtonRight:
		Mid = Spot(Screen, FVector2f(960.f + (Which == ButtonLeft ? -170.f : 170.f), NameAt));
		Half = FVector2f(36.f, 26.f) * F;
		return bShut && Packs.Crates.Num() > 1;
	case ButtonShop:
	{
		// The balance itself and the words under it
		const float From = FMath::Min(SignAt.X * Screen.X - 34.f * F, Screen.X - (Left + 118.f) * F), To = Screen.X - (Left - 14.f) * F;
		Mid = FVector2f((From + To) * 0.5f, Spot(Screen, FVector2f(0.f, 207.f)).Y);
		Half = FVector2f((To - From) * 0.5f, 52.f * F);
	}
		return bShut && Levels()->IsOnline() && Packs.Shop.Num() > 0;
	default:
		if (Which >= ButtonGuns)
		{
			const int32 Off = Which - ButtonGuns - 2;
			Mid = Spot(Screen, FVector2f(960.f + FMath::Sign(Off) * (GunNear + GunNext * (FMath::Abs(Off) - 1)), GunsAt));
			Half = FVector2f(FMath::Abs(Off) == 1 ? 95.f : 65.f, 46.f) * F;
			return bShut && Off != 0 && Chosen() && Chosen()->bPick && HasGun((GunPick + Off + GunSetup::All().Num()) % GunSetup::All().Num());
		}
		Mid = Spot(Screen, FVector2f(960.f + (Which - ButtonOffers - (Packs.Shop.Num() - 1) * 0.5f) * CardStep, CardsAt));
		Half = CardSize * 0.5f * F;
		return bShop && Which - ButtonOffers < FMath::Min(4, Packs.Shop.Num());
	}
}

int32 UPacksPage::ButtonUnder(const FVector2f& Screen, const FVector2f& At) const
{
	FVector2f Mid, Half;
	for (int32 i = 0; i < ButtonAll; ++i) if (Place(i, Screen, Mid, Half) && FMath::Abs(At.X - Mid.X) < Half.X && FMath::Abs(At.Y - Mid.Y) < Half.Y) return i;
	return INDEX_NONE;
}

FReply UPacksPage::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetCursorDelta().IsNearlyZero()) return FReply::Handled();
	bPad = false;
	const FVector2f Way = FVector2f(Event.GetCursorDelta()) / FMath::Max((float)Geometry.GetAbsoluteSize().Y, 1.f) * 230.f;
	if (bDrag && Stage) Stage->Turn(FVector2f(-Way.X, Way.Y));
	else Over = ButtonUnder(FVector2f(Geometry.GetLocalSize()), FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())));
	if (Over >= ButtonOffers && Over < ButtonGuns) Pick = Over - ButtonOffers;
	return FReply::Handled();
}

FReply UPacksPage::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	FReply Mine = FReply::Handled().SetUserFocus(TakeWidget(), EFocusCause::Mouse);
	if (Event.GetEffectingButton() == EKeys::RightMouseButton || Event.GetEffectingButton() == EKeys::ThumbMouseButton) { if (bShop) OpenShop(false); else bLeaving = Step == EStep::Shut || Step == EStep::Shown; return Mine; }
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return Mine;
	const int32 Which = ButtonUnder(FVector2f(Geometry.GetLocalSize()), FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())));
	if (Which != INDEX_NONE) { Press(Which); return Mine; }
	if (bShop) return Mine;
	if (Step != EStep::Shown) { Main(true); return Mine.CaptureMouse(TakeWidget()); }
	bDrag = true;
	if (Stage) Stage->Hold(true);
	return Mine.CaptureMouse(TakeWidget()).UseHighPrecisionMouseMovement(TakeWidget());
}

FReply UPacksPage::NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event)
{
	return NativeOnMouseButtonDown(Geometry, Event);   // two quick presses are two presses
}

FReply UPacksPage::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
	bDown = false;
	if (bDrag && Stage) Stage->Hold(false);
	bDrag = false;
	return FReply::Handled().ReleaseMouseCapture();
}

FReply UPacksPage::NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Stage && Step == EStep::Shown) Stage->Zoom(Event.GetWheelDelta() > 0.f ? 1.f : -1.f, 1.f, PacksPage::Nearest);
	return FReply::Handled();
}

FReply UPacksPage::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	bPad = Key.IsGamepadKey();
	if (!bShop) if (const int32 Way = Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Add || Key == EKeys::Equals || Key == EKeys::Gamepad_DPad_Up ? 1 : Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Subtract || Key == EKeys::Hyphen || Key == EKeys::Gamepad_DPad_Down ? -1 : 0) { Count(Way); return FReply::Handled(); }
	if (Event.IsRepeat()) return FReply::Handled();
	const bool bToLeft = Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftShoulder, bToRight = Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_RightShoulder;
	if (bShop)
	{
		const int32 Offers = FMath::Max(1, FMath::Min(4, Levels()->GetPacks().Shop.Num()));
		if (bToLeft || bToRight) { if (Waiting.IsEmpty()) Pick = (Pick + (bToLeft ? Offers - 1 : 1)) % Offers; }
		else if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom) Order(Pick);
		else if (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right) OpenShop(false);
		return FReply::Handled();
	}
	if (Chosen() && Chosen()->bPick && (Key == EKeys::Q || Key == EKeys::E || Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_RightShoulder)) { PickGun(Key == EKeys::Q || Key == EKeys::Gamepad_LeftShoulder ? -1 : 1); return FReply::Handled(); }
	if (bToLeft || bToRight) { Choose(Kind + (bToLeft ? -1 : 1), bToLeft ? -1.f : 1.f); return FReply::Handled(); }
	if (Step == EStep::Shut && (Key == EKeys::G || Key == EKeys::Gamepad_FaceButton_Left)) { OpenShop(true); return FReply::Handled(); }
	if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom) Main(true, true);
	else if (Key == EKeys::X || Key == EKeys::Gamepad_FaceButton_Left) Wear();
	else if (Key == EKeys::B || Key == EKeys::Gamepad_FaceButton_Top) Buy();
	else if (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right) { if (bAuto) bAuto = false; else bLeaving = Step == EStep::Shut || Step == EStep::Shown; }
	return FReply::Handled();
}

FReply UPacksPage::NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom) bDown = false;
	return FReply::Handled();
}

FReply UPacksPage::NativeOnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event)
{
	const float Value = FMath::Abs(Event.GetAnalogValue()) < 0.18f ? 0.f : Event.GetAnalogValue();
	if (Event.GetKey() == EKeys::Gamepad_RightX) Stick.X = Value;
	else if (Event.GetKey() == EKeys::Gamepad_RightY) Stick.Y = Value;
	else if (Event.GetKey() == EKeys::Gamepad_RightTriggerAxis) Pull = Value;
	else if (Event.GetKey() == EKeys::Gamepad_LeftTriggerAxis) Pull = -Value;
	if (Value != 0.f) bPad = true;
	return FReply::Handled();
}

// ---------------------------------------------------------------- what happens

void UPacksPage::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	using namespace PacksPage;
	const float Dt = Ticked == GFrameCounter ? 0.f : FMath::Min(GetWorld()->GetDeltaSeconds(), 0.05f);   // in step with the case and the gun, also while it is filmed (that draws the page twice)
	Ticked = GFrameCounter;
	APlayerController* PC = GetOwningPlayer();
	if (PC == nullptr) return;
	if (!HasUserFocus(PC)) SetUserFocus(PC);
	const bool bBlack = Stage == nullptr || bLeaving;
	Cover = FMath::Clamp(Cover + Dt / (bBlack ? 0.16f : -0.4f), 0.f, 1.f);
	if (bBlack && Cover >= 1.f)
	{
		if (bLeaving) { RemoveFromParent(); return; }
		for (const FGunOnPage& Each : GunSetup::All()) Kept.Add(GunSetup::ClassOf(Each.Key));   // now, under the black
		for (const TCHAR* Each : SoundNames) Sounds.Add(Each, LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Sound/Pack/SW_Pack_%s.SW_Pack_%s"), Each, Each)));
		for (int32 i = 1; i <= NumBrass; ++i) Sounds.Add(*FString::Printf(TEXT("Brass_%d"), i), LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Sound/Pack/SW_Pack_Brass_%d.SW_Pack_Brass_%d"), i, i)));
		Levels()->BrassSign();
		for (const FGunOnPage& Each : GunSetup::All())
		{
			const FString Name = FString::Printf(TEXT("T_Gun_%s"), Each.Key);
			FSlateBrush& Icon = GunIcons.AddDefaulted_GetRef();
			if (UTexture2D* Picture = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/HUD/WeaponIcons/%s.%s"), *Name, *Name)))
			{
				Icon.SetResourceObject(Picture);
				Icon.ImageSize = FVector2D(Picture->GetSizeX(), Picture->GetSizeY());
			}
		}
		if (UGunPaint::Table()) Kept.Add(const_cast<UGunPaintTable*>(UGunPaint::Table()));
		Stage = AGunStage::Raise(GetWorld());
		if (Stage == nullptr) { RemoveFromParent(); return; }
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Case = GetWorld()->SpawnActor<APackCase>(Stage->GetActorLocation(), FRotator::ZeroRotator, Params);
		Sparks = GetWorld()->SpawnActor<APackSparks>(Stage->GetActorLocation(), FRotator::ZeroRotator, Params);
		Sparks->SetCase(Case);
		Shapes = GetWorld()->SpawnActor<APackShapes>(Stage->GetActorLocation() - FVector(0., 0., 6000.), FRotator::ZeroRotator, Params);
		if (Shapes) Shapes->SetWall(Case->GetWall());
		Pieces = GetWorld()->SpawnActor<APackBrass>(Stage->GetActorLocation(), FRotator::ZeroRotator, Params);
		Pieces->SetCase(Case);
		Stage->SetWall(Case->GetWall());
		Levels()->bPageOpen = true;
		MenuCamera = PC->GetViewTarget();
		PC->SetViewTarget(Stage);
	}
	if (Stage == nullptr || Case == nullptr || Sparks == nullptr || Pieces == nullptr) return;
	Since += Dt;
	ULevelSubsystem* Mine = Levels();
	const FPacks& Packs = Mine->GetPacks();
	if (!bKind && Packs.Crates.Num())   // the first kind there is one of
	{
		bKind = true;
		Kind = FMath::Max(0, Packs.Crates.IndexOfByPredicate([](const FCrate& Each) { return Each.Have > 0; }));
		Case->SetGrade(Kind, 0.f);
	}
	const bool bFlies = Flight >= 0.f && !bGain && !bLanded;   // the new one is not there before it is paid
	if (Chosen() && Chosen()->bPick && !HasGun(GunPick)) PickGun(1);   // everything found for that one
	if (Flight < 0.f && !bBuying && Chosen()) Many = FMath::Clamp(Many, 1, FMath::Max(1, Packs.MostOf(*Chosen())));
	Beat = FMath::Max(0.f, Beat - Dt / 0.22f);
	const bool bCan = Chosen() && Chosen()->Have - (bFlies ? Sold : 0) > 0 && Mine->IsOnline() && !bShop && !bBuying && Flight < 0.f && (!Chosen()->bPick || HasGun(GunPick));
	if (Flight >= 0.f)
	{
		const bool bStart = Flight == 0.f;
		Flight += Dt;
		const FVector2D Size = GetCachedGeometry().GetLocalSize();
		const float Aspect = Size.X / FMath::Max(Size.Y, 1.);
		if (bGain)
		{
			if (bStart) { Pieces->Gain(Pick, Stage->PointAt(SignAt, Aspect)); Sound(TEXT("Scoop")); Landings = 0; }
			else if (!Pieces->IsBusy()) { bLanded = true; Flight = -1.f; }
			Gleam = FMath::Max(Gleam, FMath::Min(1.f, Pieces->GetThere() * 1.5f));
		}
		else if (Case->IsOpen() && !Pieces->IsBusy()) { Many = 1; Pieces->Pay((Chosen() ? Chosen()->Price : 100) * Sold, Stage->PointAt(SignAt, Aspect)); Flight = 0.01f; Sound(TEXT("Scoop")); Landings = 0; }
		else if (Pieces->GetThere() >= 1.f)
		{
			if (Lying < 0.f) Lying = 0.f;
			Lying += Dt;
			if (Lying > 0.30f) Case->Feed(false);
			if (Case->TakeShut())
			{
				Pieces->Clear();
				bLanded = true;
				Gleam = 1.f;
				Flight = Lying = -1.f;
				Case->Land();
				Stage->Shake(0.9f);
				Sound(TEXT("Latch_2"));
			}
		}
	}
	// Every piece is heard where it lands, a handful now and then, and the heap when it has come to rest
	if (const int32 Hits = Pieces->TakeHits(); Hits > 0)
	{
		if (FPlatformTime::Seconds() - Clinked > 0.03)
		{
			Clinked = FPlatformTime::Seconds();
			int32 Which = FMath::RandRange(1, NumBrass - 1);
			Which += Which >= LastBrass;   // never the same one twice
			LastBrass = Which;
			if (UAudioComponent* Clink = Sound(*FString::Printf(TEXT("Brass_%d"), Which), (bGain || Prize.Brass > 0 ? 0.6f : 0.95f) * FMath::FRandRange(0.7f, 1.f))) Clink->SetPitchMultiplier(FMath::FRandRange(0.94f, 1.08f));
		}
		if (Landings / 6 != (Landings + Hits) / 6) Sound(*FString::Printf(TEXT("Handful_%d"), 1 + (Landings / 6) % 3), bGain ? 0.4f : 0.6f);
		Landings += Hits;
	}
	if (!Waiting.IsEmpty() && !bBuying && FPlatformTime::Seconds() > AskAt)
	{
		AskAt = FPlatformTime::Seconds() + 2.;
		if (AskAt - AskedSince > 600.) Waiting.Reset();   // the server keeps looking by itself
		else
		{
			bBuying = true;
			Mine->AskOrder(Waiting, [Here = TWeakObjectPtr<UPacksPage>(this)](const FString& State)
			{
				if (!Here.IsValid()) return;
				Here->bBuying = false;
				if (Here->Waiting.IsEmpty() || State.IsEmpty() || State == TEXT("open")) return;
				Here->Waiting.Reset();
				if (State == TEXT("paid")) { Here->bShop = false; Here->Flight = 0.f; Here->bGain = true; Here->bLanded = false; Here->Before = FMath::Max(Here->Brass, 0.f); return; }
				Here->Note = TEXT("Nothing was paid");
				Here->NoteAt = FPlatformTime::Seconds();
			});
		}
	}
	if (Packs.DayEnds > 0. && FPlatformTime::Seconds() > Packs.DayEnds + 2. && FPlatformTime::Seconds() > NextLook)   // a new day, new tasks
	{
		NextLook = FPlatformTime::Seconds() + 30.;
		Mine->Refresh();
	}

	FLinearColor Tone = HudColor::Amber;
	float Power = bCan ? 1.1f + 0.5f * FMath::Sin(FPlatformTime::Seconds() * 1.7) : 0.12f, Halo = bCan ? 0.35f : 0.f, Rays = 0.f;
	if (Step == EStep::Shut && !bGain) { Power += 7.f * Gleam * Gleam; Halo += 1.1f * Gleam * Gleam; }
	float Strain = 0.f, Closer = 0.f, Fog = 0.f;
	switch (Step)
	{
	case EStep::Shut:
	{
		const int32 Was = Case->GetLoose();
		if (!bCan) bAuto = false;
		const bool bHeld = bDown || bAuto;
		Charge = bHeld && bCan && Since > 0.15f ? FMath::Min(1.f, Charge + Dt / HoldFor) : FMath::Max(0.f, Charge - Dt / 0.4f);
		Tone = FMath::Lerp(HudColor::Amber, FLinearColor(1.f, 0.93f, 0.82f), Charge);
		Power += 3.4f * Charge * Charge;
		Halo += Charge;
		Case->Press(Charge);
		Sparks->Wait(bCan, bHeld && bCan ? Charge : 0.f);
		if (Was != Case->GetLoose())
		{
			Stage->Shake(0.5f);
			if (Case->GetLoose() > Was) Sparks->Latch(Case->GetLoose() == 1 ? -1.f : 1.f);
			if (Case->GetLoose() > Was) Sound(Case->GetLoose() == 1 ? TEXT("Latch_1") : TEXT("Latch_2"));
		}
		// The hum climbs along with the hand and dies away when it lets go
		if (bHeld && bCan && Charge > 0.f && !Humming) { Humming = Sound(TEXT("Hold")); Hush(true); }
		else if (Humming && !bHeld) { Humming->FadeOut(0.25f, 0.f); Humming = nullptr; Hush(false); }
		if (Charge >= 1.f)
		{
			bAnswered = bGot = bWorn = bAuto = false;
			Go(EStep::Asking);
			Mine->OpenPack(Chosen()->Id, GunSetup::All()[GunPick].Key, [Here = TWeakObjectPtr<UPacksPage>(this)](const FPrize* What)
			{
				if (!Here.IsValid()) return;
				Here->bAnswered = true;
				Here->bGot = What != nullptr;
				if (What) Here->Prize = *What;
			});
		}
		break;
	}
	case EStep::Asking:
		Tone = FLinearColor(1.f, 0.93f, 0.82f);
		Power = 4.5f;
		Halo = 1.35f;
		if (!bAnswered || Since < 0.3f) break;
		if (bGot)
		{
			Rung = -1;
			Go(EStep::Climbing);
			// The whole climb is time to get it ready. Without that the picture stood still for half a second just when it appears
			if (Prize.Brass <= 0) Stage->Ready(GunSetup::ClassOf(Prize.Gun), UGunSetups::Get(this)->On(Prize.Gun), *Prize.Id);
			break;
		}
		Note = TEXT("No connection. Your pack is safe");
		NoteAt = FPlatformTime::Seconds();
		bDown = false;
		if (Humming) Humming->FadeOut(0.3f, 0.f);
		Humming = nullptr;
		Hush(false);
		Go(EStep::Shut);
		break;
	case EStep::Climbing:
	{
		// The light goes up through the colours and stops at what it is
		int32 Now = 0;
		while (Now < FMath::Clamp(Prize.Rarity, 0, 4) && Since >= RungAt[Now + 1]) ++Now;
		if (Now > Rung)
		{
			if (Humming) Humming->FadeOut(0.35f, 0.f);
			Humming = nullptr;
			Rung = Now;
			bBreath = bWaits = false;
			Beaten = 0;
			Case->Kick();
			Stage->Shake(0.5f + 0.35f * Rung);
			Sparks->Wait(false, 0.f);
			Sparks->Rung(Rung);
			Sound(*FString::Printf(TEXT("Rung_%d"), Rung));
		}
		Tone = HudColor::Rarity(Rung);
		Power = 2.2f + 0.9f * Rung;
		Halo = 1.4f + 0.5f * Rung;
		Rays = 0.25f * Rung;
		// It holds its breath: the light sinks into the case, nothing moves, and then
		const int32 Rare = FMath::Clamp(Prize.Rarity, 0, 4);
		if (Rung == Rare && WaitFor[Rare] > 0.f)
		{
			const float In_ = Since - RungAt[Rare], Up = FMath::Clamp((In_ - WaitFrom) / (ShownFor(Rare) - WaitFrom), 0.f, 1.f);
			if (In_ > WaitFrom && !bWaits && !bBreath) { bWaits = true; Humming = Sound(*FString::Printf(TEXT("Wait_%d"), Rare)); }
			float Thump = 0.f;
			for (int32 i = 0; i < Beats[Rare].Num(); ++i) if (In_ >= Beats[Rare][i])
			{
				Thump = FMath::Exp(-(In_ - Beats[Rare][i]) * 7.f);
				if (i < Beaten) continue;
				Beaten = i + 1;
				if (bBreath) continue;
				Case->Kick();
				Sparks->Beat(Rare, float(i + 1) / Beats[Rare].Num());
				if (Rare == 4 && Shapes) Shapes->Next(FMath::Min(0.30f, 0.42f * ((Beats[Rare].IsValidIndex(i + 1) ? Beats[Rare][i + 1] : ShownFor(Rare)) - Beats[Rare][i])));
				Stage->Shake(0.35f + 0.9f * Up);
			}
			if (bWaits && !bBreath) Sparks->Wait(true, 0.35f + 1.05f * Up, Rare);   // the light goes back into the case, faster and faster
			// First it goes darker, then every beat lets out more of it
			const float In = FMath::SmoothStep(0.f, 0.25f, In_ - WaitFrom);
			Strain = Up;
			Closer = 0.85f * FMath::SmoothStep(0.f, 1.f, Up) + 0.10f * Thump * Up;
			Power = Power * FMath::Lerp(1.f, 0.45f + 1.0f * Up * Up, In) + (2.5f + 7.5f * Up) * Thump;
			Halo = Halo * FMath::Lerp(1.f, 0.38f + 0.75f * Up * Up, In) + (0.5f + 1.9f * Up) * Thump;
			Rays = Rays * FMath::Lerp(1.f, 0.30f + 1.3f * Up * Up, In) + (0.35f + 1.0f * Up) * Thump;
			if (Rare == 4)
			{
				// Now it is sure: the red falters like a lamp that is about to go, then it stands behind the case, and the shadows come
				const float Falter = 1.f - FMath::SmoothStep(0.92f, 1.28f, In_), Lamp = FMath::Square(FMath::Clamp(0.55f + 1.5f * FMath::PerlinNoise1D(In_ * 13.f + 3.7f), 0.f, 1.f));
				const float Lit = FMath::Lerp(1.f, 0.12f + 1.25f * Lamp, Falter * In);
				Power *= Lit;
				Halo *= Lit;
				Rays *= Lit * (1.f - 0.55f * In);
				Fog = In * Lit * (0.10f + 0.11f * Up + (0.05f + 0.06f * Up) * Thump);
				Closer *= 0.35f;
			}
		}
		const float Last = RungAt[Rare] + ShownFor(Prize.Rarity) + BreathFor, In = FMath::Clamp((Since - (Last - BreathFor)) / (BreathFor * 0.8f), 0.f, 1.f);
		if (In > 0.f && !bBreath)
		{
			bBreath = true;
			if (Humming) Humming->FadeOut(0.12f, 0.f);
			Humming = nullptr;
			Sound(TEXT("Breath"));
			if (Shapes) Shapes->Off(0.16f);
		}
		Sparks->Breathe(In > 0.f);
		if (In > 0.f && WaitFor[Rare] > 0.f) { Closer = 0.85f + 0.15f * In; Strain = 1.f - In; }
		if (Rung == 4)
		{
			// A dark red that stays red: at full strength the slit of the case burnt out to pink and white
			Tone = DeepRed;
			Power *= 0.42f;
			Halo *= 0.62f;
			Rays *= 0.8f;
		}
		const float Out = 1.f - FMath::SmoothStep(0.f, 1.f, In);
		Power *= 0.06f + 0.94f * Out;
		Halo *= 0.10f + 0.90f * Out;
		Rays *= Out;
		Fog *= Out;
		if (Since > Last)
		{
			Sound(*FString::Printf(TEXT("Open_%d"), FMath::Clamp(Prize.Rarity, 0, 4)));
			Case->Burst();
			Stage->Shake(1.6f + 0.6f * Prize.Rarity);
			Sparks->Burst(Prize.Rarity);
			Go(EStep::Bursting);
		}
		break;
	}
	case EStep::Bursting:
		Tone = Prize.Rarity > 3 ? DeepRed : HudColor::Rarity(Prize.Rarity);
		Power = Prize.Rarity > 3 ? 7.f : 16.f;
		Halo = Prize.Rarity > 3 ? 0.8f : 4.f;
		Rays = 1.6f;
		Flash = FMath::Clamp(Since / FlashAt, 0.f, 1.f);
		if (Since < FlashAt) break;
		if (Prize.Brass > 0)
		{
			const FVector2D Size = GetCachedGeometry().GetLocalSize();
			Pieces->Back(Prize.Brass, Stage->PointAt(SignAt, Size.X / FMath::Max(Size.Y, 1.)));
			Landings = 0;
			Sound(TEXT("Handful_2"));
		}
		else
		{
			Stage->Place(FVector2f(0.f, -0.02f), 0.46f, 0.19f);   // it rises out of the case, and a pistol's grip stays clear of the words below
			Stage->Present(GunSetup::ClassOf(Prize.Gun), UGunSetups::Get(this)->On(Prize.Gun), *Prize.Id);
		}
		Case->Drop();
		Sparks->Rest(FMath::Clamp(Prize.Rarity, 0, 4));
		Go(EStep::Shown);
		break;
	case EStep::Shown:
	{
		const float Much = Prize.Rarity > 3 ? 0.30f : 0.22f + 0.10f * Prize.Rarity;   // red fills a room sooner than gold
		Tone = Prize.Rarity > 3 ? DeepRed : HudColor::Rarity(Prize.Rarity);
		Power = 5.f;
		Halo = Much + (Prize.Rarity > 3 ? 0.7f : 1.3f) * FMath::Exp(-Since * 1.6f);
		Rays = Much + 2.2f * FMath::Exp(-Since * 1.6f);
		Flash = FMath::Max(0.f, Flash - Dt / 0.55f);
		if (Since > (Prize.Brass > 0 ? 2.5f : 5.f)) Hush(false);
		if (Prize.Brass > 0 && Pieces->GetThere() > 0.f) Gleam = FMath::Max(Gleam, 0.8f);
		break;
	}
	}
	if (Step != EStep::Shown && Step != EStep::Bursting) Flash = FMath::Max(0.f, Flash - Dt / 0.3f);
	Case->Strain(Strain);
	Stage->Push(Closer);
	// The strip of light in the case adds white to a strong colour. The dark red has to stay dark: it still beats, but never past a deep red
	const bool bDark = Step == EStep::Climbing && Rung == 4 || (Step == EStep::Bursting || Step == EStep::Shown) && Prize.Rarity > 3;
	Case->Glow(bDark ? FLinearColor(0.62f, 0.003f, 0.010f) : Tone, bDark ? 0.42f * (1.f - FMath::Exp(-Power / 3.2f)) : Power);
	Sparks->Light(Tone, Power);
	Case->GetWall()->SetScalarParameterValue(TEXT("Power"), Halo);
	Case->GetWall()->SetScalarParameterValue(TEXT("Rays"), Rays);
	Case->GetWall()->SetScalarParameterValue(TEXT("Fog"), Fog);
	Stage->Rim(Tone, Step == EStep::Shown ? 0.55f + 1.2f * FMath::Exp(-Since * 1.5f) : FMath::Clamp(Charge, 0.f, 1.f) * 0.8f);
	if (Step != EStep::Shown) Stage->Place(FVector2f(0.f, 0.035f), 0.46f);
	if (!Stick.IsZero() && Step == EStep::Shown) Stage->Turn(FVector2f(-Stick.X, -Stick.Y) * (90.f + 130.f * Stick.Size()) * Dt);
	if (Pull != 0.f && Step == EStep::Shown) Stage->Zoom(Pull * Dt * 7.f, 1.f, Nearest);
	Away = FMath::FInterpTo(Away, Step == EStep::Shown ? FMath::Clamp((Stage->GetNear() - 1.f) / 0.45f, 0.f, 1.f) : 0.f, Dt, 7.f);
	Side = FMath::FInterpTo(Side, bShop ? 0.f : Step == EStep::Shut ? FMath::Max(0.f, 1.f - Charge * 2.2f) : 0.f, Dt, 9.f);
	GunAt = FMath::Fmod(GunAt + GunFar(GunPick) * (1.f - FMath::Exp(-Dt * 11.f)) + GunSetup::All().Num(), float(GunSetup::All().Num()));
	GunsOut = FMath::FInterpTo(GunsOut, bBuying || Flight >= 0.f && !bGain || Case->IsOpen() || Charge > 0.f ? 1.f : 0.f, Dt, 10.f);
	Gleam = FMath::Max(0.f, Gleam - Dt / 1.0f);
	if (bShop && Pick != PickHeard && PickHeard != INDEX_NONE) Sound(*FString::Printf(TEXT("Gun_%d"), FMath::RandRange(1, 3)), 0.8f);
	PickHeard = bShop ? Pick : INDEX_NONE;
	if (Pick != Armed) Armed = INDEX_NONE;
	Again = FMath::FInterpTo(Again, Armed != INDEX_NONE ? 1.f : 0.f, Dt, 12.f);
	ShopIn = FMath::FInterpTo(ShopIn, bShop ? 1.f : 0.f, Dt, 11.f);
	{
		TArray<FVector> Places;
		const FVector2f Screen(GetCachedGeometry().GetLocalSize());
		for (int32 i = 0; i < FMath::Min(4, Packs.Shop.Num()) && Screen.Y > 1.f; ++i)
			Places.Add(Stage->PointAt((Spot(Screen, FVector2f(960.f + (i - (FMath::Min(4, Packs.Shop.Num()) - 1) * 0.5f) * CardStep, CardsAt - 88.f))) / Screen, Screen.X / Screen.Y, -12.));
		Pieces->Shop(bShop, Places, Pick);
		Case->StepAside(bShop);
	}
	const bool bBack = Prize.Brass > 0 && (Step == EStep::Climbing || Step == EStep::Bursting || Step == EStep::Shown);
	Purse = FMath::FInterpTo(Purse, bBack && Step == EStep::Shown ? 1.f : 0.f, Dt, 7.f);
	// The server has paid already. On the screen it goes up as the pieces arrive
	if (bBack && (Step != EStep::Shown || Pieces->IsBusy())) Brass = Packs.Coins - Prize.Brass * (1.f - (Step == EStep::Shown ? Pieces->GetThere() : 0.f));
	else if (Flight >= 0.f) Brass = FMath::Lerp(Before, float(Packs.Coins), bGain ? Pieces->GetThere() : Pieces->GetGone());   // it goes and comes with the pieces
	else Brass = Brass < 0.f && Packs.Coins >= 0 ? Packs.Coins : FMath::Abs(Packs.Coins - Brass) < 0.6f ? Packs.Coins : FMath::FInterpTo(Brass, float(Packs.Coins), Dt, 6.f);
	for (int32 i = 0; i < ButtonAll; ++i) ButtonLit[i] = FMath::FInterpTo(ButtonLit[i], (!bPad && Over == i) || (i >= ButtonOffers && i < ButtonGuns && bShop && Pick == i - ButtonOffers) ? 1.f : 0.f, Dt, 14.f);
}

// ---------------------------------------------------------------- the picture

namespace PacksPage
{
	/** A plate with cut corners: dark glass, a fine edge */
	void Frame(const FHudPaint& P, int32 L, const FVector2f& Mid, const FVector2f& Half, float Cut, const FLinearColor& Top, const FLinearColor& Low, const FLinearColor& Edge, float Width)
	{
		const TArray<FVector2f> At = { Mid + FVector2f(-Half.X + Cut, -Half.Y), Mid + FVector2f(Half.X, -Half.Y), Mid + FVector2f(Half.X, Half.Y - Cut), Mid + FVector2f(Half.X - Cut, Half.Y), Mid + FVector2f(-Half.X, Half.Y), Mid + FVector2f(-Half.X, -Half.Y + Cut) };
		TArray<FLinearColor> Tones;
		for (const FVector2f& Each : At) Tones.Add(FMath::Lerp(Top, Low, (Each.Y - Mid.Y + Half.Y) / (2.f * Half.Y)));
		P.Mesh(L, At, Tones, { 0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 5 });
		TArray<FVector2f> Round = At;
		Round.Add(At[0]);
		P.Line(L + 1, Round, Edge, Width);
	}
	FString Price(const FOffer& What)
	{
		const FString Number = FString::Printf(TEXT("%d.%02d"), What.Cents / 100, What.Cents % 100);
		return What.Currency == TEXT("USD") ? TEXT("$") + Number : Number + TEXT(" ") + What.Currency;
	}
}

void UPacksPage::Opener(const FHudPaint& P, int32 L, const FVector2f& S, float F, bool bCan) const
{
	using namespace PacksPage;
	using namespace HudColor;
	const float Lit = bCan ? ButtonLit[ButtonOpen] : 0.f, Breath = bCan ? 0.5f + 0.5f * FMath::Sin(FPlatformTime::Seconds() * 2.2) : 0.f;
	const FVector2f Mid = Spot(S, OpenAt), Half = PlateSize * 0.5f * F;
	Frame(P, L, Mid, Half, 11.f * F, With(FMath::Lerp(FLinearColor(0.020f, 0.017f, 0.013f), FLinearColor(0.62f, 0.33f, 0.075f), bCan ? 0.62f + 0.12f * Breath + 0.26f * Lit : 0.f), 0.90f), With(bCan ? FLinearColor(0.16f, 0.075f, 0.014f) : FLinearColor(0.006f, 0.005f, 0.004f), 0.90f), With(Amber, bCan ? 0.75f + 0.25f * Lit : 0.12f), 1.2f * F);
	P.Text(L + 2, Mid, TEXT("OPEN CRATE"), Face(TEXT("BoldCondensed"), 19.f * F, 110), With(White, bCan ? 1.f : 0.30f), 0.5f, 0.5f);
}

void UPacksPage::Plate(const FHudPaint& P, int32 L, const FVector2f& S, float F) const
{
	using namespace PacksPage;
	using namespace HudColor;
	const FPacks& Packs = Levels()->GetPacks();
	const FCrate& What = *Chosen();
	if (What.Unseen < 1) return;
	const bool bCan = Packs.CanBuy(What);
	const float Lit = bCan ? ButtonLit[ButtonBuy] : 0.f;
	const int32 Count_ = bBuying || Flight >= 0.f ? Sold : Many;   // until the brass has landed
	const FVector2f Mid = Spot(S, PlateAt), Half = PlateSize * 0.5f * F;
	const FLinearColor Warm(0.115f, 0.070f, 0.024f);
	Frame(P, L, Mid, Half, 11.f * F, With(FMath::Lerp(FLinearColor(0.020f, 0.017f, 0.013f), Warm, 0.35f + 0.65f * Lit), 0.88f), With(FLinearColor(0.006f, 0.005f, 0.004f), 0.88f), With(Amber, bCan ? 0.42f + 0.58f * Lit : 0.16f), 1.2f * F);
	if (Lit > 0.01f)   // a light that runs over it now and then
	{
		const float Run = FMath::Frac(FPlatformTime::Seconds() / 1.7f) * 1.7f, Wide = 60.f * F, X = Mid.X - Half.X + (2.f * Half.X - Wide) * FMath::Clamp(Run / 0.8f, 0.f, 1.f);
		if (Run < 0.8f) P.Fade(L + 1, FVector2f(X, Mid.Y - Half.Y + 1.f), FVector2f(Wide, 2.f * Half.Y - 2.f), With(FLinearColor(1.f, 0.86f, 0.60f), 0.16f * Lit * FMath::Sin(Run / 0.8f * UE_PI)), { 0.f, 1.f, 0.f });
	}
	const float Coin = 44.f * F, Dim = bCan ? 1.f : 0.45f;
	P.Box(L + 2, Mid + FVector2f(-Half.X + 9.f * F, -Coin * 0.5f), FVector2f(Coin), With(FLinearColor::White, Dim), &Levels()->BrassSign());
	P.Text(L + 2, Mid + FVector2f(-Half.X + 61.f * F, 0.f), FText::AsNumber(What.Price * (bCan ? Count_ : 1)).ToString(), Face(TEXT("BoldCondensed"), 24.f * F, 30), With(White, bCan ? 1.f : 0.5f), 0.f, 0.5f);
	P.Text(L + 2, Mid + FVector2f(Half.X - 20.f * F, 0.f), bCan ? FString(TEXT("BUY")) : FString::Printf(TEXT("%s MORE"), *FText::AsNumber(What.Price - Packs.Coins).ToString()), Face(TEXT("BoldCondensed"), 15.f * F, 110), bCan ? FMath::Lerp(Amber, FLinearColor(1.f, 0.90f, 0.70f), Lit) : With(Soft, 0.6f), 1.f, 0.5f);
	// Less and more of them, as long as the brass is there
	const int32 Most = FMath::Max(Packs.MostOf(What), Count_);
	if (Most > 1) P.Text(L + 2, Spot(S, CountMid), FString::Printf(TEXT("\u00D7%d"), Count_), Face(TEXT("BoldCondensed"), (19.f + 5.f * Beat * Beat) * F, 40), FMath::Lerp(White, Amber, FMath::Max(Beat, Count_ > 1 ? 0.55f : 0.f)), 0.5f, 0.5f);
	if (Most > 1) for (const float Way : { -1.f, 1.f })
	{
		const bool bMay = Way < 0.f ? Count_ > 1 : Count_ < Most;
		const float Near = bMay ? ButtonLit[Way < 0.f ? ButtonLess : ButtonMore] : 0.f, D = (7.f + 1.f * Near) * F;
		const FVector2f At = Spot(S, CountMid + FVector2f(Way * CountAt, 0.f));
		const FLinearColor C = FMath::Lerp(With(White, bMay ? 0.62f : 0.16f), Amber, Near);
		P.Box(L + 2, At - FVector2f(D, 1.f * F), FVector2f(2.f * D, 2.f * F), C);
		if (Way > 0.f) P.Box(L + 2, At - FVector2f(1.f * F, D), FVector2f(2.f * F, 2.f * D), C);
	}
	if (!bCan) P.Box(L + 2, Mid + FVector2f(-Half.X, Half.Y - 2.f * F), FVector2f(2.f * Half.X * FMath::Clamp(float(Packs.Coins) / FMath::Max(1, What.Price), 0.f, 1.f) - 11.f * F * (Packs.Coins > What.Price * 0.95f), 2.f * F), With(Amber, 0.8f));   // how much of it is saved
}

void UPacksPage::Guns(const FHudPaint& P, int32 L, const FVector2f& S, float F) const
{
	using namespace PacksPage;
	using namespace HudColor;
	if (Chosen() == nullptr || !Chosen()->bPick) return;
	const TArrayView<const FGunOnPage> All = GunSetup::All();
	const FVector2f Head = Spot(S, FVector2f(960.f, 184.f));
	const FString Name = All.IsValidIndex(GunPick) ? LevelGuns::Label(All[GunPick].Key).ToUpper() : FString();
	const FSlateFontInfo Small = Face(TEXT("Regular"), 11.f * F, 60), Big = Face(TEXT("BoldCondensed"), 22.f * F, 80);
	const float A = P.Measure(TEXT("FOR THE"), Small).X, B = P.Measure(Name, Big).X, X = Head.X - (A + B + 10.f * F) * 0.5f;
	P.Text(L, FVector2f(X, Head.Y + 1.f * F), TEXT("FOR THE"), Small, With(Soft, 0.8f), 0.f, 0.5f);
	P.Text(L, FVector2f(X + A + 10.f * F, Head.Y), Name, Big, White, 0.f, 0.5f);
	const float There = FMath::Square(1.f - GunsOut);
	if (There < 0.01f) return;
	for (int32 i = 0; i < All.Num() && GunIcons.IsValidIndex(i); ++i)
	{
		const float Way = GunFar(i), Far = FMath::Abs(Way);
		const UTexture2D* Picture = Cast<UTexture2D>(GunIcons[i].GetResourceObject());   // asked now: right after loading its size may not be known yet
		const FVector2f Full = Picture ? FVector2f(Picture->GetSizeX(), Picture->GetSizeY()) : FVector2f::ZeroVector;
		if (Far > 2.9f || Full.X < 1.f || Full.Y < 1.f) continue;
		const int32 Button = ButtonGuns + 2 + FMath::RoundToInt(Way);
		const float Lit = FMath::Abs(Way - FMath::RoundToInt(Way)) < 0.2f && Button >= ButtonGuns && Button < ButtonAll ? ButtonLit[Button] : 0.f;
		const float Large = Far < 1.f ? FMath::Lerp(1.f, 0.50f, Far) : FMath::Lerp(0.50f, 0.34f, FMath::Min(Far - 1.f, 1.f));
		const float Seen = Far < 1.f ? FMath::Lerp(1.f, 0.46f, Far) : Far < 2.f ? FMath::Lerp(0.46f, 0.18f, Far - 1.f) : 0.18f * FMath::Max(0.f, 1.f - (Far - 2.f) / 0.9f);
		const FVector2f Mid = Spot(S, FVector2f(960.f + FMath::Sign(Way) * (GunNear * FMath::Min(Far, 1.f) + GunNext * FMath::Max(Far - 1.f, 0.f)), GunsAt));
		const float Fit = FMath::Min(330.f / Full.X, 128.f / Full.Y) * F * Large * (1.f + 0.05f * Lit);
		P.Box(L, Mid - Full * Fit * 0.5f, Full * Fit, With(White, There * FMath::Min(1.f, Seen + 0.35f * Lit) * (HasGun(i) ? 1.f : 0.3f)), &GunIcons[i]);
	}
}

void UPacksPage::Shop(const FHudPaint& Under, int32 L, const FVector2f& S, float F) const
{
	using namespace PacksPage;
	using namespace HudColor;
	if (ShopIn < 0.01f) return;
	FHudPaint P = Under;
	const TArray<FOffer>& All = Levels()->GetPacks().Shop;
	P.Alpha = ShopIn;
	const float Rise = (1.f - ShopIn) * 26.f * F;
	const FVector2f Head = Spot(S, FVector2f(960.f, 262.f)) + FVector2f(0.f, Rise);
	P.Text(L + 2, Head, TEXT("BRASS"), Face(TEXT("BoldCondensed"), 38.f * F, 160), White, 0.5f, 0.5f);
	P.Box(L + 2, Head + FVector2f(-22.f, 34.f) * F, FVector2f(44.f, 2.f) * F, Amber);
	const bool bWait = !Waiting.IsEmpty();
	const bool bNote = FPlatformTime::Seconds() - NoteAt < 6. && !Note.IsEmpty();
	for (int32 i = 0; i < FMath::Min(4, All.Num()); ++i)
	{
		FVector2f Mid, Half;
		Mid = Spot(S, FVector2f(960.f + (i - (FMath::Min(4, All.Num()) - 1) * 0.5f) * CardStep, CardsAt)) + FVector2f(0.f, Rise * (1.f + 0.35f * i));
		Half = CardSize * 0.5f * F;
		const float Lit = ButtonLit[ButtonOffers + i];
		P.Alpha = ShopIn * (bWait && Pick != i ? 0.30f : 1.f);
		Mid.Y -= 7.f * F * Lit;
		Frame(P, L + 1, Mid, Half, 18.f * F, With(FMath::Lerp(FLinearColor(0.10f, 0.09f, 0.08f), FLinearColor(0.30f, 0.20f, 0.09f), Lit), 0.05f + 0.09f * Lit), With(FLinearColor(0.002f, 0.0018f, 0.0015f), 0.55f), With(Amber, 0.20f + 0.80f * Lit), 1.2f * F);
		const FString Figure = FText::AsNumber(All[i].Brass).ToString();
		P.Text(L + 4, Mid + FVector2f(0.f, 62.f * F), Figure, Face(TEXT("BoldCondensed"), 40.f * F, 30), White, 0.5f, 0.5f);
		P.Text(L + 4, Mid + FVector2f(0.f, 98.f * F), TEXT("BRASS"), Face(TEXT("BoldCondensed"), 12.f * F, 260), Amber, 0.5f, 0.5f);
		P.Text(L + 4, Mid + FVector2f(0.f, (148.f - 11.f * (Pick == i ? Again : 0.f)) * F), Price(All[i]), Face(TEXT("Regular"), 18.f * F, 30), FMath::Lerp(With(Soft, 0.8f), White, Lit), 0.5f, 0.5f);
		if (Pick == i && Again > 0.01f) P.Text(L + 4, Mid + FVector2f(0.f, 164.f * F), TEXT("PRESS AGAIN TO BUY"), Face(TEXT("BoldCondensed"), 12.f * F, 140), With(Amber, Again), 0.5f, 0.5f);
	}
	P.Alpha = ShopIn;
	if (bNote || bWait) P.Text(L + 4, Spot(S, FVector2f(960.f, 826.f)), bNote ? Note : FString(TEXT("Steam asks you in its own window")), Face(TEXT("Regular"), 13.f * F, 20), bNote ? Amber : With(Soft, 0.7f + 0.3f * FMath::Sin(FPlatformTime::Seconds() * 3.)), 0.5f, 0.5f);
	P.Text(L + 4, Spot(S, FVector2f(960.f, 1040.f)), bPad ? TEXT("LEFT RIGHT  choose      CROSS / A twice  buy      CIRCLE / B  back") : TEXT("PRESS TWICE  buy      ESC  back"), Face(TEXT("Regular"), 10.f * F, 60), With(White, 0.36f), 0.5f, 0.5f);
}

int32 UPacksPage::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	using namespace PacksPage;
	using namespace HudColor;
	const int32 L = Super::NativePaint(Args, Geometry, Culling, Out, Layer, Style, bEnabled) + 1;
	const FVector2f S(Geometry.GetLocalSize());
	const float F = Scale(S);
	const double Time = FPlatformTime::Seconds();
	FHudPaint P(Geometry, Out, Face(TEXT("BoldCondensed"), 20.f, 60));
	if (Stage)
	{
		ULevelSubsystem* Mine = Levels();
		const FPacks& Packs = Mine->GetPacks();
		const float X0 = Left * F, X1 = S.X - Left * F;
		const FLinearColor Glow = Step == EStep::Shut || Step == EStep::Asking ? Amber : HudColor::Rarity(FMath::Max(0, Step == EStep::Climbing ? Rung : Prize.Rarity));

		// Everything around it goes away once it begins
		P.Alpha = 1.f;
		const float Top = Spot(S, FVector2f(0.f, 184.f)).Y;
		P.Alpha = Side;
		P.Text(L + 3, FVector2f(X0, Top), TEXT("PACKS"), Face(TEXT("BoldCondensed"), 30.f * F, 60), White, 0.f, 0.5f);
		P.Box(L + 3, FVector2f(X0, Top + 36.f * F), FVector2f(44.f, 2.f) * F, Amber);
		// The brass, across from it
		P.Alpha = FMath::Max(Side, Purse);
		const float Lean = 1.f + 0.10f * (bGain || Purse > 0.5f ? Gleam : 0.f) + 0.06f * ButtonLit[ButtonShop];
		const FString Figure = FText::AsNumber(FMath::RoundToInt(Brass < 0.f && Packs.Coins >= 0 ? 0.f : Brass)).ToString();
		const FVector2f Sign(X1 - P.Text(L + 3, FVector2f(X1, Top), Figure, Face(TEXT("BoldCondensed"), 32.f * F, 30), FMath::Lerp(White, Amber, FMath::Clamp(Gleam, 0.f, 1.f)), 1.f, 0.5f).X - 32.f * F, Top);
		P.Box(L + 3, Sign - FVector2f(25.f * F * Lean), FVector2f(50.f * F * Lean), FLinearColor::White, &Mine->BrassSign());
		SignAt = Sign / S;
		P.Alpha = Side;
		if (Mine->IsOnline() && Packs.Shop.Num())
		{
			const FVector2f Mid(0.f, Spot(S, FVector2f(0.f, 238.f)).Y);
			const float Lit = ButtonLit[ButtonShop], Wide = P.Text(L + 3, FVector2f(X1, Mid.Y), TEXT("GET BRASS"), Face(TEXT("BoldCondensed"), 14.f * F, 90), FMath::Lerp(With(Soft, 0.75f), White, Lit), 1.f, 0.5f).X;
			P.Box(L + 3, FVector2f(X1 - Wide * FMath::Lerp(0.3f, 1.f, Lit), Mid.Y + 16.f * F), FVector2f(Wide * FMath::Lerp(0.3f, 1.f, Lit), 2.f * F), With(Amber, 0.45f + 0.55f * Lit));
		}
		if (Packs.Tasks.Num())
		{
			float Y = Top + 112.f * F;
			const float Wide = 300.f * F;
			P.Text(L + 3, FVector2f(X0, Y), TEXT("TODAY"), Face(TEXT("Regular"), 10.f * F, 160), With(Soft, 0.75f), 0.f, 0.5f);
			const int32 Minutes = FMath::Max(0, FMath::FloorToInt((Packs.DayEnds - Time) / 60.));
			P.Text(L + 3, FVector2f(X0 + Wide, Y), Minutes >= 60 ? FString::Printf(TEXT("%d h %d min left"), Minutes / 60, Minutes % 60) : FString::Printf(TEXT("%d min left"), Minutes), Face(TEXT("Regular"), 10.f * F, 30), Muted, 1.f, 0.5f);
			Y += 32.f * F;
			P.Text(L + 3, FVector2f(X0, Y), Packs.Theme.ToUpper(), Face(TEXT("BoldCondensed"), 22.f * F, 60), Amber, 0.f, 0.5f);
			Y += 25.f * F;
			Y += 24.f * F;
			int32 Ready = 0, Today = 0;
			for (const FDayTask& Each : Packs.Tasks)
			{
				const bool bDone = Each.Done + 1e-3 >= Each.Need;
				Ready += bDone;
				Today += Each.Coins;
				P.Text(L + 3, FVector2f(X0, Y), Each.Name, Face(TEXT("Regular"), 13.f * F, 20), bDone ? Amber : White, 0.f, 0.5f);
				const FSlateFontInfo Fine = Face(TEXT("Regular"), 10.f * F, 30);
				P.Text(L + 3, FVector2f(X0, Y + 31.f * F), bDone ? FString(TEXT("Done")) : FString::Printf(TEXT("%s / %s"), *FText::AsNumber(FMath::FloorToInt(Each.Done)).ToString(), *FText::AsNumber(Each.Need).ToString()), Fine, bDone ? Amber : With(White, 0.55f), 0.f, 0.5f);
				float End = X0 + Wide;
				End -= P.Text(L + 3, FVector2f(End, Y + 31.f * F), FString::Printf(TEXT("+%s XP"), *FText::AsNumber(Each.Xp).ToString()), Fine, bDone ? Amber : With(White, 0.55f), 1.f, 0.5f).X + 14.f * F;
				End -= P.Text(L + 3, FVector2f(End, Y + 31.f * F), FString::Printf(TEXT("+%d"), Each.Coins), Fine, bDone ? Amber : With(White, 0.85f), 1.f, 0.5f).X + 21.f * F;
				P.Box(L + 3, FVector2f(End, Y + 22.f * F), FVector2f(18.f * F), With(FLinearColor::White, bDone ? 1.f : 0.85f), &Mine->BrassSign());
				P.Box(L + 3, FVector2f(X0, Y + 17.f * F), FVector2f(Wide, 2.f * F), With(White, 0.12f));
				P.Box(L + 4, FVector2f(X0, Y + 17.f * F), FVector2f(Wide * FMath::Clamp(float(Each.Done / FMath::Max(1, Each.Need)), 0.f, 1.f), 2.f * F), Amber);
				Y += 64.f * F;
			}
			P.Text(L + 3, FVector2f(X0, Y + 4.f * F), Ready == Packs.Tasks.Num() ? FString::Printf(TEXT("All %d brass earned today"), Today) : FString::Printf(TEXT("%d brass to earn today"), Today), Face(TEXT("Regular"), 11.f * F, 20), With(Soft, 0.85f), 0.f, 0.5f);
			// The days finished, on the way to a good one
			Y += 40.f * F;
			const int32 Sure = FMath::Max(1, Packs.DaysForSure), Had = Packs.Days % Sure == 0 && Ready == Packs.Tasks.Num() ? Sure : Packs.Days % Sure;
			for (int32 i = 0; i < Sure; ++i)
			{
				const float D = 7.f * F;
				P.Box(L + 3, FVector2f(X0 + i * 18.f * F, Y - D * 0.5f), FVector2f(D), i < Had ? Amber : With(White, 0.16f), FHudPaint::Disc());
			}
			P.Text(L + 3, FVector2f(X0 + Sure * 18.f * F + 8.f * F, Y), FString::Printf(TEXT("%d days: epic or better"), Sure), Face(TEXT("Regular"), 11.f * F, 20), With(Soft, 0.6f), 0.f, 0.5f);
		}
		const FCrate* Now = Chosen();
		if (Now)
		{
			Guns(P, L + 3, S, F);
			const TStaticArray<float, FCrate::Most>* Its = Now->bPick && GunSetup::All().IsValidIndex(GunPick) ? Now->Guns.Find(GunSetup::All()[GunPick].Key) : nullptr;
			const float* Odds = Its ? &(*Its)[0] : Now->Odds;
			const uint8* ItsFull = Now->bPick && GunSetup::All().IsValidIndex(GunPick) ? Now->GunsFull.Find(GunSetup::All()[GunPick].Key) : nullptr;
			const uint8 Full = Now->Back > 0 ? ItsFull ? *ItsFull : Now->Full : 0;
			float Y = Top + 112.f * F;
			const float Wide = 210.f * F, X = X1 - Wide;
			P.Text(L + 3, FVector2f(X, Y), TEXT("INSIDE"), Face(TEXT("Regular"), 10.f * F, 160), With(Soft, 0.75f), 0.f, 0.5f);
			P.Text(L + 3, FVector2f(X1, Y), Now->bPick ? TEXT("no duplicates") : TEXT("no duplicates"), Face(TEXT("Regular"), 10.f * F, 30), Muted, 1.f, 0.5f);
			Y += 40.f * F;
			for (int32 i = 0; i < Now->Kinds; ++i, Y += 34.f * F)
			{
				P.Box(L + 3, FVector2f(X, Y - 6.f * F), FVector2f(3.f, 12.f) * F, With(HudColor::Rarity(FMath::Min(i, 4)), Odds[i] > 0.f ? 1.f : 0.3f));
				P.Text(L + 3, FVector2f(X + 16.f * F, Y), i == 5 ? TEXT("GLOVES") : i == 4 ? TEXT("KNIFE") : Rarities[i], Face(TEXT("BoldCondensed"), 14.f * F, 80), With(White, Odds[i] > 0.f ? 1.f : 0.3f), 0.f, 0.5f);
				const float Edge = X1 - 12.f * F - P.Text(L + 3, FVector2f(X1, Y), Odds[i] > 0.f ? FString::Printf(TEXT("%g %%"), Odds[i]) : FString(TEXT("none")), Face(TEXT("Regular"), 12.f * F, 20), With(Soft, Odds[i] > 0.f ? 1.f : 0.4f), 1.f, 0.5f).X;
				if (i < 4 && Odds[i] > 0.f && Full & 1 << i)   // all of those are theirs: brass instead
				{
					const float End = Edge - P.Text(L + 3, FVector2f(Edge, Y), FString::Printf(TEXT("+%d"), Now->Back), Face(TEXT("Regular"), 10.f * F, 20), Amber, 1.f, 0.5f).X;
					P.Box(L + 3, FVector2f(End - 19.f * F, Y - 8.f * F), FVector2f(16.f * F), FLinearColor::White, &Mine->BrassSign());
				}
			}
			if (!(Full & 1 << 2)) P.Text(L + 3, FVector2f(X, Y + 8.f * F), Now->Until <= 1 ? FString(TEXT("Next one is epic or better")) : FString::Printf(TEXT("Epic or better within %d"), Now->Until), Face(TEXT("Regular"), 11.f * F, 20), With(Soft, 0.85f), 0.f, 0.5f);
			P.Text(L + 3, FVector2f(X, Y + 32.f * F), FString::Printf(TEXT("%d opened"), Packs.Opened), Face(TEXT("Regular"), 11.f * F, 20), With(Soft, 0.55f), 0.f, 0.5f);
		}

		// How many, and how it is opened
		if (Step == EStep::Shut || Step == EStep::Asking)
		{
			const bool bOnline = Mine->IsOnline(), bFlies = Flight >= 0.f && !bGain && !bLanded;
			const int32 Have = Now ? Now->Have - (bFlies ? Sold : 0) : Packs.Have;
			const bool bCan = bOnline && Have > 0;
			const FVector2f At = Spot(S, FVector2f(960.f, 818.f));
			P.Alpha = Side;
			// Which kind, with the other one to the side
			if (Now)
			{
				const FVector2f Name = Spot(S, FVector2f(960.f, NameAt));
				P.Text(L + 3, Name, Now->Name.ToUpper(), Face(TEXT("BoldCondensed"), 17.f * F, 240), Kind ? Amber : With(Soft, 0.9f), 0.5f, 0.5f);
				if (Packs.Crates.Num() > 1) for (int32 i = 0; i < 2; ++i)
				{
					const float Lit = ButtonLit[ButtonLeft + i], Way = i ? 1.f : -1.f, D = 7.f * F;
					const FVector2f Tip = Name + FVector2f(Way * (170.f + 5.f * Lit) * F, 0.f);
					P.Line(L + 3, { Tip + FVector2f(-Way * D * 0.5f, -D), Tip + FVector2f(Way * D * 0.5f, 0.f), Tip + FVector2f(-Way * D * 0.5f, D) }, FMath::Lerp(With(White, 0.45f), Amber, Lit), 2.f * F);
				}
			}
			if (!bFlies || Have > 0) P.Text(L + 3, At, Have == 1 ? FString(TEXT("1 PACK")) : Have > 0 ? FString::Printf(TEXT("%d PACKS"), Have) : FString(TEXT("NO PACK YET")), Face(TEXT("BoldCondensed"), (34.f + 5.f * (bGain ? 0.f : Gleam * Gleam)) * F, 90), Have > 0 ? FMath::Lerp(White, Amber, bGain ? 0.f : Gleam) : With(White, 0.55f), 0.5f, 0.5f);
			P.Alpha = Step == EStep::Asking ? 0.f : (1.f - ShopIn) * (1.f - FMath::Clamp((Charge - 0.8f) * 5.f, 0.f, 1.f));
			const FVector2f Low = At + FVector2f(0.f, 48.f) * F;
			const bool bNote = Time - NoteAt < 6. && !Note.IsEmpty() && !bShop;
			const FString Line = bNote ? Note : !bOnline ? FString(TEXT("No connection")) : bCan ? FString() : Now && Now->Unseen < 1 ? FString(TEXT("You own every camo in this crate")) : FString();
			P.Text(L + 3, Low, Line, Face(TEXT("Regular"), 12.f * F, 20), bNote ? With(Amber, 0.9f) : With(Soft, 0.8f), 0.5f, 0.5f);
			if (Charge > 0.f)
			{
				const float Half = 130.f * F;
				P.Box(L + 3, Low + FVector2f(-Half, 24.f * F), FVector2f(Half * 2.f, 2.f * F), With(White, 0.12f));
				P.Box(L + 4, Low + FVector2f(-Half * Charge, 24.f * F), FVector2f(Half * 2.f * Charge, 2.f * F), Amber);
			}
			if (bOnline && Now)
			{
				P.Alpha = Side * FMath::Clamp(1.f - Charge * 6.f, 0.f, 1.f) * (bBuying ? 0.55f : 1.f);
				Opener(P, L + 3, S, F, bCan && Flight < 0.f && (!Now->bPick || HasGun(GunPick)));
				Plate(P, L + 3, S, F);
			}
		}

		// What it was
		if (Step == EStep::Shown)
		{
			const FVector2f At = Spot(S, FVector2f(960.f, 838.f));
			const float A = Ease((Since - 0.60f) / 0.4f), B = Ease((Since - 0.75f) / 0.45f), C = Ease((Since - 1.15f) / 0.4f);
			P.Alpha = A * (1.f - Away);
			P.Text(L + 4, At + FVector2f(0.f, -52.f) * F, Rarities[FMath::Clamp(Prize.Rarity, 0, 4)], Face(TEXT("BoldCondensed"), 15.f * F, FMath::RoundToInt(FMath::Lerp(620.f, 260.f, A))), Prize.Rarity > 3 ? FMath::Lerp(Glow, FLinearColor(1.f, 0.62f, 0.60f, Glow.A), 0.55f) : Glow, 0.5f, 0.5f);
			P.Alpha = B * (1.f - Away);
			P.Text(L + 4, At + FVector2f(0.f, 10.f * (1.f - B)) * F, (Prize.Brass > 0 ? FString::Printf(TEXT("+%d BRASS"), Prize.Brass) : Prize.Name.ToUpper()), Face(TEXT("BoldCondensed"), (46.f + 14.f * (1.f - B)) * F, 90), White, 0.5f, 0.5f);
			P.Box(L + 4, At + FVector2f(-60.f * B, 40.f) * F, FVector2f(120.f * B, 2.f) * F, Glow);
			if (Prize.Brass > 0) P.Text(L + 4, At + FVector2f(0.f, 62.f) * F, FString::Printf(TEXT("YOU OWN EVERY %s CAMO"), Rarities[FMath::Clamp(Prize.Rarity, 0, 3)]), Face(TEXT("Regular"), 12.f * F, 130), Soft, 0.5f, 0.5f);
			else if (Prize.Gun != GunSetup::Knife) P.Text(L + 4, At + FVector2f(0.f, 62.f) * F, (Prize.Gun == GunSetup::Gloves ? TEXT("") : TEXT("FOR THE ")) + LevelGuns::Label(Prize.Gun), Face(TEXT("Regular"), 12.f * F, 130), Soft, 0.5f, 0.5f);
			for (int32 i = Prize.Brass > 0 ? 1 : 0; i < 2; ++i)
			{
				const FVector2f Mid = Spot(S, Prize.Brass > 0 ? FVector2f(960.f, Buttons[i].Y) : Buttons[i]) + FVector2f(0.f, 8.f * F * (1.f - C));
				const bool bOn = i == 0 && bWorn;
				P.Alpha = C;
				const FString Word = i == 0 ? FString(Prize.Gun == GunSetup::Knife ? (bWorn ? TEXT("IN YOUR HAND") : TEXT("CARRY IT")) : Prize.Gun == GunSetup::Gloves ? (bWorn ? TEXT("ON YOUR HANDS") : TEXT("PUT THEM ON")) : bWorn ? TEXT("ON YOUR GUN") : TEXT("PUT IT ON")) : Packs.Have ? FString::Printf(TEXT("NEXT PACK  %d"), Packs.Have) : FString(TEXT("DONE"));
				P.Text(L + 4, Mid, Word, Face(TEXT("BoldCondensed"), 18.f * F, 80), bOn ? Amber : FMath::Lerp(With(White, 0.72f), White, ButtonLit[i]), 0.5f, 0.5f);
				const float Half = FMath::Lerp(18.f, 46.f, ButtonLit[i]) * F;
				P.Box(L + 4, Mid + FVector2f(-Half, 22.f * F), FVector2f(Half * 2.f, 2.f * F), bOn || ButtonLit[i] > 0.02f ? With(Amber, bOn ? 1.f : ButtonLit[i]) : With(White, 0.f));
			}
		}

		// Which button does what
		P.Alpha = Step == EStep::Shown ? Ease((Since - 0.95f) / 0.4f) : Side;
		const FString Keys = Step == EStep::Shown && Prize.Brass > 0 ? FString(bPad ? TEXT("CROSS / A  next      CIRCLE / B  back") : TEXT("SPACE  next      ESC  back")) : Step == EStep::Shown ? FString(bPad ? TEXT("SQUARE / X  put it on      CROSS / A  next      RIGHT STICK  turn      L2 R2  zoom      CIRCLE / B  back") : TEXT("X  put it on      SPACE  next      DRAG  turn      WHEEL  zoom      ESC  back"))
			: bPad ? FString(TEXT("LEFT RIGHT  box      ")) + (Now && Now->bPick ? TEXT("L1 R1  gun      ") : TEXT("")) + TEXT("CROSS / A  open      TRIANGLE / Y  buy      UP DOWN  how many      ") + (Packs.Shop.Num() ? TEXT("SQUARE / X  get brass      ") : TEXT("")) + TEXT("CIRCLE / B  back")
			: FString(TEXT("LEFT RIGHT  box      ")) + (Now && Now->bPick ? TEXT("Q E  gun      ") : TEXT("")) + TEXT("ENTER  open      B  buy      UP DOWN  how many      ") + (Packs.Shop.Num() ? TEXT("G  get brass      ") : TEXT("")) + TEXT("ESC  back");
		P.Text(L + 3, Spot(S, FVector2f(960.f, 1040.f)), Keys, Face(TEXT("Regular"), 10.f * F, 60), With(White, 0.36f), 0.5f, 0.5f);

		Shop(P, L + 6, S, F);

		if (Flash > 0.f)
		{
			P.Alpha = 1.f;
			P.Box(L + 6, FVector2f::ZeroVector, S, Prize.Rarity > 3 ? With(FLinearColor(0.40f, 0.004f, 0.012f), Flash * Flash * Flash * 0.36f) : With(FMath::Lerp(Glow, White, 0.55f), Flash * Flash * Flash * Flash * 0.60f));
		}
	}
	if (Cover > 0.f)
	{
		P.Alpha = 1.f;
		P.Box(L + 13, FVector2f::ZeroVector, S, With(Dark, FMath::SmoothStep(0.f, 1.f, Cover)));
	}
	return L + 14;
}
