// Hand-placed map hints for bots (T-0019).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shooter/Team.h"
#include "BotHintPoint.generated.h"

// Order matters: placed hint actors store the index. Append new values at the end only.
UENUM(BlueprintType)
enum class EBotHintType : uint8
{
	Cover UMETA(DisplayName = "Cover"),
	SniperSpot UMETA(DisplayName = "Sniper Spot"),
	Ambush UMETA(DisplayName = "Ambush"),
	PatrolPoint UMETA(DisplayName = "Patrol Point"),
	FlagDefense UMETA(DisplayName = "Flag Defense"),
	Overlook UMETA(DisplayName = "Overlook")
};

/**
 * A spot in the map that is good for something (cover, sniping, patrolling...). Place it on the navmesh and point the
 * arrow where a bot standing there should look. Bots and EQS queries find these with GetHintsOfType / TActorIterator.
 * Pure data: no tick, not replicated (AI runs on the server only).
 */
UCLASS()
class SHOOTER_API ABotHintPoint : public AActor
{
	GENERATED_BODY()
public:
	ABotHintPoint();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bot Hint")
	EBotHintType HintType = EBotHintType::PatrolPoint;

	// Only bots on this team use the hint. ET_NoTeam = everyone (and always in Free For All).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bot Hint")
	ETeam Team = ETeam::ET_NoTeam;

	// Relative preference between hints of the same type (higher = picked more often)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bot Hint", meta = (ClampMin = "0.0"))
	float Weight = 1.f;

	// The bot should crouch here (low cover, sniper nest)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bot Hint")
	bool bCrouch = false;

	// Turn a hint off without deleting it
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bot Hint")
	bool bEnabled = true;

	// Where a bot standing here should look (the arrow's direction)
	UFUNCTION(BlueprintPure, Category = "Bot Hint")
	FVector GetFacingDirection() const;

	// True if a bot on BotTeam may use this hint
	UFUNCTION(BlueprintPure, Category = "Bot Hint")
	bool IsUsableBy(ETeam BotTeam) const;

	// All enabled hints of a type usable by BotTeam in the world
	UFUNCTION(BlueprintCallable, Category = "Bot Hint", meta = (WorldContext = "WorldContextObject"))
	static TArray<ABotHintPoint*> GetHintsOfType(const UObject* WorldContextObject, EBotHintType Type, ETeam BotTeam);

protected:
	UPROPERTY(VisibleAnywhere, Category = "Bot Hint")
	class USceneComponent* Root;

	UPROPERTY(VisibleAnywhere, Category = "Bot Hint")
	class UArrowComponent* FacingArrow;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	class UBillboardComponent* EditorIcon;
#endif
};
