#pragma once

#include "CoreMinimal.h"

class UStaticMeshComponent;
struct FStreamableHandle;

/** One piece of a knife. A piece that moves turns about its pivot, together with the one it hangs on */
struct FKnifePiece
{
	const TCHAR* Name;
	FVector Pivot = FVector::ZeroVector;
	int32 On = INDEX_NONE;   // the piece it hangs on
	int32 Joint = INDEX_NONE;   // which of the two angles turns it
};

struct FKnifeShape
{
	const TCHAR* Key;
	const TCHAR* Title;
	TArray<FKnifePiece> Pieces;
	bool bReverse = false;   // the blade leaves the fist at the little finger
	float Guard = 5.f;   // where the blade begins
};

/** What a knife is made of and how thick its handle is. Axes: X thickness, Y to the tip, Z to the back of the blade, cm; 0 is the middle of the hand */
namespace KnifeLook
{
	const TArray<FKnifeShape>& All();
	/** The meshes of every knife, to load them ahead */
	void AddMeshes(TArray<struct FSoftObjectPath>& To);
	const FKnifeShape& Find(FName Knife);
	/** The rare paints (docs/weapons/knives/finishes.txt): every one fits every knife */
	struct FFinish { const TCHAR* Key; const TCHAR* Title; };
	const TArray<FFinish>& Finishes();
	/** What to write for it: KARAMBIT, or KARAMBIT BLACK OPAL */
	FString Title(FName Knife, FName Finish);
	/** The name of a knife with its finish on the levels server, karambit.opal, and back. False: there is no such one */
	FName IdOf(FName Knife, FName Finish);
	bool Read(const FString& Id, FName& Knife, FName& Finish);
	/** For what can also show a pair of gloves: then Knife is its key. Anything else is the plain knife */
	void ReadAny(FName Id, FName& Knife, FName& Finish);
	/** Only another paint and not another thing */
	bool IsAlike(FName A, FName B);
	FString PaintPath(FName Finish);
	class UMaterialInterface* Paint(FName Finish);
	/** Loads all of it in the background, so that nothing stutters when it is drawn for the first time. Keep what comes back */
	TSharedPtr<FStreamableHandle> Warm(FName Knife, FName Finish);
}

/** The pieces of a knife as they stand in the world. Or a pair of gloves (FGloves), which is one piece */
struct FKnifeParts
{
	FName Knife, Finish;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> Pieces;
	/** Makes them anew if it is another knife or finish. True: they were */
	bool Take(AActor* Owner, FName NewKnife, FName NewFinish, TFunctionRef<void(UStaticMeshComponent*)> Setup, float Glow = 0.3f);   // Glow: 1 in one's own hands; on others it must not give anybody away
	void Place(const FTransform& World, const float (&Angles)[2]);
	/** All of it, open, in its own axes */
	FBox GetBox() const;
	void Show(bool bShow);
	void Drop();
private:
	void Cover(const FKnifeShape& Shape, class UMaterialInterface* Paint, float Glow);
};
