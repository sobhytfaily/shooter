#include "GunSetups.h"
#include "GunClasses.h"
#include "GunPaint.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/Paths.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RenderingThread.h"
#include "RHIGPUReadback.h"
#include "TextureResource.h"
#include "Engine/Texture2D.h"
#include "Shooter/Knife/KnifeLook.h"
#include "Shooter/ShooterComponent/Gloves.h"
#include "Shooter/Levels/LevelGuns.h"
#include "Shooter/Levels/LevelSubsystem.h"
#include "Shooter/Weapon.h"

/** Looks whether anything is in a picture, without making the game wait for the graphics card */
struct FFilmCheck
{
	std::atomic<int32> Filled{ -1 };   // of 10,000 points; -1 while it is not known
	FIntPoint Size = FIntPoint::ZeroValue;
	int32 Least = 0;
	FRHIGPUTextureReadback Copy{ TEXT("GunPicture") };   // render thread

	bool IsEmpty() const { return Filled >= 0 && Filled < Least; }

	static TSharedPtr<FFilmCheck, ESPMode::ThreadSafe> Of(UTextureRenderTarget2D* Film, int32 Least)
	{
		FTextureRenderTargetResource* From = Film->GameThread_GetRenderTargetResource();
		if (From == nullptr) return nullptr;
		TSharedPtr<FFilmCheck, ESPMode::ThreadSafe> Check(new FFilmCheck, [](FFilmCheck* Old) { ENQUEUE_RENDER_COMMAND(DropFilmCheck)([Old](FRHICommandListImmediate&) { delete Old; }); });
		Check->Size = FIntPoint(Film->SizeX, Film->SizeY);
		Check->Least = Least;
		ENQUEUE_RENDER_COMMAND(CopyFilm)([Check, From](FRHICommandListImmediate& List)
		{
			FRHITexture* Texture = From->GetRenderTargetTexture();
			if (Texture == nullptr) return;
			List.Transition(FRHITransitionInfo(Texture, ERHIAccess::Unknown, ERHIAccess::CopySrc));
			Check->Copy.EnqueueCopy(List, Texture, FIntVector::ZeroValue, 0, FIntVector(Check->Size.X, Check->Size.Y, 1));
			List.Transition(FRHITransitionInfo(Texture, ERHIAccess::CopySrc, ERHIAccess::SRVMask));
		});
		return Check;
	}

	static void Look(const TSharedPtr<FFilmCheck, ESPMode::ThreadSafe>& Check)
	{
		if (Check->Filled >= 0) return;
		ENQUEUE_RENDER_COMMAND(LookAtFilm)([Check](FRHICommandListImmediate&)
		{
			if (Check->Filled >= 0 || !Check->Copy.IsReady()) return;
			int32 Row = 0;
			const uint8* Points = static_cast<const uint8*>(Check->Copy.Lock(Row));
			int64 Lit = 0;
			for (int32 Y = 0; Points && Y < Check->Size.Y; ++Y) for (int32 X = 0; X < Check->Size.X; ++X) Lit += Points[(Y * int64(Row) + X) * 4 + 1] > 40;
			Check->Copy.Unlock();
			Check->Filled = int32(Lit * 10000 / FMath::Max(1, Check->Size.X * Check->Size.Y));
		});
	}
};

namespace GunSetup
{
	/** A script's tries stay out of the player's own */
	const TCHAR* Slot()
	{
		static const bool bScript = FCString::Stristr(FCommandLine::Get(), TEXT("-Playtest=")) != nullptr;
		return bScript ? TEXT("GunSetupsTest") : TEXT("GunSetups");
	}

	TArrayView<const FGunOnPage> All()
	{
		static const FGunOnPage Guns[] = {
			{ TEXT("ar"), TEXT("BP_AssualtRifle") }, { TEXT("ak"), TEXT("BP_AK") }, { TEXT("lmg"), TEXT("BP_LMG") }, { TEXT("smg"), TEXT("BP_SMG") }, { TEXT("shotgun"), TEXT("BP_shotgun") },
			{ TEXT("marksman"), TEXT("BP_Dragunov") }, { TEXT("sniper"), TEXT("BP_SniperRifle") }, { TEXT("pistol"), TEXT("BP_Pistol") }, { TEXT("glock"), TEXT("BP_Glock") }, { TEXT("deagle"), TEXT("BP_DesertEagle") }, { TEXT("rocket"), TEXT("BP_RocketLuncher") }, { TEXT("launcher"), TEXT("BP_GranadeLuncher") } };
		return Guns;
	}

