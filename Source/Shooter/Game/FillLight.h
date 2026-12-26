#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FillLight.generated.h"

class ADirectionalLight;

/**
 * A faint light from behind the eye that reaches fighters, their guns and hands, and nothing of the map.
 * In the shade with the sun behind them they were black cut-outs. It throws no shadows and gives no glints, so nobody sees it as a light.
 */
UCLASS()
class SHOOTER_API UFillLight : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UFillLight, STATGROUP_Tickables); }
private:
	UPROPERTY() TObjectPtr<ADirectionalLight> Lamp;
	float Sun = 0.f;
};
