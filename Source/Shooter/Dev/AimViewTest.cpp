// Tests of the sights one can change while aiming, not in the finished game:
//   aim.State <word>            the sight of every gun in the hands, as this machine sees it, and how fast the own look turns
//   aim.Sens <low> <mid> <high> the scope sensitivities of the settings page, for mouse and controller

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"

namespace AimViewTest
{
	static FAutoConsoleCommandWithWorldAndArgs State(TEXT("aim.State"), TEXT("aim.State word"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
		{
			const AWeapon* Gun = It->GetEqiuppedWeapon();
			if (Gun == nullptr) continue;
			UE_LOG(LogTemp, Display, TEXT("[Aim] %s %s %s: view %d of %d, folded %.2f, scope %d, fov %.0f, magnified %d, look %.3f"), A.Num() ? *A[0] : TEXT(""), It->IsLocallyControlled() ? TEXT("me") : TEXT("other"), *Gun->GetClass()->GetName(),
				Gun->GetAimView(), Gun->AimViews.Num(), Gun->GetFolded(), Gun->bThroughScope ? 1 : 0, Gun->GetZoomedFov(), It->GetCombat() ? It->GetCombat()->GetMagnification() : 0, It->GetAimLookScale());
		}
	}));
	// Where every glass hangs in front of the eye: cm ahead, right, up of its middle, and which way it looks. The aimed one has to be 0 right and 0 up
	static FAutoConsoleCommandWithWorldAndArgs Glass(TEXT("aim.Glass"), TEXT("aim.Glass word"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		const APlayerController* PC = World->GetFirstPlayerController();
		const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (Me == nullptr || PC->PlayerCameraManager == nullptr) return;
		const FTransform Eye(PC->PlayerCameraManager->GetCameraRotation(), PC->PlayerCameraManager->GetCameraLocation());
		if (const AWeapon* Gun = const_cast<AShooterCharacter*>(Me)->GetEqiuppedWeapon())
		{
			const FTransform& Mesh = Gun->GetWeaponMesh()->GetComponentTransform();
			UE_LOG(LogTemp, Display, TEXT("[Glass] sight %s, gun in the world %s, by itself %s"), *Gun->FirstPersonSight.ToString(), *Mesh.GetScale3D().ToString(), *Gun->GetWeaponMesh()->GetRelativeScale3D().ToString());
			TInlineComponentArray<UStaticMeshComponent*> Mine(Gun);
			for (const UStaticMeshComponent* Each : Mine)
				if (Each->GetStaticMesh() && Each->GetStaticMesh()->GetName() == TEXT("SM_UA_Reddot_01"))
					UE_LOG(LogTemp, Display, TEXT("[Glass] piece in gun %s, on %s, scale %s"), *(Mesh.InverseTransformPosition(Each->GetComponentTransform().TransformPosition(FVector(0., 0., 4.65))) * Mesh.GetScale3D().X).ToString(), *Each->GetAttachSocketName().ToString(), *Each->GetComponentScale().ToString());
		}
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			const UStaticMeshComponent* Each = *It;
			if (Each->GetWorld() != World || Each->GetStaticMesh() == nullptr || !Each->GetStaticMesh()->GetName().StartsWith(TEXT("SM_UA_Reddot"))) continue;
			const FVector At = Eye.InverseTransformPosition(Each->GetComponentTransform().TransformPosition(FVector(0., 0., Each->GetStaticMesh()->GetName().Contains(TEXT("_01")) ? 4.65 : Each->GetStaticMesh()->GetName().Contains(TEXT("_04")) ? 3.835 : 3.595)));
			const FVector Way = Eye.InverseTransformVectorNoScale(Each->GetComponentQuat().GetAxisY());
			UE_LOG(LogTemp, Display, TEXT("[Glass] %s %s at %.3f %.3f %.3f looks %.4f %.4f %.4f owner %s vis %d"), A.Num() ? *A[0] : TEXT(""), *Each->GetStaticMesh()->GetName(), At.X, At.Y, At.Z, Way.X, Way.Y, Way.Z, *GetNameSafe(Each->GetOwner()), Each->IsVisible());
		}
	}));
	static FAutoConsoleCommandWithWorldAndArgs Sens(TEXT("aim.Sens"), TEXT("aim.Sens low mid high"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		for (int32 i = 0; i < 3 && i < A.Num(); ++i) for (const TCHAR* Device : { TEXT(""), TEXT("Pad") }) ShooterBindings::SetValue(*(FString(Device) + AShooterCharacter::ScopeSensitivityKeys[i]), FCString::Atof(*A[i]));
		for (TActorIterator<AShooterCharacter> It(World); It; ++It) It->RefreshMouseSensitivity();
	}));
}
#endif
