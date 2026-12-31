#include "WeaponsPage.h"
#include "GunStage.h"
#include "GunClasses.h"
#include "GunPaint.h"
#include "PlayerGuns.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/AssetManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/HUD/HudPaint.h"
#include "Shooter/HUD/QuietNote.h"
#include "Shooter/HUD/ReturnToMainMenu.h"
#include "Shooter/HUD/SightReticle.h"
#include "Shooter/Levels/LevelGuns.h"
#include "Shooter/Levels/LevelSubsystem.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/Range/RangeGameMode.h"
#include "Shooter/ShooterComponent/Gloves.h"
#include "Shooter/Weapon.h"
#include "UObject/UObjectIterator.h"

namespace WeaponsPage
{
	constexpr float Left = 120.f, ListTop = 262.f, RowHigh = 58.f;
	constexpr float CellWide = 150.f, StripTop = 884.f, StripHigh = 112.f, StripHalf = 690.f;
	// The camos: one row, the chosen one large in the middle, the others smaller and fading out to both sides
	const FVector2f Card(236.f, 118.f);
	constexpr float HeadWide = 176.f, Least = 0.62f, GunsAt = 40.f, TabsAt = 108.f;
	constexpr float RowMid = 872.f, HeadMid = 976.f, CardNext = 206.f, CardApart = 158.f, InSight = 5.4f, NameAt = 712.f;
	struct FGroup { const TCHAR* Name; const TCHAR* Keys[3]; };
	const FGroup Groups[] = {
		{ TEXT("ASSAULT"), { TEXT("ar"), TEXT("ak"), TEXT("lmg") } }, { TEXT("CLOSE RANGE"), { TEXT("smg"), TEXT("shotgun") } }, { TEXT("SNIPERS"), { TEXT("marksman"), TEXT("sniper") } },
		{ TEXT("PISTOLS"), { TEXT("pistol"), TEXT("glock"), TEXT("deagle") } }, { TEXT("LAUNCHERS"), { TEXT("rocket"), TEXT("launcher") } }, { TEXT("KNIFE & GLOVES"), { TEXT("knife"), TEXT("gloves") } } };
	const TCHAR* const Kinds[] = { TEXT("STARTER"), TEXT("VETERAN"), TEXT("MASTER"), TEXT("PACKS") };
	const FLinearColor Idle(1.f, 0.97f, 0.92f, 0.62f), Soft(0.82f, 0.80f, 0.77f, 1.f), Dark(0.f, 0.f, 0.f, 1.f);

	const TCHAR* WordOf(const FUnlock& Goal) { return Goal.By == FUnlock::Heads ? TEXT("headshots") : Goal.By == FUnlock::Damage ? TEXT("damage") : TEXT("kills"); }
	const TCHAR* const Rarities[] = { TEXT("COMMON"), TEXT("RARE"), TEXT("EPIC"), TEXT("LEGENDARY"), TEXT("MYTHIC") };
	/** What the living camos do */
	FString DoesOf(FName Camo)
	{
		static const TMap<FName, const TCHAR*> Does = {
			{ TEXT("ember"), TEXT("Reacts to the damage you deal") }, { TEXT("frostbite"), TEXT("Reacts to the damage you deal") }, { TEXT("bloodline"), TEXT("Reacts to the damage you deal") },
			{ TEXT("lastdrop"), TEXT("Drains with your magazine") }, { TEXT("heartbeat"), TEXT("Beats with your health") }, { TEXT("storm"), TEXT("Reacts to the damage you deal") }, { TEXT("nebula"), TEXT("Reacts to the damage you deal") },
			{ TEXT("deepsea"), TEXT("Reacts to the damage you deal") }, { TEXT("legend"), TEXT("Reacts to the damage you deal") }, { TEXT("dragonhide"), TEXT("Reacts to the damage you deal") },
			{ TEXT("honeycomb"), TEXT("Drains with your shells") }, { TEXT("aurora"), TEXT("Brightest when you stand still") }, { TEXT("highnoon"), TEXT("Reacts to the damage you deal") },
			{ TEXT("pharaoh"), TEXT("Reacts to the damage you deal") }, { TEXT("khokhloma"), TEXT("Reacts to the damage you deal") },
			{ TEXT("glitch"), TEXT("Reacts to the damage you deal") }, { TEXT("warhawk"), TEXT("Reacts to the damage you deal") }, { TEXT("coderain"), TEXT("Reacts to the damage you deal") },
			{ TEXT("blackhole"), TEXT("Reacts to the damage you deal") }, { TEXT("phoenix"), TEXT("Reacts to the damage you deal") }, { TEXT("stainedglass"), TEXT("Reacts to the damage you deal") },
			{ TEXT("symbiote"), TEXT("Reacts to the damage you deal") }, { TEXT("seraph"), TEXT("Reacts to the damage you deal") }, { TEXT("runes"), TEXT("Reacts to the damage you deal") }, { TEXT("equalizer"), TEXT("Reacts to the damage you deal") },
			{ TEXT("reactor"), TEXT("Reacts to the damage you deal") }, { TEXT("diamond"), TEXT("Shifts as you turn") }, { TEXT("morpho"), TEXT("Shifts as you turn") },
			{ TEXT("prism"), TEXT("Shifts as you turn") }, { TEXT("tigereye"), TEXT("Shifts as you turn") },
			{ TEXT("hyperlane"), TEXT("Animated") }, { TEXT("lavalamp"), TEXT("Animated") }, { TEXT("redsilk"), TEXT("Animated") }, { TEXT("ink"), TEXT("Animated") } };
		const TCHAR* const* Line = Does.Find(Camo);
		return Line ? FString(*Line) : FString();
	}
	/** What is not theirs yet: a small lock, on a dark disc where it lies on a picture. R: half its height */
	void Padlock(const FHudPaint& P, int32 L, const FVector2f& Middle, float R, float Strong, bool bDisc = true)
	{
		const FLinearColor Tone(0.93f, 0.95f, 1.f, Strong), Ground(0.012f, 0.014f, 0.02f, 0.72f * Strong);
		if (bDisc) P.Box(L, Middle - FVector2f(R * 1.95f), FVector2f(R * 3.9f), Ground, FHudPaint::Disc());
		const FVector2f Body(R * 1.5f, R * 1.12f);
		P.Box(L + 1, Middle + FVector2f(-Body.X * 0.5f, -R * 0.12f), Body, Tone, FHudPaint::Round());
		TArray<FVector2f> Bow;
		Bow.Add(Middle + FVector2f(-0.46f, -0.05f) * R);
		for (int32 i = 0; i <= 8; ++i) Bow.Add(Middle + FVector2f(-0.46f * FMath::Cos(PI * i / 8.f), -0.50f - 0.46f * FMath::Sin(PI * i / 8.f)) * R);
		Bow.Add(Middle + FVector2f(0.46f, -0.05f) * R);
		P.Line(L + 1, Bow, Tone, FMath::Max(1.f, R * 0.24f));
		if (bDisc) P.Box(L + 2, Middle + FVector2f(-0.16f, 0.27f) * R, FVector2f(R * 0.32f), FLinearColor(0.02f, 0.022f, 0.03f, Strong), FHudPaint::Disc());
	}
	/** Attachments that belong together, in the order they are shown: what is alike stands side by side. In each family the quickest to open comes first */
	const TCHAR* const Families[] = {
		TEXT("Irons_Own Irons_01 Irons_02"), TEXT("Reddot_01 Reddot_05 Dot_Closed Reddot_04 Reddot_02 Reflex_Wide"), TEXT("Reddot_03 Holo_Armor Scope_06"), TEXT("Scope_07 Scope_10 Scope_12 Dot_Tube Scope_08"),
		TEXT("Scope_13 Scope_01 Scope_Prism Scope_02 Scope_03 Scope_SR_Ring Scope_SR_Prism Scope_SR_Mil"), TEXT("Scope_LPVO Scope_11 Scope_SR_LPVO Scope_SR_Tac Scope_04 Scope_15 Scope_14 Scope_09"), TEXT("Magnifier"), TEXT("Canted_Dot Canted_Big Canted_Reflex"),
		TEXT("MuzzleBrake_01 MuzzleBrake_02 MuzzleBrake_03 Brake_Ported Brake_Cone Comp_Linear MuzzleBrake_04 Hider_Prong Breacher Shroud"), TEXT("Silencer_Can Silencer_Slim Silencer_01 Silencer_Hex Silencer_Fluted Silencer_02 Silencer_03"),
		TEXT("ForeGrip_01 Grip_Skeleton Grip_Broom Grip_Ported ForeGrip_04 ForeGrip_06"), TEXT("Grip_Stub ForeGrip_05 ForeGrip_02"), TEXT("ForeGrip_03 Grip_Wedge Grip_Stop"),
		TEXT("Laser_02 Laser_Green Laser_01 Laser_Twin"), TEXT("Flashlight_02 Light_Mini Flashlight_01"), TEXT("Combo_Light"), TEXT("Bipod_03 Bipod_01 Bipod_02"),
		TEXT("Mag_AR_Ext Mag_AK_Ext Mag_SMG_Ext Mag_Pistol_Ext Mag_Glock_Ext Mag_Deagle_Ext Mag_Dragunov_Ext Mag_Sniper_Ext Mag_Shotgun_Tube Mag_LMG_Box"), TEXT("Mag_AR_Drum Mag_AK_Drum Mag_SMG_Drum Mag_Pistol_Drum Mag_Glock_Drum"),
		TEXT("Stock_AR_None Stock_AK_None Stock_SG_None Stock_AR_Wire Stock_AK_Wire Stock_SMG_Wire Stock_SMG_Brace Stock_AR_Skeleton Stock_LMG_Skeleton Stock_SR_Light Stock_AR_Crane Stock_SG_Collapse Stock_AK_Poly"),
		TEXT("Stock_SR_Wood Stock_AR_Heavy Stock_AK_Heavy Stock_SG_Heavy Stock_LMG_Heavy Stock_SR_Heavy"), TEXT("Stock_Cheek Stock_Pad Stock_Rounds Stock_Shells Stock_Bag"),
		TEXT("Charm_Tags Charm_Bullet Charm_Grenade Charm_Skull Charm_Ace Charm_Dice Charm_Eight Charm_Star Charm_Bolt Charm_Cat Charm_Duck") };
	/** Hundreds: its family, the rest: its place in there */
	int32 RankOf(const UWeaponAttachment* What)
	{
		static const TMap<FString, int32> Ranks = []
		{
			TMap<FString, int32> All;
			for (int32 i = 0; i < UE_ARRAY_COUNT(Families); ++i)
			{
				TArray<FString> Ids;
				FString(Families[i]).ParseIntoArrayWS(Ids);
				for (int32 k = 0; k < Ids.Num(); ++k) All.Add(Ids[k], (i + 1) * 100 + k);
			}
			return All;
		}();
		if (What == nullptr) return 0;
		const int32* Rank = Ranks.Find(GunSetup::IdOf(What));
		if (Rank == nullptr) UE_LOG(LogTemp, Warning, TEXT("[Weapons] %s has no place in the order (WeaponsPage::Families)"), *What->GetName());
		return Rank ? *Rank : 9900;
	}
	/** Fits one gun alone: the last one before Legend */
	bool IsOwn(FName Camo)
	{
		static const TSet<FName> Own = { TEXT("reactor"), TEXT("redsilk"), TEXT("dragonhide"), TEXT("equalizer"), TEXT("honeycomb"), TEXT("aurora"), TEXT("highnoon"), TEXT("glitch"), TEXT("warhawk"), TEXT("lavalamp"), TEXT("pharaoh"), TEXT("khokhloma") };
		return Own.Contains(Camo);
	}
	/** Short, under its picture */
	FString GoalOf(const FUnlock& Goal) { return Goal.By == FUnlock::Pack ? FString(Rarities[FMath::Clamp(Goal.Rarity, 0, 4)]) : Goal.By == FUnlock::All ? FString(TEXT("ALL OTHERS")) : FText::AsNumber(Goal.Need).ToString() + TEXT(" ") + FString(WordOf(Goal)).ToUpper(); }
	/** How far it is */
	FString WayTo(const FUnlock& Goal, const FGunState& Has) { return Goal.By == FUnlock::Pack ? FString(TEXT("Only in packs")) : Goal.By == FUnlock::All ? FString(TEXT("Earn every other camo of this gun")) : FString::Printf(TEXT("%s of %s %s with this gun"), *FText::AsNumber(FMath::Min(FMath::FloorToInt32(Has.Done(Goal.By) + 1e-6), Goal.Need)).ToString(), *FText::AsNumber(Goal.Need).ToString(), WordOf(Goal)); }

