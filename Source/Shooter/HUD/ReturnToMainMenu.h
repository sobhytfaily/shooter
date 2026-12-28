// The menu of a match (Esc, Options): a few words in the middle of the dimmed picture. The match goes on behind it. The settings and the
// WEAPONS page open over it and come back to it. Drawn, no Widget Blueprint; it also knows how to leave a match in good order.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ReturnToMainMenu.generated.h"

UCLASS()
class SHOOTER_API UReturnToMainMenu : public UUserWidget
{
	GENERATED_BODY()

public:
	void MenuSetup();
	void MenuTearDown();

protected:
	virtual bool Initialize() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override { return NativeOnMouseButtonDown(Geometry, Event); }
	virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override { return FReply::Handled(); }
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FNavigationReply NativeOnNavigation(const FGeometry& Geometry, const FNavigationEvent& Event, const FNavigationReply& Default) override { return FNavigationReply::Stop(); }

private:
	enum class ELine : uint8 { Resume, Weapons, Settings, Team, Respawn, Leave, Num };

	bool IsOffered(ELine Line) const;    // there at all in this match
	bool IsReady(ELine Line) const;      // and can be used right now
	bool NeedsASecond(ELine Line) const; // press again to do it
	FString NameOf(ELine Line) const;
	FString HintOf(ELine Line) const;
	void Use(ELine Line);
	void Move(int32 Step);
	void Pick(ELine Line);
	bool IsOver() const;                 // the match
	bool IsAway() const;                 // another page is over it
	void TakeInput();
	int32 Under(const FVector2f& Screen, const FVector2f& At) const;
	float Middle(int32 Which, const FVector2f& Screen) const;   // of a line, from above
	TArray<ELine, TInlineAllocator<6>> Lines() const;
	static float Scale(const FVector2f& Screen) { return FMath::Min(Screen.X / 1920.f, Screen.Y / 1080.f); }

	class AShooterPlayerController* Player() const;
	const class AShooterGameState* Match() const;
	class AShooterCharacter* Body() const;   // alive

	ELine Chosen = ELine::Resume;
	bool bAsked = false;                 // the chosen line has been pressed once and waits for the second time
	float Lit[(int32)ELine::Num] = {};
	float In = 0.f, Away = 0.f;
	double Opened = 0.0;
	bool bWasOver = false;               // opened when the match was over already
	TWeakObjectPtr<class USettingsWidget> SettingsPage;
	TWeakObjectPtr<class UWeaponsPage> WeaponsPage;
	bool HasStage() const;               // the camera is with the guns
	UPROPERTY() TObjectPtr<class UBackgroundBlur> Blur;

	// Leaving: the server lets the body go first, then the session ends, then the main menu loads
	UFUNCTION() void OnDestroySession(bool bWasSuccessful);
	UFUNCTION() void OnPlayerLeftGame();
	void LeaveMatch();
	void UnbindLeftGame();
	void TravelToMainMenu();
	bool bLeaving = false;
	bool bDestroyIssued = false;
	TWeakObjectPtr<class AShooterCharacter> BoundCharacter;
	FTimerHandle LeaveFallbackTimer;
	UPROPERTY() TObjectPtr<class UMultiplayerSessionsSubsystem> Sessions;
};
