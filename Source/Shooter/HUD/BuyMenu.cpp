#include "BuyMenu.h"
#include "HudPaint.h"
#include "Components/InputComponent.h"
#include "Engine/Texture2D.h"
#include "Shooter/Chat/MatchChat.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/HUD/MatchBoardWidget.h"
#include "Shooter/HUD/MatchIntro.h"
#include "Shooter/HUD/TeamSelectWidget.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Shooter/Input/TapHold.h"
#include "Shooter/Loadout/GunSetups.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Search/PlayerPurse.h"
#include "Shooter/Search/SearchHands.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon/Projectile.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"

namespace BuyLook
{
	constexpr float CellW = 184.f, CellH = 84.f, GapX = 8.f, GapY = 6.f, Rim = 26.f;
	constexpr float Head = 72.f, Titles = 30.f;      // the money, the names of the shelves
	constexpr float MatesW = 158.f, Foot = 34.f;
	constexpr int32 Shelves = (int32)EShopShelf::Num;
	constexpr float W = Rim + Shelves * CellW + (Shelves - 1) * GapX + Rim + MatesW + Rim;

	float Ease(float T) { return 1.f - FMath::Cube(1.f - FMath::Clamp(T, 0.f, 1.f)); }
	FLinearColor Thin(FLinearColor C, float A) { C.A *= A; return C; }
	float Length(ELevelGun Gun)
	{
		switch (Gun)
		{
		case ELevelGun::LMG: case ELevelGun::Sniper: case ELevelGun::Marksman: return 162.f;
		case ELevelGun::Rifle: case ELevelGun::AK:   return 150.f;
		case ELevelGun::Shotgun: return 148.f;
		case ELevelGun::SMG:     return 84.f;
		default:                 return 72.f;
		}
	}
}

// ---- small drawings ----

FSlateFontInfo ShopSign::Letters(int32 Size, int32 Spacing)
{
	FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(TEXT("BoldCondensed"), Size);
	F.LetterSpacing = Spacing;
	F.OutlineSettings.OutlineSize = 1;
	F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.35f);
	return F;
}

UTexture2D* ShopSign::GunIcon(ELevelGun Gun)
{
	static TMap<uint8, TWeakObjectPtr<UTexture2D>> Known;
	TWeakObjectPtr<UTexture2D>& Found = Known.FindOrAdd((uint8)Gun);
	if (!Found.IsValid() && Gun < ELevelGun::Grenade)
	{
		Found = LoadObject<UTexture2D>(nullptr, *(TEXT("/Game/BluePrints/HUD/WeaponIcons/") + LevelGuns::Icon(LevelGuns::Key(Gun))));
		if (Found.IsValid()) Found->AddToRoot();   // eight small pictures, for as long as the game runs
	}
	return Found.Get();
}

