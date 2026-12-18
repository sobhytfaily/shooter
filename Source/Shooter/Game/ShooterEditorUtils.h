#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ShooterEditorUtils.generated.h"

class UBlendSpace;
class UAnimBlueprint;
class UAnimationAsset;
class UAnimSequence;

/** Editor-only helpers callable from editor Python scripts (unreal.ShooterEditorUtils). */
UCLASS()
class SHOOTER_API UShooterEditorUtils : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Rebuilds a blend space's internal grid/triangulation after its samples were changed by script. Returns false outside the editor. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static bool ResampleBlendSpace(UBlendSpace* BlendSpace);

	/** Every asset-player node in the anim blueprint (all graphs / state machines): "Graph | Node | /Path/To/Asset" */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<FString> ListAnimBlueprintAssets(UAnimBlueprint* AnimBlueprint);

	/** Points every asset-player node that plays From at To instead (From itself is untouched), then recompiles. Returns the node count. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 ReplaceAnimAssetInAnimBlueprint(UAnimBlueprint* AnimBlueprint, UAnimationAsset* From, UAnimationAsset* To);

	/**
	 * Removes a constant rotation from the root bone and moves it into the root's children, so the visible pose is unchanged.
	 * Retargeted Lyra clips have a root rolled 90 degrees, which makes Rotate Root Bone tip the character over.
	 * Returns the largest component-space change of any child of the root (cm, and degrees), or -1 on failure.
	 */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static float RemoveRootRotation(UAnimSequence* Sequence, FRotator RootRotation);

	/** Overwrites To's bone tracks with From's (same skeleton and key count), keeping To's settings and every reference to it. Returns tracks copied, -1 on mismatch. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 CopyBoneTracks(UAnimSequence* From, UAnimSequence* To);

	/** Deletes every triangle not mainly skinned to one of the given bones or their children, or within JointRadius cm of them. Use on a duplicate. Returns triangles kept, -1 on failure. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 KeepOnlyBones(class USkeletalMesh* Mesh, const TArray<FName>& Bones, float JointRadius);

	/** Gives the triangles mainly skinned to these bones (or their children) their own material slot. Use on a duplicate. Returns triangles changed, -1 on failure. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 GiveBonesMaterial(class USkeletalMesh* Mesh, const TArray<FName>& Bones, FName Slot, class UMaterialInterface* Material, float BeyondX = 0.f);

	/** Separate pieces of the mesh that lie fully inside Region, with their bounds; bDelete removes them. Use on a duplicate. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<FString> MeshPiecesInBox(class USkeletalMesh* Mesh, FBox Region, bool bDelete);

	/** Tips a bone forward (the way the character faces) by this many degrees in every frame, on top of its animation. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static bool LeanBoneForward(UAnimSequence* Sequence, FName Bone, float Degrees);

	/** Makes a clip loop without a hitch: its last Frames ease into the first one. SmoothBones (with their children) also lose frame-to-frame shake. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 CloseLoop(UAnimSequence* Sequence, int32 Frames, const TArray<FName>& SmoothBones, int32 SmoothPasses);

	/** Lists the FABRIK nodes of an anim blueprint; with bCopyTargetRotation the tip bone also takes the target's rotation. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<FString> SetFabrikRotation(UAnimBlueprint* AnimBlueprint, bool bCopyTargetRotation);

	/** The root bone's reference-pose rotation of the sequence's skeleton. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static FRotator GetRefRootRotation(UAnimSequence* Sequence);
};
