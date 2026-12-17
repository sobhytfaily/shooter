// Hand-placed map hints for bots (T-0019).

#include "BotHintPoint.h"
#include "Components/SceneComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/Engine.h"

ABotHintPoint::ABotHintPoint()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	FacingArrow = CreateDefaultSubobject<UArrowComponent>(TEXT("FacingArrow"));
	FacingArrow->SetupAttachment(Root);
	FacingArrow->ArrowSize = 1.5f;
	FacingArrow->bIsScreenSizeScaled = true;
	FacingArrow->SetHiddenInGame(true);

#if WITH_EDITORONLY_DATA
	EditorIcon = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("EditorIcon"));
	if (EditorIcon)
	{
		EditorIcon->SetupAttachment(Root);
		EditorIcon->bIsScreenSizeScaled = true;
		EditorIcon->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
	}
#endif
}

FVector ABotHintPoint::GetFacingDirection() const
{
	return FacingArrow ? FacingArrow->GetForwardVector() : GetActorForwardVector();
}

bool ABotHintPoint::IsUsableBy(ETeam BotTeam) const
{
	if (!bEnabled) return false;
	return Team == ETeam::ET_NoTeam || BotTeam == ETeam::ET_NoTeam || Team == BotTeam;
}

TArray<ABotHintPoint*> ABotHintPoint::GetHintsOfType(const UObject* WorldContextObject, EBotHintType Type, ETeam BotTeam)
{
	TArray<ABotHintPoint*> Result;
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	if (World == nullptr) return Result;
	for (TActorIterator<ABotHintPoint> It(World); It; ++It)
	{
		ABotHintPoint* Hint = *It;
		if (Hint && Hint->HintType == Type && Hint->IsUsableBy(BotTeam))
		{
			Result.Add(Hint);
		}
	}
	return Result;
}
