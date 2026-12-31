// The classes on the weapons page: the five of them on the left, everything that is in the chosen one in the light on the right.
// A press on one opens the page of that gun, and what is changed there, the gun itself too, belongs to this class only. docs/systems/classes.md
#include "WeaponsPage.h"
#include "GunClasses.h"
#include "GunStage.h"
#include "Engine/Texture2D.h"
#include "PlayerGuns.h"
#include "Shooter/HUD/HudPaint.h"
#include "Shooter/Levels/LevelGuns.h"
#include "Shooter/ShooterComponent/Gloves.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/WeaponAttachment.h"
#include "Shooter/Weapon/Projectile.h"

namespace ClassView
{
	constexpr float Left = 120.f, ListTop = 262.f, RowHigh = 58.f;
	const FLinearColor Idle(1.f, 0.97f, 0.92f, 0.62f), Soft(0.82f, 0.80f, 0.77f, 1.f);
	float Ease(float T) { T = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - T * T * T; }
	FLinearColor With(FLinearColor C, float Share) { C.A *= Share; return C; }
	FSlateFontInfo Face(const TCHAR* Cut, float Size, int32 Spacing)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(Cut, FMath::Max(1, FMath::RoundToInt(Size)));
		F.LetterSpacing = Spacing;
		F.OutlineSettings.OutlineSize = 0;
		return F;
	}
	// On a screen of 1920 x 1080: where it hangs, where its writing begins, and the room in which the arrow is on it
	struct FCell { const TCHAR* Title; float X, Y, Text, Half, Top, Bottom; };
	const FCell Cells[] = {
		{ TEXT("PRIMARY"), 1284.f, 340.f, 478.f, 410.f, 170.f, 598.f },
		{ TEXT("SECONDARY"), 880.f, 706.f, 794.f, 160.f, 612.f, 886.f },
		{ TEXT("TACTICAL"), 1168.f, 706.f, 794.f, 126.f, 612.f, 886.f },
		{ TEXT("KNIFE"), 1424.f, 706.f, 794.f, 126.f, 612.f, 886.f },
		{ TEXT("GLOVES"), 1680.f, 706.f, 794.f, 126.f, 612.f, 886.f } };
}


bool UWeaponsPage::HasClasses() const
{
	const APlayerController* PC = GetOwningPlayer();
	return PC && PC->IsA<AShooterPlayerController>() ? UPlayerGuns::HasClasses(PC) : GunClasses::IsOn();
}

FString UWeaponsPage::PartKey(int32 Which) const
{
	const UGunClasses* Classes = UGunClasses::Get(this);
	const FGunClass& Class = Classes->At(Classes->GetChosen());
	return Which == Big ? Class.Big : Which == Small ? Class.Small : Which == Tactical ? FString(TEXT("tactical")) : RowOf(Which == Hands ? GunSetup::Gloves : GunSetup::Knife) != INDEX_NONE ? FString(Which == Hands ? GunSetup::Gloves : GunSetup::Knife) : FString();
}

FString UWeaponsPage::PartName(int32 Which) const
{
	const UGunClasses* Classes = UGunClasses::Get(this);
	if (Which == Tactical) return Classes->At(Classes->GetChosen()).bFlash ? TEXT("FLASHBANG") : TEXT("SMOKE");
	if (Which == Hands)
	{
		const FName On = UGunSetups::Get(this)->CamoOf(GunSetup::Gloves, Classes->GetChosen());
		for (const FGloves::FLook& Each : FGloves::All()) if (On == Each.Key) return Each.Title;
		return TEXT("STANDARD");
	}
	if (Which != Blade) return LevelGuns::Label(PartKey(Which));
	FName Knife = TEXT("field"), Finish;
	const FName Has = UGunSetups::Get(this)->CamoOf(GunSetup::Knife, Classes->GetChosen());
	if (Has.IsNone() || !KnifeLook::Read(Has.ToString(), Knife, Finish)) Knife = TEXT("field");
	return KnifeLook::Find(Knife).Title;
}

