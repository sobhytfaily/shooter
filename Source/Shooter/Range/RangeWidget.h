// What the range tells about a shot: a small number at the target, and one quiet line at the top.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RangeWidget.generated.h"

UCLASS()
class SHOOTER_API URangeWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	static URangeWidget* Show(APlayerController* Player);
	/** KillSeconds below 0: the target still stands */
	void Hit(const AActor& Target, float Damage, bool bHead, float Metres, float KillSeconds);

	/** Guns that fire straight: what flies in an arc has no pattern to show */
	static bool HasSpray(const class AWeapon& Gun);
	/** The player fired. View: where they look; Aim and Ways: the crosshair and the bullets as the muzzle sees them; Moved: what the recoil has turned the view so far. True: a new spray began */
	bool Shot(const class AWeapon& Gun, const FRotator& View, const FVector& Aim, const TArray<FVector>& Ways, float SpreadDeg, const FVector2D& Moved);

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	struct FNumber
	{
		TWeakObjectPtr<const AActor> Target;
		FVector At = FVector::ZeroVector;
		float Damage = 0.f;
		float Time = 0.f;
		bool bHead = false;
		bool bNext = false;   // took the place of the one before
	};
	static constexpr float Together = 0.04f;   // hits this close are one number: pellets, a blast; the fastest gun takes longer between two shots
	static constexpr float NumberSeconds = 0.95f;
	static constexpr float LineSeconds = 5.f;

	/** One spray. Places are in cm on a wall 25 m away, from where the player aimed at the first shot (X right, Y up) */
	struct FSpray
	{
		TWeakObjectPtr<UClass> Gun;
		TArray<FVector2f> Bullets;
		TArray<FVector2f> Climb;                    // the gun's own way, without the player's hand
		FRotator First = FRotator::ZeroRotator;
		FVector2D Moved = FVector2D::ZeroVector;    // what the recoil had turned before
		FVector2D Peak = FVector2D::ZeroVector;     // the highest since the last shot (degrees)
		FVector2f LastAim = FVector2f::ZeroVector;
		float Cone = 0.f, Highest = 0.f;            // degrees
		float Group = 0.f;                          // the two bullets furthest apart
		float ShotAt = -100.f;
		int32 Shots = 0, NewFrom = 0;
		FVector2f Place(const FVector& Way) const;
		FVector2f Place(const FVector2D& Turned) const { return Place(FRotator(First.Pitch + Turned.Y, First.Yaw + Turned.X, 0.f).Vector()); }
	};
	void DrawSpray(struct FHudPaint& P, int32& Layer, const FGeometry& Geometry) const;
	/** How many cm the panel has to reach up from the first aim to show it all */
	float NeededReach() const;
	FSpray Spray, Before;
	float Shown = 0.f;      // 0 to 1
	float Reach = 0.f;      // cm, eased

	float Now() const;

	TArray<FNumber> Numbers;
	float LineAt = -100.f;
	float LineMetres = 0.f;
	float LineDamage = 0.f;
	float LineKill = -1.f;
	bool bLineHead = false;
};
