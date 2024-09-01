// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using UnrealBuildTool.Rules;

public class HorizonRPGDemo : ModuleRules
{
	public HorizonRPGDemo(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { 
			"Core", 
			"CoreUObject", 
			"Engine", 
			"GameplayTags",
			"InputCore", 
		});
		PublicDependencyModuleNames.AddRange(new string[] {
            "HorizonRPGBase",
            "HorizonGameItem",
			"HorizonInventory",
			"HorizonInventoryGridBased",
			"HorizonInventorySlotBased",
        });

        PrivateDependencyModuleNames.AddRange(new string[] {
            "HorizonEquipItem"
        });

		PrivateDependencyModuleNames.AddRange(new string[] { "PhysicsCore", "SlateCore", "Slate", "UMG", "StructUtils" });

        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new string[] { "DeveloperToolSettings" });
        }


		PrivateDependencyModuleNames.AddRange(new string[] { "HorizonAI",
															 "HorizonRPG", 
															 "HorizonInventoryGridBased" });


    }
}
