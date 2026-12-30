// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class Shooter : ModuleRules
{
	public Shooter(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Each file on its own: many of them have small helpers of the same name, lumped together they clash
		bUseUnity = false;
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "AnimationCore", "CoreUObject", "CoreOnline", "Engine", "InputCore", "UMG", "Slate", "SlateCore", "Niagara", "MultiplayerSessions", "OnlineSubsystem", "OnlineSubsystemSteam",
			// Bot mode (T-0018). StateTree / GameplayStateTree plugins must also be enabled in Shooter.uproject.
			"AIModule", "NavigationSystem", "GameplayTasks", "StateTreeModule", "GameplayStateTreeModule"});

		PrivateDependencyModuleNames.AddRange(new string[] { "EngineSettings", "PhysicsCore", "RenderCore", "RHI", "MoviePlayer", "AudioMixer", "HTTP", "Json", "ProceduralMeshComponent" });

		// Asks Steam which controller is really plugged in (Input/PadNames.cpp)
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			AddEngineThirdPartyPrivateStaticDependencies(Target, "Steamworks");
			PrivateDefinitions.Add("SHOOTER_WITH_STEAM=1");
		}
		else
		{
			PrivateDefinitions.Add("SHOOTER_WITH_STEAM=0");
		}

		// Editor-only helpers (UShooterEditorUtils): anim blueprint asset retargeting
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "AnimGraph", "BlueprintGraph", "Kismet", "MeshDescription", "StaticMeshDescription", "SkeletalMeshDescription" });
		}

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