	float Ease(float T) { T = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - T * T * T; }
	FLinearColor With(FLinearColor C, float Share) { C.A *= Share; return C; }
	FSlateFontInfo Face(const TCHAR* Cut, float Size, int32 Spacing)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(Cut, FMath::Max(1, FMath::RoundToInt(Size)));
		F.LetterSpacing = Spacing;
		F.OutlineSettings.OutlineSize = 0;
		return F;
	}

	constexpr EAttachSlot NoSlot = EAttachSlot(200);   // the camo: the middle of the gun
	struct FSlotLook { EAttachSlot Slot; const TCHAR* Name; FVector2f Label; bool bAbove; };
	// In the order of the page: along the top from the shoulder to the muzzle, then back along the bottom
	static const FSlotLook Slots[] = {
		{ EAttachSlot::Magnifier, TEXT("MAGNIFIER"), FVector2f(520.f, 262.f), true },
		{ EAttachSlot::Optic, TEXT("OPTIC"), FVector2f(800.f, 218.f), true },
		{ EAttachSlot::Canted, TEXT("SECOND SIGHT"), FVector2f(1080.f, 218.f), true },
		{ EAttachSlot::Extra, TEXT("RAIL"), FVector2f(1340.f, 262.f), true },
		{ EAttachSlot::Muzzle, TEXT("MUZZLE"), FVector2f(1590.f, 400.f), true },
		{ EAttachSlot::Bipod, TEXT("BIPOD"), FVector2f(1420.f, 720.f), false },
		{ EAttachSlot::Grip, TEXT("GRIP"), FVector2f(1190.f, 756.f), false },
		{ EAttachSlot::Magazine, TEXT("MAGAZINE"), FVector2f(960.f, 766.f), false },
		{ EAttachSlot::Side, TEXT("LASER / LIGHT"), FVector2f(730.f, 756.f), false },
		{ EAttachSlot::Charm, TEXT("CHARM"), FVector2f(500.f, 720.f), false },
		{ EAttachSlot::Stock, TEXT("STOCK"), FVector2f(330.f, 610.f), false },
	};
}

UWeaponsPage* UWeaponsPage::Open(APlayerController* PC)
{
	UWeaponsPage* Page = PC ? CreateWidget<UWeaponsPage>(PC) : nullptr;
	if (Page) Page->AddToViewport(50);
	return Page;
}

void UWeaponsPage::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
	Cover = 0.f;
	for (const FGunOnPage& Each : GunSetup::All())
	{
		FRow& Row = Rows.AddDefaulted_GetRef();
		Row.Key = Each.Key;
		Row.Name = LevelGuns::Label(Row.Key);
	}
	for (const TCHAR* What : { GunSetup::Knife, GunSetup::Gloves }) if (GetGameInstance()->GetSubsystem<ULevelSubsystem>()->GetTable(What).Num())   // a server that gives them out
	{
		FRow& Row = Rows.AddDefaulted_GetRef();
		Row.Key = What;
		Row.Name = LevelGuns::Label(What);
	}
	for (int32 i = 0; i < Rows.Num(); ++i) Listed.Add(i);
	if (APlayerController* PC = GetOwningPlayer()) SetUserFocus(PC);
}

void UWeaponsPage::NativeDestruct()
{
	if (UGunSetups* Setups = UGunSetups::Get(this)) Setups->AtClass = UGunSetups::General;
	APlayerController* PC = GetOwningPlayer();
	AShooterPlayerController* Player = Cast<AShooterPlayerController>(PC);
	if (Player && Stage)
	{
		Player->LetViewGo();
		SetAside(false);
	}
	else if (PC && MenuCamera && Stage) PC->SetViewTarget(MenuCamera);
	if (UPlayerGuns* Guns = Player ? Player->FindComponentByClass<UPlayerGuns>() : nullptr) Guns->Tell();
	GetGameInstance()->GetSubsystem<ULevelSubsystem>()->bPageOpen = false;
	if (Stage) Stage->Destroy();
	Stage = nullptr;
	Super::NativeDestruct();
}

void UWeaponsPage::SetAside(bool bAway)
{
	APlayerController* PC = GetOwningPlayer();
	if (PC && PC->GetHUD()) PC->GetHUD()->bShowHUD = !bAway;
	if (!bAway)
	{
		for (const TPair<TWeakObjectPtr<UUserWidget>, FVector2D>& Each : MovedOut) if (Each.Key.IsValid()) Each.Key->SetRenderTranslation(Each.Value);
		MovedOut.Reset();
		return;
	}
	// Not hidden: they show and hide themselves all the time. Moved out of the picture
	for (TObjectIterator<UUserWidget> It; It; ++It)
	{
		if (*It == this || It->GetWorld() != GetWorld() || !It->IsInViewport() || It->IsA<UReturnToMainMenu>() || It->IsA<UQuietNote>() || MovedOut.Contains(*It)) continue;
		MovedOut.Add(*It, It->GetRenderTransform().Translation);
		It->SetRenderTranslation(FVector2D(0., 100000.));
	}
}

// ---------------------------------------------------------------- doing things

void UWeaponsPage::Leave()
{
	if (bEdit && bPlace) { ClosePlace(); return; }
	if (bEdit)
	{
		bEdit = false;
		bCamos = bPlace = false;
		CoatDue = 0.0;
		if (OfClass != INDEX_NONE) { SetView(EView::Classes); return; }
		Turned = FPlatformTime::Seconds();
		if (Stage) { Stage->LookAt({}); Stage->Reset(); Stage->Dress(UGunSetups::Get(this)->On(Rows[Gun].Key)); Stage->Paint(OnStage(UGunSetups::Get(this)->CamoOf(Rows[Gun].Key))); }
		Count();
		return;
	}
	bLeaving = true;
}

void UWeaponsPage::ClosePlace()
{
	bPlace = bWheeled = false;
	CoatDue = 0.0;
	Hover = INDEX_NONE;
	Note.Reset();
	if (Places.IsValidIndex(Place)) Item = Places[Place].On;   // what was only looked at is off again
	if (Stage) { Stage->LookAt({}); Stage->Reset(); Stage->Dress(UGunSetups::Get(this)->On(Rows[Gun].Key)); Stage->Paint(OnStage(UGunSetups::Get(this)->CamoOf(Rows[Gun].Key))); }
	Count();
}

void UWeaponsPage::ChooseGun(int32 New)
{
	if (Stage == nullptr || !Rows.IsValidIndex(New) || (New == Gun && !Stage->IsEmpty())) return;
	Gun = New;
	if (bEdit && OfClass != INDEX_NONE) PutGun();
	ShowGun();
	if (bEdit) OpenGun();
	Count();
}

void UWeaponsPage::StepGun(int32 By)
{
	if (Listed.Num() < 2) return;   // the one knife of a class
	const int32 At = Listed.IndexOfByKey(Gun);
	ChooseGun(Listed[(FMath::Max(At, 0) + By + Listed.Num()) % Listed.Num()]);
}

void UWeaponsPage::ShowGun()
{
	const FString& Key = Rows[Gun].Key;
	const UGunSetups* Setups = UGunSetups::Get(this);
	CoatDue = 0.0;
	Turned = FPlatformTime::Seconds();
	if (Hung == Key && !Stage->IsEmpty())   // it hangs there already
	{
		Stage->LookAt({});
		Stage->Reset();
		Stage->Dress(Setups->On(Key));
	}
	else Stage->Show(GunSetup::ClassOf(Key), Setups->On(Key));
	Stage->Paint(OnStage(Setups->CamoOf(Key)));
	Hung = Key;
}

void UWeaponsPage::Count()
{
	if (IsExtra()) return;   // nothing on it to weigh against anything
	const AWeapon* Plain = GunSetup::ClassOf(Rows[Gun].Key).GetDefaultObject();
	const FThings On = UGunSetups::Get(this)->On(Rows[Gun].Key);
	Bare = FGunStats::Of(Plain, {});
	Taken = FGunStats::Of(Plain, On);
	Shown = bEdit && Places.IsValidIndex(Place) ? FGunStats::Of(Plain, Wearing(Place, Item)) : Taken;
}

void UWeaponsPage::OpenGun()
{
	const bool bNext = bEdit && bPlace && Places.IsValidIndex(Place);   // from another gun: the same place stays open, if this one has it
	const EAttachSlot Was = bNext ? Places[Place].Slot : EAttachSlot::Optic;
	bEdit = true;
	bPlace = false;
	OverGun = INDEX_NONE;
	Turned = FPlatformTime::Seconds();
	Note.Reset();
	ReadPlaces();
	Place = 0;
	for (int32 i = 0; i < Places.Num(); ++i) if (Places[i].Slot == EAttachSlot::Optic) Place = i;
	for (int32 i = 0; bNext && i < Places.Num(); ++i) if (Places[i].Slot == Was) { Place = i; bPlace = true; }
	if (IsExtra()) bCamos = true;
	if (PaintAt() == INDEX_NONE) bCamos = false;
	if (PaintAt() != INDEX_NONE) { LoadCoats(); Slide = Places[PaintAt()].On; Under = Places[PaintAt()].Items[Places[PaintAt()].On].Kind; SlideSpeed = 0.f; }
	if (bCamos) Place = PaintAt();
	if (Places.Num()) { Item = Places[Place].On; Scroll = ScrollTo = RowTo(Item); ScrollSpeed = 0.f; }
	if (Stage) Stage->LookAt({});   // the whole gun first
}

FName UWeaponsPage::OnStage(FName Camo) const
{
	return IsGloves() && Camo.IsNone() ? FGloves::Issued : Camo;
}

int32 UWeaponsPage::NumKinds() const
{
	return IsGloves() ? FGloves::NumShapes : IsExtra() ? KnifeLook::All().Num() : 4;
}

int32 UWeaponsPage::GroupOf(const FString& Key)
{
	for (int32 i = 0; i < NumGroups; ++i) for (const TCHAR* Each : WeaponsPage::Groups[i].Keys) if (Each && Key == Each) return i;
	return 0;
}

TArray<UWeaponsPage::FLine> UWeaponsPage::LinesDown() const
{
	TArray<FLine> Out;
	float Y = 0.f;
	for (int32 Group = 0; Group < NumGroups; ++Group)
	{
		const float Much = FMath::SmoothStep(0.f, 1.f, GroupOpen[Group]);
		const int32 Before = Out.Num();
		Out.Add({ Group, INDEX_NONE, Y, WeaponsPage::RowHigh, 1.f });
		int32 Num = 0;
		for (const int32 Row : Listed) Num += GroupOf(Rows[Row].Key) == Group;
		// Each keeps its place, and comes when there is room for it: nothing slides over another name
		float Down = Y + WeaponsPage::RowHigh - 4.f;
		const float Room = Down + (Num * 46.f + 16.f) * Much;
		for (const int32 Row : Listed) if (GroupOf(Rows[Row].Key) == Group) { Out.Add({ Group, Row, Down, 46.f, FMath::Clamp((Room - Down) / 46.f - 0.25f, 0.f, 1.f) }); Down += 46.f; }
		if (Out.Num() == Before + 1) { Out.Pop(); continue; }
		Y = FMath::Lerp(Y + WeaponsPage::RowHigh, Down + 16.f, Much);
	}
	return Out;
}

TArray<UWeaponsPage::FLine> UWeaponsPage::LinesAcross() const
{
	TArray<FLine> Out;
	const TSharedRef<FSlateFontMeasure> Font = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	auto Wide = [&Font](const FString& Word, float Size, int32 Apart) { return float(Font->Measure(Word, WeaponsPage::Face(TEXT("BoldCondensed"), Size, Apart)).X); };
	TSet<int32> Which;
	for (const int32 Row : Listed) Which.Add(GroupOf(Rows[Row].Key));
	const bool bGroups = Which.Num() > 1;
	float X = 0.f;
	for (int32 Group = 0; Group < NumGroups; ++Group)
	{
		if (!Which.Contains(Group)) continue;
		const float Much = bGroups ? FMath::SmoothStep(0.f, 1.f, GroupOpen[Group]) : 1.f, Closed = bGroups ? Wide(WeaponsPage::Groups[Group].Name, 13.f, 90) + 46.f : 0.f;
		if (bGroups) Out.Add({ Group, INDEX_NONE, X, Closed, 1.f - Much });
		float Open = 0.f;
		const int32 First = Out.Num();
		for (const int32 Row : Listed) if (GroupOf(Rows[Row].Key) == Group) { const float Size = Wide(Rows[Row].Name, 15.f, 80) + 38.f; Out.Add({ Group, Row, X + Open, Size, Much }); Open += Size; }
		const float All = FMath::Lerp(Closed, Open, Much);
		for (int32 i = First; i < Out.Num(); ++i) Out[i].At = X + (Out[i].At - X) * (Open > 0.f ? All / Open : 1.f);
		if (bGroups) Out[First - 1].At = X + (All - Closed) * 0.5f;
		X += All;
	}
	for (FLine& Each : Out) Each.At -= X * 0.5f;
	return Out;
}

int32 UWeaponsPage::GroupUnder(const FVector2f& Screen, const FVector2f& At) const
{
	using namespace WeaponsPage;
	if (View == EView::Classes && !bEdit) return INDEX_NONE;
	const float F = Scale(Screen);
	if (bEdit)
	{
		const FVector2f D = (At - Spot(Screen, FVector2f(960.f, GunsAt))) / F;
		if (D.Y > -34.f && D.Y < 28.f) for (const FLine& Each : LinesAcross()) if (Each.Row == INDEX_NONE && Each.Much > 0.5f && D.X >= Each.At && D.X < Each.At + Each.Size) return Each.Group;
		return INDEX_NONE;
	}
	const float Y = (At.Y - Spot(Screen, FVector2f(0.f, ListTop)).Y) / F;
	if (At.X > (Left + 440.f) * F || At.X < (Left - 60.f) * F) return INDEX_NONE;
	for (const FLine& Each : LinesDown()) if (Each.Row == INDEX_NONE && Y >= Each.At && Y < Each.At + Each.Size) return Each.Group;
	return INDEX_NONE;
}

void UWeaponsPage::ChooseGroup(int32 Which)
{
	if (Rows.IsValidIndex(Gun) && GroupOf(Rows[Gun].Key) == Which) return;
	int32 To = Listed.Contains(LastOf[Which]) ? LastOf[Which] : INDEX_NONE;
	for (int32 i = 0; To == INDEX_NONE && i < Listed.Num(); ++i) if (GroupOf(Rows[Listed[i]].Key) == Which) To = Listed[i];
	if (To != INDEX_NONE) ChooseGun(To);
}

