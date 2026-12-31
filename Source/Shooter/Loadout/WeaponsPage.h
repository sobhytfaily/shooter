// The WEAPONS page of the main menu: every gun of the game, and what is put on it. A gun hangs in the light (AGunStage) and can be turned;
// lines lead to the places on it, its camos lie below, and the other guns stand above: everything about a gun on one page. A place that is
// opened puts what fits there where the camos were. Drawn like the rest of the menu. docs/systems/weapons-page.md
// Beside it, on the same page: the five weapon classes with all that is in them (WeaponsPageClasses.cpp). docs/systems/classes.md

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GunSetups.h"
#include "Shooter/Knife/KnifeLook.h"
#include "Shooter/Weapon/GunStats.h"
#include "Shooter/Levels/LevelSubsystem.h"
#include "WeaponsPage.generated.h"

UCLASS()
class SHOOTER_API UWeaponsPage : public UUserWidget
{
	GENERATED_BODY()
public:
	static UWeaponsPage* Open(APlayerController* PC);
	/** The menu behind it is out of sight */
	bool HasStage() const { return Stage != nullptr; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event) override;
	virtual FReply NativeOnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event) override;
	virtual FNavigationReply NativeOnNavigation(const FGeometry& Geometry, const FNavigationEvent& Event, const FNavigationReply& Default) override { return FNavigationReply::Stop(); }

