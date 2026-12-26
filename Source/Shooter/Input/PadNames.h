#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

/** Names of the controller's buttons on screen: Xbox or PlayStation. Setting "PadNames": 0 = whatever is plugged in, 1 = Xbox, 2 = PlayStation */
namespace PadNames
{
	bool IsPlayStation();
	/** nullptr = the same on both */
	const TCHAR* PlayStationName(const FKey& Key);
}