// ---------------------------------------------------------------- doing things

void UWeaponsPage::SetClass(int32 New)
{
	OfClass = New;
	UGunSetups::Get(this)->AtClass = New == INDEX_NONE ? (int32)UGunSetups::General : New;
}

void UWeaponsPage::SetView(EView New)
{
	if (Stage == nullptr) return;
	const UGunClasses* Classes = UGunClasses::Get(this);
	const bool bAnew = View != New;
	View = New;
	bNaming = false;
	Over = Tile = INDEX_NONE;
	Listed.Reset();
	SetClass(New == EView::Guns ? INDEX_NONE : Classes->GetChosen());
	for (int32 i = 0; i < Rows.Num(); ++i) Listed.Add(i);
	if (New == EView::Classes) { LayClass(bAnew); return; }
	Stage->LayOut({});
	ShowGun();
	Count();
}

void UWeaponsPage::LayClass(bool bAnew)
{
	const UGunSetups* Setups = UGunSetups::Get(this);
	const FGunClass& Class = UGunClasses::Get(this)->At(OfClass);
	Gun = FMath::Max(0, RowOf(Class.Big));
	if (bAnew) Hung.Reset();   // another class: all of it comes up, also what is the same in both
	ShowGun();
	if (Thrown[0] == nullptr) for (int32 i = 0; i < 2; ++i)
		if (UClass* What = LoadClass<AProjectile>(nullptr, i ? TEXT("/Game/BluePrints/Weapon/Projectile/BP_FlashGrenade.BP_FlashGrenade_C") : TEXT("/Game/BluePrints/Weapon/Projectile/BP_SmokeGrenade.BP_SmokeGrenade_C")))
		{
			Kept.Add(What);
			Thrown[i] = What->GetDefaultObject<AProjectile>()->GetMesh();
		}
	TArray<FStageExtra> All;
	All.Add({ GunSetup::ClassOf(Class.Small), Setups->On(Class.Small), Setups->CamoOf(Class.Small) });
	All.AddDefaulted_GetRef().Thrown = Thrown[Class.bFlash];
	if (!PartKey(Blade).IsEmpty()) All.AddDefaulted_GetRef().Camo = Setups->CamoOf(GunSetup::Knife);
	if (const FName On = Setups->CamoOf(GunSetup::Gloves); !PartKey(Hands).IsEmpty()) All.AddDefaulted_GetRef().Camo = On.IsNone() ? FGloves::Issued : On;
	Stage->LayOut(All);
	LayTiles();
	Count();
}

void UWeaponsPage::LayTiles()
{
	Tile = INDEX_NONE;
	const UGunSetups* Setups = UGunSetups::Get(this);
	const ULevelSubsystem* Levels = GetGameInstance()->GetSubsystem<ULevelSubsystem>();
	for (int32 i = 0; i < 2; ++i)
	{
		Tiles[i].Reset();
		const FString Key = PartKey(i);
		for (const UWeaponAttachment* What : Setups->On(Key))
		{
			if (What == nullptr || What->Icon == nullptr) continue;
			FTile& One = Tiles[i].AddDefaulted_GetRef();
			One.Picture.SetResourceObject(What->Icon);
			One.Size = FVector2f(What->Icon->GetSizeX(), What->Icon->GetSizeY());
			One.Name = What->Label.ToUpper();
			One.Slot = What->Slot;
			Kept.AddUnique(What->Icon);
		}
		const FName Camo = Setups->CamoOf(Key);
		if (UTexture2D* Swatch = Camo.IsNone() ? nullptr : LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/Camos/T_Camo_%s.T_Camo_%s"), *Camo.ToString(), *Camo.ToString()), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			FTile& One = Tiles[i].AddDefaulted_GetRef();
			One.Picture.SetResourceObject(Swatch);
			One.Picture.DrawAs = ESlateBrushDrawType::RoundedBox;
			One.Picture.OutlineSettings = FSlateBrushOutlineSettings(4.f);
			One.bCamo = true;
			Kept.AddUnique(Swatch);
			for (const FUnlock& Each : Levels->GetTable(Key)) if (Each.bCamo && Each.Id == Camo.ToString()) One.Name = Each.Name.ToUpper();
		}
		FTile& More = Tiles[i].AddDefaulted_GetRef();
		More.bMore = true;
		More.Name = TEXT("ATTACHMENTS AND CAMOS");
	}
}

