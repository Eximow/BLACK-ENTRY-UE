// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class BLACK_ENTRY : ModuleRules
{
	public BLACK_ENTRY(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"UMG",
			"Slate",
			"PhysicsCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });

		PublicIncludePaths.AddRange(new string[] {
			"BLACK_ENTRY",
			"BLACK_ENTRY/Core",
			"BLACK_ENTRY/Environment",
			"BLACK_ENTRY/Interaction",
			"BLACK_ENTRY/Player",
			"BLACK_ENTRY/Variant_Horror",
			"BLACK_ENTRY/Variant_Horror/UI",
			"BLACK_ENTRY/Variant_Shooter",
			"BLACK_ENTRY/Variant_Shooter/AI",
			"BLACK_ENTRY/Variant_Shooter/UI",
			"BLACK_ENTRY/Variant_Shooter/Weapons"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
