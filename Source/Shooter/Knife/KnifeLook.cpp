#include "KnifeLook.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Actor.h"
#include "Shooter/ShooterComponent/Gloves.h"

const TArray<FKnifeShape>& KnifeLook::All()
{
	static const TArray<FKnifeShape> Shapes = {
		{ TEXT("field"), TEXT("FIELD KNIFE"), { { TEXT("Body") } }, false, 5.1f },
		{ TEXT("bayonet"), TEXT("BAYONET"), { { TEXT("Body") } }, false, 5.0f },
		{ TEXT("karambit"), TEXT("KARAMBIT"), { { TEXT("Body") } }, true, 3.9f },
		// The handle in the palm is what is held: the blade swings on it, the other handle on the blade
		{ TEXT("butterfly"), TEXT("BUTTERFLY"), { { TEXT("HandleA"), FVector(0., 6.1, 0.74) }, { TEXT("Blade"), FVector(0., 6.1, 0.74), 0, 0 }, { TEXT("HandleB"), FVector(0., 6.1, -0.74), 1, 1 } }, false, 4.9f },
		{ TEXT("kukri"), TEXT("KUKRI"), { { TEXT("Body") } }, false, 5.6f },
		{ TEXT("stiletto"), TEXT("STILETTO"), { { TEXT("Body") }, { TEXT("Blade"), FVector(0., 5.35, 0.), 0, 0 } }, false, 4.8f },
		{ TEXT("tanto"), TEXT("TANTO"), { { TEXT("Body") } }, false, 6.6f },
		{ TEXT("dagger"), TEXT("DAGGER"), { { TEXT("Body") } }, false, 6.4f } };
	return Shapes;
}

const FKnifeShape& KnifeLook::Find(FName Knife)
{
	for (const FKnifeShape& Shape : All()) if (Knife == Shape.Key) return Shape;
	return All()[0];
}

const TArray<KnifeLook::FFinish>& KnifeLook::Finishes()
{
	static const TArray<FFinish> List = {
		{ TEXT("supernova"), TEXT("SUPERNOVA") }, { TEXT("opal"), TEXT("BLACK OPAL") }, { TEXT("dragon"), TEXT("DRAGONLORD") }, { TEXT("magma"), TEXT("MAGMA") },
		{ TEXT("thunder"), TEXT("THUNDERSTORM") }, { TEXT("bloodmoon"), TEXT("BLOOD MOON") }, { TEXT("glacier"), TEXT("GLACIER") }, { TEXT("jade"), TEXT("IMPERIAL JADE") },
		{ TEXT("pearl"), TEXT("MOTHER OF PEARL") }, { TEXT("spectrum"), TEXT("SPECTRUM") }, { TEXT("raindrop"), TEXT("RAINDROP") } };
	return List;
}

FString KnifeLook::Title(FName Knife, FName Finish)
{
	const FString Name = Find(Knife).Title;
	for (const FFinish& Each : Finishes()) if (Finish == Each.Key) return Name + TEXT(" ") + Each.Title;
	return Name;
}

FName KnifeLook::IdOf(FName Knife, FName Finish)
{
	return Finish.IsNone() ? NAME_None : FName(*(Knife.ToString() + TEXT(".") + Finish.ToString()));
}

bool KnifeLook::Read(const FString& Id, FName& Knife, FName& Finish)
{
	FString First, Second;
	if (!Id.Split(TEXT("."), &First, &Second)) return false;
	const FKnifeShape* Shape = All().FindByPredicate([&First](const FKnifeShape& Each) { return First == Each.Key; });
	const FFinish* Paint = Finishes().FindByPredicate([&Second](const FFinish& Each) { return Second == Each.Key; });
	if (Shape == nullptr || Paint == nullptr) return false;
	Knife = Shape->Key;
	Finish = Paint->Key;
	return true;
}

void KnifeLook::ReadAny(FName Id, FName& Knife, FName& Finish)
{
	Knife = All()[0].Key;
	Finish = NAME_None;
	if (!FGloves::PairPath(Id).IsEmpty()) Knife = Id;
	else Read(Id.ToString(), Knife, Finish);
}

bool KnifeLook::IsAlike(FName A, FName B)
{
	return A == B || (!FGloves::PairPath(A).IsEmpty() && FGloves::PairPath(A) == FGloves::PairPath(B));
}