FVector2f UWeaponsPage::TileAt(int32 InPart, int32 Which, FVector2f& Size) const
{
	const ClassView::FCell& Cell = ClassView::Cells[InPart];
	const float High = InPart == Big ? 42.f : 32.f, Wide = InPart == Big ? 76.f : 58.f, End = High, Apart = InPart == Big ? 14.f : 10.f;
	const int32 Num = Tiles[InPart].Num();
	const float All = (Num - 1) * (Wide + Apart) + End;
	Size = FVector2f(Which == Num - 1 ? End : Wide, High);
	return FVector2f(Cell.X - All * 0.5f + Which * (Wide + Apart) + Size.X * 0.5f, Cell.Bottom - High * 0.5f - 2.f);
}

void UWeaponsPage::OpenTile(int32 Which)
{
	if (!Tiles[Part].IsValidIndex(Which)) return;
	const FTile One = Tiles[Part][Which];
	UsePart();
	if (One.bCamo) ToCamos();
	else if (!One.bMore) for (int32 i = 0; i < Places.Num(); ++i) if (!Places[i].bPaint && Places[i].Slot == One.Slot) { ToPlaces(i); ChoosePlace(i); break; }
}

void UWeaponsPage::ChooseClass(int32 New)
{
	UGunClasses* Classes = UGunClasses::Get(this);
	New = (New + GunClasses::Num) % GunClasses::Num;
	bNaming = false;
	if (New == Classes->GetChosen()) return;
	Classes->Choose(New);
	SetClass(New);
	LayClass(true);
}

void UWeaponsPage::UsePart()
{
	if (Part == Tactical)
	{
		UGunClasses* Classes = UGunClasses::Get(this);
		Classes->Change(OfClass).bFlash ^= true;
		Classes->Save();
		LayClass(false);
	}
	else
	{
		Stage->LayOut({});
		Gun = FMath::Max(0, RowOf(PartKey(Part)));
		Listed.Reset();   // what it can be changed for, on the same page. The knives are all on one page, like the camos of a gun
		if (Part >= Blade) Listed.Add(Gun);
		else for (const FString& Key : Part == Small ? GunClasses::Small() : GunClasses::Big()) if (const int32 Row = RowOf(Key); Row != INDEX_NONE) Listed.Add(Row);
		Listed.Sort();   // by their groups, as in the list of all
		ShowGun();
		OpenGun();
		Count();
	}
}

void UWeaponsPage::PutGun()
{
	UGunClasses* Classes = UGunClasses::Get(this);
	FGunClass& Class = Classes->Change(OfClass);
	(Part == Small ? Class.Small : Class.Big) = Rows[Gun].Key;
	Classes->Save();
}

FReply UWeaponsPage::NativeOnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event)
{
	const TCHAR C = FChar::ToUpper(Event.GetCharacter());
	if (!bNaming) return FReply::Handled();
	FString& Name = UGunClasses::Get(this)->Change(OfClass).Name;
	if (Name.Len() < GunClasses::LongestName && (FChar::IsAlnum(C) || C == TEXT(' ') || C == TEXT('-')) && C < 128) Name.AppendChar(C);
	return FReply::Handled();
}

// ---------------------------------------------------------------- where