	TSubclassOf<AWeapon> ClassOf(const FString& Key)
	{
		for (const FGunOnPage& Each : All()) if (Key == Each.Key) return LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), Each.Blueprint, Each.Blueprint));
		return nullptr;
	}

	FString KeyOf(const AWeapon* Gun)
	{
		if (Gun == nullptr) return FString();
		const FString Key = LevelGuns::Key(LevelGuns::Of(Gun, false));
		return All().ContainsByPredicate([&Key](const FGunOnPage& Each) { return Key == Each.Key; }) ? Key : FString();
	}

	FString IdOf(const UWeaponAttachment* What)
	{
		FString Name = GetNameSafe(What);
		Name.RemoveFromStart(TEXT("DA_"));
		return Name;
	}

	UWeaponAttachment* Find(const FString& Id)
	{
		return LoadObject<UWeaponAttachment>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/Attachments/DA_%s.DA_%s"), *Id, *Id), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	bool Clash(const AWeapon& Plain, const UWeaponAttachment* A, const UWeaponAttachment* B)
	{
		if (A == nullptr || B == nullptr || A == B) return false;
		if (A->Slot == B->Slot) return true;
		auto Zooms = [](const UWeaponAttachment* What) { return What->Slot == EAttachSlot::Optic && (What->Sight.Fov > 0.f || What->Sight.ScopeTimes.Num() > 0); };
		if ((A->Slot == EAttachSlot::Magnifier && Zooms(B)) || (B->Slot == EAttachSlot::Magnifier && Zooms(A))) return true;
		if ((A->Slot == EAttachSlot::Canted && B->Slot == EAttachSlot::Optic) || (B->Slot == EAttachSlot::Canted && A->Slot == EAttachSlot::Optic)) return false;   // placed beside every scope there is by eye: the box round a long one covers the whole rail
		constexpr double Touch = 0.8;   // cm; closer is still side by side
		TArray<FBox> Mine, Theirs;
		Plain.GetBoxes(A, Mine);
		Plain.GetBoxes(B, Theirs);
		for (const FBox& One : Mine) for (const FBox& Other : Theirs)
		{
			const FBox Both = One.Overlap(Other);
			if (Both.IsValid && Both.GetSize().GetMin() > Touch) return true;
		}
		return false;
	}

	AWeapon* SpawnForShow(UWorld* World, TSubclassOf<AWeapon> Class, const FVector& At)
	{
		if (World == nullptr || Class == nullptr) return nullptr;
		AWeapon* Gun = World->SpawnActorDeferred<AWeapon>(Class, FTransform(At), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Gun == nullptr) return nullptr;
		Gun->SetFlags(RF_Transient);
		Gun->SetReplicates(false);
		Gun->bDestroyWeapon = true;   // not a gun of a rack: nothing comes back in its place
		Gun->FinishSpawning(FTransform(At), true);
		Gun->SetActorEnableCollision(false);
		Gun->SetActorScale3D(FVector::OneVector);
		Gun->EnableCustomDepth(false);
		return Gun;
	}
}

UGunSetups* UGunSetups::Get(const UObject* World)
{
	const UWorld* Here = World ? World->GetWorld() : nullptr;
	return Here && Here->GetGameInstance() ? Here->GetGameInstance()->GetSubsystem<UGunSetups>() : nullptr;
}

void UGunSetups::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Mine = Cast<UGunSetupSave>(UGameplayStatics::LoadGameFromSlot(GunSetup::Slot(), 0));
	if (Mine == nullptr) Mine = NewObject<UGunSetupSave>(this);