void ShopSign::Draw(const FHudPaint& P, int32 L, EShopKind Kind, FVector2f Mid, float H, const FLinearColor& C)
{
	const FLinearColor Dark(0.02f, 0.02f, 0.03f, 0.75f * C.A);
	auto Body = [&](float W, float Top, float Foot, float Round)
	{
		const FSlateRoundedBoxBrush Brush(FLinearColor::White, Round);
		P.Box(L, Mid + FVector2f(-W * 0.5f, Top) * H, FVector2f(W, Foot - Top) * H, C, &Brush);
	};
	auto Lever = [&](float Wide)
	{
		P.Box(L, Mid + FVector2f(-0.10f, -0.5f) * H, FVector2f(0.20f, 0.13f) * H, C);
		P.Line(L, { Mid + FVector2f(0.02f, -0.46f) * H, Mid + FVector2f(Wide, -0.42f) * H, Mid + FVector2f(Wide + 0.05f, -0.06f) * H }, C, FMath::Max(1.2f, H * 0.065f));
	};
	switch (Kind)
	{
	case EShopKind::Frag:
		Body(0.62f, -0.33f, 0.5f, H * 0.28f);
		Lever(0.32f);
		for (const float Y : { -0.08f, 0.16f }) P.Box(L + 1, Mid + FVector2f(-0.31f, Y) * H, FVector2f(0.62f * H, FMath::Max(1.f, H * 0.045f)), Dark);
		P.Box(L + 1, Mid + FVector2f(-0.022f, -0.33f) * H, FVector2f(FMath::Max(1.f, H * 0.045f), 0.83f * H), Dark);
		break;
	case EShopKind::Smoke:
		Body(0.44f, -0.35f, 0.5f, H * 0.06f);
		Lever(0.27f);
		P.Box(L + 1, Mid + FVector2f(-0.22f, -0.10f) * H, FVector2f(0.44f, 0.16f) * H, Dark);
		break;
	case EShopKind::Flash:
		Body(0.34f, -0.35f, 0.5f, H * 0.05f);
		Lever(0.23f);
		for (const float Y : { -0.18f, 0.02f, 0.22f }) for (const float X : { -0.09f, 0.03f }) P.Box(L + 1, Mid + FVector2f(X, Y) * H, FVector2f(0.07f, 0.10f) * H, Dark, FHudPaint::Round());
		break;
	default:
		// A pair of cutters
		for (const float Way : { -1.f, 1.f })
		{
			// Long handles in red, once it is drawn large enough to see it
			const FLinearColor Grip = H > 24.f ? FLinearColor(C.R * 0.62f, C.G * 0.10f, C.B * 0.07f, C.A) : C;
			P.Line(L, { Mid + FVector2f(Way * 0.12f, 0.02f) * H, Mid + FVector2f(0.f, -0.10f) * H }, C, FMath::Max(1.6f, H * 0.115f));
			P.Line(L, { Mid + FVector2f(Way * 0.30f, 0.5f) * H, Mid + FVector2f(Way * 0.27f, 0.22f) * H, Mid + FVector2f(Way * 0.10f, 0.01f) * H }, Grip, FMath::Max(1.6f, H * 0.125f));
			P.Line(L, { Mid + FVector2f(0.f, -0.10f) * H, Mid + FVector2f(-Way * 0.15f, -0.28f) * H, Mid + FVector2f(-Way * 0.04f, -0.5f) * H }, C, FMath::Max(1.4f, H * 0.095f));
		}
		P.Box(L + 1, Mid + FVector2f(-0.05f, -0.15f) * H, FVector2f(0.10f) * H, Dark, FHudPaint::Disc());
		break;
	}
}

// ---- open and closed ----

void UBuyMenu::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

UPlayerPurse* UBuyMenu::Purse() const { return UPlayerPurse::Of(GetOwningPlayer()); }
bool UBuyMenu::LooksByPad() const
{
	const AShooterCharacter* Me = GetOwningPlayer() ? Cast<AShooterCharacter>(GetOwningPlayer()->GetPawn()) : nullptr;
	return Me && Me->IsUsingGamepad();
}

void UBuyMenu::ShowPointer(bool bShow)
{
	APlayerController* PC = GetOwningPlayer();
	if (PC == nullptr || bPointer == bShow) return;
	bPointer = bShow;
	PC->bShowMouseCursor = bShow;
	if (bShow)
	{
		FInputModeGameAndUI Mix;
		Mix.SetHideCursorDuringCapture(false);
		Mix.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mix);
	}
	else PC->SetInputMode(FInputModeGameOnly());
}

void UBuyMenu::Open()
{
	AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	// The pause menu, the choice of a side or the opening have the screen
	if (bOpen || PC == nullptr || PC->bShowMouseCursor || PC->SideChoice || PC->IsViewHeld()) return;
	bOpen = true;
	Turned = FPlatformTime::Seconds();
	Shelf = Chosen = -1;
	bPadLook = LooksByPad();
	bPad = bPadLook || FTapHold::FromPad(*PC, "Buy");
	MoneyShown = -1.f;
	bByKeys = bPad;
	if (bByKeys) Chosen = SearchShop::On(EShopShelf::Rifles)[0];
	SetVisibility(ESlateVisibility::Visible);
	if (!bByKeys) ShowPointer(true);
	if (Keys == nullptr)
	{
		// Before the soldier's own keys, and what is pressed here goes no further. Everything else does
		Keys = NewObject<UInputComponent>(PC, UInputComponent::StaticClass(), TEXT("BuyKeys"), RF_Transient);
		Keys->RegisterComponent();
		Keys->Priority = 20;
		auto On = [this](const FKey& Key, TFunction<void()> Do)
		{
			FInputKeyBinding Bind(FInputChord(Key), IE_Pressed);
			const bool bFrom = Key.IsGamepadKey();
			Bind.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this, [this, Do, bFrom] { bPad = bFrom; Do(); });
			Keys->KeyBindings.Add(MoveTemp(Bind));
		};
		const FKey Row[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six };
		const FKey Pad[] = { EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadThree, EKeys::NumPadFour, EKeys::NumPadFive, EKeys::NumPadSix };
		for (int32 i = 0; i < 6; ++i) { On(Row[i], [this, i] { Number(i); }); On(Pad[i], [this, i] { Number(i); }); }
		On(EKeys::Escape, [this] { Close(); });
		On(EKeys::Gamepad_FaceButton_Right, [this] { Close(); });
		On(EKeys::BackSpace, [this] { GiveBack(); });
		On(EKeys::Gamepad_FaceButton_Left, [this] { GiveBack(); });
		On(EKeys::Gamepad_FaceButton_Bottom, [this] { Choose(); });
		On(EKeys::Gamepad_DPad_Left, [this] { Step(-1, 0); });
		On(EKeys::Gamepad_DPad_Right, [this] { Step(1, 0); });
		On(EKeys::Gamepad_DPad_Up, [this] { Step(0, -1); });
		On(EKeys::Gamepad_DPad_Down, [this] { Step(0, 1); });
		// The controller opens it with the button that steps down in here
		FTapHold::OnPressed(*Keys, *PC, "Buy", [this] { const APlayerController* Who = GetOwningPlayer(); if (Who && !FTapHold::FromPad(*Who, "Buy")) Close(); });
		// The line to type in needs the pointer gone first
		FTapHold::OnPressed(*Keys, *PC, "Chat", [this] { UMatchChat* Chat = UMatchChat::Of(GetOwningPlayer()); if (Chat && Chat->HasCompany()) { Close(); Chat->OpenBox(); } });
	}
	PC->PushInputComponent(Keys);
}