int32 UWeaponsPage::PartUnder(const FVector2f& Screen, const FVector2f& At, int32& OutTile) const
{
	OutTile = INDEX_NONE;
	for (int32 i = 0; i < NumParts; ++i)
	{
		const ClassView::FCell& Cell = ClassView::Cells[i];
		const FVector2f D = (At - Spot(Screen, FVector2f(Cell.X, 0.f))) / Scale(Screen);
		if (FMath::Abs(D.X) > Cell.Half || D.Y < Cell.Top || D.Y > Cell.Bottom || PartKey(i).IsEmpty()) continue;
		for (int32 k = 0; i <= Small && k < Tiles[i].Num(); ++k)
		{
			FVector2f Size;
			const FVector2f Far = (At - Spot(Screen, TileAt(i, k, Size))) / Scale(Screen);
			if (FMath::Abs(Far.X) < Size.X * 0.5f + 5.f && FMath::Abs(Far.Y) < Size.Y * 0.5f + 5.f) OutTile = k;
		}
		return i;
	}
	return INDEX_NONE;
}

int32 UWeaponsPage::HeadUnder(const FVector2f& Screen, const FVector2f& At) const
{
	if (!HasClasses()) return INDEX_NONE;
	const FVector2f D = (At - FVector2f(ClassView::Left * Scale(Screen), Spot(Screen, FVector2f(0.f, ClassView::ListTop - 78.f)).Y)) / Scale(Screen);
	return FMath::Abs(D.Y) > 34.f || D.X < -30.f || D.X > 400.f ? INDEX_NONE : D.X > 187.f;
}

void UWeaponsPage::PutParts(const FVector2f& Screen)
{
	for (int32 i = Small; i < NumParts; ++i)
	{
		const ClassView::FCell& Cell = ClassView::Cells[i];
		Stage->PutExtra(i - Small, (Spot(Screen, FVector2f(Cell.X, Cell.Y)) - Screen * 0.5f) / Screen.Y, i == Blade ? 0.125f : 0.115f, i == Tactical ? 0.105f : i == Hands ? 0.122f : 0.12f, i == Part && View == EView::Classes ? 1.f : 0.f);
	}
}

// ---------------------------------------------------------------- the picture

void UWeaponsPage::PaintHead(const FHudPaint& P, int32 L, const FVector2f& Screen, float F) const
{
	using namespace ClassView;
	using namespace HudColor;
	const FVector2f At(Left * F, Spot(Screen, FVector2f(0.f, ListTop - 78.f)).Y);
	const FSlateFontInfo Big30 = Face(TEXT("BoldCondensed"), 30.f * F, 60);
	const bool bBoth = HasClasses();
	const float To = View == EView::Classes ? 1.f : 0.f;
	P.Text(L, At, TEXT("WEAPONS"), Big30, FMath::Lerp(White, With(White, 0.30f), To), 0.f, 0.5f);
	const float Next = P.Measure(TEXT("WEAPONS"), Big30).X + 34.f * F;
	if (bBoth) P.Text(L, At + FVector2f(Next, 0.f), TEXT("CLASSES"), Big30, FMath::Lerp(With(White, 0.30f), White, To), 0.f, 0.5f);
	P.Box(L, At + FVector2f(Next * To, 36.f * F), FVector2f(44.f, 2.f) * F, Amber);
}