#if !UE_BUILD_SHIPPING
	// For tests: -MyGuns=ar:Silencer_02,Reddot_04;pistol:Laser_02
	FString Given;
	if (FParse::Value(FCommandLine::Get(), TEXT("-MyGuns="), Given, false))
	{
		Mine->Guns.Reset();
		TArray<FString> Each;
		Given.ParseIntoArray(Each, TEXT(";"));
		FString Gun, Ids;
		for (const FString& One : Each) if (One.Split(TEXT(":"), &Gun, &Ids)) Mine->Guns.Add(Gun, Ids);
	}
	// -MyCamos=ar:gold;pistol:highnoon
	if (FParse::Value(FCommandLine::Get(), TEXT("-MyCamos="), Given, false))
	{
		Mine->Camos.Reset();
		TArray<FString> Each;
		Given.ParseIntoArray(Each, TEXT(";"));
		FString Gun, Id;
		for (const FString& One : Each) if (One.Split(TEXT(":"), &Gun, &Id)) Mine->Camos.Add(Gun, Id);
	}
#endif
}

const FString* UGunSetups::Entry(const FString& Gun, int32 Class, bool bCamo) const
{
	if (Class == Open) Class = AtClass;
	const UGunClasses* Classes = Class >= 0 ? GetGameInstance()->GetSubsystem<UGunClasses>() : nullptr;
	const FString* Own = Classes ? (bCamo ? Classes->At(Class).Camos : Classes->At(Class).Guns).Find(Gun) : nullptr;
	return Own ? Own : (bCamo ? Mine->Camos : Mine->Guns).Find(Gun);
}

FThings UGunSetups::On(const FString& Gun, int32 Class) const
{
	FThings Things;
	const FString* Saved = Entry(Gun, Class, false);
	if (Saved == nullptr) return Things;
	const ULevelSubsystem* Levels = GetGameInstance()->GetSubsystem<ULevelSubsystem>();
	const TSubclassOf<AWeapon> Kind = GunSetup::ClassOf(Gun);
	TArray<FString> Ids;
	Saved->ParseIntoArray(Ids, TEXT(","));
	for (const FString& Id : Ids)
	{
		if (Levels && !Levels->IsOpen(Gun, Id)) continue;
		// Kept from a time when the gun still took it: gone
		if (UWeaponAttachment* What = GunSetup::Find(Id); What && Kind && Kind.GetDefaultObject()->CanAttach(What)) Things.Add(What);
	}
	return Things;
}

void UGunSetups::Put(const FString& Gun, const FThings& Things)
{
	const FString Ids = FString::JoinBy(Things, TEXT(","), [](const UWeaponAttachment* What) { return GunSetup::IdOf(What); });
	if (UGunClasses* Classes = AtClass >= 0 ? GetGameInstance()->GetSubsystem<UGunClasses>() : nullptr)
	{
		Classes->Change(AtClass).Guns.Add(Gun, Ids);   // also when it is nothing: bare in this class
		Classes->Save();
		return;
	}
	if (Mine->Guns.FindRef(Gun) == Ids) return;
	if (Ids.IsEmpty()) Mine->Guns.Remove(Gun); else Mine->Guns.Add(Gun, Ids);
	UGameplayStatics::AsyncSaveGameToSlot(Mine, GunSetup::Slot(), 0);
}

FName UGunSetups::CamoOf(const FString& Gun, int32 Class) const
{
	const FString* Saved = Entry(Gun, Class, true);
	const ULevelSubsystem* Levels = GetGameInstance()->GetSubsystem<ULevelSubsystem>();
	if (Saved == nullptr || (Levels && !Levels->IsOpen(Gun, *Saved))) return NAME_None;
	FName Knife, Finish;
	return (Gun == GunSetup::Knife ? KnifeLook::Read(*Saved, Knife, Finish) : Gun == GunSetup::Gloves ? FGloves::Has(**Saved) : UGunPaint::Find(**Saved) != nullptr) ? FName(**Saved) : NAME_None;
}

void UGunSetups::PutCamo(const FString& Gun, FName Camo)
{
	if (UGunClasses* Classes = AtClass >= 0 ? GetGameInstance()->GetSubsystem<UGunClasses>() : nullptr)
	{
		Classes->Change(AtClass).Camos.Add(Gun, Camo.IsNone() ? FString() : Camo.ToString());
		Classes->Save();
		return;
	}
	if (Mine->Camos.FindRef(Gun) == (Camo.IsNone() ? FString() : Camo.ToString())) return;
	if (Camo.IsNone()) Mine->Camos.Remove(Gun); else Mine->Camos.Add(Gun, Camo.ToString());
	UGameplayStatics::AsyncSaveGameToSlot(Mine, GunSetup::Slot(), 0);
}

