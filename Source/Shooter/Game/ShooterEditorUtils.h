#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ShooterEditorUtils.generated.h"

class UBlendSpace;

/** Editor-only helpers callable from editor Python scripts (unreal.ShooterEditorUtils). */
UCLASS()
class SHOOTER_API UShooterEditorUtils : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Rebuilds a blend space's internal grid/triangulation after its samples were changed by script. Returns false outside the editor. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static bool ResampleBlendSpace(UBlendSpace* BlendSpace);
};
