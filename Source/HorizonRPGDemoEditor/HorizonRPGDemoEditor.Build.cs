// Fill out your copyright notice in the Description page of Project Settings.

using System.IO;
using UnrealBuildTool;

public class HorizonRPGDemoEditor : ModuleRules
{
	public HorizonRPGDemoEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivatePCHHeaderFile = "Private/HorizonRPGDemoEditorPrivate.h";

		PublicDependencyModuleNames.AddRange(
            new string[]
            {
				"Core"
            }
            );


		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"GameplayAbilitiesEditor",
				"GameplayTags",
			}
			);
 		PublicDefinitions.Add("WITH_HORIZONRPGDEMOEDITOR=1");
	}
}
