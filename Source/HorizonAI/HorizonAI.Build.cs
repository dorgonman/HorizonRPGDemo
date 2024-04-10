// Fill out your copyright notice in the Description page of Project Settings.

using System.IO;
using UnrealBuildTool;

public class HorizonAI : ModuleRules
{
	public HorizonAI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivatePCHHeaderFile = "Private/HorizonAIPrivate.h";
        PublicDependencyModuleNames.AddRange(
            new string[]
            {
                "AIModule",
                "Core",
                "GameplayTags",
                "GameplayTasks",
            }
            );

        PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine"
			}
			);

        

        PrivateDependencyModuleNames.AddRange(
            new string[]
            {
                "HorizonRPGBase",
            }
            );

        PublicDefinitions.Add("WITH_HORIZONAI=1");
	}
}
