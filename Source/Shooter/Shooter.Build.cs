// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class Shooter : ModuleRules
{
	public Shooter(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "AnimationCore", "CoreUObject", "Engine", "InputCore", "UMG", "Slate", "SlateCore", "Niagara", "MultiplayerSessions", "OnlineSubsystem", "OnlineSubsystemSteam",
			// Bot mode (T-0018). StateTree / GameplayStateTree plugins must also be enabled in Shooter.uproject.
			"AIModule", "NavigationSystem", "GameplayTasks", "StateTreeModule", "GameplayStateTreeModule"});

		PrivateDependencyModuleNames.AddRange(new string[] { "RHI", "MoviePlayer" });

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
