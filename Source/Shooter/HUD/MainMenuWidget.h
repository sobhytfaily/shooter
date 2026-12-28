// The main menu: one drawn screen over the war scene of StartGameMap. Start page, what can be played, play against bots, create a match.
// The online part (finding, hosting, invites) stays in UMenu; the server list and the settings open over this.

#pragma once

#include "CoreMinimal.h"
#include "Menu.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "MainMenuWidget.generated.h"

UCLASS()
class SHOOTER_API UMainMenuWidget : public UMenuScreen
{
	GENERATED_BODY()
public:
	virtual void OpenHostPage() override { OpenPage(EPage::Host); }
	virtual bool IsHostPageOpen() const override { return Page == EPage::Host; }
	virtual void SetBusy(bool bInBusy, const FString& InStatus) override { bBusy = bInBusy; Status = InStatus; BusySince = FPlatformTime::Seconds(); }
	/** Only the page that makes a match waits for it, and not for ever */
	bool IsBusy() const { return bBusy && Page == EPage::Host && FPlatformTime::Seconds() - BusySince < 20.; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override { return NativeOnMouseButtonDown(Geometry, Event); }
	virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event) override;
	virtual FNavigationReply NativeOnNavigation(const FGeometry& Geometry, const FNavigationEvent& Event, const FNavigationReply& Default) override { return FNavigationReply::Stop(); }

private:
	enum class EPage : uint8 { Home, Play, Bots, Host };
	enum class ELine : uint8
	{
		Play, PlayBots, Multiplayer, Range, Weapons, Packs, Settings, Exit,
		BotMode, BotMap, BotCount, BotSkill, BotEven, BotStart,
		HostMode, HostMap, HostPlayers, HostAccess, HostPassword, HostBots, HostBotCount, HostBotSkill, HostStart,
		Back, Num
	};
	enum class EKind : uint8 { Action, Choice, Tick, Letters };
	struct FPlace { ELine Line; float Mid; float Height; float Here; };   // Here: 0 folded away, 1 open

	void OpenPage(EPage New);
	void Leave();                      // one page back
	void Use(ELine Line, int32 Step);  // a click, a key: Step -1 or 1 for choices
	void Move(int32 Step);
	bool IsOffered(ELine Line) const;  // depends on other lines: the password only of a private match
	bool IsAway() const;               // the server list or the settings are over it
	static bool IsList(EPage Which) { return Which == EPage::Home || Which == EPage::Play; }   // only big lines that lead somewhere
	static EKind KindOf(ELine Line);
	static TArrayView<const ELine> LinesOf(EPage Which);
	FString NameOf(ELine Line) const;
	FString ValueOf(ELine Line) const;
	FString HintOf(ELine Line) const;
	/** The map after this one in the choice of a mode; None is "in turn" and comes first */
	static FName TurnMap(EBotMatchMode Mode, FName Map, int32 Step);
	static FString MapHint(EBotMatchMode Mode, FName Map);
	float Scale(const FVector2f& Screen) const { return FMath::Min(Screen.X / 1920.f, Screen.Y / 1080.f); }
	TArray<FPlace> Arrange(const FVector2f& Screen) const;
	const FPlace* Under(const TArray<FPlace>& Places, const FVector2f& Screen, const FVector2f& Mouse) const;
	void TurnCamera(float DeltaTime);

	EPage Page = EPage::Home;
	ELine Chosen = ELine::Play;
	float Lit[(int32)ELine::Num] = {};    // how much a line is the chosen one
	float Open[(int32)ELine::Num] = {};   // how much a line is unfolded
	double Born = 0.0;
	double Turned = 0.0;       // when the page came up
	float Away = 0.f;
	float Wide = 0.f;          // the dark reaches further, for the server list
	bool bBusy = false;
	double BusySince = 0.;
	FString Status;
	FString LeftBecause;       // the last match ended without the player asking for it
	FBotMatchSettings Bots;
	TWeakObjectPtr<class USettingsWidget> Settings;
	TWeakObjectPtr<class UWeaponsPage> Weapons;
	TWeakObjectPtr<class UPacksPage> Packs;
	TSharedPtr<struct FStreamableHandle> Prepared;   // what those two need

	UPROPERTY()
	TObjectPtr<class UTexture2D> Logo;
	FSlateBrush LogoBrush;

	// The camera breathes and leans after the mouse
	UPROPERTY()
	TObjectPtr<class ACameraActor> Camera;
	bool bStaged = false;
	FVector CameraAt = FVector::ZeroVector;
	FRotator CameraLook = FRotator::ZeroRotator;
	FVector2f Mouse = FVector2f::ZeroVector;   // -1..1 from the middle
	FVector2f Lean = FVector2f::ZeroVector;
};
