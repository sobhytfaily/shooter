// The chat on the lower left: lines come and fade, and while typing the last ones stay. Under it who is talking right now.
// While the line is open the game gets no input at all; Watch looks after it that the game always gets it back.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MatchChat.h"
#include "ChatBox.generated.h"

class UCanvasPanelSlot;
class UEditableText;
class UGameViewportClient;

UCLASS()
class SHOOTER_API UChatBox : public UUserWidget
{
	GENERATED_BODY()
public:
	void Add(const AShooterPlayerState* From, const FString& Text, EChatTo To);
	void Open();
	/** Sends nothing. The input goes back when the key that closed it is up again */
	void Close();
	bool IsOpen() const { return bOpen; }
	/** Every frame, from the chat of the player on this machine */
	void Watch();

#if !UE_BUILD_SHIPPING
	void TestType(const FString& Text);
	void TestSend() { Send(); }
	void TestChannel() { Switch(); }
	int32 GetNumLines() const { return Lines.Num(); }
	bool HasInput() const;
#endif

protected:
	virtual bool Initialize() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FCursorReply NativeOnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	struct FLine
	{
		FString Name, Text;
		TArray<FString> Rows;   // the text as it is broken, the first one stands behind the name
		FLinearColor Tone;
		EChatTo To = EChatTo::All;
		float NameWidth = 0.f;
		double Since = 0.0;
	};
	TArray<FLine> Lines;

	void Send();
	void Switch();
	void GiveBack();
	void Break(FLine& Line) const;
	bool ToTeam() const;
	UFUNCTION()
	void OnTyped(const FText& Text);

	UPROPERTY(Transient)
	TObjectPtr<UEditableText> Entry;
	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanelSlot> EntrySlot;

	bool bOpen = false;
	bool bTeams = false;
	double OpenedAt = 0.0;
	double ClosedAt = 0.0;
	double RefusedAt = -100.0;
	float Shown = 0.f;          // of the line to type in
	static bool bTeamChosen;    // as it was the last time, through all matches
	/** The game window that gets nothing because of a chat. Outlives this widget: a new match may begin while somebody types */
	static TWeakObjectPtr<UGameViewportClient> Taken;
};