// ---------------------------------------------------------------- the silhouette

const FSlateBrush* UGunSetups::Picture(UWorld* World, TSubclassOf<AWeapon> Class, const FThings& Things) { return Film(World, Class, Things, nullptr); }
const FSlateBrush* UGunSetups::Painted(UWorld* World, TSubclassOf<AWeapon> Class, const FThings& Things, FName Camo) { return Film(World, Class, Things, &Camo); }
const FSlateBrush* UGunSetups::Painted(UWorld* World, const UStaticMeshComponent* Thing)
{
	const FName Bare;
	return Thing && Thing->GetStaticMesh() ? Film(World, nullptr, {}, &Bare, Thing) : nullptr;
}

const FSlateBrush* UGunSetups::Film(UWorld* World, TSubclassOf<AWeapon> Class, const FThings& Things, const FName* Camo, const UStaticMeshComponent* Thing)
{
	if (World == nullptr || (Class == nullptr && Thing == nullptr)) return nullptr;
	TArray<FString> Ids;
	for (const UWeaponAttachment* What : Things) if (What) Ids.Add(What->GetName());
	Ids.Sort();
	const FString Key = (Camo ? TEXT("=") + Camo->ToString() + TEXT("/") : FString()) + (Thing ? Thing->GetStaticMesh()->GetName() : Class->GetName()) + TEXT("/") + FString::Join(Ids, TEXT("/"));
	const double Now = FPlatformTime::Seconds();
	FPicture* Ready = Pictures.Find(Key);
	// The engine leaves out whatever is not ready on the graphics card yet, all of the gun or some of it. So again and again until it is really in the picture, and once more after that
	bool bEmpty = false;
	if (Ready) for (const TSharedPtr<FFilmCheck, ESPMode::ThreadSafe>& Each : Ready->Checks) { FFilmCheck::Look(Each); bEmpty |= Each->IsEmpty(); }
	const bool bAgain = Ready && Ready->Tries < 60 && (bEmpty ? Now - Ready->Made > FMath::Min(0.3 * Ready->Tries, 3.) : !Ready->bSure && Now - Ready->Made > 1.5);
	const bool bSure = bAgain && !bEmpty;
	const int32 Tries = bAgain ? Ready->Tries + 1 : 1;
#if !UE_BUILD_SHIPPING
	if (Ready && bAgain && FParse::Param(FCommandLine::Get(), TEXT("GunPictures"))) UE_LOG(LogTemp, Display, TEXT("[Guns] %s again, try %d, filled %d"), *Key, Tries, Ready->Checks.Num() ? Ready->Checks[0]->Filled.load() : -2);
#endif
	if (Ready && !bAgain) { Ready->Used = Now; return Ready->Brush.Get(); }

	UMaterialInterface* White = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BluePrints/HUD/WeaponIcons/M_GunWhite.M_GunWhite"));
	UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, Camo ? TEXT("/Game/BluePrints/HUD/WeaponIcons/M_GunShown.M_GunShown") : TEXT("/Game/BluePrints/HUD/WeaponIcons/M_GunPicture.M_GunPicture"));
	Kept.Add(TEXT(" white"), White);   // or a clean-up between two tries starts its preparation all over
	Kept.Add(Camo ? TEXT(" shown") : TEXT(" look"), Look);
	const FVector Away(0., 0., -40000.);
	AWeapon* Gun = White && Look && !Thing ? GunSetup::SpawnForShow(World, Class, Away) : nullptr;
	AActor* Shown = Gun;
	if (White && Look && Thing)
	{
		FActorSpawnParameters Quiet;
		Quiet.ObjectFlags |= RF_Transient;
		Shown = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Away), Quiet);
		UStaticMeshComponent* Copy = Shown ? NewObject<UStaticMeshComponent>(Shown, NAME_None, RF_Transient) : nullptr;
		if (Copy)
		{
			Copy->SetMobility(EComponentMobility::Movable);
			Copy->SetStaticMesh(Thing->GetStaticMesh());
			for (int32 i = 0; i < Thing->GetNumMaterials(); ++i) Copy->SetMaterial(i, Thing->GetMaterial(i));
			Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Copy->SetWorldTransform(FTransform(FRotator(0., -90., 0.), Away));
			Shown->SetRootComponent(Copy);
			Copy->RegisterComponent();
		}
	}
	if (Shown == nullptr) return nullptr;
	if (Gun) Gun->Dress(Things);
	if (Gun && Camo && !Camo->IsNone()) Gun->SetCamo(*Camo);

	// The whole gun, whatever is on it
	TArray<UPrimitiveComponent*> Body, Parts;
	FBox Box(ForceInit);
	Shown->ForEachComponent<UMeshComponent>(false, [&](UMeshComponent* Each)
	{
		if (Each->bHiddenInGame || !Each->IsVisible() || Each->ComponentHasTag(TEXT("Glass"))) return;
		if (!Each->IsA<UStaticMeshComponent>() && !Each->IsA<USkeletalMeshComponent>()) return;
		if (Camo == nullptr) for (int32 i = 0; i < Each->GetNumMaterials(); ++i) Each->SetMaterial(i, White);
		else
		{
			// Nobody looks at it in the world, so only its smallest pictures would be loaded. The second film has them sharp
			for (int32 i = 0; i < Each->GetNumMaterials(); ++i)
			{
				TArray<UTexture*> Used;
				if (const UMaterialInterface* Skin = Each->GetMaterial(i)) Skin->GetUsedTextures(Used);
				for (UTexture* One : Used) if (UTexture2D* Flat = Cast<UTexture2D>(One)) Flat->SetForceMipLevelsToBeResident(20.f);
			}
		}
		(Gun && Gun->IsAttachedPart(Each) ? Parts : Body).Add(Each);
		Box += Each->Bounds.GetBox();
		// What a gun with bones says of its own size comes from the blocks it falls with, and those leave out the stock: all of its shape counts
		if (const USkeletalMeshComponent* Boned = Cast<USkeletalMeshComponent>(Each); Boned && Boned->GetSkeletalMeshAsset()) Box += Boned->GetSkeletalMeshAsset()->GetImportedBounds().TransformBy(Boned->GetComponentTransform()).GetBox();
	});
	const FVector Size = Box.GetSize(), Middle = Box.GetCenter();
	constexpr double Edge = 1.02;
	const double Finest = FMath::Min(640. / Size.Y, 360. / Size.Z);   // pixels for a centimetre
	const FIntPoint Pixels(FMath::CeilToInt(Size.Y * Finest * Edge), FMath::CeilToInt(Size.Z * Finest * Edge));

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	ASceneCapture2D* Eye = World->SpawnActor<ASceneCapture2D>(Middle - FVector(300., 0., 0.), FRotator::ZeroRotator, Params);
	USceneCaptureComponent2D* Lens = Eye->GetCaptureComponent2D();
	Lens->ProjectionType = ECameraProjectionMode::Orthographic;
	Lens->OrthoWidth = Size.Y * Edge;
	Lens->CaptureSource = ESceneCaptureSource::SCS_BaseColor;
	Lens->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Lens->bCaptureEveryFrame = Lens->bCaptureOnMovement = false;
	TArray<TSharedPtr<FFilmCheck, ESPMode::ThreadSafe>> Checks;
	auto Take = [&](const TArray<UPrimitiveComponent*>& Who, bool bFine = false, const TCHAR* Name = nullptr)
	{
		UTextureRenderTarget2D* Film = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
		Film->RenderTargetFormat = bFine ? RTF_RGBA16f : RTF_RGBA8;
		Film->ClearColor = FLinearColor::Black;
		Film->bAutoGenerateMips = true;
		Film->Filter = TF_Trilinear;
		Film->AddressX = Film->AddressY = TA_Clamp;   // or the top edge shows again under a small picture
		Film->InitAutoFormat(Pixels.X, Pixels.Y);
		Film->UpdateResourceImmediate(true);
		Lens->TextureTarget = Film;
		Lens->ShowOnlyComponents.Reset();
		for (UPrimitiveComponent* Each : Who) Lens->ShowOnlyComponents.Add(Each);
		int32 Blind = 0;
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("-GunPicturesBlind="), Blind);   // the first so many tries see nothing
#endif
		if (Who.Num() && Tries > Blind) Lens->CaptureScene();
		if (Who.Num() && !bFine) if (TSharedPtr<FFilmCheck, ESPMode::ThreadSafe> Check = FFilmCheck::Of(Film, &Who == &Body ? 400 : 5)) Checks.Add(Check);