int32 UWeaponsPage::PaintAt() const
{
	return Places.Num() && Places.Last().bPaint ? Places.Num() - 1 : INDEX_NONE;
}

void UWeaponsPage::ToCamos()
{
	if (!bEdit || bCamos || PaintAt() == INDEX_NONE) return;
	if (bPlace) ClosePlace();
	bCamos = true;
	ChoosePlace(PaintAt(), false);
}

void UWeaponsPage::ToPlaces(int32 Which)
{
	if (!bEdit || IsExtra() || Places.Num() < 2) return;
	if (Which == INDEX_NONE) Which = FMath::Max(0, Places.IndexOfByPredicate([](const FPlace& Each) { return Each.Slot == EAttachSlot::Optic; }));
	const bool bWas = bCamos;
	bCamos = false;
	ChoosePlace(Which, false);
	if (bWas && Stage) { Stage->Paint(OnStage(UGunSetups::Get(this)->CamoOf(Rows[Gun].Key))); Count(); }   // a camo that was only looked at is off again
}

void UWeaponsPage::LoadCoats()
{
	// The first look at a paint would hold up everything for a moment, just when the row moves
	TArray<FSoftObjectPath> Paths;
	if (IsGloves()) for (const FGloves::FLook& Each : FGloves::All()) Paths.Emplace(FGloves::LookPath(Each.Key));
	else if (IsExtra()) for (const KnifeLook::FFinish& Each : KnifeLook::Finishes()) Paths.Emplace(KnifeLook::PaintPath(Each.Key));
	else
	for (const FItem& Each : Places[PaintAt()].Items) if (!Each.Camo.IsNone()) Paths.Emplace(FString::Printf(TEXT("/Game/BluePrints/Weapon/Camos/M_Camo_%s.M_Camo_%s"), *Each.Camo.ToString(), *Each.Camo.ToString()));
	if (Paths.IsEmpty()) return;
	// What is beside the one that is on comes first
	if (!IsExtra())
	{
		const int32 On = Places[PaintAt()].On;
		TArray<FSoftObjectPath> Sorted;
		for (int32 Far = 0; Far <= Paths.Num() + 1; ++Far)
			for (const int32 At : { On - 1 + Far, On - 1 - Far }) if (Paths.IsValidIndex(At)) Sorted.AddUnique(Paths[At]);
		if (Sorted.Num() == Paths.Num()) Paths = MoveTemp(Sorted);
	}
	Coats = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateWeakLambda(this, [this, Paths]
	{
		TArray<UMaterialInterface*> Paints;
		for (const FSoftObjectPath& Each : Paths) if (UMaterialInterface* Paint = Cast<UMaterialInterface>(Each.ResolveObject())) Paints.Add(Paint);
		if (Stage) Stage->Warm(Paints);
	}));
}

const TCHAR* UWeaponsPage::KindName(int32 Kind) const
{
	return IsGloves() ? FGloves::ShapeTitle(Kind) : IsExtra() ? KnifeLook::All()[Kind].Title : WeaponsPage::Kinds[Kind];
}

