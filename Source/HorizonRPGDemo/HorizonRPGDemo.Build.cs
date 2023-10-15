// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class HorizonRPGDemo : ModuleRules
{
	public HorizonRPGDemo(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { 
			"Core", 
			"CoreUObject", 
			"Engine", 
			"GameplayAbilities",
			"GameplayTags",
			"InputCore", 
			"StructUtils",
		});
		PublicDependencyModuleNames.AddRange(new string[] { 
			"HorizonGameItem",
			"HorizonInventory",
		});

		PrivateDependencyModuleNames.AddRange(new string[] { "PhysicsCore", "SlateCore", "Slate", "UMG" });

        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new string[] { "DeveloperToolSettings" });
        }


		PrivateDependencyModuleNames.AddRange(new string[] { "HorizonRPG", "HorizonInventoryGridBased" });

	}
}
