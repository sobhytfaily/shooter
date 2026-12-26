// A quiet word beside the aim point, under the place of the player's own kills: an enemy they had hurt fell to somebody else.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AssistNote.generated.h"

UCLASS()
class SHOOTER_API UAssistNote : public UUserWidget
{
	GENERATED_BODY()

public:
	void Add(const FString& Name);

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	struct FNote { FString Name; double Time = -100.0; };
	TArray<FNote> Notes;
};
