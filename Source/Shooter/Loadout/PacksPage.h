// The PACKS page of the main menu: a case in the dark room of the weapons page, what gives the next one and what the chances are. Held long enough it
// goes off, and the gun with its new camo comes out. What is inside was decided on the levels server before anything moves. docs/systems/packs.md

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Shooter/Levels/LevelSubsystem.h"
#include "PacksPage.generated.h"

UCLASS()
class SHOOTER_API UPacksPage : public UUserWidget
{
	GENERATED_BODY()
public:
	static UPacksPage* Open(APlayerController* PC);
	/** Loads in the background what the page and the weapons page need, so that they open at once. As long as the handle is kept */
	static TSharedPtr<struct FStreamableHandle> Prepare();
	bool HasStage() const { return Stage != nullptr; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event) override;
	virtual void NativeOnFocusLost(const FFocusEvent& Event) override { bDown = false; }
	virtual FNavigationReply NativeOnNavigation(const FGeometry& Geometry, const FNavigationEvent& Event, const FNavigationReply& Default) override { return FNavigationReply::Stop(); }

private:
	enum class EStep : uint8 { Shut, Asking, Climbing, Bursting, Shown };
	void Go(EStep New);
	void Main(bool bNow, bool bByKey = false);       // the one button
	void Next();                // the case again
	void Wear();                // the new camo goes on the gun
	void Buy();                 // a pack for brass: the server is asked, nothing changes here before it has answered
	class UAudioComponent* Sound(const TCHAR* Name, float Volume = 1.f);   // /Game/Sound/Pack/SW_Pack_<Name>
	void Hush(bool bNow);       // the music of the menu steps back
	enum EButton { ButtonWear, ButtonNext, ButtonOpen, ButtonBuy, ButtonLess, ButtonMore, ButtonLeft, ButtonRight, ButtonShop, ButtonOffers, ButtonGuns = ButtonOffers + 4, ButtonAll = ButtonGuns + 5 };
	bool Place(int32 Which, const FVector2f& Screen, FVector2f& Mid, FVector2f& Half) const;   // false: it is not there now
	int32 ButtonUnder(const FVector2f& Screen, const FVector2f& At) const;
	void Press(int32 Which);
	const struct FCrate* Chosen() const;
	void Choose(int32 New, float Way);   // the other kind of pack
	void OpenShop(bool bNow);
	void Order(int32 Which);    // Steam asks the player, the server tells when it is paid
	void Opener(const struct FHudPaint& P, int32 L, const FVector2f& S, float F, bool bCan) const;   // OPEN CRATE
	void Plate(const struct FHudPaint& P, int32 L, const FVector2f& S, float F) const;   // the price
	void Shop(const struct FHudPaint& P, int32 L, const FVector2f& S, float F) const;
	float Scale(const FVector2f& Screen) const { return FMath::Min(Screen.X / 1920.f, Screen.Y / 1080.f); }
	FVector2f Spot(const FVector2f& Screen, const FVector2f& On1920) const;
	ULevelSubsystem* Levels() const;

	UPROPERTY(Transient) TObjectPtr<class AGunStage> Stage;
	UPROPERTY(Transient) TObjectPtr<class APackCase> Case;
	UPROPERTY(Transient) TObjectPtr<class APackSparks> Sparks;
	UPROPERTY(Transient) TObjectPtr<class APackShapes> Shapes;
	UPROPERTY(Transient) TObjectPtr<AActor> MenuCamera;
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;   // the guns, so none has to be waited for
	UPROPERTY(Transient) TMap<FName, TObjectPtr<class USoundBase>> Sounds;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> Humming;   // while it is held
	bool bHushed = false, bBreath = false, bWaits = false;
	uint64 Ticked = 0;
	int32 Beaten = 0;                                                 // of the beats before the rare ones open
	EStep Step = EStep::Shut;
	float Since = 0.f;       // in this step
	float Charge = 0.f;
	bool bAuto = false;         // one press on OPEN CRATE holds it by itself
	bool bDown = false, bPad = false, bLeaving = false, bAnswered = false, bGot = false, bWorn = false, bDrag = false;
	FPrize Prize;
	int32 Rung = 0;          // how far the light has climbed
	float Flash = 0.f, Side = 1.f, Cover = 1.f;
	float ButtonLit[ButtonAll] = {};
	int32 Kind = 0;             // of pack
	float GunsOut = 0.f;        // the row of guns makes room while the case is open
	float GunAt = 0.f;          // which one is in the middle right now, on its way to GunPick
	float GunFar(int32 Which) const;   // how many places it is from the middle, the short way round
	int32 GunPick = 0;          // for this gun, where a pack lets them choose: which of GunSetup::All()
	UPROPERTY(Transient) TArray<FSlateBrush> GunIcons;
	bool HasGun(int32 Which) const;   // such a pack still has something for it
	void PickGun(int32 Way);          // the next one, or none if there is only this
	void Guns(const struct FHudPaint& P, int32 L, const FVector2f& S, float F) const;
	bool bKind = false, bBuying = false;
	int32 Many = 1, Sold = 1;   // packs to buy at once; those that are being paid right now
	float Beat = 0.f;           // the number jumps a little when it changes
	void Count(int32 Way);      // one more or one less
	float Flight = -1.f;        // seconds since the brass set off, below 0: none is on its way
	bool bGain = false, bLanded = false;   // towards the player; it has arrived
	float Before = 0.f;            // the balance before it
	mutable FVector2f SignAt = FVector2f(0.9f, 0.17f);   // where the balance is, in shares of the screen
	double Clinked = 0.;
	int32 Landings = 0, LastBrass = 0, PickHeard = INDEX_NONE, Armed = INDEX_NONE;   // Armed: the offer pressed once
	float Lying = -1.f;         // seconds since the last piece fell into the case
	UPROPERTY(Transient) TObjectPtr<class APackBrass> Pieces;
	float Purse = 0.f;          // the balance is seen while brass comes back out of a pack
	float Gleam = 0.f, Brass = -1.f;   // the light when it arrives; the number on the screen runs after the real one
	bool bShop = false;
	float ShopIn = 0.f, Again = 0.f;
	int32 Pick = 1;
	FString Waiting;            // the order Steam asks about
	double AskAt = 0., AskedSince = 0.;
	int32 Over = INDEX_NONE;
	FVector2f Stick = FVector2f::ZeroVector;
	float Pull = 0.f, Away = 0.f;   // the triggers; how far the words have stepped back for a gun that is looked at closely
	FString Note;
	double NoteAt = -100., NextLook = 0.;
};