void UWeaponsPage::SetCard(FItem& Of, const FString& Name)
{
	const FString Path = IsGloves() ? FString(TEXT("/Game/BluePrints/Characters/Gloves/Cards/T_Card_")) : FString(TEXT("/Game/BluePrints/Weapon/Knives/Cards/T_Knife_"));
	UTexture2D* Picture = LoadObject<UTexture2D>(nullptr, *(Path + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Picture == nullptr) return;
	Of.Picture.SetResourceObject(Picture);
	Of.Picture.DrawAs = ESlateBrushDrawType::RoundedBox;
	Of.Picture.OutlineSettings = FSlateBrushOutlineSettings(5.f);
	Of.Size = WeaponsPage::Card;
	Kept.AddUnique(Picture);
}

void UWeaponsPage::GreyOut(FItem& Of)
{
	UObject* Picture = Of.Picture.GetResourceObject();
	if (Of.bOpen || Picture == nullptr) return;
	TObjectPtr<UMaterialInstanceDynamic>& Grey = Greys.FindOrAdd(Picture);
	if (Grey == nullptr)
	{
		UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BluePrints/HUD/WeaponIcons/M_CardLocked.M_CardLocked"), nullptr, LOAD_NoWarn | LOAD_Quiet);   // docs/weapons/make_card_locked.py
		if (Look == nullptr) return;
		Grey = UMaterialInstanceDynamic::Create(Look, this);
		Grey->SetTextureParameterValue(TEXT("Picture"), Cast<UTexture>(Picture));
	}
	Of.Picture.SetResourceObject(Grey);
}

FString UWeaponsPage::HintOf(const UWeaponAttachment* What)
{
	return What ? What->Note : FString();   // docs/weapons/attachment_stats.py
}

void UWeaponsPage::ReadPlaces()
{
	PlacesOf = Gun;
	Places.Reset();
	const AWeapon* Plain = GunSetup::ClassOf(Rows[Gun].Key).GetDefaultObject();
	const ULevelSubsystem* Levels = GetGameInstance()->GetSubsystem<ULevelSubsystem>();
	if (Plain == nullptr && !IsExtra()) return;
	const FString& Key = Rows[Gun].Key;
	const TArray<FUnlock>& Table = Levels->GetTable(Key);
	const FThings On = UGunSetups::Get(this)->On(Key);
	if (Plain) for (const WeaponsPage::FSlotLook& Look : WeaponsPage::Slots)
	{
		FPlace One;
		One.Slot = Look.Slot;
		One.Name = Look.Name;
		One.Label = Look.Label;
		One.bAbove = Look.bAbove;
		bool bOwn = false;
		auto Add = [&](UWeaponAttachment* What, const FString& Name, const FUnlock& Goal)
		{
			FItem& New = One.Items.AddDefaulted_GetRef();
			New.What = What;
			New.Name = Name.ToUpper();
			New.Hint = HintOf(What);
			New.Goal = Goal;
			New.bOpen = What == nullptr || Levels->IsOpen(Key, GunSetup::IdOf(What));
			New.Rank = WeaponsPage::RankOf(What);
			New.Kind = New.Rank / 100;
			if (What && What->Icon)
			{
				New.Picture.SetResourceObject(What->Icon);
				New.Size = FVector2f(What->Icon->GetSizeX(), What->Icon->GetSizeY());
				Kept.AddUnique(What->Icon);
			}
		};
		TArray<UWeaponAttachment*> Fits;
		for (const FAttachMount& Mount : Plain->Mounts)
		{
			if (Mount.Slot != Look.Slot) continue;
			bOwn |= Mount.Replaces.Num() > 0 || !Mount.ReplacesSlot.IsNone();
			for (const FAttachFit& Fit : Mount.Fits) if (Fit.What && !Plain->Bare.Contains(Fit.What)) Fits.Add(Fit.What);
		}
		if (Fits.Num() == 0) continue;
		bOwn |= Look.Slot == EAttachSlot::Magazine;
		const TObjectPtr<UWeaponAttachment>* Own = Plain->Bare.FindByPredicate([&Look](const UWeaponAttachment* Each) { return Each && Each->Slot == Look.Slot; });
		Add(nullptr, Own ? TEXT("IRON SIGHTS") : !bOwn ? TEXT("NOTHING") : Look.Slot == EAttachSlot::Stock ? TEXT("STANDARD STOCK") : TEXT("STANDARD"), FUnlock());
		if (UTexture2D* Icon = Own ? (*Own)->Icon.Get() : nullptr)
		{
			One.Items[0].Picture.SetResourceObject(Icon);
			One.Items[0].Size = FVector2f(Icon->GetSizeX(), Icon->GetSizeY());
			Kept.AddUnique(Icon);
		}
		// What can be opened, in that order. What is not in the table is not given out
		for (const FUnlock& Each : Table) if (!Each.bCamo) for (UWeaponAttachment* What : Fits) if (GunSetup::IdOf(What) == Each.Id) Add(What, Each.Name, Each);
		if (Table.Num() == 0) for (UWeaponAttachment* What : Fits) if (!What->GetName().StartsWith(TEXT("DA_Under_"))) Add(What, What->Label, FUnlock());
		if (One.Items.Num() < 2) continue;
		// What can be used on the left, what cannot yet on the right, both in the same order: what is opened moves over to its own kind. The empty place stays at the front
		One.Items.StableSort([](const FItem& A, const FItem& B)
		{
			auto Key = [](const FItem& Each) { return Each.What == nullptr ? 0 : Each.Kind + (Each.bOpen ? 0 : 1000); };
			return Key(A) < Key(B);   // and in each kind from quick to long, as in the table
		});
		for (int32 i = 1; i < One.Items.Num(); ++i) if (On.Contains(One.Items[i].What)) One.On = i;
		Places.Add(MoveTemp(One));
	}
	// The paint
	FPlace Paint;
	Paint.bPaint = true;
	Paint.Slot = WeaponsPage::NoSlot;
	Paint.Name = TEXT("CAMO");

	Paint.Items.AddDefaulted_GetRef().Name = IsGloves() ? TEXT("STANDARD GLOVES") : IsExtra() ? KnifeLook::All()[0].Title : TEXT("AS IT WAS MADE");
	if (IsExtra()) SetCard(Paint.Items[0], IsGloves() ? FGloves::Issued.ToString() : FString(TEXT("field")));
	int32 Work = 0;   // the table goes from the quickest to the longest: ten of them to a stretch
	for (const FUnlock& Each : Table)
	{
		FName Knife, Finish;
		if (!Each.bCamo || !(IsGloves() ? FGloves::Has(*Each.Id) : IsExtra() ? KnifeLook::Read(Each.Id, Knife, Finish) : UGunPaint::Find(*Each.Id) != nullptr)) continue;
		FItem& New = Paint.Items.AddDefaulted_GetRef();
		New.Camo = *Each.Id;
		New.Name = Each.Name.ToUpper();
		New.Hint = WeaponsPage::DoesOf(New.Camo);
		New.Goal = Each;
		New.bOpen = Levels->IsOpen(Key, Each.Id);
		if (IsExtra())   // by the kind of knife or the cut of the glove, as the game lists them
		{
			if (IsGloves()) New.Kind = FGloves::All().FindByPredicate([&Each](const FGloves::FLook& Look) { return Each.Id == Look.Key; })->Shape;
			else New.Kind = KnifeLook::All().IndexOfByPredicate([Knife](const FKnifeShape& Shape) { return Knife == Shape.Key; });
			SetCard(New, Each.Id.Replace(TEXT("."), TEXT("_")));
			GreyOut(New);
			continue;
		}
		New.Kind = Each.By == FUnlock::Pack ? 3 : FMath::Min(Work++ / 10, 2);
		if (UTexture2D* Swatch = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/Camos/T_Camo_%s.T_Camo_%s"), *Each.Id, *Each.Id), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			New.Picture.SetResourceObject(Swatch);
			New.Picture.DrawAs = ESlateBrushDrawType::RoundedBox;
			New.Picture.OutlineSettings = FSlateBrushOutlineSettings(5.f);
			New.Size = WeaponsPage::Card;
			Kept.AddUnique(Swatch);
			GreyOut(New);
		}
	}
	Paint.Items.StableSort([](const FItem& A, const FItem& B)   // in each kind what they have first, then from quick to long, as in the table
	{
		return A.Kind != B.Kind ? A.Kind < B.Kind : A.Camo.IsNone() != B.Camo.IsNone() ? A.Camo.IsNone() : A.bOpen && !B.bOpen;
	});
	const FName Has = UGunSetups::Get(this)->CamoOf(Key);
	for (int32 i = 1; i < Paint.Items.Num(); ++i) if (Paint.Items[i].Camo == Has) Paint.On = i;
	if (Paint.Items.Num() > 1) Places.Add(MoveTemp(Paint));
}

FName UWeaponsPage::Coat() const
{
	return bEdit && Places.IsValidIndex(Place) && Places[Place].bPaint && Places[Place].Items.IsValidIndex(Item) ? Places[Place].Items[Item].Camo : UGunSetups::Get(this)->CamoOf(Rows[Gun].Key);
}

FThings UWeaponsPage::Wearing(int32 InPlace, int32 Which) const
{
	const AWeapon* Plain = GunSetup::ClassOf(Rows[Gun].Key).GetDefaultObject();
	UWeaponAttachment* New = Places.IsValidIndex(InPlace) && Places[InPlace].Items.IsValidIndex(Which) ? Places[InPlace].Items[Which].What : nullptr;
	FThings Things;
	for (int32 i = 0; i < Places.Num(); ++i)
	{
		UWeaponAttachment* What = i == InPlace ? New : Places[i].Items[Places[i].On].What;
		if (What && (i == InPlace || !GunSetup::Clash(*Plain, What, New))) Things.Add(What);
	}
	return Things;
}

void UWeaponsPage::ChoosePlace(int32 New, bool bOpenIt)
{
	const int32 Num = bCamos || PaintAt() == INDEX_NONE ? Places.Num() : Places.Num() - 1;   // the camos have their own side
	if (Num == 0) return;
	Place = (New + Num) % Num;
	Item = Places[Place].On;
	Scroll = ScrollTo = RowTo(Item);
	ScrollSpeed = 0.f;
	bWheeled = false;
	CoatDue = 0.0;
	Hover = INDEX_NONE;
	Note.Reset();
	if (!bOpenIt && !bCamos) return;
	bPlace = !bCamos;
	if (Stage) { Stage->LookAt(Places[Place].bPaint ? TOptional<EAttachSlot>() : Places[Place].Slot); Stage->Dress(Wearing(Place, Item)); Stage->Paint(OnStage(Coat())); }
	Count();
}

void UWeaponsPage::Try(int32 New)
{
	if (!Places.IsValidIndex(Place) || !Places[Place].Items.IsValidIndex(New) || New == Item) return;
	Item = New;
	Note.Reset();
	if (Stage == nullptr) return;
	if (Places[Place].bPaint) { CoatDue = FPlatformTime::Seconds() + 0.09; return; }
	Stage->LookAt(Places[Place].Slot);
	Stage->Dress(Wearing(Place, Item));
	Count();
}

void UWeaponsPage::Keep(const FThings& Things)
{
	for (FPlace& Each : Places)
	{
		if (Each.bPaint) continue;
		const int32 Was = Each.On;
		Each.On = 0;
		for (int32 i = 1; i < Each.Items.Num(); ++i) if (Things.Contains(Each.Items[i].What)) Each.On = i;
		if (Was && !Each.On && &Each != &Places[Place]) Note = Each.Items[Was].Name + TEXT(" CAME OFF, NO ROOM FOR BOTH");
	}
	UGunSetups::Get(this)->Put(Rows[Gun].Key, Things);
	if (Stage) Stage->Dress(Things);
	Count();
	Changed = FPlatformTime::Seconds();
}

void UWeaponsPage::Take()
{
	if (!Places.IsValidIndex(Place)) return;
	FPlace& Here = Places[Place];
	if (!Here.Items[Item].bOpen) { Refused = FPlatformTime::Seconds(); return; }
	Note.Reset();
	if (Here.bPaint)
	{
		CoatDue = 0.0;
		if (Here.On == Item) { if (Stage) Stage->Paint(OnStage(Coat())); return; }   // it is on already and stays on. The empty one or X takes it off
		Here.On = Item;
		UGunSetups::Get(this)->PutCamo(Rows[Gun].Key, Here.Items[Item].Camo);
		if (Stage) Stage->Paint(OnStage(Coat()));
		Changed = FPlatformTime::Seconds();
		return;
	}
	if (Here.On == Item) return;   // it stays on: the empty one or X takes it off
	Keep(Wearing(Place, Item));
}

void UWeaponsPage::Strip()
{
	if (Places.Num() == 0) return;
	Note.Reset();
	if (Places[Place].bPaint) { Item = 0; Take(); return; }   // only the paint
	Item = 0;
	Keep({});
	Note.Reset();
}

// ---------------------------------------------------------------- where things are

FVector2f UWeaponsPage::Spot(const FVector2f& Screen, const FVector2f& On1920) const
{
	return Screen * 0.5f + (On1920 - FVector2f(960.f, 540.f)) * Scale(Screen);
}

float UWeaponsPage::RowTo(float Cell) const
{
	using namespace WeaponsPage;
	const int32 Num = Places.IsValidIndex(Place) ? Places[Place].Items.Num() : 0;
	const float Fit = StripHalf * 2.f / CellWide;
	return Num <= Fit ? (Num - 1) * 0.5f : FMath::Clamp(Cell, Fit * 0.5f - 0.5f, Num - Fit * 0.5f - 0.5f);
}

void UWeaponsPage::StepPlace(int32 Aside, int32 Down)
{
	// The nearest one that way, as they stand on the screen
	const FVector2f Way(Aside, Down), From = Places[Place].Label;
	int32 Best = INDEX_NONE;
	float Least = 1e9f;
	for (int32 i = 0; i < Places.Num(); ++i)
	{
		const FVector2f To = Places[i].Label - From;
		const float Along = To | Way, Off = FMath::Abs(To.X * Way.Y - To.Y * Way.X);
		if (i == Place || Places[i].bPaint || Along < 30.f) continue;
		if (const float Far = Along + Off * (Aside ? 1.6f : 0.6f); Far < Least) { Least = Far; Best = i; }
	}
	if (Best != INDEX_NONE) ChoosePlace(Best, false);
}

float UWeaponsPage::CellAt(const FVector2f& Screen, int32 Which) const
{
	using namespace WeaponsPage;
	return Screen.X * 0.5f + (Which - Scroll - 0.5f) * CellWide * Scale(Screen);
}

int32 UWeaponsPage::RowUnder(const FVector2f& Screen, const FVector2f& At) const
{
	using namespace WeaponsPage;
	const float F = Scale(Screen), Y = (At.Y - Spot(Screen, FVector2f(0.f, ListTop)).Y) / F;
	const int32 Row = FMath::FloorToInt(Y / RowHigh);
	if (At.X > (Left + 440.f) * F || At.X < (Left - 60.f) * F) return INDEX_NONE;
	if (View == EView::Classes) return Row >= 0 && Row < GunClasses::Num ? Row : INDEX_NONE;
	for (const FLine& Each : LinesDown()) if (Each.Row != INDEX_NONE && Each.Much > 0.9f && Y >= Each.At && Y < Each.At + Each.Size) return Each.Row;
	return INDEX_NONE;
}

int32 UWeaponsPage::PlaceUnder(const FVector2f& Screen, const FVector2f& At) const
{
	const float F = Scale(Screen);
	if (!bEdit || bCamos) return INDEX_NONE;
	for (int32 i = 0; i < Places.Num(); ++i)
	{
		if (Places[i].bPaint) continue;
		const FVector2f D = (At - Spot(Screen, Places[i].Label)) / F;
		if (FMath::Abs(D.X) < 118.f && FMath::Abs(D.Y) < 32.f) return i;
	}
	return INDEX_NONE;
}

FVector2f UWeaponsPage::CardAt(int32 Which, float& Size, float& Seen) const
{
	using namespace WeaponsPage;
	const float Way = Which - Slide, Far = FMath::Abs(Way);
	Size = FMath::Lerp(1.f, Least, FMath::SmoothStep(0.f, 1.f, Far));
	Seen = 1.f - FMath::SmoothStep(InSight - 2.4f, InSight, Far);
	return FVector2f(960.f + FMath::Sign(Way) * (FMath::Min(Far, 1.f) * CardNext + FMath::Max(Far - 1.f, 0.f) * CardApart), RowMid);
}

int32 UWeaponsPage::KindUnder(const FVector2f& Screen, const FVector2f& At) const
{
	const FVector2f D = (At - Spot(Screen, FVector2f(960.f, WeaponsPage::HeadMid + 8.f))) / Scale(Screen);
	const int32 Kind = FMath::FloorToInt(D.X / WeaponsPage::HeadWide + NumKinds() * 0.5f);
	return RowUp() && FMath::Abs(D.Y) < 26.f && Kind >= 0 && Kind < NumKinds() ? Kind : INDEX_NONE;
}

void UWeaponsPage::ChooseKind(int32 Kind)
{
	const TArray<FItem>& All = Places[PaintAt()].Items;
	const int32 On = Places[PaintAt()].On;
	if (All.IsValidIndex(On) && All[On].Kind == Kind && All[Item].Kind != Kind) { Try(On); return; }   // the one that is worn, if it is one of them
	for (int32 i = 0; i < All.Num(); ++i) if (All[i].Kind == Kind && !All[i].Camo.IsNone()) { Try(i); return; }
}

int32 UWeaponsPage::GunUnder(const FVector2f& Screen, const FVector2f& At) const
{
	const FVector2f D = (At - Spot(Screen, FVector2f(960.f, WeaponsPage::GunsAt))) / Scale(Screen);
	if (bEdit && Listed.Num() > 1 && D.Y > -34.f && D.Y < 28.f) for (const FLine& Each : LinesAcross()) if (Each.Row != INDEX_NONE && Each.Much > 0.5f && D.X >= Each.At && D.X < Each.At + Each.Size) return Each.Row;
	return INDEX_NONE;
}

int32 UWeaponsPage::TabUnder(const FVector2f& Screen, const FVector2f& At) const
{
	const FVector2f D = (At - Spot(Screen, FVector2f(960.f, WeaponsPage::TabsAt))) / Scale(Screen);
	return !bEdit || IsExtra() || PaintAt() == INDEX_NONE || FMath::Abs(D.Y) > 28.f || D.X < -210.f || D.X > 150.f ? INDEX_NONE : D.X > 0.f;
}

void UWeaponsPage::StepCard(int32 Aside, int32 Down)
{
	Hover = INDEX_NONE;
	const TArray<FItem>& All = Places[Place].Items;
	if (Aside) Try(FMath::Clamp(Item + Aside, 0, All.Num() - 1));
	else for (int32 Kind = All[Item].Kind + Down; Kind >= 0 && Kind < NumKinds(); Kind += Down)   // the next kind there is
		if (All.ContainsByPredicate([Kind](const FItem& Each) { return Each.Kind == Kind && !Each.Camo.IsNone(); })) { ChooseKind(Kind); return; }
}

bool UWeaponsPage::OnStrip(const FVector2f& Screen, const FVector2f& At) const
{
	if (RowUp())
	{
		const FVector2f D = (At - Spot(Screen, FVector2f(960.f, 0.f))) / Scale(Screen);
		return FMath::Abs(D.Y - WeaponsPage::RowMid) < WeaponsPage::Card.Y * 0.5f + 8.f && FMath::Abs(D.X) < 900.f;
	}
	if (!StripUp()) return false;
	const float Y = (At.Y - Spot(Screen, FVector2f(0.f, WeaponsPage::StripTop)).Y) / Scale(Screen);
	return Y > -6.f && Y < WeaponsPage::StripHigh + 6.f && FMath::Abs(At.X - Screen.X * 0.5f) < WeaponsPage::StripHalf * Scale(Screen);
}

int32 UWeaponsPage::ItemUnder(const FVector2f& Screen, const FVector2f& At) const
{
	if (!Places.IsValidIndex(Place) || !OnStrip(Screen, At)) return INDEX_NONE;
	if (RowUp())
	{
		for (int32 i = 0; i < Places[PaintAt()].Items.Num(); ++i)
		{
			float Size, Seen;
			const FVector2f D = (At - Spot(Screen, CardAt(i, Size, Seen))) / Scale(Screen), Half = WeaponsPage::Card * Size * 0.5f + FVector2f(5.f);
			if (Seen > 0.2f && FMath::Abs(D.X) < Half.X && FMath::Abs(D.Y) < Half.Y) return i;
		}
		return INDEX_NONE;
	}
	const int32 Which = FMath::FloorToInt((At.X - CellAt(Screen, 0)) / (WeaponsPage::CellWide * Scale(Screen)));
	return Places[Place].Items.IsValidIndex(Which) ? Which : INDEX_NONE;
}

// ---------------------------------------------------------------- hands

FReply UWeaponsPage::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FVector2f S(Geometry.GetLocalSize()), At(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	if (bDrag && Stage)
	{
		// The arrow is hidden and held meanwhile, so the edge of the screen stops nobody: only how far the hand moved counts
		const FVector2f Way = FVector2f(Event.GetCursorDelta()) / FMath::Max((float)Geometry.GetAbsoluteSize().Y, 1.f) * 230.f;
		Stage->Turn(FVector2f(-Way.X, Way.Y));
		Dragged += Way.Size();
		return FReply::Handled();
	}
	if ((At - Last).SizeSquared() < 0.25f) return FReply::Handled();
	bPad = false;
	if (!bEdit && View == EView::Classes)
	{
		Over = RowUnder(S, At);
		if (const int32 Which = PartUnder(S, At, Tile); Which != INDEX_NONE) Part = Which;
	}
	else if (OverGroup = GroupUnder(S, At); OverGroup != INDEX_NONE) { OverGun = INDEX_NONE; if (bEdit) Hover = INDEX_NONE; }
	else if (!bEdit) { if (const int32 Row = RowUnder(S, At); Row != INDEX_NONE) ChooseGun(Row); }
	else if (OverGun = GunUnder(S, At); OverGun != INDEX_NONE) Hover = INDEX_NONE;
	else if (!bPlace)
	{
		Hover = ItemUnder(S, At);   // the row moves, so only a click chooses
		if (const int32 Which = PlaceUnder(S, At); Which != INDEX_NONE && Which != Place) ToPlaces(Which);
	}
	else if (const int32 Which = ItemUnder(S, At); Which != INDEX_NONE) Try(Which);
	else if (Places.IsValidIndex(Place) && OnStrip(S, Last)) Try(Places[Place].On);   // off the strip again: as it is
	Last = At;
	return FReply::Handled();
}

FReply UWeaponsPage::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	FReply Mine = FReply::Handled().SetUserFocus(TakeWidget(), EFocusCause::Mouse);
	if (Event.GetEffectingButton() == EKeys::RightMouseButton || Event.GetEffectingButton() == EKeys::ThumbMouseButton) { Leave(); return Mine; }
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return Mine;
	const FVector2f S(Geometry.GetLocalSize()), At(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	Last = At;
	if (!bEdit)
	{
		if (const int32 Head = HeadUnder(S, At); Head != INDEX_NONE) { SetView(Head ? EView::Classes : EView::Guns); return Mine; }
		const int32 Row = RowUnder(S, At);
		if (View == EView::Classes)
		{
			if (Row != INDEX_NONE) { ChooseClass(Row); return Mine; }
			if (const int32 Which = PartUnder(S, At, Tile); Which != INDEX_NONE)
			{
				Part = Which;
				if (Tile != INDEX_NONE) { OpenTile(Tile); return Mine; }
				if (Which != Big) { UsePart(); return Mine; }   // the big one can be turned as well: a click is known when the button comes up
			}
		}
		else if (Row != INDEX_NONE) { ChooseGun(Row); OpenGun(); return Mine; }
		else if (const int32 Group = GroupUnder(S, At); Group != INDEX_NONE) { ChooseGroup(Group); return Mine; }
	}
	else
	{
		if (const int32 Which = GunUnder(S, At); Which != INDEX_NONE) { ChooseGun(Which); return Mine; }
		if (const int32 Which = GroupUnder(S, At); Which != INDEX_NONE) { ChooseGroup(Which); return Mine; }
		if (const int32 Which = TabUnder(S, At); Which != INDEX_NONE) { if (Which == 0 && bPlace) ClosePlace(); else if (Which == 0 && bCamos) ToPlaces(); else if (Which == 1) ToCamos(); return Mine; }
		if (const int32 Which = PlaceUnder(S, At); Which != INDEX_NONE)
		{
			if (bPlace && Which == Place) { ClosePlace(); return Mine; }   // a second press puts it away again
			ToPlaces(Which);
			ChoosePlace(Which);
			return Mine;
		}
		if (const int32 Which = KindUnder(S, At); Which != INDEX_NONE) { ChooseKind(Which); return Mine; }
		if (const int32 Which = ItemUnder(S, At); Which != INDEX_NONE)
		{
			// A camo that is open goes on at once. One that is not comes to the middle, to be looked at
			const bool bWas = Which == Item;
			Try(Which);
			if (!bCamos || bWas || (Places[Place].Items[Which].bOpen && Places[Place].On != Which)) Take();
			return Mine;
		}
	}
	bDrag = true;
	Dragged = 0.f;
	if (Stage) Stage->Hold(true);
	return Mine.CaptureMouse(TakeWidget()).UseHighPrecisionMouseMovement(TakeWidget());
}

FReply UWeaponsPage::NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FVector2f S(Geometry.GetLocalSize()), At(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	if (bEdit && Stage && Event.GetEffectingButton() == EKeys::LeftMouseButton && PlaceUnder(S, At) == INDEX_NONE && ItemUnder(S, At) == INDEX_NONE && GunUnder(S, At) == INDEX_NONE && GroupUnder(S, At) == INDEX_NONE) { Stage->Reset(); return FReply::Handled(); }
	return NativeOnMouseButtonDown(Geometry, Event);
}

FReply UWeaponsPage::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDrag || Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Handled();
	bDrag = false;
	if (Stage) Stage->Hold(false);
	if (!bEdit && Dragged < 1.f)   // a click on the gun itself
	{
		int32 On = INDEX_NONE;
		if (View == EView::Guns) OpenGun();
		else if (PartUnder(FVector2f(Geometry.GetLocalSize()), Last, On) == Big) UsePart();
	}
	return FReply::Handled().ReleaseMouseCapture();
}

