#include "Gloves.h"
#include "BodyGlove.h"
#include "Engine/AssetManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstance.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/ShooterCharacter.h"

static TAutoConsoleVariable<FString> CVarGlove(TEXT("gun.Glove"), TEXT(""), TEXT("Gloves on the own hands: cognac, volt, redline ... Empty: those the player wears"));

namespace Gloves
{
	const TCHAR* const Folder = TEXT("/Game/BluePrints/Characters/Gloves/");
	const TCHAR* const Shapes[FGloves::NumShapes] = { TEXT("Driver"), TEXT("Sport"), TEXT("Moto") };
}

const FName FGloves::Issued(TEXT("issued"));

const TArray<FGloves::FLook>& FGloves::All()
{
	static const TArray<FLook> List = {   // as in docs/characters/gloves/skins.cpp
		{ TEXT("cognac"), TEXT("COGNAC"), 0 }, { TEXT("oxblood"), TEXT("OXBLOOD"), 0 }, { TEXT("noir"), TEXT("NOIR"), 0 }, { TEXT("baroque"), TEXT("BAROQUE"), 0 }, { TEXT("riviera"), TEXT("RIVIERA"), 0 }, { TEXT("emerald"), TEXT("EMERALD"), 0 },
		{ TEXT("volt"), TEXT("VOLT"), 1 }, { TEXT("sakura"), TEXT("SAKURA"), 1 }, { TEXT("heatwave"), TEXT("HEATWAVE"), 1 }, { TEXT("fjord"), TEXT("FJORD"), 1 },
		{ TEXT("redline"), TEXT("REDLINE"), 2 }, { TEXT("hornet"), TEXT("HORNET"), 2 }, { TEXT("bengal"), TEXT("BENGAL"), 2 }, { TEXT("porcelain"), TEXT("PORCELAIN"), 2 } };
	return List;
}

const TCHAR* FGloves::ShapeTitle(int32 Shape)
{
	static const TCHAR* const Titles[NumShapes] = { TEXT("DRIVER"), TEXT("SPORT"), TEXT("MOTO") };
	return Titles[FMath::Clamp(Shape, 0, NumShapes - 1)];
}

bool FGloves::Has(FName Key)
{
	return All().ContainsByPredicate([Key](const FLook& Each) { return Key == Each.Key; });
}

FString FGloves::PairPath(FName Key)
{
	const FLook* Look = All().FindByPredicate([Key](const FLook& Each) { return Key == Each.Key; });
	if (Look == nullptr && Key != Issued) return FString();
	const FString Name = FString(TEXT("SM_Glove_")) + (Look ? Gloves::Shapes[Look->Shape] : TEXT("Issued"));
	return Gloves::Folder + Name + TEXT(".") + Name;
}

FString FGloves::LookPath(FName Key)
{
	return FString::Printf(TEXT("%sMI_Glove_%s.MI_Glove_%s"), Gloves::Folder, *Key.ToString(), *Key.ToString());
}

FName FGloves::Worn(const AShooterCharacter* On)
{
	if (const FString Test = CVarGlove.GetValueOnGameThread(); !Test.IsEmpty()) return FName(*Test);
	const UKnifeComponent* Hands = On ? On->GetKnife() : nullptr;
	return Hands ? Hands->GetGloves() : NAME_None;
}

USkeletalMesh* FGloves::Load(FName Key, UMaterialInterface*& Look)
{
	Look = LoadObject<UMaterialInterface>(nullptr, *LookPath(Key), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Look == nullptr) return nullptr;
	// A look belongs to one shape: its parent is named after it
	const UMaterialInterface* Parent = nullptr;
	if (const UMaterialInstance* Own = Cast<UMaterialInstance>(Look)) Parent = Own->Parent;
	return Parent ? LoadObject<USkeletalMesh>(nullptr, *(Gloves::Folder + Parent->GetName().Replace(TEXT("MI_Shape_"), TEXT("SK_Glove_"))), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
}

/** The body without its hands: the soldiers wear mittens, no glove fits over them */
static FString BarePath(const USkeletalMesh* Body)
{
	const FString Name = GetNameSafe(Body) + TEXT("_Bare");
	return Gloves::Folder + (TEXT("Body/") + Name) + TEXT(".") + Name;
}

static FString BodyShapePath(FName Key)
{
	const FGloves::FLook* Look = FGloves::All().FindByPredicate([Key](const FGloves::FLook& Each) { return Key == Each.Key; });
	const FString Name = FString::Printf(TEXT("SK_Glove_%s_Body"), Look ? Gloves::Shapes[Look->Shape] : TEXT("None"));
	return Gloves::Folder + (TEXT("Body/") + Name) + TEXT(".") + Name;
}

USkeletalMesh* FGloves::Bare(const USkeletalMesh* Body)
{
	return Body ? FindObject<USkeletalMesh>(nullptr, *BarePath(Body)) : nullptr;
}

TSharedPtr<FStreamableHandle> FGloves::Warm(FName Key, const USkeletalMesh* Body, FStreamableDelegate Done)
{
	if (!Has(Key) || Body == nullptr) return nullptr;
	TArray<FSoftObjectPath> Paths = { FSoftObjectPath(BodyShapePath(Key)), FSoftObjectPath(LookPath(Key)), FSoftObjectPath(BarePath(Body)) };
	return UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, Done, FStreamableManager::AsyncLoadHighPriority, false, false, TEXT("Gloves"));
}

bool FGloves::DressBody(USkinnedMeshComponent* Body, FName Key, TWeakObjectPtr<UBodyGlove>& On)
{
	UMaterialInterface* Look = Key.IsNone() || Body == nullptr ? nullptr : FindObject<UMaterialInterface>(nullptr, *LookPath(Key));
	USkeletalMesh* Shape = Look ? FindObject<USkeletalMesh>(nullptr, *BodyShapePath(Key)) : nullptr;
	if (Shape == nullptr)
	{
		if (On.IsValid()) On->DestroyComponent();
		On.Reset();
		return false;
	}
	UBodyGlove* Mesh = On.Get();
	if (Mesh == nullptr)
	{
		Mesh = NewObject<UBodyGlove>(Body->GetOwner(), NAME_None, RF_Transient);
		Mesh->SetupAttachment(Body);
		On = Mesh;
	}
	Mesh->SetReceivesDecals(Body->bReceivesDecals);
	Mesh->Follow(Body, Shape);
	for (int32 i = 0; i < Mesh->GetNumMaterials(); ++i) Mesh->SetMaterial(i, Look);
	return true;
}