void UWeaponsPage::PaintClasses(const FHudPaint& P, int32 L, const FVector2f& Screen, float F, float Since) const
{
	using namespace ClassView;
	using namespace HudColor;
	const UGunClasses* Classes = UGunClasses::Get(this);
	const float Whole = P.Alpha, Slip = -40.f * F * (1.f - Kit), Top = Spot(Screen, FVector2f(0.f, ListTop)).Y;
	FHudPaint Q = P;
	for (int32 i = 0; i < GunClasses::Num; ++i)
	{
		const FGunClass& Each = Classes->At(i);
		const float T = ClassLit[i], X = Left * F + Slip, Y = Top + (i + 0.5f) * RowHigh * F, Step = i == OfClass ? T : 0.f;
		const bool bWrites = bNaming && i == OfClass;
		Q.Box(L, FVector2f(X, Y - F), FVector2f(30.f * Step, 2.f) * F, Amber);
		Q.Text(L + 1, FVector2f(X + 44.f * Step * F, Y), bWrites ? Each.Name + (FMath::Fmod(FPlatformTime::Seconds(), 1.0) < 0.5 ? TEXT("_") : TEXT(" ")) : Each.Name, Face(TEXT("BoldCondensed"), 21.f * F, 70), bWrites ? Amber : FMath::Lerp(Idle, White, T), 0.f, 0.5f);
		Q.Text(L + 1, FVector2f(X + 400.f * F, Y), LevelGuns::Label(Each.Big), Face(TEXT("BoldCondensed"), 15.f * F, 40), FMath::Lerp(With(White, 0.35f), Amber, Step), 1.f, 0.5f);
	}
	for (int32 i = 0; i < NumParts; ++i)
	{
		if (PartKey(i).IsEmpty()) continue;
		const FCell& Cell = Cells[i];
		const float T = PartLit[i], In = Ease((Since - 0.10f - i * 0.05f) / 0.35f);
		const FVector2f At = Spot(Screen, FVector2f(Cell.X, Cell.Text)) + FVector2f(0.f, 12.f * F * (1.f - In));
		Q.Alpha = Whole * In;
		const FTile* Lit = i == Part && i <= Small && Tiles[i].IsValidIndex(Tile) ? &Tiles[i][Tile] : nullptr;   // its name stands where the title was
		Q.Text(L + 1, At, Lit ? Lit->Name : FString(Cell.Title), Face(TEXT("Regular"), 10.f * F, 160), FMath::Lerp(With(Soft, 0.6f), Amber, T), 0.5f, 0.5f);
		const FSlateFontInfo Name = Face(TEXT("BoldCondensed"), (i == Big ? 34.f : 20.f) * F, 80);
		const FVector2f NameAt = At + FVector2f(0.f, i == Big ? 32.f : 26.f) * F;
		Q.Text(L + 1, NameAt, PartName(i), Name, FMath::Lerp(Idle, White, T), 0.5f, 0.5f);
		if (i > Small) continue;
		// What is on it, and room for more
		for (int32 k = 0; k < Tiles[i].Num(); ++k)
		{
			const FTile& One = Tiles[i][k];
			FVector2f Size;
			const FVector2f Middle = Spot(Screen, TileAt(i, k, Size)) + FVector2f(0.f, 12.f * F * (1.f - In));
			Size *= F * FMath::Lerp(1.f, 1.08f, One.Lit);
			const FLinearColor Tone = FMath::Lerp(With(White, FMath::Lerp(0.42f, 0.72f, T)), Amber, One.Lit);
			if (One.bMore)
			{
				const float R = 6.f * F;
				Q.Ring(L + 1, Middle, Size.Y * 0.34f, With(Tone, 0.55f), 1.2f * F);
				Q.Line(L + 1, { Middle - FVector2f(R, 0.f), Middle + FVector2f(R, 0.f) }, Tone, 1.5f * F);
				Q.Line(L + 1, { Middle - FVector2f(0.f, R), Middle + FVector2f(0.f, R) }, Tone, 1.5f * F);
			}
			else if (One.bCamo) Q.Box(L + 1, Middle - Size * FVector2f(0.42f, 0.38f), Size * FVector2f(0.84f, 0.76f), FLinearColor(1.f, 1.f, 1.f, FMath::Lerp(0.8f, 1.f, FMath::Max(T, One.Lit))), &One.Picture);
			else
			{
				const float Fit = FMath::Min3(Size.X / One.Size.X, Size.Y / One.Size.Y, 0.5f * F);
				Q.Box(L + 1, Middle - One.Size * Fit * 0.5f, One.Size * Fit, Tone, &One.Picture);
			}
		}
	}
}