FReply UWeaponsPage::NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FVector2f S(Geometry.GetLocalSize()), At(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	const float Way = Event.GetWheelDelta() > 0.f ? 1.f : -1.f;
	if (!bEdit && (RowUnder(S, At) != INDEX_NONE || GroupUnder(S, At) != INDEX_NONE)) { if (View != EView::Classes) StepGun(-(int32)Way); }
	else if (RowUp() && OnStrip(S, At)) StepCard(-(int32)Way, 0);
	else if (GunUnder(S, At) != INDEX_NONE || GroupUnder(S, At) != INDEX_NONE) StepGun(-(int32)Way);
	else if (bEdit && OnStrip(S, At) && Places.IsValidIndex(Place))
	{
		ScrollTo = RowTo(ScrollTo - Event.GetWheelDelta() * 2.f);
		bWheeled = true;
	}
	else if (Stage) Stage->Zoom(Way);
	return FReply::Handled();
}

FReply UWeaponsPage::NativeOnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event)
{
	const FKey Key = Event.GetKey();
	const float Value = FMath::Abs(Event.GetAnalogValue()) < 0.18f ? 0.f : Event.GetAnalogValue();
	if (Key == EKeys::Gamepad_RightX) Stick.X = Value;
	else if (Key == EKeys::Gamepad_RightY) Stick.Y = Value;
	else if (Key == EKeys::Gamepad_RightTriggerAxis) Pull = Value;
	else if (Key == EKeys::Gamepad_LeftTriggerAxis) Pull = -Value;
	else return FReply::Handled();
	if (Value != 0.f) bPad = true;
	return FReply::Handled();
}

FReply UWeaponsPage::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	auto Any = [&Key](std::initializer_list<FKey> Keys) { for (const FKey& Each : Keys) if (Key == Each) return true; return false; };
	bPad = Key.IsGamepadKey();
	const bool bUp = Any({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up }), bDown = Any({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down });
	const bool bLeft = Any({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left }), bRight = Any({ EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right });
	const bool bYes = Any({ EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom });
	if (bLeaving) return FReply::Handled();
	if (bNaming)
	{
		UGunClasses* Classes = UGunClasses::Get(this);
		FString& Name = Classes->Change(Classes->GetChosen()).Name;
		if (Key == EKeys::BackSpace) Name.LeftChopInline(1);
		else if (Any({ EKeys::Enter, EKeys::Escape, EKeys::F2 }) || bPad)
		{
			Name.TrimStartAndEndInline();
			if (Name.IsEmpty() || Key == EKeys::Escape) Name = WasNamed;
			bNaming = false;
			Classes->Save();
		}
		return FReply::Handled();
	}
	if (Any({ EKeys::Escape, EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right })) Leave();
	else if (Any({ EKeys::R, EKeys::Gamepad_RightThumbstick })) { if (Stage) Stage->Reset(); }
	else if (const bool bBefore = Any({ EKeys::Q, EKeys::Gamepad_LeftShoulder }); bBefore || Any({ EKeys::E, EKeys::Gamepad_RightShoulder }))
	{
		if (!bEdit && HasClasses()) SetView(bBefore ? EView::Guns : EView::Classes);
		else StepGun(bBefore ? -1 : 1);
	}
	else if (!bEdit && View == EView::Classes)
	{
		static const FKey Numbers[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five };
		const int32 Now = UGunClasses::Get(this)->GetChosen();
		Tile = INDEX_NONE;
		if (bUp || bDown) ChooseClass(Now + (bUp ? -1 : 1));
		else if (bLeft || bRight) do Part = (Part + (bLeft ? -1 : 1) + NumParts) % NumParts; while (PartKey(Part).IsEmpty());
		else if (Event.IsRepeat()) return FReply::Handled();
		else if (bYes) UsePart();
		else if (Key == EKeys::F2) { bNaming = true; WasNamed = UGunClasses::Get(this)->At(Now).Name; }
		else for (int32 i = 0; i < GunClasses::Num; ++i) if (Key == Numbers[i]) ChooseClass(i);
	}
	else if (!bEdit)
	{
		if (bUp) StepGun(-1);
		else if (bDown || Key == EKeys::Tab) StepGun(1);
		else if (bYes || bRight) { if (!Event.IsRepeat()) OpenGun(); }
	}
	else if (Places.IsValidIndex(Place))
	{
		const int32 Num = Places[Place].Items.Num();
		if (Any({ EKeys::Tab, EKeys::Gamepad_FaceButton_Top })) { if (!Event.IsRepeat()) { if (bCamos) ToPlaces(); else ToCamos(); } }
		else if (bCamos && (bUp || bDown || bLeft || bRight)) StepCard(int32(bRight) - int32(bLeft), int32(bDown) - int32(bUp));
		else if (!bCamos && !bPlace && (bUp || bDown || bLeft || bRight)) StepPlace(int32(bRight) - int32(bLeft), bLeft || bRight ? 0 : int32(bDown) - int32(bUp));
		else if (!bCamos && !bPlace && bYes) { if (!Event.IsRepeat()) ChoosePlace(Place); }
		else if (bUp) ChoosePlace(Place - 1);
		else if (bDown) ChoosePlace(Place + 1);
		else if (bLeft || bRight) { Try(FMath::Clamp(Item + (bRight ? 1 : -1), 0, Num - 1)); ScrollTo = RowTo(Item); bWheeled = false; }
		else if (bYes) { if (!Event.IsRepeat()) Take(); }
		else if (Any({ EKeys::X, EKeys::Delete, EKeys::Gamepad_FaceButton_Left })) { if (!Event.IsRepeat()) Strip(); }
	}
	return FReply::Handled();
}

void UWeaponsPage::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	APlayerController* PC = GetOwningPlayer();
	if (PC == nullptr) return;
	if (!HasUserFocus(PC)) SetUserFocus(PC);
	const bool bBlack = Stage == nullptr || bLeaving;
	Cover = FMath::Clamp(Cover + Dt / (bBlack ? 0.16f : -0.4f), 0.f, 1.f);
	if (bBlack && Cover >= 1.f)
	{
		if (bLeaving) { RemoveFromParent(); return; }
		const ULevelSubsystem* Levels = GetGameInstance()->GetSubsystem<ULevelSubsystem>();
		for (FRow& Row : Rows)
		{
			if (!IsExtra(Row.Key)) Kept.Add(GunSetup::ClassOf(Row.Key));   // now, under the black: later there is no waiting for a gun
			Row.Level = Levels->GetGun(Row.Key).Level;
			for (const FUnlock& Each : Levels->GetTable(Row.Key)) { ++(Each.bCamo ? Row.AllCamos : Row.All); (Each.bCamo ? Row.Camos : Row.Open) += Levels->IsOpen(Row.Key, Each.Id); }
		}
		Stage = AGunStage::Raise(GetWorld());
		if (Stage == nullptr) { RemoveFromParent(); return; }
		GetGameInstance()->GetSubsystem<ULevelSubsystem>()->bPageOpen = true;
		MenuCamera = PC->GetViewTarget();
		if (AShooterPlayerController* Player = Cast<AShooterPlayerController>(PC))
		{
			Player->HoldView(Stage);
			const AShooterGameState* State = GetWorld()->GetGameState<AShooterGameState>();
			When = ARangeGameMode::Is(this) ? FString() : State && State->IsSearch() ? TEXT("CHANGES COUNT FROM THE NEXT MATCH ON") : TEXT("CHANGES ARE THERE WHEN YOU RESPAWN");
		}
		else PC->SetViewTarget(Stage);
		ChooseGun(0);
	}
	if (Stage == nullptr) return;
	if (PC->IsA<AShooterPlayerController>() && FPlatformTime::Seconds() > NextLook) { NextLook = FPlatformTime::Seconds() + 0.2; SetAside(true); }
	Edit = FMath::FInterpTo(Edit, bEdit ? 1.f : 0.f, Dt, 8.f);
	// Beside the list, or in the middle with room for the lines
	Wall = FMath::FInterpTo(Wall, RowUp() ? 1.f : 0.f, Dt, bPlace ? 14.f : 8.f);
	Kit = FMath::FInterpTo(Kit, !bEdit && View == EView::Classes ? 1.f : 0.f, Dt, 8.f);
	List = FMath::FInterpTo(List, !bEdit && View != EView::Classes ? 1.f : 0.f, Dt, 8.f);
	for (int32 i = 0; i < NumParts; ++i) PartLit[i] = FMath::FInterpTo(PartLit[i], i == Part ? 1.f : 0.f, Dt, 14.f);
	for (int32 i = 0; i < GunClasses::Num; ++i) ClassLit[i] = FMath::FInterpTo(ClassLit[i], i == OfClass ? 1.f : i == Over ? 0.35f : 0.f, Dt, 14.f);
	PutParts(FVector2f(Geometry.GetLocalSize()));
	if (!bEdit && View == EView::Classes) Stage->Place(FVector2f(0.30f, -0.205f), 0.46f, 0.140f);
	else Stage->Place(!bEdit ? FVector2f(0.30f, -0.012f) : bCamos ? FVector2f(0.f, -0.105f) : FVector2f(0.f, 0.015f), !bEdit ? 0.50f : bCamos ? 0.58f : 0.41f);
	// Both rows get going softly, keep their speed from one step to the next and run out softly
	const int32 Paints = PaintAt(), Middle = Paints == INDEX_NONE ? 0 : Paints == Place ? Item : Places[Paints].On;   // of the camos
	FMath::CriticallyDampedSmoothing(Slide, SlideSpeed, float(Middle), 0.f, Dt, 0.13f);
	FMath::CriticallyDampedSmoothing(Scroll, ScrollSpeed, ScrollTo, 0.f, Dt, 0.12f);
	Strip01 = FMath::FInterpTo(Strip01, StripUp() ? 1.f : 0.f, Dt, 10.f);
	if (CoatDue > 0.0 && FPlatformTime::Seconds() > CoatDue && FMath::Abs(Slide - Item) < 0.7f) { CoatDue = 0.0; Stage->Paint(OnStage(Coat())); }
	if (bWheeled && FMath::Abs(Scroll - ScrollTo) < 0.12f)
	{
		bWheeled = false;
		if (const int32 Which = StripUp() ? ItemUnder(FVector2f(Geometry.GetLocalSize()), Last) : INDEX_NONE; Which != INDEX_NONE) Try(Which);
	}
	if (Paints != INDEX_NONE) Under = FMath::FInterpTo(Under, float(Places[Paints].Items[Middle].Kind), Dt, 11.f);
	if (!Stick.IsZero()) Stage->Turn(FVector2f(-Stick.X, -Stick.Y) * (90.f + 130.f * Stick.Size()) * Dt);
	for (int32 i = 0; i < FGunStats::Num; ++i) Bars[i] = FMath::FInterpTo(Bars[i], Shown.Bar[i], Dt, 9.f);
	if (Pull != 0.f) Stage->Zoom(Pull * Dt * 9.f);
	const int32 InGroup = Rows.IsValidIndex(Gun) ? GroupOf(Rows[Gun].Key) : INDEX_NONE;
	if (InGroup != INDEX_NONE) LastOf[InGroup] = Gun;
	for (int32 i = 0; i < NumGroups; ++i)
	{
		GroupOpen[i] = Stage ? FMath::Clamp(GroupOpen[i] + (i == InGroup ? Dt : -Dt) / 0.26f, 0.f, 1.f) : i == InGroup;
		GroupLit[i] = FMath::FInterpTo(GroupLit[i], i == OverGroup ? 1.f : 0.f, Dt, 14.f);
	}
	for (int32 i = 0; i < Rows.Num(); ++i) Rows[i].Lit = FMath::FInterpTo(Rows[i].Lit, i == Gun ? 1.f : i == OverGun ? 0.5f : 0.f, Dt, 14.f);
	for (int32 i = 0; i < Places.Num(); ++i) Places[i].Lit = FMath::FInterpTo(Places[i].Lit, i == Place ? 1.f : 0.f, Dt, 13.f);
	if (Places.IsValidIndex(Place)) for (int32 i = 0; i < Places[Place].Items.Num(); ++i) { float& T = Places[Place].Items[i].Lit; T = FMath::FInterpTo(T, i == Item ? 1.f : bCamos && i == Hover ? 0.6f : 0.f, Dt, 14.f); }
	if (Paints != INDEX_NONE && Paints != Place) for (int32 i = 0; i < Places[Paints].Items.Num(); ++i) { float& T = Places[Paints].Items[i].Lit; T = FMath::FInterpTo(T, i == Middle ? 1.f : i == Hover ? 0.6f : 0.f, Dt, 14.f); }
	for (int32 k = 0; k < 2; ++k) for (int32 i = 0; i < Tiles[k].Num(); ++i) Tiles[k][i].Lit = FMath::FInterpTo(Tiles[k][i].Lit, k == Part && i == Tile ? 1.f : 0.f, Dt, 14.f);
}

