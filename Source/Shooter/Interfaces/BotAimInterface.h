#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "BotAimInterface.generated.h"

UINTERFACE(MinimalAPI)
class UBotAimInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * Implemented by AI controllers (bots). UCombatComponent asks the pawn's controller for its aim point through this
 * interface whenever the controller is not a player controller, instead of deprojecting the viewport (which on a
 * listen server would be the host's screen).
 */
class SHOOTER_API IBotAimInterface
{
	GENERATED_BODY()

public:
	// World-space point the bot wants its shots to land on (aim error already applied by the implementer).
	virtual FVector GetBotAimPoint() const = 0;
};
