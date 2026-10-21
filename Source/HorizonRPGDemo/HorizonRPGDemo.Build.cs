// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using UnrealBuildTool.Rules;

public class HorizonRPGDemo : ModuleRules
{
	public HorizonRPGDemo(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { 
            "AIModule",
			"Core", 
			"CoreUObject", 
			"Engine", 
			"GameplayTags",
			"InputCore",
            "DataRegistry",
            "GameFeatures",
        });
		PublicDependencyModuleNames.AddRange(new string[] {
            "HorizonGameItem",
            "HorizonInventory",
            "HorizonInventoryGridBased",
            "HorizonInventorySlotBased",
            "HorizonRPG",
            "HorizonRPGBase",
        });

        PrivateDependencyModuleNames.AddRange(new string[] {
            "HorizonEquipItem",
            "HorizonInventoryWeightBased"
        });

		PrivateDependencyModuleNames.AddRange(new string[] { "PhysicsCore", "SlateCore", "Slate", "UMG", "StructUtils" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ChaosSolverEngine" });

        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new string[] { "DeveloperToolSettings", "UnrealEd", "ApplicationCore" });
        }


		PrivateDependencyModuleNames.AddRange(new string[] { "HorizonAI",
                                                             "HorizonAbility",
															 "HorizonRPG", 
															 "HorizonInventoryGridBased" });


    }
}
