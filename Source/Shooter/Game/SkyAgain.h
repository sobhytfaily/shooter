#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "SkyAgain.generated.h"

/** The sky light takes a picture of the sky when a map opens, sometimes before the sky's own material is ready to be drawn.
 *  Then everything in the shade is pitch black for the whole match, below the best light setting. So it takes the picture again a few times, until two in a row show the same light. */
UCLASS()
class SHOOTER_API USkyAgain : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

private:
	void Again();
	FTimerHandle Timer;
	int32 Times = 0;
	float Before = 0.f;
};