#if !UE_BUILD_SHIPPING
		if (FParse::Param(FCommandLine::Get(), TEXT("GunPictures")))   // to look at them: Saved/GunPictures
		{
			UE_LOG(LogTemp, Display, TEXT("[Guns] picture %s: %d parts, box %s at %s, %dx%d"), *Key, Who.Num(), *Size.ToCompactString(), *Middle.ToCompactString(), Pixels.X, Pixels.Y);
			UKismetRenderingLibrary::ExportRenderTarget(World, Film, FPaths::ProjectSavedDir() / TEXT("GunPictures"), Name ? FString::Printf(TEXT("%s_%s.%s"), *(Thing ? Thing->GetStaticMesh()->GetName() : Class->GetName()), Name, bFine ? TEXT("exr") : TEXT("png")) : FString::Printf(TEXT("%s_%d_%d.png"), *(Thing ? Thing->GetStaticMesh()->GetName() : Class->GetName()), Ids.Num(), int32(Who == Parts)));
		}
#endif
		return Film;
	};
	UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Look, this);
	if (Camo)
	{
		// Its colours, which way its surfaces look and what shines by itself, each on its own. The lamps are in the material: the map's own light would make every gun blue in the snow and red in the desert
		TArray<UPrimitiveComponent*> All = Body;
		All.Append(Parts);
		Paint->SetTextureParameterValue(TEXT("Colour"), Take(All, false, TEXT("colour")));
		Lens->CaptureSource = ESceneCaptureSource::SCS_Normal;
		Paint->SetTextureParameterValue(TEXT("Normal"), Take(All, true, TEXT("normal")));
		Lens->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
		Lens->ShowFlags.SetGlobalIllumination(false);
		Lens->ShowFlags.SetLumenGlobalIllumination(false);
		Lens->ShowFlags.SetLumenReflections(false);
		Lens->ShowFlags.SetReflectionEnvironment(false);
		Lens->ShowFlags.SetSkyLighting(false);
		Lens->ShowFlags.SetFog(false);
		Lens->ShowFlags.SetVolumetricFog(false);
		Lens->ShowFlags.SetAtmosphere(false);
		for (UPrimitiveComponent* Each : All) Each->SetLightingChannels(false, false, true);   // out of the sun
		Paint->SetTextureParameterValue(TEXT("Glow"), Take(All, true, TEXT("glow")));
		Lens->CaptureSource = ESceneCaptureSource::SCS_BaseColor;
		for (UPrimitiveComponent* Each : All) for (int32 i = 0; i < Each->GetNumMaterials(); ++i) Each->SetMaterial(i, White);
		Paint->SetTextureParameterValue(TEXT("Shape"), Take(All, false, TEXT("shape")));
	}
	else
	{
		Paint->SetTextureParameterValue(TEXT("Body"), Take(Body));
		Paint->SetTextureParameterValue(TEXT("Parts"), Take(Parts));
	}
	Eye->Destroy();
	Shown->Destroy();

	if (Pictures.Num() >= 40)
	{
		FString Oldest;
		double Since = TNumericLimits<double>::Max();
		for (const TPair<FString, FPicture>& Each : Pictures) if (Each.Value.Used < Since) { Since = Each.Value.Used; Oldest = Each.Key; }
		Pictures.Remove(Oldest);
		Kept.Remove(Oldest);
	}
	FPicture& New = Pictures.Add(Key, { MakeShared<FSlateBrush>(), Now, Now, Tries, bSure, Checks });
	New.Brush->SetResourceObject(Paint);
	New.Brush->ImageSize = FVector2D(Pixels);
	Kept.Add(Key, Paint);
	return New.Brush.Get();
}