private:
	struct FItem
	{
		UWeaponAttachment* What = nullptr;   // none: the gun as it is
		FName Camo;                          // or a paint
		FString Name, Hint;
		FUnlock Goal;                        // what opens it
		bool bOpen = true;
		int32 Kind = 0;                      // of a camo: WeaponsPage::Kinds, of an attachment: WeaponsPage::Families
		int32 Rank = 0;                      // where an attachment stands among the others
		FSlateBrush Picture;
		FVector2f Size = FVector2f::ZeroVector;
		float Lit = 0.f;
	};
	struct FPlace
	{
		EAttachSlot Slot = EAttachSlot::Optic;
		FString Name;
		TArray<FItem> Items;
		bool bPaint = false;                 // the camo, no place on the gun
		int32 On = 0;                        // which of them is on the gun
		FVector2f Label = FVector2f::ZeroVector;   // on a screen of 1920 x 1080
		bool bAbove = false;
		float Lit = 0.f;
	};
	struct FRow { FString Key, Name; int32 Level = 1, Open = 0, All = 0, Camos = 0, AllCamos = 0; float Lit = 0.f; };

	void Leave();
	enum class EView : uint8 { Guns, Classes };   // all the guns; the five classes
	enum EPart : int32 { Big, Small, Tactical, Blade, Hands, NumParts };
	EView View = EView::Guns;
	int32 OfClass = INDEX_NONE;             // whose things are being looked at
	int32 Part = 0;                         // of the class
	/** What is on a gun of the class, small under its name: a press opens that place */
	struct FTile { FSlateBrush Picture; FVector2f Size = FVector2f::ZeroVector; FString Name; EAttachSlot Slot = EAttachSlot::Optic; bool bCamo = false, bMore = false; float Lit = 0.f; };
	TArray<FTile> Tiles[2];                 // of the big gun and of the small one
	int32 Tile = INDEX_NONE;                // the one under the arrow
	void LayTiles();
	void OpenTile(int32 Which);
	FVector2f TileAt(int32 InPart, int32 Which, FVector2f& Size) const;   // its middle on a screen of 1920 x 1080
	int32 Over = INDEX_NONE;                // the class under the arrow
	bool bNaming = false;
	FString WasNamed;
	float Kit = 0.f, List = 0.f;            // how much of the classes and of a list of guns is there
	float PartLit[NumParts] = {}, ClassLit[8] = {};
	TArray<int32> Listed;                   // which of the rows
	FString Hung;                           // the gun on the stage
	const class UStaticMeshComponent* Thrown[2] = {};   // smoke, flash
	bool HasClasses() const;
	void SetView(EView New);
	void SetClass(int32 New);
	void ShowGun();                         // the chosen one on the stage
	void StepGun(int32 By);
	void LayClass(bool bAnew);
	void ChooseClass(int32 New);
	void UsePart();                         // opens it, or the other thing to throw
	void PutGun();                          // the chosen gun goes into the class
	int32 RowOf(const FString& Key) const { return Rows.IndexOfByPredicate([&Key](const FRow& Row) { return Row.Key == Key; }); }
	FString PartKey(int32 Which) const;
	FString PartName(int32 Which) const;
	int32 PartUnder(const FVector2f& Screen, const FVector2f& At, int32& OutTile) const;
	int32 HeadUnder(const FVector2f& Screen, const FVector2f& At) const;
	void PutParts(const FVector2f& Screen);
	void PaintHead(const struct FHudPaint& P, int32 L, const FVector2f& Screen, float F) const;
	void PaintClasses(const struct FHudPaint& P, int32 L, const FVector2f& Screen, float F, float Since) const;
	static bool IsExtra(const FString& Key) { return Key == GunSetup::Knife || Key == GunSetup::Gloves; }   // the knife and the gloves: no places on them, only the row of all there are
	bool IsExtra() const { return Rows.IsValidIndex(Gun) && IsExtra(Rows[Gun].Key); }
	bool IsGloves() const { return Rows.IsValidIndex(Gun) && Rows[Gun].Key == GunSetup::Gloves; }
	FName OnStage(FName Camo) const;        // what the stage is told to show: the standard gloves have a name there
	int32 NumKinds() const;
	/** The guns in groups of two or three; only the one of the chosen gun is open. One line is the name of a group (Row none) or a gun of an open one.
	 *  At, Size: from the top in the list, from the middle in the row above a gun, on a screen of 1920 x 1080 */
	struct FLine { int32 Group = 0, Row = INDEX_NONE; float At = 0.f, Size = 0.f, Much = 1.f; };
	static constexpr int32 NumGroups = 6;
	float GroupOpen[NumGroups] = {}, GroupLit[NumGroups] = {};
	int32 LastOf[NumGroups] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };   // where one was in it
	int32 OverGroup = INDEX_NONE;
	static int32 GroupOf(const FString& Key);
	TArray<FLine> LinesDown() const;
	TArray<FLine> LinesAcross() const;
	int32 GroupUnder(const FVector2f& Screen, const FVector2f& At) const;   // a closed one's name
	void ChooseGroup(int32 Which);
	const TCHAR* KindName(int32 Kind) const;
	void ChooseGun(int32 New);
	void OpenGun();
	void SetCard(FItem& Of, const FString& Name);   // the picture of a knife or a pair of gloves
	void GreyOut(FItem& Of);                // not theirs yet: its picture without colour
	void ReadPlaces();                      // of the gun that is open
	void ChoosePlace(int32 New, bool bOpenIt = true);   // not open: only the line to it is lit
	void ClosePlace();                      // the gun again, with all its places
	bool StripUp() const { return bEdit && !bCamos && bPlace && Places.IsValidIndex(Place); }
	void StepPlace(int32 MovedOut, int32 Down);
	float RowTo(float Cell) const;          // as far as the row goes
	void LoadCoats();                       // all the paints of this gun, while the page goes on
	int32 PaintAt() const;                  // the camos among the places, the last of them
	/** The side with the camos is up. The places on the gun are the other one: nothing lies between a camo that is only looked at and turning the gun with it */
	bool RowUp() const { return bEdit && bCamos && PaintAt() != INDEX_NONE; }
	void ToCamos();
	void ToPlaces(int32 Which = INDEX_NONE);   // the one that is asked for, or the sight
	int32 TabUnder(const FVector2f& Screen, const FVector2f& At) const;   // 0 attachments, 1 camos
	void PaintTabs(const struct FHudPaint& P, int32 L, const FVector2f& Screen, float F) const;
	void StepCard(int32 MovedOut, int32 Down);
	FVector2f CardAt(int32 Which, float& Size, float& Seen) const;   // middle of a camo in their row on a screen of 1920 x 1080, how large, how much of it there is
	int32 KindUnder(const FVector2f& Screen, const FVector2f& At) const;
	void ChooseKind(int32 Kind);
	int32 GunUnder(const FVector2f& Screen, const FVector2f& At) const;    // of those above
	void PaintGuns(const struct FHudPaint& P, int32 L, const FVector2f& Screen, float F) const;
	void PaintWall(const struct FHudPaint& P, int32 L, const FVector2f& Screen, float F, double Time) const;
	void Try(int32 Item);                   // on the gun in the picture only
	void Take();                            // what is chosen goes on, or off again
	void Strip();
	FName Coat() const;                     // the paint of the gun in the picture
	FThings Wearing(int32 InPlace, int32 Item) const;   // everything on it, with this in that place
	void Keep(const FThings& Things);
	void Count();                           // the bars, for what is on the gun in the picture
	void PaintStats(const struct FHudPaint& P, int32 L, FVector2f At, float F, int32 Columns) const;
	void PaintDial(const struct FHudPaint& P, int32 L, const FVector2f& Screen, float F) const;
	static FString HintOf(const UWeaponAttachment* What);

	float Scale(const FVector2f& Screen) const { return FMath::Min(Screen.X / 1920.f, Screen.Y / 1080.f); }
	FVector2f Spot(const FVector2f& Screen, const FVector2f& On1920) const;   // from the middle, so wide screens stay in balance
	float CellAt(const FVector2f& Screen, int32 Item) const;                  // left edge
	int32 RowUnder(const FVector2f& Screen, const FVector2f& At) const;
	int32 PlaceUnder(const FVector2f& Screen, const FVector2f& At) const;
	int32 ItemUnder(const FVector2f& Screen, const FVector2f& At) const;
	bool OnStrip(const FVector2f& Screen, const FVector2f& At) const;

	UPROPERTY(Transient) TObjectPtr<class AGunStage> Stage;
	UPROPERTY(Transient) TObjectPtr<AActor> MenuCamera;
	void SetAside(bool bAway);   // everything else a match has on the screen
	TMap<TWeakObjectPtr<UUserWidget>, FVector2D> MovedOut;
	double NextLook = 0.0;
	FString When;            // in a match: from when on it counts
	UPROPERTY(Transient) TMap<TObjectPtr<UObject>, TObjectPtr<class UMaterialInstanceDynamic>> Greys;   // of the pictures of what is still locked
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;   // pictures and guns of the page
	FGunStats Bare, Shown, Taken;   // the gun by itself, as it is in the picture, as it is kept
	float Bars[FGunStats::Num] = {};   // on their way
	TArray<FRow> Rows;
	TArray<FPlace> Places;
	int32 PlacesOf = INDEX_NONE;   // the gun they belong to: another one can be chosen while the wall of the last one still fades
	int32 Gun = 0, Place = 0, Item = 0;
	bool bEdit = false;
	bool bPlace = false;     // a place on the gun is open: the row of what fits there is up. The way back: place, gun, list
	float Strip01 = 0.f;     // the row on its way up
	bool bCamos = false;     // the camos are looked at, not the places
	float Wall = 0.f;        // the row of camos on its way up
	float Slide = 0.f, SlideSpeed = 0.f;   // which camo is in the middle of their row, on its way
	double CoatDue = 0.0;    // the gun is painted when the row has nearly come to rest, not for every one that goes by
	TSharedPtr<struct FStreamableHandle> Coats;
	float Under = 0.f;       // which kind the line is under, on its way
	int32 Hover = INDEX_NONE;   // a camo under the arrow
	int32 OverGun = INDEX_NONE; // a gun of those above
	bool bLeaving = false;
	bool bPad = false;
	bool bDrag = false;
	float Dragged = 0.f;     // degrees, since the button went down
	FVector2f Last = FVector2f::ZeroVector;
	FVector2f Stick = FVector2f::ZeroVector;
	float Pull = 0.f;
	float Cover = 1.f;       // black over everything while the stage changes
	float Edit = 0.f;        // 0 the list, 1 the gun
	float Scroll = 0.f, ScrollTo = 0.f, ScrollSpeed = 0.f;   // of the strip, in cells
	bool bWheeled = false;   // what comes to rest under the arrow is looked at
	double Turned = 0.0;     // when this gun or this side of the page came up
	double Changed = -10.0;  // when something was put on
	double Refused = -10.0;
	FString Note;            // what came off because of it
};