void UBuyMenu::Close()
{
	if (!bOpen) return;
	bOpen = false;
	Turned = FPlatformTime::Seconds();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	APlayerController* PC = GetOwningPlayer();
	if (PC && Keys) PC->PopInputComponent(Keys);
	ShowPointer(false);
}

void UBuyMenu::Watch()
{
	const double Now = FPlatformTime::Seconds();
	const UPlayerPurse* Mine = Purse();
	if (Mine == nullptr) return;
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	if (LooksByPad() != bPadLook) bPad = bPadLook = !bPadLook;
	if (bOpen && PC && PC->SideChoice) { bPointer = false; Close(); }   // the pointer is its own now
	if (bOpen && !Mine->CanBuyNow()) Close();
	if (bOpen && !bPad && !bPointer) ShowPointer(true);
	if (bOpen && bPad && bPointer) { ShowPointer(false); bByKeys = true; if (Chosen < 0) Chosen = SearchShop::On(EShopShelf::Rifles)[0]; }

	// The own guns from the side, one at a time
	const AShooterGameState* State = GetWorld()->GetGameState<AShooterGameState>();
	const int32 Num = SearchShop::All().Num();
	if (Now < NextPicture || State == nullptr || State->Search.Phase != ESearchPhase::Prepare || Mine->GetTimeLeft() <= 0.f || (!bOpen && PictureAt >= 2 * Num)) return;
	NextPicture = Now + 0.2;
	PictureOf(SearchShop::All()[PictureAt++ % Num]);
}

const FSlateBrush* UBuyMenu::PictureOf(const FShopItem& Item) const
{
	UGunSetups* Setups = UGunSetups::Get(this);
	if (Setups == nullptr) return nullptr;
	if (Item.IsGun())
	{
		const FString Key = LevelGuns::Key(Item.Gun);
		return Setups->Painted(GetWorld(), Item.GetClass(), Setups->On(Key), Setups->CamoOf(Key));
	}
	const AShooterCharacter* Me = GetOwningPlayer() ? Cast<AShooterCharacter>(GetOwningPlayer()->GetPawn()) : nullptr;
	const TSubclassOf<AProjectile> Class = Me && Me->GetCombat() ? Me->GetCombat()->GetThrown(Item.Kind == EShopKind::Smoke, Item.Kind == EShopKind::Flash) : nullptr;
	return Class && Item.Kind != EShopKind::Kit ? Setups->Painted(GetWorld(), Class.GetDefaultObject()->GetMesh()) : nullptr;
}

// ---- choosing ----

FVector2f UBuyMenu::Corner(FVector2f Screen, float Tall)
{
	using namespace BuyLook;
	// Under the last seconds of the countdown, over the weapon block, and right of the chat
	const float X = FMath::Min(FMath::Max((Screen.X - W) * 0.5f, 546.f), Screen.X - W - 20.f);
	return FVector2f(FMath::RoundToFloat(X), FMath::RoundToFloat(FMath::Min(Screen.Y * 0.42f + 54.f, Screen.Y - 168.f - Tall)));
}