// ---------------------------------------------------------------- the picture

void UWeaponsPage::PaintStats(const FHudPaint& P, int32 L, FVector2f At, float F, int32 Columns) const
{
	using namespace WeaponsPage;
	using namespace HudColor;
	// White is the gun by itself, amber what it has gained, red what it costs
	const FLinearColor Loss(0.86f, 0.20f, 0.14f, 1.f);
	const FVector2f Cell = Columns > 1 ? FVector2f(212.f, 31.f) : FVector2f(0.f, 34.f);
	const float Wide = (Columns > 1 ? 180.f : 230.f) * F;
	const int32 Lines = FMath::DivideAndRoundUp((int32)FGunStats::Num, Columns);
	for (int32 i = 0; i < FGunStats::Num; ++i)
	{
		const FVector2f X = At + FVector2f(Cell.X * (i / Lines), Cell.Y * (i % Lines)) * F;
		const float Own = Bare.Bar[i], Now = Bars[i], Change = Shown.Change[i], Y = X.Y + 11.f * F;
		const bool bUp = Change >= 0.005f, bDown = Change <= -0.005f;
		P.Text(L, X, FGunStats::Name(i), Face(TEXT("Regular"), 8.5f * F, 110), With(Soft, 0.72f), 0.f, 0.5f);
		const FString Value = i == FGunStats::Magazine ? FString::FromInt(Shown.Rounds) : i == FGunStats::Reload && Columns > 1 ? FString::Printf(TEXT("%.1f s"), Shown.ReloadTime) : bUp || bDown ? FString::Printf(TEXT("%+d%%"), FMath::RoundToInt(Change * 100.f)) : FString();
		P.Text(L, X + FVector2f(Wide, 0.f), Value, Face(TEXT("BoldCondensed"), 11.f * F, 30), bUp ? Amber : bDown ? Loss : White, 1.f, 0.5f);
		P.Box(L, FVector2f(X.X, Y), FVector2f(Wide, 3.f * F), FLinearColor(1.f, 1.f, 1.f, 0.11f));
		P.Box(L + 1, FVector2f(X.X, Y), FVector2f(Wide * FMath::Min(Own, Now), 3.f * F), With(White, 0.9f));
		if (FMath::Abs(Now - Own) > 0.002f) P.Box(L + 1, FVector2f(X.X + Wide * FMath::Min(Own, Now), Y), FVector2f(Wide * FMath::Abs(Now - Own), 3.f * F), Now > Own ? Amber : With(Loss, 0.85f));
		// Where it is with what is kept, while something else is looked at
		if (FMath::Abs(Taken.Bar[i] - Shown.Bar[i]) > 0.004f) P.Box(L + 2, FVector2f(X.X + Wide * Taken.Bar[i] - F, Y - 3.f * F), FVector2f(2.f, 9.f) * F, White);
	}
}

void UWeaponsPage::PaintDial(const FHudPaint& P, int32 L, const FVector2f& Screen, float F) const
{
	// Under the gun while it turns: the edge of a turntable, seen from the side
	const float T = Stage->GetTurning();
	if (T < 0.02f) return;
	const FVector2f Mid(Screen.X * 0.5f + FMath::Lerp(324.f, 0.f, Edit) * F, Screen.Y * 0.5f + FMath::Lerp(196.f, 196.f, Edit) * F), Reach(FMath::Lerp(350.f, 330.f, Edit) * F, 34.f * F);
	const float Heading = Stage->GetHeading();
	for (int32 i = 0; i < 72; ++i)
	{
		const float Way = FMath::DegreesToRadians(i * 5.f - Heading), Front = -FMath::Cos(Way + UE_HALF_PI);
		const FVector2f Out(FMath::Cos(Way), FMath::Sin(Way));
		const bool bLong = i % 6 == 0;
		const float Shade = T * FMath::Lerp(0.05f, bLong ? 0.55f : 0.26f, FMath::Clamp(Front * 0.5f + 0.5f, 0.f, 1.f));
		P.Line(L, { Mid + Out * Reach, Mid + Out * Reach * (bLong ? 1.045f : 1.022f) + FVector2f(0.f, bLong ? 3.f : 1.5f) * F }, WeaponsPage::With(i == 0 ? HudColor::Amber : HudColor::White, i == 0 ? FMath::Max(Shade * 1.8f, 0.3f * T) : Shade), F * (i == 0 ? 2.4f : 1.2f));
	}
}

void UWeaponsPage::PaintGuns(const FHudPaint& P, int32 L, const FVector2f& Screen, float F) const
{
	// The guns one can change to, above the one that hangs there
	using namespace WeaponsPage;
	if (Listed.Num() < 2) return;
	const FSlateFontInfo Name = Face(TEXT("BoldCondensed"), 15.f * F, 80), Small = Face(TEXT("BoldCondensed"), 13.f * F, 90);
	for (const FLine& Each : LinesAcross())
	{
		const FVector2f At = Spot(Screen, FVector2f(960.f + Each.At + Each.Size * 0.5f, GunsAt));
		const float Much = Each.Much * Each.Much;
		if (Each.Row == INDEX_NONE) { P.Text(L, At, Groups[Each.Group].Name, Small, With(HudColor::White, FMath::Lerp(0.34f, 0.8f, GroupLit[Each.Group]) * Much), 0.5f, 0.5f); continue; }
		const FRow& Row = Rows[Each.Row];
		P.Text(L, At, Row.Name, Name, With(HudColor::White, FMath::Lerp(0.62f, 1.f, Row.Lit) * Much), 0.5f, 0.5f);
		const float Half = P.Measure(Row.Name, Name).X * 0.5f * (Each.Row == Gun ? Row.Lit : 0.f) * Much;
		if (Half > 0.5f) P.Box(L, At + FVector2f(-Half, 18.f * F), FVector2f(Half * 2.f, 2.f * F), HudColor::Amber);
	}
}

void UWeaponsPage::PaintTabs(const FHudPaint& P, int32 L, const FVector2f& Screen, float F) const
{
	using namespace WeaponsPage;
	if (PaintAt() == INDEX_NONE) return;   // the server has never been heard: nobody knows which camos there are
	const FSlateFontInfo Big = Face(TEXT("BoldCondensed"), 19.f * F, 90);
	const FVector2f Mid = Spot(Screen, FVector2f(960.f, TabsAt));
	const float Gap = 24.f * F, First = P.Measure(TEXT("ATTACHMENTS"), Big).X, Second = P.Measure(TEXT("CAMOS"), Big).X;
	P.Text(L, Mid + FVector2f(-Gap, 0.f), TEXT("ATTACHMENTS"), Big, FMath::Lerp(HudColor::White, With(HudColor::White, 0.40f), Wall), 1.f, 0.5f);
	P.Text(L, Mid + FVector2f(Gap, 0.f), TEXT("CAMOS"), Big, FMath::Lerp(With(HudColor::White, 0.40f), HudColor::White, Wall), 0.f, 0.5f);
	// One line under both, it slides from one to the other
	P.Box(L, FVector2f(Mid.X + FMath::Lerp(-Gap - First, Gap, Wall), Mid.Y + 21.f * F), FVector2f(FMath::Lerp(First, Second, Wall), 2.f * F), HudColor::Amber);
}

void UWeaponsPage::PaintWall(const FHudPaint& P, int32 L, const FVector2f& Screen, float F, double Time) const
{
	using namespace WeaponsPage;
	using namespace HudColor;
	const FPlace& Here = Places[PaintAt()];
	const int32 Which = Place == PaintAt() ? Item : Here.On;
	const FItem& Now = Here.Items[Which];
	const FGunState Has = GetGameInstance()->GetSubsystem<ULevelSubsystem>()->GetGun(Rows[Gun].Key).Has;
	const float All = P.Alpha, Shake = Time - Refused < 0.35 ? FMath::Sin(float(Time - Refused) * 52.f) * 5.f * F * (1.f - float(Time - Refused) / 0.35f) : 0.f;
	FHudPaint Q = P;
	Q.bGlides = true;

	// A breath of light under the one in the middle, in the colour of what it is
	const bool bPack = Now.Goal.By == FUnlock::Pack, bOwn = IsOwn(Now.Camo);
	const FLinearColor Glow = bPack ? HudColor::Rarity(Now.Goal.Rarity) : Amber;
	const FVector2f Floor = Spot(Screen, FVector2f(960.f, RowMid + Card.Y * 0.5f + 4.f));
	for (int32 k = 0; k < 10; ++k) P.Fade(L, Floor + FVector2f(-190.f, k * 3.f) * F, FVector2f(380.f, 3.f) * F, With(Glow, 0.16f * FMath::Square(1.f - k / 10.f)), { 0.f, 0.5f, 1.f, 0.5f, 0.f });

	// The ones further out first, so the middle lies on top
	for (int32 Ring = FMath::CeilToInt(InSight); Ring >= 0; --Ring)
		for (int32 i = 0; i < Here.Items.Num(); ++i)
		{
			if (FMath::RoundToInt(FMath::Abs(i - Slide)) != Ring) continue;
			const FItem& Each = Here.Items[i];
			float Large, Seen;
			const FVector2f Middle = Spot(Screen, CardAt(i, Large, Seen)) + FVector2f(i == Which ? Shake : 0.f, 0.f);
			if (Seen <= 0.f) continue;
			Q.Alpha = All * Seen;
			const float Near = (Large - Least) / (1.f - Least);   // 1 in the middle
			const FVector2f Size = Card * F * Large * (1.f + 0.05f * Each.Lit * (1.f - Near)), Corner = Middle - Size * 0.5f;
			const bool bOn = Here.On == i;
			// Theirs: in full colour. Not theirs: grey and dark, with a lock on it
			const float Bright = Each.bOpen ? FMath::Lerp(0.94f, 1.f, FMath::Max(Near, Each.Lit)) : FMath::Lerp(0.42f, 0.72f, FMath::Max(Near, Each.Lit * 0.7f));
			if (Each.Size.X > 0.f) Q.Box(L + 1, Corner, Size, FLinearColor(1.f, 1.f, 1.f, Bright), &Each.Picture);
			else
			{
				const float R = 22.f * F * Large;
				const FLinearColor Tone = bOn ? Amber : With(White, FMath::Lerp(0.45f, 1.f, FMath::Max(Near, Each.Lit)));
				Q.Ring(L + 1, Middle, R, Tone, 1.8f * F);
				Q.Line(L + 1, { Middle + FVector2f(-0.7f, 0.7f) * R, Middle + FVector2f(0.7f, -0.7f) * R }, Tone, 1.8f * F);
			}
			if (!Each.bOpen) Padlock(Q, L + 2, Middle, 11.f * F * Large, FMath::Lerp(0.78f, 1.f, FMath::Max(Near, Each.Lit)));
			const float Foot = Corner.Y + Size.Y + 6.f * F;
			if (!Each.bOpen && Each.Goal.By < FUnlock::All)   // how far it is
			{
				const float Far = FMath::Clamp(float(Has.Done(Each.Goal.By) / FMath::Max(1, Each.Goal.Need)), 0.f, 1.f);
				Q.Box(L + 1, FVector2f(Corner.X, Foot), FVector2f(Size.X, 2.f * F), With(White, 0.12f));
				if (Far > 0.f) Q.Box(L + 2, FVector2f(Corner.X, Foot), FVector2f(Size.X * Far, 2.f * F), With(Amber, FMath::Lerp(0.6f, 1.f, Near)));
			}
			else if (Each.Goal.By == FUnlock::Pack) Q.Box(L + 1, FVector2f(Corner.X, Foot), FVector2f(Size.X, 2.f * F), With(HudColor::Rarity(Each.Goal.Rarity), Each.bOpen ? 0.95f : 0.5f));
			if (bOn && Each.Size.X > 0.f)   // worn: a small tick in the corner
			{
				const float R = 9.f * F * FMath::Lerp(1.f, 1.25f, Near);
				const FVector2f Dot(Corner.X + Size.X - R * 0.4f, Corner.Y + R * 0.4f);
				Q.Box(L + 2, Dot - FVector2f(R), FVector2f(R * 2.f), Amber, FHudPaint::Disc());
				Q.Line(L + 3, { Dot + FVector2f(-0.42f, 0.02f) * R, Dot + FVector2f(-0.10f, 0.34f) * R, Dot + FVector2f(0.46f, -0.32f) * R }, FLinearColor(0.05f, 0.03f, 0.f, 1.f), 1.8f * F);
			}
		}

	// Its name, what it does, and what it takes
	const FVector2f At = Spot(Screen, FVector2f(960.f, NameAt));
	const float Fresh = 1.f - FMath::SmoothStep(0.f, 0.6f, float(Time - Changed));
	const FString Way = Now.bOpen ? FString() : GetGameInstance()->GetSubsystem<ULevelSubsystem>()->IsComing(Rows[Gun].Key, Now.Camo.ToString()) ? FString(TEXT("Earned. Yours after this match")) : WayTo(Now.Goal, Has);
	if (bPack || bOwn) P.Text(L, At + FVector2f(0.f, -31.f) * F, bPack ? FString(Rarities[FMath::Clamp(Now.Goal.Rarity, 0, 4)]) : TEXT("ONLY ON THE ") + Rows[Gun].Name, Face(TEXT("Regular"), 10.f * F, 170), Glow, 0.5f, 0.5f);
	P.Text(L, At, Now.Name, Face(TEXT("BoldCondensed"), 30.f * F, 90), FMath::Lerp(Now.bOpen ? White : With(White, 0.75f), Amber, FMath::Max(Fresh, Here.On == Which && Which ? 0.85f : 0.f)), 0.5f, 0.5f);
	const FString& First = Now.Hint.IsEmpty() ? Way : Now.Hint;
	P.Text(L, At + FVector2f(0.f, 31.f) * F, First, Face(TEXT("Regular"), 12.f * F, 20), Now.Hint.IsEmpty() ? With(Amber, 0.9f) : With(White, 0.85f), 0.5f, 0.5f);
	if (!Way.IsEmpty() && !Now.Hint.IsEmpty()) P.Text(L, At + FVector2f(0.f, 54.f) * F, Way, Face(TEXT("Regular"), 11.f * F, 20), With(Amber, 0.9f), 0.5f, 0.5f);

	// From quick to long, and the packs, with one line that slides under them
	const float Half = (NumKinds() - 1) * 0.5f;
	TArray<int32, TInlineAllocator<8>> Num, Open;
	Num.SetNumZeroed(NumKinds());
	Open.SetNumZeroed(NumKinds());
	for (const FItem& Each : Here.Items) if (!Each.Camo.IsNone()) { ++Num[Each.Kind]; Open[Each.Kind] += Each.bOpen; }
	for (int32 Kind = 0; Kind < NumKinds(); ++Kind)
	{
		const FVector2f Head = Spot(Screen, FVector2f(960.f + (Kind - Half) * HeadWide, HeadMid));
		const float Lit = 1.f - FMath::Min(1.f, FMath::Abs(Under - Kind));
		P.Text(L, Head, KindName(Kind), Face(TEXT("BoldCondensed"), 14.f * F, 110), With(White, FMath::Lerp(0.40f, 1.f, Lit)), 0.5f, 0.5f);
		P.Text(L, Head + FVector2f(0.f, 19.f) * F, FString::Printf(TEXT("%d of %d"), Open[Kind], Num[Kind]), Face(TEXT("Regular"), 10.5f * F, 40), Open[Kind] ? With(FMath::Lerp(White, Amber, Lit), FMath::Lerp(0.62f, 0.95f, Lit)) : With(White, FMath::Lerp(0.30f, 0.6f, Lit)), 0.5f, 0.5f);
	}
	const FVector2f Line = Spot(Screen, FVector2f(960.f + (Under - Half) * HeadWide, HeadMid + 32.f));
	P.Box(L, Line - FVector2f(28.f * F, 0.f), FVector2f(56.f * F, 2.f * F), Amber);
}

