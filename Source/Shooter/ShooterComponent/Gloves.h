#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"

/** The gloves a player can win. Their shapes and looks are made by docs/characters/gloves; what comes with them: docs/systems/gloves.md.
 *  On the levels server they are the camos of a "gun" called gloves, as the knives are those of "knife". None: what the soldier wears */
struct SHOOTER_API FGloves
{
	struct FLook { const TCHAR* Key; const TCHAR* Title; int32 Shape; };   // named as on the levels server
	static const TArray<FLook>& All();
	/** The three cuts they come in, as the row on the WEAPONS page sorts them */
	static constexpr int32 NumShapes = 3;
	static const TCHAR* ShapeTitle(int32 Shape);
	static bool Has(FName Key);
	/** The soldier's own ones, where a pair of them has to be shown */
	static const FName Issued;
	/** A pair standing side by side, for the menu. Null: neither a look nor Issued */
	static FString PairPath(FName Key);
	static FString LookPath(FName Key);

	/** On the own hands: what the test command says, else what this body wears */
	static FName Worn(const class AShooterCharacter* On);
	/** Its shape, and its look in Look; null when there is no such glove */
	static class USkeletalMesh* Load(FName Key, class UMaterialInterface*& Look);
	/** On a body as others see it: a mesh of its own in place of the hands, moving with the body. Both have to be in memory (Warm). On: what is there now, made, changed or taken away. True: it is on */
	static bool DressBody(class USkinnedMeshComponent* Body, FName Key, TWeakObjectPtr<class UBodyGlove>& On);
	/** The same soldier without his hands; null while it is not in memory */
	static class USkeletalMesh* Bare(const class USkeletalMesh* Body);
	static TSharedPtr<FStreamableHandle> Warm(FName Key, const class USkeletalMesh* Body, FStreamableDelegate Done);
};
