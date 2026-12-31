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

	/** Looks straight down on the loaded map from TopZ: height (float) and hit mesh (int32 index) for every cell, rows along -X (north up), columns along +Y. Returns the mesh names. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<FString> SampleTopDown(FVector2D Center, float Size, int32 Cells, float TopZ, float BottomZ, const FString& File);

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

	/**
	 * Replaces the geometry of a weapon mesh with static meshes, each one moving with a bone of its skeleton (body, magazine, bolt...).
	 * Fit moves and scales the parts into place; all get the one material. Use on a duplicate. Returns triangles, -1 on failure.
	 */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 BuildWeaponMesh(class USkeletalMesh* Mesh, const TArray<class UStaticMesh*>& Parts, const TArray<FName>& Bones, FTransform Fit, class UMaterialInterface* Material);

	/** Every triangle of a gun's mesh at rest, three corners each, in the axes of the mesh: to measure where things can be put on it. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<FVector> SkeletalTriangles(class USkeletalMesh* Mesh);

	/** A copy of a weapon part (kept in memory only) grown round a point, both in the part's own numbers: for BuildWeaponMesh. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static class UStaticMesh* GrownPart(class UStaticMesh* Part, FVector About, float Size);

	/** Fills Mesh from a file written by docs/weapons/knives/knife_models.py: corners with their own normals and colours, one slot for each material, smaller copies for far away. Returns its slots in order, empty on failure. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<FName> FillMesh(class UStaticMesh* Mesh, const FString& File);

	/** Adds Others to Mesh as they stand, each with its own material slot (Looks: Mesh first, then the others; the same look shares a slot). Use on a duplicate. Returns its triangles, -1 on failure. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 JoinMeshes(class UStaticMesh* Mesh, const TArray<class UStaticMesh*>& Others, const TArray<class UMaterialInterface*>& Looks);

	/**
	 * Adds a solid with flat sides to a weapon mesh, moving with one bone: two outlines with as many corners each, joined side by side and closed at
	 * both ends. For sights, rails and other small parts no pack has. Slot is made if missing. Returns the triangles added, -1 = failed.
	 */
	UFUNCTION(BlueprintCallable, Category = "Editor")
	static int32 AddWeaponSolid(class USkeletalMesh* Mesh, FName Bone, FName Slot, class UMaterialInterface* Material, const TArray<FVector>& From, const TArray<FVector>& To);

	/** Adds or moves a socket on this mesh only (a skeleton socket of the same name is overridden by it). */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static bool SetMeshSocket(class USkeletalMesh* Mesh, FName Socket, FName Bone, FVector Location, FRotator Rotation);

	/** Makes the lights of a Cascade effect reach less far (ours only: duplicate a marketplace one first). */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 ScaleEffectLights(class UParticleSystem* Effect, float Radius, float Brightness);

	/** Opens a tube along Y: polygons that lie fully within Radius of the line X,Z between YMin and YMax. bDelete removes them. Use on a duplicate. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<FString> MeshPolygonsInTube(class USkeletalMesh* Mesh, float X, float Z, float Radius, float YMin, float YMax, bool bDelete);

	/** Tips a bone forward (the way the character faces) by this many degrees in every frame, on top of its animation. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static bool LeanBoneForward(UAnimSequence* Sequence, FName Bone, float Degrees);

	/** Every loose piece of a mesh that lies wholly inside the box (mesh space) goes with another bone. Returns how many points. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 GivePiecesToBone(USkeletalMesh* Mesh, const FVector& Min, const FVector& Max, FName Bone);

	/** Moves every point inside the box (mesh space): makes a handle longer, a part shorter. Returns how many points. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 MovePoints(USkeletalMesh* Mesh, const FVector& Min, const FVector& Max, const FVector& By);

	/** For a clip that ends one frame short of its start: adds that closing frame, a copy of the first. bEaseLast also halves the step before it. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 AddClosingFrame(UAnimSequence* Sequence, bool bEaseLast);

	/** Makes a clip loop without a hitch: its last Frames ease into the first one. SmoothBones (with their children) also lose frame-to-frame shake. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 CloseLoop(UAnimSequence* Sequence, int32 Frames, const TArray<FName>& SmoothBones, int32 SmoothPasses);

	/** Lists the FABRIK nodes of an anim blueprint; with bCopyTargetRotation the tip bone also takes the target's rotation. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<FString> SetFabrikRotation(UAnimBlueprint* AnimBlueprint, bool bCopyTargetRotation);

	/** Every state machine transition: "machine: from -> to | automatic | blend time | rule". */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<FString> ListAnimTransitions(UAnimBlueprint* AnimBlueprint);

	/** Lets this transition fire by itself when its clip is about to end, instead of by its rule. Returns how many were changed. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 SetTransitionAutomatic(UAnimBlueprint* AnimBlueprint, const FString& Machine, const FString& From, const FString& To, float TriggerTime, float BlendTime);

	/** Adds a section at the end of a montage: Clip stretched to Seconds, with the ReloadFinished notify at FinishAt. An existing section of that name stays as it is. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static bool AddMontageSection(class UAnimMontage* Montage, FName Section, UAnimSequence* Clip, float Seconds, float FinishAt);
	/** The same notify as one the montage already has, at At seconds of this section. Removes others of that name in the section first when bFirst */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static bool AddMontageNotify(class UAnimMontage* Montage, FName Section, const FString& Like, float At, bool bFirst);
	/** What a montage is made of, a line each: "section <name> <start>" and "clip <start> <from> <to> <speed> <path>" */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static TArray<FString> DescribeMontage(const class UAnimMontage* Montage);
	/** Builds the walking map of the open level completely, also without a window (the console command stops halfway there). Returns how many tiles it has. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 BuildNavigation();
	/** The open level no longer knows the light that was baked for it: for a map that is a copy of a baked one and is lit live. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static bool ForgetBakedLight();
	/** A map that was loaded without a window has no solid things: this makes them, so rays hit what is there. Returns how many were made. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 WakeCollision();
	/** A mesh whose own triangles are its collision needs no closed hull: only the navigation still sees it, as a shell round the house that no bot walks through. Takes it out. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static bool DropOldHull(class UStaticMesh* Mesh);
	/** One actor that holds many copies of a mesh (grass, stones). Beyond FarEnd they are not drawn; bThin: fewer of them on low settings. No collision. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static class AActor* PlantMany(class UStaticMesh* Mesh, const TArray<FTransform>& Where, class UMaterialInterface* Look, float FarStart, float FarEnd, bool bShadow, bool bThin);
	/** Moves the joints of a physics asset to where the bones of this mesh are (same bone names, other proportions); shapes grow by Size. Returns how many joints. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 FitJoints(class UPhysicsAsset* Asset, USkeletalMesh* Mesh, float Size);
	/** The root bone's reference-pose rotation of the sequence's skeleton. */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static FRotator GetRefRootRotation(UAnimSequence* Sequence);

	/** Writes a skinned mesh as text, for the tools that work on it: B bones, V places with their weights, T triangles with their slot */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static bool WriteSkinned(USkeletalMesh* Mesh, const FString& File);

	/** The sleeves of From with other hands: what hangs on these bones is taken off and the hands in File (docs/characters/hands/hand.js) put on. Returns the triangles, -1 on failure */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 FillHands(USkeletalMesh* Mesh, USkeletalMesh* From, const FString& File, const TArray<FName>& Off, float OffWeight = 0.5f);
	/** What of the slot Hand sits on the forearm (strap and pad) gets the slot Band, so that it stays when other gloves are worn. Returns how many triangles, -1 on failure */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 SplitHand(USkeletalMesh* Mesh, float Beyond = 74.6f);
	/** How many of its triangles each level of detail keeps, before it is filled or trimmed (it is built anew then) */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 SetLodShares(USkeletalMesh* Mesh, const TArray<float>& Shares);
	/** Takes off what lies this far out on both sides, the hands: for the soldiers other gloves are put on. Returns how many triangles went, -1 on failure */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 TrimHands(USkeletalMesh* Mesh, float Beyond);
	/** The other way round: writes the part with this slot into a file FillHands reads. Returns how many triangles */
	UFUNCTION(BlueprintCallable, Category = "Shooter|Editor")
	static int32 SaveHands(USkeletalMesh* Mesh, FName Slot, const FString& File);
};