int32 UWeaponsPage::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	using namespace WeaponsPage;
	using namespace HudColor;
	const int32 L = Super::NativePaint(Args, Geometry, Culling, Out, Layer, Style, bEnabled) + 1;
	const FVector2f S(Geometry.GetLocalSize());
	const float F = Scale(S);
	const double Time = FPlatformTime::Seconds();
	const float Since = float(Time - Turned);
	FHudPaint P(Geometry, Out, Face(TEXT("BoldCondensed"), 20.f, 60));
	if (Stage && Rows.IsValidIndex(Gun))
	{
		const ULevelSubsystem* Levels = GetGameInstance()->GetSubsystem<ULevelSubsystem>();
		const ULevelSubsystem::FGunLevel Has = Levels->GetGun(Rows[Gun].Key);
		const float X0 = Left * F;
		auto Bar = [&](FVector2f At, float Wide, float Full)
		{
			P.Box(L + 2, At, FVector2f(Wide, 2.f * F), FLinearColor(1.f, 1.f, 1.f, 0.14f));
			P.Box(L + 3, At, FVector2f(Wide * FMath::Clamp(Full, 0.f, 1.f), 2.f * F), Amber);
		};
		const float Full = Has.Need > 0 ? float(Has.Into) / Has.Need : 1.f;
		const FString Xp = Has.Need > 0 ? FString::Printf(TEXT("%s / %s XP"), *FText::AsNumber(Has.Into).ToString(), *FText::AsNumber(Has.Need).ToString()) : FString(TEXT("TOP LEVEL"));

		P.Alpha = 1.f;
		PaintDial(P, L + 1, S, F);
		if (List > 0.01f)   // all the guns
		{
			const float Slip = -40.f * F * (1.f - List), Top = Spot(S, FVector2f(0.f, ListTop)).Y;
			P.Alpha = List * List;
			for (const FLine& Each : LinesDown())
			{
				const float Y = Top + (Each.At + Each.Size * 0.5f) * F, X = X0 + Slip;
				P.Alpha = List * List;
				if (Each.Row == INDEX_NONE)
				{
					const float Open = GroupOpen[Each.Group];
					P.Text(L + 3, FVector2f(X, Y), Groups[Each.Group].Name, Face(TEXT("BoldCondensed"), 21.f * F, 70), FMath::Lerp(FMath::Lerp(Idle, White, GroupLit[Each.Group]), Amber, Open), 0.f, 0.5f);
					continue;
				}
				if (Each.Much < 0.02f) continue;
				const FRow& Row = Rows[Each.Row];
				const float T = Row.Lit;
				P.Alpha = List * List * Each.Much * Each.Much;
				P.Box(L + 2, FVector2f(X, Y - F), FVector2f(24.f * T, 2.f) * F, Amber);
				P.Text(L + 3, FVector2f(X + (24.f + 14.f * T) * F, Y), Row.Name, Face(TEXT("BoldCondensed"), 18.f * F, 70), FMath::Lerp(Idle, White, T), 0.f, 0.5f);
				if (!IsExtra(Row.Key)) P.Text(L + 3, FVector2f(X + 400.f * F, Y), FString::Printf(TEXT("LV %d"), Row.Level), Face(TEXT("BoldCondensed"), 15.f * F, 40), FMath::Lerp(With(White, 0.35f), Amber, T), 1.f, 0.5f);
			}
			// The one in the light
			const float In = Ease((Since - 0.12f) / 0.35f);
			P.Alpha = List * List * In;
			const FVector2f At = Spot(S, FVector2f(1284.f, 790.f)) + FVector2f(0.f, 12.f * F * (1.f - In));
			P.Text(L + 3, At, Rows[Gun].Name, Face(TEXT("BoldCondensed"), 34.f * F, 90), White, 0.5f, 0.5f);
			P.Text(L + 3, At + FVector2f(0.f, -30.f) * F, LevelGuns::Kind(Rows[Gun].Key), Face(TEXT("Regular"), 10.f * F, 160), With(Soft, 0.75f), 0.5f, 0.5f);
			if (IsExtra()) P.Text(L + 3, At + FVector2f(0.f, 40.f) * F, FString::Printf(TEXT("%d of %d %s"), Rows[Gun].Camos, Rows[Gun].AllCamos, IsGloves() ? TEXT("pairs") : TEXT("knives")), Face(TEXT("Regular"), 11.f * F, 20), With(Soft, 0.75f), 0.5f, 0.5f);
			else
			{
				Bar(At + FVector2f(-120.f, 36.f) * F, 240.f * F, Full * In);
				P.Text(L + 3, At + FVector2f(-120.f, 54.f) * F, FString::Printf(TEXT("LEVEL %d"), Has.Level), Face(TEXT("Regular"), 10.f * F, 90), White, 0.f, 0.5f);
				P.Text(L + 3, At + FVector2f(120.f, 54.f) * F, Xp, Face(TEXT("Regular"), 10.f * F, 40), Muted, 1.f, 0.5f);
				if (Rows[Gun].All) P.Text(L + 3, At + FVector2f(0.f, 86.f) * F, FString::Printf(TEXT("%d of %d attachments      %d of %d camos"), Rows[Gun].Open, Rows[Gun].All, Rows[Gun].Camos, Rows[Gun].AllCamos), Face(TEXT("Regular"), 11.f * F, 20), With(Soft, 0.75f), 0.5f, 0.5f);
				PaintStats(P, L + 3, At + FVector2f(-302.f, 122.f) * F, F, 3);
			}
		}

		if (Edit < 0.99f) { P.Alpha = FMath::Square(1.f - Edit); PaintHead(P, L + 2, S, F); }
		if (Kit > 0.01f) { P.Alpha = Kit * Kit; PaintClasses(P, L + 2, S, F, Since); }

		if (Edit > 0.01f)   // one gun
		{
			P.Alpha = Edit * Edit;
			const float Y0 = Spot(S, FVector2f(0.f, 106.f)).Y, Slip = 40.f * F * (1.f - Edit);
			P.Text(L + 2, FVector2f(X0 + Slip, Y0), Rows[Gun].Name, Face(TEXT("BoldCondensed"), 30.f * F, 60), White, 0.f, 0.5f);
			P.Text(L + 3, FVector2f(X0 + Slip, Y0 - 32.f * F), (OfClass == INDEX_NONE ? FString() : UGunClasses::Get(this)->At(OfClass).Name + TEXT("   /   ")) + LevelGuns::Kind(Rows[Gun].Key), Face(TEXT("Regular"), 10.f * F, 160), With(Soft, 0.75f), 0.f, 0.5f);
			if (!IsExtra())
			{
				Bar(FVector2f(X0 + Slip, Y0 + 32.f * F), 210.f * F, Full);
				P.Text(L + 3, FVector2f(X0 + Slip, Y0 + 50.f * F), FString::Printf(TEXT("LEVEL %d"), Has.Level), Face(TEXT("Regular"), 10.f * F, 90), White, 0.f, 0.5f);
				P.Text(L + 3, FVector2f(X0 + Slip + 210.f * F, Y0 + 50.f * F), Xp, Face(TEXT("Regular"), 10.f * F, 40), Muted, 1.f, 0.5f);
				PaintTabs(P, L + 3, S, F);
			}
			PaintGuns(P, L + 3, S, F);
			P.Alpha = Edit * Edit * (1.f - Wall);
			if (Wall < 0.98f && !IsExtra()) PaintStats(P, L + 3, FVector2f(X0 + Slip - 30.f * F * Wall, Y0 + 98.f * F), F, 1);   // a camo changes none of them
			if (Wall > 0.02f && PlacesOf == Gun && PaintAt() != INDEX_NONE) { P.Alpha = Edit * Edit * Wall; PaintWall(P, L + 3, S, F, Time); }
			const float Turned3D = FMath::SmoothStep(0.1f, 0.8f, Stage->GetTurning());   // nothing in the way while it is looked at from all sides

			// Seen from its other side, the lines of the other places would cross it
			const float Facing = FMath::GetMappedRangeValueClamped(FVector2f(60.f, 110.f), FVector2f(1.f, 0.f), FMath::Abs(Stage->GetHeading()));

			// The places, each with a line to the gun
			for (int32 i = 0; i < Places.Num(); ++i)
			{
				const FPlace& Each = Places[i];
				const float T = Each.Lit, In = Ease((Since - 0.15f - i * 0.04f) / 0.4f);
				if (In <= 0.f || Each.bPaint || Wall > 0.98f) continue;
				P.Alpha = Edit * Edit * In * (1.f - 0.92f * Turned3D) * (1.f - Wall);
				const FVector2f At = Spot(S, Each.Label);
				const FItem& On = Each.Items[Each.On];
				const float Wide = FMath::Lerp(64.f, 96.f, T) * F, Line = At.Y + (Each.bAbove ? 26.f : -26.f) * F;
				P.Text(L + 4, At + FVector2f(0.f, Each.bAbove ? -13.f : -7.f) * F, Each.Name, Face(TEXT("Regular"), 10.f * F, 160), FMath::Lerp(With(Soft, 0.6f), Amber, T), 0.5f, 0.5f);
				P.Text(L + 4, At + FVector2f(0.f, Each.bAbove ? 8.f : 14.f) * F, On.Name, Face(TEXT("BoldCondensed"), 16.f * F, 50), Each.On ? White : With(White, 0.42f), 0.5f, 0.5f);
				const FLinearColor Tone = FMath::Lerp(With(White, 0.30f), Amber, T);
				P.Quad(L + 2, { FVector2f(At.X - Wide, Line), FVector2f(At.X, Line), FVector2f(At.X - Wide, Line + F), FVector2f(At.X, Line + F) }, { With(Tone, 0.f), Tone, With(Tone, 0.f), Tone });
				P.Quad(L + 2, { FVector2f(At.X, Line), FVector2f(At.X + Wide, Line), FVector2f(At.X, Line + F), FVector2f(At.X + Wide, Line + F) }, { Tone, With(Tone, 0.f), Tone, With(Tone, 0.f) });
				FVector2f Mark;
				if (Stage->Find(Each.Slot, Mark))
				{
					Mark *= S;
					const FVector2f From(At.X, Line), Tip = FMath::Lerp(From, Mark, In), Way = (Mark - From).GetSafeNormal();
					P.Line(L + 2, { From, Tip - Way * 5.f * F }, With(Tone, FMath::Lerp(0.55f * Facing, 0.9f, T)), F * 1.1f);
					const float R = FMath::Lerp(2.6f, 3.6f, T) * F;
					P.Box(L + 3, Tip - FVector2f(R), FVector2f(R * 2.f), FMath::Lerp(With(White, 0.75f), Amber, T), FHudPaint::Disc());
					if (T > 0.05f) P.Ring(L + 3, Tip, (7.f + FMath::Sin(float(Time) * 3.f)) * F, With(Amber, 0.55f * T), F * 1.2f);
				}
			}

			// What fits there
			if (Strip01 > 0.01f && Places.IsValidIndex(Place) && !Places[Place].bPaint)
			{
				const float Up = Edit * Edit * Strip01;
				const FPlace& Here = Places[Place];
				const FItem& Now = Here.Items[Item];
				const float Mid = S.X * 0.5f, Top = Spot(S, FVector2f(0.f, StripTop)).Y + 26.f * F * (1.f - Strip01), Reach = StripHalf * F;
				P.Alpha = Up;
				P.bGlides = true;
				const float Shake = Time - Refused < 0.35 ? FMath::Sin(float(Time - Refused) * 52.f) * 5.f * F * (1.f - float(Time - Refused) / 0.35f) : 0.f;
				for (int32 i = 0; i < Here.Items.Num(); ++i)
				{
					const FItem& Each = Here.Items[i];
					const float X = CellAt(S, i), C = X + CellWide * 0.5f * F, Off = FMath::Abs(C - Mid) / Reach;
					const float Edge = 1.f - FMath::SmoothStep(0.86f, 1.04f, Off);
					if (Edge <= 0.f) continue;
					P.Alpha = Up * Edge;
					const bool bOn = Here.On == i;
					const FVector2f Middle(C + (i == Item ? Shake : 0.f), Top + 50.f * F);
					// Where the next kind begins
					if (i > 1 && (Here.Items[i - 1].Kind != Each.Kind || Here.Items[i - 1].bOpen != Each.bOpen)) P.Box(L + 2, FVector2f(X - 0.5f * F, Middle.Y - 17.f * F), FVector2f(F, 34.f * F), With(White, Here.Items[i - 1].bOpen != Each.bOpen ? 0.34f : 0.14f));
					// A breath of light under the chosen one
					if (Each.Lit > 0.02f)
					{
						for (int32 k = 0; k < 14; ++k)
							P.Fade(L + 1, FVector2f(X, Top + (14.f + k * 7.f) * F), FVector2f(CellWide, 7.f) * F, With(Amber, 0.13f * Each.Lit * FMath::Square((k + 1) / 14.f)), { 0.f, 0.35f, 1.f, 0.35f, 0.f });
					}
					const FLinearColor Tone = bOn ? Amber : Each.bOpen ? FMath::Lerp(With(White, 0.72f), White, Each.Lit) : With(White, FMath::Lerp(0.16f, 0.34f, Each.Lit));
					if (Each.What == nullptr && Each.Size.X <= 0.f)
					{
						const float R = 13.f * F;
						P.Ring(L + 3, Middle, R, Tone, 1.6f * F);
						P.Line(L + 3, { Middle + FVector2f(-0.7f, 0.7f) * R, Middle + FVector2f(0.7f, -0.7f) * R }, Tone, 1.6f * F);
					}
					else if (Each.Size.X > 0.f)
					{
						const float Fit = FMath::Min3(118.f / Each.Size.X, 62.f / Each.Size.Y, 0.62f) * F * FMath::Lerp(1.f, 1.07f, Each.Lit);
						P.Box(L + 3, Middle - Each.Size * Fit * 0.5f, Each.Size * Fit, Tone, &Each.Picture);
					}
					const float Foot = Top + 98.f * F;
					if (!Each.bOpen)
					{
						const FString Goal = WeaponsPage::GoalOf(Each.Goal);
						const FSlateFontInfo Small = Face(TEXT("Regular"), 9.f * F, 100);
						P.Text(L + 3, FVector2f(C + 6.f * F, Foot), Goal, Small, With(Soft, FMath::Lerp(0.62f, 0.95f, Each.Lit)), 0.5f, 0.5f);
						Padlock(P, L + 3, FVector2f(C - P.Measure(Goal, Small).X * 0.5f - 4.f * F, Foot - F), 5.f * F, FMath::Lerp(0.55f, 0.95f, Each.Lit), false);
					}
					if (!Each.bOpen && Each.Goal.By < FUnlock::All)   // a hair of a line: how far it is
					{
						const float Far = FMath::Clamp(float(Has.Has.Done(Each.Goal.By) / FMath::Max(1, Each.Goal.Need)), 0.f, 1.f), Line = 68.f * F;
						P.Box(L + 3, FVector2f(C - Line * 0.5f, Top + StripHigh * F), FVector2f(Line, 1.5f * F), With(White, 0.10f));
						if (Far > 0.f) P.Box(L + 3, FVector2f(C - Line * 0.5f, Top + StripHigh * F), FVector2f(Line * Far, 1.5f * F), With(Amber, FMath::Lerp(0.6f, 1.f, Each.Lit)));
					}
					const float Mark = bOn ? 34.f : 26.f * Each.Lit;
					if (bOn || (Each.bOpen && Each.Lit > 0.02f)) P.Box(L + 3, FVector2f(C - Mark * F, Top + StripHigh * F), FVector2f(Mark * 2.f, 2.f) * F, bOn ? Amber : With(White, 0.6f * Each.Lit));
				}
				// More to the sides
				P.bGlides = false;
				P.Alpha = Up;
				const float R = 8.f * F, Y = Top + 50.f * F;
				if (CellAt(S, 0) < Mid - Reach - F) P.Line(L + 3, { FVector2f(Mid - Reach - 18.f * F + R, Y - R), FVector2f(Mid - Reach - 18.f * F, Y), FVector2f(Mid - Reach - 18.f * F + R, Y + R) }, With(White, 0.5f), 1.8f * F);
				if (CellAt(S, Here.Items.Num()) > Mid + Reach + F) P.Line(L + 3, { FVector2f(Mid + Reach + 18.f * F - R, Y - R), FVector2f(Mid + Reach + 18.f * F, Y), FVector2f(Mid + Reach + 18.f * F - R, Y + R) }, With(White, 0.5f), 1.8f * F);

				// What the eye will see through it
				if (Now.What && Now.What->Slot == EAttachSlot::Optic && Now.What->Sight.bSight && Now.What->Sight.bDot)
				{
					const FAttachSight& Sight = Now.What->Sight;
					const FSightReticle::EGlass Kind = Sight.ScopeTimes.Num() ? FSightReticle::EGlass::Scope : Sight.Opening > 0.f ? FSightReticle::EGlass::Tube : FSightReticle::EGlass::Window;
					const float Come = FMath::SmoothStep(0.f, 0.28f, float(Time - Changed)), Round = 74.f * F * FMath::Lerp(0.94f, 1.f, Come);
					FHudPaint Through = P;
					Through.Alpha = Up * (Now.bOpen ? 1.f : 0.6f) * FMath::Lerp(0.35f, 1.f, Come);
					const FVector2f Pane(Mid - Reach + 78.f * F, Top - 116.f * F);
					FSightReticle::PaintGlass(Through, L + 2, Pane, Round, Kind, Sight.Reticle, Sight.ReticleTone);
					FString Times;
					for (const int32 Each : Sight.ScopeTimes) Times += FString::Printf(TEXT("%s%dx"), Times.IsEmpty() ? TEXT("") : TEXT("  "), Each);
					Through.Text(L + 4, Pane + FVector2f(0.f, 91.f * F), !Times.IsEmpty() ? Times : !Sight.Label.IsEmpty() ? Sight.Label : FString(TEXT("1x")), Face(TEXT("Regular"), 10.5f * F, 60), With(Soft, 0.85f), 0.5f, 0.5f);
				}

				// How many of them there are
				int32 Open = 0;
				for (const FItem& Each : Here.Items) Open += Each.What && Each.bOpen;
				if (Here.Items.Num() > 1) P.Text(L + 3, FVector2f(Mid + Reach, Top - 12.f * F), FString::Printf(TEXT("%d of %d open"), Open, Here.Items.Num() - 1), Face(TEXT("Regular"), 10.f * F, 40), With(White, 0.36f), 1.f, 0.5f);

				// Its name, and what it does or what it takes
				const float Fresh = 1.f - FMath::SmoothStep(0.f, 0.6f, float(Time - Changed));
				P.Text(L + 3, FVector2f(Mid, Top - 62.f * F), Now.Name, Face(TEXT("BoldCondensed"), 20.f * F, 80), FMath::Lerp(Now.bOpen ? White : With(White, 0.6f), Amber, FMath::Max(Fresh, Here.On == Item && Item ? 0.85f : 0.f)), 0.5f, 0.5f);
				const FString Line = !Note.IsEmpty() ? Note : Now.bOpen ? Now.Hint : Levels->IsComing(Rows[Gun].Key, Now.What ? GunSetup::IdOf(Now.What) : Now.Camo.ToString()) ? FString(TEXT("Earned. Yours after this match")) : WeaponsPage::WayTo(Now.Goal, Has.Has);
				P.Text(L + 3, FVector2f(Mid, Top - 37.f * F), Line, Face(TEXT("Regular"), 12.f * F, 20), !Note.IsEmpty() || !Now.bOpen ? With(Amber, 0.9f) : With(White, 0.85f), 0.5f, 0.5f);

				// What it gives and what it costs
				if (Now.What)
				{
					const TArray<TPair<FString, bool>> Effects = FGunStats::Effects(*Now.What, GunSetup::ClassOf(Rows[Gun].Key).GetDefaultObject());
					const FSlateFontInfo Small = Face(TEXT("Regular"), 10.5f * F, 20);
					float Wide = 0.f;
					for (const TPair<FString, bool>& Each : Effects) Wide += P.Measure(Each.Key, Small).X + 26.f * F;
					float X = Mid - (Wide - 26.f * F) * 0.5f;
					for (const TPair<FString, bool>& Each : Effects)
					{
						P.Text(L + 3, FVector2f(X, Top - 13.f * F), Each.Key, Small, Each.Value ? Amber : FLinearColor(0.90f, 0.24f, 0.17f, 1.f), 0.f, 0.5f);
						X += P.Measure(Each.Key, Small).X + 26.f * F;
					}
				}
			}
		}

		P.Alpha = 1.f;
		if (!When.IsEmpty()) P.Text(L + 2, FVector2f(X0, Spot(S, FVector2f(960.f, 1040.f)).Y), When, Face(TEXT("Regular"), 10.f * F, 140), With(Amber, 0.85f), 0.f, 0.5f);
		// Which button does what
		const bool bOne = Listed.Num() < 2;   // no other gun to change to
		FString Keys;
		auto Say = [&Keys](const TCHAR* Key, const TCHAR* Does) { Keys += FString::Printf(TEXT("%s%s  %s"), Keys.IsEmpty() ? TEXT("") : TEXT("      "), Key, Does); };
		const bool bGun = bEdit && !IsExtra();
		if (!bEdit) Say(bPad ? TEXT("CROSS / A") : TEXT("CLICK"), TEXT("change it"));
		else Say(bPad ? TEXT("CROSS / A") : TEXT("CLICK"), IsGloves() ? TEXT("put on") : IsExtra() ? TEXT("carry it") : bCamos || bPlace ? TEXT("put on") : TEXT("open"));
		if (!bEdit && View == EView::Classes)
		{
			Say(bPad ? TEXT("UP DOWN") : TEXT("1 - 5"), TEXT("class"));
			if (bPad) Say(TEXT("L1 R1"), TEXT("weapons"));
			else Say(TEXT("F2"), TEXT("rename"));
		}
		if (bGun && !bPlace) Say(bPad ? TEXT("TRIANGLE / Y") : TEXT("TAB"), bCamos ? TEXT("attachments") : TEXT("camos"));
		if (bEdit && IsExtra() && NumKinds() > 1) Say(TEXT("UP DOWN"), TEXT("other kind"));
		Say(bPad ? TEXT("RIGHT STICK") : TEXT("DRAG"), TEXT("turn"));
		if (bEdit || View == EView::Guns) Say(bPad ? TEXT("L2 R2") : TEXT("WHEEL"), TEXT("zoom"));
		if (bEdit && !bOne) Say(bPad ? TEXT("L1 R1") : TEXT("Q E"), TEXT("other gun"));
		if (bGun) Say(bPad ? TEXT("SQUARE / X") : TEXT("X"), bCamos ? TEXT("camo off") : TEXT("take all off"));
		Say(bPad ? TEXT("CIRCLE / B") : TEXT("ESC"), TEXT("back"));
		P.Text(L + 2, Spot(S, FVector2f(960.f, 1040.f)), Keys, Face(TEXT("Regular"), 10.f * F, 60), With(White, 0.36f), 0.5f, 0.5f);
	}
	if (Cover > 0.f)
	{
		P.Alpha = 1.f;
		P.Box(L + 8, FVector2f::ZeroVector, S, FLinearColor(0.f, 0.f, 0.f, FMath::SmoothStep(0.f, 1.f, Cover)));
	}
	return L + 9;
}