static FString MeshPath(const FKnifeShape& Shape, const FKnifePiece& Piece)
{
	FString Key = Shape.Key;
	Key[0] = FChar::ToUpper(Key[0]);
	const FString Name = FString::Printf(TEXT("SM_Knife_%s_%s"), *Key, Piece.Name);
	return FString::Printf(TEXT("/Game/BluePrints/Weapon/Knives/%s.%s"), *Name, *Name);
}

FString KnifeLook::PaintPath(FName Finish) { return FString::Printf(TEXT("/Game/BluePrints/Weapon/Knives/Finishes/M_Finish_%s.M_Finish_%s"), *Finish.ToString(), *Finish.ToString()); }

UMaterialInterface* KnifeLook::Paint(FName Finish)
{
	for (const FFinish& Each : Finishes()) if (Finish == Each.Key) return LoadObject<UMaterialInterface>(nullptr, *PaintPath(Finish), nullptr, LOAD_NoWarn | LOAD_Quiet);
	return nullptr;   // nothing that came over the net is looked for on the disk
}

void KnifeLook::AddMeshes(TArray<FSoftObjectPath>& To)
{
	for (const FKnifeShape& Shape : All()) for (const FKnifePiece& Piece : Shape.Pieces) To.Emplace(MeshPath(Shape, Piece));
	for (const FGloves::FLook& Each : FGloves::All()) To.AddUnique(FSoftObjectPath(FGloves::PairPath(Each.Key)));
}

TSharedPtr<FStreamableHandle> KnifeLook::Warm(FName Knife, FName Finish)
{
	if (IsRunningDedicatedServer()) return nullptr;
	TArray<FSoftObjectPath> All;
	const FKnifeShape& Shape = Find(Knife);
	for (const FKnifePiece& Piece : Shape.Pieces) All.Emplace(MeshPath(Shape, Piece));
	for (const FFinish& Each : Finishes()) if (Finish == Each.Key) All.Emplace(PaintPath(Finish));
	return UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(All));
}

bool FKnifeParts::Take(AActor* Owner, FName NewKnife, FName NewFinish, TFunctionRef<void(UStaticMeshComponent*)> Setup, float Glow)
{
	bool bWhole = Knife == NewKnife && Finish == NewFinish && Pieces.Num() > 0;
	for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : Pieces) bWhole &= Piece.IsValid();
	if (bWhole) return false;
	Drop();
	Knife = NewKnife;
	Finish = NewFinish;
	const FKnifeShape& Shape = KnifeLook::Find(Knife);
	const FString Pair = FGloves::PairPath(Knife);
	auto Add = [&](const FString& Path)
	{
		UStaticMeshComponent* New = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
		New->SetMobility(EComponentMobility::Movable);
		New->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *Path));
		New->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		New->SetGenerateOverlapEvents(false);
		New->SetCanEverAffectNavigation(false);
		New->SetReceivesDecals(false);
		New->SetVisibility(false);
		Setup(New);
		if (!New->IsRegistered()) New->RegisterComponent();
		Pieces.Add(New);
		return New;
	};
	if (!Pair.IsEmpty())
	{
		UStaticMeshComponent* Gloves = Add(Pair);
		if (UMaterialInterface* Look = FGloves::Has(Knife) ? LoadObject<UMaterialInterface>(nullptr, *FGloves::LookPath(Knife), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr) Gloves->SetMaterialByName(TEXT("Glove"), Look);
		return true;
	}
	for (const FKnifePiece& Piece : Shape.Pieces) Add(MeshPath(Shape, Piece));
	if (UMaterialInterface* Paint = KnifeLook::Paint(Finish)) Cover(Shape, Paint, Glow);
	return true;
}

/** The butterfly's blade is drawn from the knife's own middle, everything else from its pivot */
static FVector OffsetOf(const FKnifeShape& Shape, int32 i)
{
	const bool bFromMiddle = FCString::Strcmp(Shape.Pieces[i].Name, TEXT("Blade")) == 0 && Shape.Pieces.Num() > 2;
	return bFromMiddle ? FVector::ZeroVector : Shape.Pieces[i].Pivot;
}

FBox FKnifeParts::GetBox() const
{
	FBox All(ForceInit);
	const FKnifeShape& Shape = KnifeLook::Find(Knife);   // of gloves it is the first one, whose only piece is in its place too
	for (int32 i = 0; i < Pieces.Num(); ++i) if (const UStaticMesh* Mesh = Pieces[i].IsValid() ? Pieces[i]->GetStaticMesh() : nullptr) All += Mesh->GetBoundingBox().ShiftBy(OffsetOf(Shape, i));
	return All;
}

