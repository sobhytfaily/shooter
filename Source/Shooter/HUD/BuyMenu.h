// The shop of Search and Destroy: a small panel under the middle of the picture. Four shelves, the money, and the team's.
// Mouse, numbers (shelf, then thing) or controller; walking, looking round, voice and map go on meanwhile. docs/systems/search-economy.md

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Shooter/Search/SearchShop.h"
#include "BuyMenu.generated.h"

struct FHudPaint;
class UInputComponent;
class UPlayerPurse;
class UTexture2D;

namespace ShopSign
{
	/** Grenades and kit as small drawings, Mid is their middle and H their height */
	void Draw(const FHudPaint& P, int32 L, EShopKind Kind, FVector2f Mid, float H, const FLinearColor& C);
	/** The narrow letters of the quiet notes */
	FSlateFontInfo Letters(int32 Size, int32 Spacing);
	UTexture2D* GunIcon(ELevelGun Gun);
}

UCLASS()
class SHOOTER_API UBuyMenu : public UUserWidget
{
	GENERATED_BODY()
public:
	void Open();
	void Close();
	bool IsOpen() const { return bOpen; }
	/** Every tick: closes when the shop does, and makes the pictures one after the other before anybody looks */
	void Watch();

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override { return bOpen ? FReply::Handled() : FReply::Unhandled(); }
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override { return NativeOnMouseButtonDown(Geometry, Event); }
	virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override { return bOpen ? FReply::Handled() : FReply::Unhandled(); }

private:
	UPlayerPurse* Purse() const;
	bool LooksByPad() const;
	void ShowPointer(bool bShow);
	/** Top left corner of the panel, and where a thing stands in it */
	static FVector2f Corner(FVector2f Screen, float Tall);
	/** Only as high as what this side can buy */
	float GetTall() const;
	static FVector2f CellAt(int32 Shelf, int32 Row);
	int32 Under(const FGeometry& Geometry, const FPointerEvent& Event) const;
	bool IsForSale(int32 Item) const;

	/** The gun with its own camo and attachments, a grenade: made once, then kept. Null: not ready, or it has none */
	const FSlateBrush* PictureOf(const FShopItem& Item) const;

	void Number(int32 Which);
	void Step(int32 Aside, int32 Down);
	void Choose();
	void GiveBack();

	UPROPERTY(Transient) TObjectPtr<UInputComponent> Keys;
	bool bOpen = false;
	bool bPointer = false;
	bool bPad = false, bPadLook = false;   // what the hand is on: the last key in here, or how the view was turned last
	bool bByKeys = false;      // the last choice came from keys or controller: the mouse does not count until it moves
	double Turned = -100.0;    // opened or closed
	int32 Shelf = -1;          // chosen by its number
	int32 Chosen = -1;         // the thing under the pointer or the controller's choice
	FVector2D LastMouse = FVector2D(-1.0);
	double NextPicture = 0.0;
	int32 PictureAt = 0;
	mutable float MoneyShown = -1.f, CostGlow = 0.f, LongestLeft = 0.f;
	mutable int32 CostShown = 0;
	mutable float Glow[16] = {};
	mutable double PaintedAt = 0.0;
};