float UBuyMenu::GetTall() const
{
	int32 Rows = 1;
	for (int32 s = 0; s < BuyLook::Shelves; ++s)
	{
		int32 Here = 0;
		for (const int32 Each : SearchShop::On((EShopShelf)s)) Here += IsForSale(Each);
		Rows = FMath::Max(Rows, Here);
	}
	return BuyLook::Head + BuyLook::Titles + Rows * BuyLook::CellH + (Rows - 1) * BuyLook::GapY + BuyLook::Foot;
}

FVector2f UBuyMenu::CellAt(int32 InShelf, int32 Row)
{
	using namespace BuyLook;
	return FVector2f(Rim + InShelf * (CellW + GapX), Head + Titles + Row * (CellH + GapY));
}

int32 UBuyMenu::Under(const FGeometry& Geometry, const FPointerEvent& Event) const
{
	const FVector2f At = FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) - Corner(FVector2f(Geometry.GetLocalSize()), GetTall());
	for (int32 s = 0; s < BuyLook::Shelves; ++s)
	{
		const TArray<int32>& Things = SearchShop::On((EShopShelf)s);
		for (int32 r = 0; r < Things.Num(); ++r)
		{
			const FVector2f In = At - CellAt(s, r);
			if (In.X >= 0.f && In.Y >= 0.f && In.X < BuyLook::CellW && In.Y < BuyLook::CellH) return IsForSale(Things[r]) ? Things[r] : -1;
		}
	}
	return -1;
}

bool UBuyMenu::IsForSale(int32 Item) const
{
	if (SearchShop::All()[Item].Kind != EShopKind::Kit) return true;
	const AShooterPlayerState* Me = GetOwningPlayer() ? GetOwningPlayer()->GetPlayerState<AShooterPlayerState>() : nullptr;
	return Me && Me->GetTeam() == AShooterGameState::Defenders;
}

FReply UBuyMenu::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bOpen) return FReply::Unhandled();
	if (!Event.GetScreenSpacePosition().Equals(LastMouse, 1.0)) { bByKeys = bPad = false; Chosen = Under(Geometry, Event); }
	LastMouse = Event.GetScreenSpacePosition();
	return FReply::Handled();
}

FReply UBuyMenu::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bOpen) return FReply::Unhandled();
	Chosen = Under(Geometry, Event);
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton) Choose();
	else if (Event.GetEffectingButton() == EKeys::RightMouseButton) GiveBack();
	return FReply::Handled();
}

void UBuyMenu::Number(int32 Which)
{
	bByKeys = true;
	if (Shelf < 0) { if (Which < BuyLook::Shelves) { Shelf = Which; Chosen = -1; } return; }
	const TArray<int32>& Things = SearchShop::On((EShopShelf)Shelf);
	Shelf = -1;
	if (!Things.IsValidIndex(Which) || !IsForSale(Things[Which])) return;
	Chosen = Things[Which];
	// What is there already cannot be bought again: the same number gives it back
	const UPlayerPurse* Mine = Purse();
	const FShopItem& Item = SearchShop::All()[Chosen];
	if (Mine && (Mine->Returns >> Chosen & 1) && (Item.IsGun() || Item.Kind == EShopKind::Kit)) GiveBack(); else Choose();
}

void UBuyMenu::Step(int32 Aside, int32 Down)
{
	bByKeys = true;
	Shelf = -1;
	int32 s = 2, r = 0;
	for (int32 i = 0; i < BuyLook::Shelves; ++i) if (const int32 Found = SearchShop::On((EShopShelf)i).IndexOfByKey(Chosen); Found != INDEX_NONE) { s = i; r = Found; }
	s = (s + Aside + BuyLook::Shelves) % BuyLook::Shelves;
	TArray<int32> Things;
	for (const int32 Each : SearchShop::On((EShopShelf)s)) if (IsForSale(Each)) Things.Add(Each);
	r = Down ? (r + Down + Things.Num()) % Things.Num() : FMath::Min(r, Things.Num() - 1);
	Chosen = Things[r];
}

void UBuyMenu::Choose() { if (UPlayerPurse* Mine = Purse(); Mine && Chosen >= 0) Mine->Ask(Chosen, false); }
void UBuyMenu::GiveBack() { if (UPlayerPurse* Mine = Purse(); Mine && Chosen >= 0 && (Mine->Returns >> Chosen & 1)) Mine->Ask(Chosen, true); }

// ---- drawing ----

