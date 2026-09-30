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
				// Scoped Blueprint lifecycle audit/guard authoring; editor-only engine modules.
				"UnrealEd",
				"BlueprintGraph",
				"KismetCompiler",
				"HorizonGameItem",
				// Public Demo GAS-backed equipment admission automation.
				"GameplayAbilities",
				"HorizonRPGDemo",
				"HorizonInventory",
				"HorizonInventorySlotBased",
				"HorizonInventoryGridBased",
				"HorizonEquipItem",
			}
			);
 		PublicDefinitions.Add("WITH_HORIZONRPGDEMOEDITOR=1");
	}
}
