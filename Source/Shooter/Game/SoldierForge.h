#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SoldierForge.generated.h"

/** Editor only: brings in the soldiers made by the forge (docs/character_renovation) */
UCLASS()
class SHOOTER_API USoldierForge : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Fills a body from a .sol file: every distance step with its own corners, normals and weights. Use on a duplicate of a body that has the right bones. Returns the triangles of each step, empty on failure */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<int32> FillBody(class USkeletalMesh* Mesh, const FString& File, const TArray<float>& ScreenSizes);
	/** Writes a skinned or static mesh as text, with its place on the picture: B bones, V places with weights, T triangles with slot and three times u v */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static bool WriteLook(class UObject* Mesh, const FString& File);
	/** Dresses the arms of first person anew: points, bones, weights and triangles stay those of From, only the light over the surface and the place on the picture come from the file (for each corner: normal, tangent, side, u v; in the order of WriteLook). Returns the triangles, below 0 on failure */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 DressArms(class USkeletalMesh* Mesh, class USkeletalMesh* From, const FString& File, const FString& Lining = TEXT(""));
	/** Says in words whether two skinned meshes have exactly the same points, weights, triangles and bones */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static FString SameShape(class USkeletalMesh* A, class USkeletalMesh* B);
	/** FillBody for what is worn on the head */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<int32> FillHeadwear(class UStaticMesh* Mesh, const FString& File, const TArray<float>& ScreenSizes);
};