void FKnifeParts::Cover(const FKnifeShape& Shape, UMaterialInterface* Paint, float Glow)
{
	const FBox Whole = GetBox();
	const double Tip = FMath::Max(0., Whole.Max.Y), Low = FMath::Min(0., Whole.Min.Z);
	// What each slot is: the steel of the blade, its sharp edge, the metal round it. All the rest is what the hand holds
	static const TSet<FString> Steel = { TEXT("blade"), TEXT("hamon"), TEXT("mirror"), TEXT("coat"), TEXT("black"), TEXT("edge"), TEXT("bevel"), TEXT("blackbevel") };
	static const TSet<FString> Soft = { TEXT("poly"), TEXT("olive"), TEXT("leather"), TEXT("wood"), TEXT("rosewood"), TEXT("silk"), TEXT("rubber") };
	for (int32 i = 0; i < Pieces.Num(); ++i)
	{
		UStaticMeshComponent* Mesh = Pieces[i].Get();
		const TArray<FName> Names = Mesh->GetMaterialSlotNames();
		const bool bHandle = FString(Shape.Pieces[i].Name).StartsWith(TEXT("Handle"));
		for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			FString Is = Names.IsValidIndex(Slot) ? Names[Slot].ToString() : FString();
			Is.RemoveFromEnd(TEXT("_t"));
			const bool bSteel = Steel.Contains(Is), bSoft = Soft.Contains(Is) || (bHandle && Is == TEXT("steel"));
			UMaterialInterface* Own = Mesh->GetMaterial(Slot);
			UMaterialInstanceDynamic* New = UMaterialInstanceDynamic::Create(Paint, Mesh);
			UTexture *Sheet = nullptr, *Bumps = nullptr;
			if (Own && Own->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Sheet")), Sheet) && Own->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Bumps")), Bumps) && Sheet && Bumps)
			{
				New->SetTextureParameterValue(TEXT("Sheet"), Sheet);
				New->SetTextureParameterValue(TEXT("Bumps"), Bumps);
				New->SetScalarParameterValue(TEXT("Carved"), 1.f);
			}
			const FVector Off = OffsetOf(Shape, i);
			New->SetVectorParameterValue(TEXT("Kind"), FLinearColor(bSteel, Is == TEXT("edge"), Is.EndsWith(TEXT("bevel")), !bSteel && !bSoft));
			New->SetVectorParameterValue(TEXT("Place"), FLinearColor(Off.X, Off.Y, Off.Z, 1.f));
			New->SetVectorParameterValue(TEXT("Frame"), FLinearColor(-8.f, Tip, Low, 3.f));
			New->SetScalarParameterValue(TEXT("Guard"), Shape.Guard);
			New->SetScalarParameterValue(TEXT("Show"), Glow);
			Mesh->SetMaterial(Slot, New);
		}
	}
}

void FKnifeParts::Place(const FTransform& World, const float (&Angles)[2])
{
	const FKnifeShape& Shape = KnifeLook::Find(Knife);
	TArray<FTransform, TInlineAllocator<4>> Turned;   // each piece's part of the knife, as it has moved in the knife's own axes
	if (!FGloves::PairPath(Knife).IsEmpty())
	{
		if (UStaticMeshComponent* Mesh = Pieces.Num() ? Pieces[0].Get() : nullptr) Mesh->SetWorldTransform(World);
		return;
	}
	for (int32 i = 0; i < Shape.Pieces.Num() && i < Pieces.Num(); ++i)
	{
		const FKnifePiece& Piece = Shape.Pieces[i];
		FTransform Own = FTransform::Identity;
		if (Piece.Joint != INDEX_NONE)
		{
			const FQuat Turn(FVector::XAxisVector, FMath::DegreesToRadians(Angles[Piece.Joint]));
			Own = FTransform(Turn, Piece.Pivot - Turn.RotateVector(Piece.Pivot));
		}
		if (Piece.On != INDEX_NONE) Own = Own * Turned[Piece.On];
		Turned.Add(Own);
		if (UStaticMeshComponent* Mesh = Pieces[i].Get()) Mesh->SetWorldTransform(FTransform(OffsetOf(Shape, i)) * Own * World);
	}
}

void FKnifeParts::Show(bool bShow)
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : Pieces) if (Piece.IsValid() && Piece->IsVisible() != bShow) Piece->SetVisibility(bShow);
}

void FKnifeParts::Drop()
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : Pieces) if (Piece.IsValid()) Piece->DestroyComponent();
	Pieces.Reset();
}
