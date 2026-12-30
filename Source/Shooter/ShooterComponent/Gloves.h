#pragma once

#include "CoreMinimal.h"

/** Which gloves the own hands wear. The shapes and looks are made by docs/characters/gloves; only the player himself sees them so close */
struct FGloves
{
	/** Key of the look, None: what the soldier wears */
	static FName Worn();
	/** Its shape, and its look in Look; null when there is no such glove */
	static class USkeletalMesh* Load(FName Key, class UMaterialInterface*& Look);
};