int32 UBuyMenu::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	const int32 L = Super::NativePaint(Args, Geometry, Culling, Out, Layer, Style, bEnabled) + 1;
	const UPlayerPurse* Mine = Purse();
	APlayerController* PC = GetOwningPlayer();
	if (!FSlateApplication::IsInitialized() || Mine == nullptr || PC == nullptr) return L;
	using namespace HudColor;
	using namespace BuyLook;
	using ShopSign::Letters;
	using ShopSign::GunIcon;
	const double Now = FPlatformTime::Seconds();
	const float Dt = FMath::Clamp(float(Now - PaintedAt), 0.f, 0.05f), Since = float(Now - Turned);
	PaintedAt = Now;
	const float In = bOpen ? Ease(Since / 0.2f) : 1.f - Ease(Since / 0.14f);
	if (In <= 0.f)
	{
		// The first picture on the screen has to wait for the graphics card, half a second of empty shelves. So one is there already, too small and faint to be seen
		const FSlateBrush* First = PictureAt > 0 && Mine->CanBuyNow() ? PictureOf(SearchShop::All()[0]) : nullptr;
		if (First) FHudPaint(Geometry, Out, FHudPaint::Plain(12), true).Box(L, FVector2f(1.f, 1.f), FVector2f(2.f, 2.f), FLinearColor(1.f, 1.f, 1.f, 0.004f), First);
		return L;
	}

	Out.PushPixelSnappingMethod(EWidgetPixelSnapping::Disabled);
	FHudPaint P(Geometry, Out, FHudPaint::Plain(12), true);
	P.Alpha = In * (1.f - UMatchBoardWidget::Presence());
	const float H = GetTall();
	const float Whole = P.Alpha;
	const FVector2f S(Geometry.GetLocalSize()), At = Corner(S, H) + FVector2f(0.f, 10.f * (1.f - In));
	const FLinearColor None(0.f, 0.f, 0.f, 0.f);

	// Dark glass, a little lighter where the light comes from, with a soft edge to the world behind it
	static const FSlateRoundedBoxBrush Pane(FLinearColor::White, 6.f), Round5(FLinearColor::White, 4.f);
	for (int32 i = 6; i > 0; --i) P.Box(L, At - FVector2f(i * 2.5f, i * 2.5f - 2.f), FVector2f(W, H) + FVector2f(i * 5.f), FLinearColor(0.f, 0.f, 0.f, 0.028f), &Pane);
	P.Box(L, At, FVector2f(W, H), FLinearColor(0.0085f, 0.0088f, 0.0115f, 0.97f), &Pane);
	P.Quad(L, { At + FVector2f(6.f, 0.f), At + FVector2f(W - 6.f, 0.f), At + FVector2f(6.f, H * 0.6f), At + FVector2f(W - 6.f, H * 0.6f) }, { Thin(White, 0.030f), Thin(White, 0.012f), None, None });
	auto Hair = [&](FVector2f From, float Long, const FLinearColor& C) { P.Quad(L + 1, { From, From + FVector2f(Long, 0.f), From + FVector2f(0.f, 1.2f), From + FVector2f(Long, 1.2f) }, { C, Thin(C, 0.f), C, Thin(C, 0.f) }); };

	// The money, rolling to its new number. What the thing under the pointer would leave stands beside it
	if (MoneyShown < 0.f) MoneyShown = float(Mine->Money);
	MoneyShown = FMath::Abs(MoneyShown - Mine->Money) < 6.f ? float(Mine->Money) : FMath::FInterpTo(MoneyShown, float(Mine->Money), Dt, 11.f);
	const float Age = float(Now - Mine->LastAnswer.At);
	const float No = Mine->LastAnswer.What == EBuyAnswer::NoMoney ? FMath::Clamp(1.f - Age / 0.5f, 0.f, 1.f) : 0.f;
	const float Line0 = Head * 0.5f - 3.f;
	const float SumW = P.Text(L + 2, At + FVector2f(Rim + 3.f * No * FMath::Sin(Age * 45.f), Line0), SearchShop::Write(FMath::RoundToInt(MoneyShown)), Letters(29, 50), FMath::Lerp(White, FLinearColor(1.f, 0.32f, 0.26f), No), 0.f, 0.5f).X;
	{
		const FShopItem* Over = Chosen >= 0 && bOpen ? &SearchShop::All()[Chosen] : nullptr;
		const bool bCosts = Over && !(Mine->Returns >> Chosen & 1 && (Over->IsGun() || Over->Kind == EShopKind::Kit)) && Mine->CountOf(*Over) < SearchShop::MostOf(Over->Kind);
		if (bCosts) CostShown = Over->Price;
		CostGlow = FMath::FInterpConstantTo(CostGlow, bCosts ? 1.f : 0.f, Dt, 7.f);
		if (CostGlow > 0.f && CostShown > 0)
		{
			const int32 Rest = Mine->Money - CostShown;
			const FLinearColor Tone = Rest >= 0 ? Amber : FLinearColor(1.f, 0.36f, 0.30f);
			P.Text(L + 2, At + FVector2f(Rim + SumW + 16.f - 5.f * (1.f - CostGlow), Line0 + 3.f), Rest >= 0 ? TEXT("- ") + SearchShop::Write(CostShown) : SearchShop::Write(-Rest) + TEXT(" SHORT"), Letters(14, 60), Thin(Tone, 0.95f * CostGlow), 0.f, 0.5f);
		}
	}
	const float LeftNow = FMath::Max(0.f, Mine->GetTimeLeft());
	const int32 Left = FMath::CeilToInt(LeftNow);
	LongestLeft = bOpen && Since < 0.05f ? FMath::Max(LeftNow, SearchShop::BuySeconds) : FMath::Max(LongestLeft, LeftNow);
	P.Text(L + 2, At + FVector2f(W - Rim, Line0), FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60), Letters(17, 80), Left <= 5 ? Amber : Thin(White, 0.7f), 1.f, 0.5f);
	// The line under it is the time: it gets shorter until the shop closes
	const float Long = W - 2.f * Rim, Share = FMath::Clamp(LeftNow / FMath::Max(LongestLeft, 1.f), 0.f, 1.f) * Ease(Since / 0.55f);
	P.Box(L + 1, At + FVector2f(Rim, Head - 9.f), FVector2f(Long, 1.f), Thin(White, 0.08f));
	P.Box(L + 1, At + FVector2f(Rim, Head - 9.5f), FVector2f(Long * Share, 1.8f), Thin(Amber, 0.9f));

	int32 Tactical = 0;   // smokes and flashes share their places
	for (const FShopItem& Each : SearchShop::All()) if (Each.Kind == EShopKind::Smoke || Each.Kind == EShopKind::Flash) Tactical += Mine->CountOf(Each);
	for (int32 s = 0; s < Shelves; ++s)
	{
		const TArray<int32>& Things = SearchShop::On((EShopShelf)s);
		const bool bShelf = Shelf == s;
		P.Alpha = Whole * (bOpen ? Ease((Since - 0.05f - s * 0.04f) / 0.24f) : 1.f);   // one shelf after the other
		const FVector2f Title = At + CellAt(s, 0) + FVector2f(0.f, -Titles * 0.5f);
		float X = Title.X + 1.f;
		if (!bPad) X += P.Text(L + 2, FVector2f(X, Title.Y), FString::FromInt(s + 1), Letters(10, 0), bShelf || Shelf < 0 ? Amber : Thin(Amber, 0.35f), 0.f, 0.5f).X + 8.f;
		P.Text(L + 2, FVector2f(X, Title.Y), SearchShop::NameOf((EShopShelf)s), Letters(10, 240), bShelf ? White : Thin(White, Shelf < 0 ? 0.6f : 0.3f), 0.f, 0.5f);

		for (int32 r = 0; r < Things.Num(); ++r)
		{
			const int32 i = Things[r];
			if (!IsForSale(i)) continue;
			const FShopItem& Item = SearchShop::All()[i];
			const FVector2f Cell = At + CellAt(s, r);
			const int32 Has = Mine->CountOf(Item);
			const bool bBack = Mine->Returns >> i & 1, bAfford = Mine->Money >= Item.Price;
			const bool bShared = Item.Kind == EShopKind::Smoke || Item.Kind == EShopKind::Flash;
			const bool bCan = bAfford && (bShared ? Tactical < SearchShop::MostTactical : Has < SearchShop::MostOf(Item.Kind));
			Glow[i] = FMath::FInterpConstantTo(Glow[i], i == Chosen && bOpen ? 1.f : 0.f, Dt, i == Chosen ? 10.f : 6.f);
			const float Fresh = Mine->LastAnswer.Item == i && Mine->LastAnswer.What == EBuyAnswer::Done && !Mine->LastAnswer.bBack ? FMath::Square(FMath::Clamp(1.f - Age / 0.7f, 0.f, 1.f)) : 0.f;
			// The card: a warm light behind the thing under the pointer
			P.Box(L + 1, Cell, FVector2f(CellW, CellH), Thin(White, 0.026f + 0.030f * Glow[i] + (bShelf ? 0.03f : 0.f)), &Round5);
			const FVector2f Mid = Cell + FVector2f(CellW * 0.5f, 34.f);
			const float Warm = (Has > 0 ? 0.045f : 0.f) + 0.11f * Glow[i] + 0.30f * Fresh;
			if (Warm > 0.f)
			{
				const FLinearColor Lit = Thin(Amber, Warm);
				P.Quad(L + 1, { Cell, FVector2f(Mid.X, Cell.Y), Cell + FVector2f(0.f, CellH), FVector2f(Mid.X, Cell.Y + CellH) }, { None, Thin(Lit, 0.35f), None, Lit });
				P.Quad(L + 1, { FVector2f(Mid.X, Cell.Y), Cell + FVector2f(CellW, 0.f), FVector2f(Mid.X, Cell.Y + CellH), Cell + FVector2f(CellW, CellH) }, { Thin(Lit, 0.35f), None, Lit, None });
			}
			if (Glow[i] > 0.f)
			{
				const float Half = CellW * 0.5f * Ease(Glow[i]), Y = Cell.Y + CellH - 1.4f;
				for (const float Way : { -1.f, 1.f }) P.Quad(L + 2, { FVector2f(Mid.X, Y), FVector2f(Mid.X + Way * Half, Y), FVector2f(Mid.X, Y + 1.4f), FVector2f(Mid.X + Way * Half, Y + 1.4f) }, { Thin(Amber, Glow[i]), None, Thin(Amber, Glow[i]), None });
			}
			// What one has: a line at its side
			if (Has > 0) P.Box(L + 2, Cell + FVector2f(0.f, 12.f), FVector2f(2.f, CellH - 24.f), Amber);

			const float Ink = Has > 0 || bCan ? 1.f : 0.30f;
			// It comes a little closer when it is looked at, and hops once when it is bought
			const float Near = 1.f + 0.07f * FMath::SmoothStep(0.f, 1.f, Glow[i]) + 0.06f * FMath::Sin(FMath::Min(Age / 0.3f, 1.f) * UE_PI) * (Fresh > 0.f ? 1.f : 0.f);
			const FSlateBrush* Side = PictureOf(Item);
			if (Side)
			{
				const FVector2f Own(Side->ImageSize);
				const FVector2f Size = Own * (Item.IsGun() ? FMath::Min(BuyLook::Length(Item.Gun) / Own.X, 48.f / Own.Y) : 44.f / Own.Y) * Near;
				const FLinearColor Seen(Ink, Ink, Ink, 0.35f + 0.65f * Ink);
				P.Box(L + 2, Mid - Size * 0.5f + FVector2f(0.f, 3.f), Size, FLinearColor(0.f, 0.f, 0.f, 0.45f), Side);
				P.Box(L + 2, Mid - Size * 0.5f, Size, Seen, Side);
			}
			else if (!Item.IsGun()) ShopSign::Draw(P, L + 2, Item.Kind, Mid, 38.f * Near, Thin(FLinearColor(0.62f, 0.64f, 0.68f, 1.f), Ink));

			const float Line = Cell.Y + CellH - 14.f;
			if (bShelf) P.Text(L + 3, Cell + FVector2f(9.f, 13.f), FString::FromInt(r + 1), Letters(12, 0), Amber, 0.f, 0.5f);
			P.Text(L + 3, FVector2f(Cell.X + 11.f, Line), Item.GetName(), Letters(11, 50), Thin(White, Ink * (0.82f + 0.18f * Glow[i])), 0.f, 0.5f);
			P.Text(L + 3, FVector2f(Cell.X + CellW - 11.f, Line), SearchShop::Write(Item.Price), Letters(11, 30), Thin(bCan ? Amber : White, bCan ? 0.95f : 0.34f), 1.f, 0.5f);
			// How many of them
			if (!Item.IsGun() && Item.Kind != EShopKind::Kit) for (int32 n = 0; n < Has; ++n) P.Box(L + 3, Cell + FVector2f(CellW - 15.f - n * 9.f, 10.f), FVector2f(5.f), Amber, FHudPaint::Disc());
			// No more fit in the pockets: said in the place where RETURN stands otherwise
			if (!bBack && !bCan && bAfford && !Item.IsGun() && Item.Kind != EShopKind::Kit && Glow[i] > 0.f)
			{
				P.Text(L + 3, FVector2f(Cell.X + 1.f, At.Y + H - Foot * 0.5f), bShared ? TEXT("2 SMOKES OR FLASHES CARRIED") : TEXT("2 CARRIED"), Letters(10, 60), Thin(White, 0.7f * Glow[i]), 0.f, 0.5f);
			}
			// It can go back: a little arrow on the card says so all the time, the key stands under it once it is chosen
			if (bBack)
			{
				const FVector2f C = Cell + FVector2f(CellW - 15.f, Item.IsGun() || Item.Kind == EShopKind::Kit ? 15.f : 28.f);
				const FLinearColor Tone = Thin(Amber, 0.55f + 0.45f * Glow[i]);
				TArray<FVector2f> Turn;
				for (int32 n = 0; n <= 14; ++n) { const float A = FMath::DegreesToRadians(-130.f + 280.f * n / 14.f); Turn.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * 5.4f); }
				P.Line(L + 3, Turn, Tone, 1.4f);
				P.Line(L + 3, { Turn[0] + FVector2f(-0.7f, -4.4f), Turn[0], Turn[0] + FVector2f(4.5f, 0.7f) }, Tone, 1.5f);
			}
			if (bBack && Glow[i] > 0.f)
			{
				const FString Key = bPad ? ShooterBindings::KeyName(EKeys::Gamepad_FaceButton_Left) : bByKeys ? FString(TEXT("BACKSPACE")) : ShooterBindings::KeyName(EKeys::RightMouseButton);
				const float KeyW = P.Text(L + 3, FVector2f(Cell.X + 1.f, At.Y + H - Foot * 0.5f), Key, Letters(10, 100), Thin(Amber, Glow[i]), 0.f, 0.5f).X;
				P.Text(L + 3, FVector2f(Cell.X + 9.f + KeyW, At.Y + H - Foot * 0.5f), TEXT("RETURN"), Letters(10, 100), Thin(White, 0.92f * Glow[i]), 0.f, 0.5f);
			}
		}
	}

	// ---- the team ----
	P.Alpha = Whole * (bOpen ? Ease((Since - 0.05f - Shelves * 0.04f) / 0.24f) : 1.f);
	const float MateX = At.X + W - Rim - MatesW;
	const float Top = At.Y + Head + Titles;
	P.Box(L + 1, FVector2f(MateX - Rim * 0.5f - 1.f, Top), FVector2f(1.f, H - Head - Titles - Foot), Thin(White, 0.07f));
	const AShooterPlayerState* Self = PC->GetPlayerState<AShooterPlayerState>();
	TArray<const FMatesPurse*> Others;
	for (const FMatesPurse& Each : Mine->Mates) if (Each.Who && Each.Who != Self) Others.Add(&Each);
	if (Others.Num()) P.Text(L + 2, FVector2f(MateX + 8.f, Top - Titles * 0.5f), TEXT("TEAM"), Letters(10, 240), Thin(White, 0.6f), 0.f, 0.5f);
	const float RowH = FMath::Min(58.f, (H - Head - Titles - Foot) / FMath::Max(Others.Num(), 1));
	for (int32 i = 0; i < Others.Num(); ++i)
	{
		const FMatesPurse& Each = *Others[i];
		const float Y = Top + i * RowH;
		const FSlateFontInfo Name = Letters(11, 30), Sum = Letters(11, 30);
		const FString Money = SearchShop::Write(Each.Money);
		FString Who = Each.Who->GetPlayerName();
		const float Room = MatesW - 16.f - P.Measure(Money, Sum).X;
		while (Who.Len() > 1 && P.Measure(Who, Name).X > Room) Who.LeftChopInline(1);
		P.Text(L + 2, FVector2f(MateX + 8.f, Y + 11.f), Who, Name, Thin(White, 0.8f), 0.f, 0.5f);
		P.Text(L + 2, FVector2f(MateX + MatesW, Y + 11.f), Money, Sum, Thin(White, 0.95f), 1.f, 0.5f);
		if (RowH < 30.f) continue;
		if (UTexture2D* Icon = GunIcon((ELevelGun)Each.Gun))
		{
			FSlateBrush Brush;
			Brush.SetResourceObject(Icon);
			const FVector2f Own((float)Icon->GetSizeX(), (float)Icon->GetSizeY()), Size = Own * FMath::Min(BuyLook::Length((ELevelGun)Each.Gun) * 0.48f / Own.X, 18.f / Own.Y);
			P.Box(L + 2, FVector2f(MateX + 8.f, Y + 31.f - Size.Y * 0.5f), Size, Thin(White, 0.5f), &Brush);
		}
		if (Each.bKit) ShopSign::Draw(P, L + 2, EShopKind::Kit, FVector2f(MateX + MatesW - 8.f, Y + 31.f), 16.f, Thin(White, 0.5f));
	}
	Out.PopPixelSnappingMethod();
	return L + 6;
}
