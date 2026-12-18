[Marketplace](https://www.unrealengine.com/marketplace/en-US/product/horizon-rpg) 

[![Build Status](https://dev.azure.com/hsgame/UEHorizonPlugin/_apis/build/status/HorizonRPGDemo-Shipping-CI?repoName=HorizonRPGDemo&branchName=main)](https://dev.azure.com/hsgame/UEHorizonPlugin/_build/latest?definitionId=54&repoName=HorizonRPGDemo&branchName=main)

public feed: nuget.org  

[![nuget.org package in feed in ](https://img.shields.io/nuget/v/HorizonRPGDemo.svg)](https://www.nuget.org/packages/HorizonRPGDemo/)



Introduction:

HorizonRPG is composed of a suite of highly integrated systems designed to provide the foundational infrastructure needed for RPG development. At the core of this plugin are the Item System (HorizonGameItem), Ability System (HorizonAbility), and Inventory System (HorizonInventory). The interaction and customization with Unreal’s GameplayFramework are central to the entire architectural design.

Within this plugin, all items are collectively referred to as GameItems. Each GameItem can trigger effects defined on the item itself through the UseItem function. These effects are managed by deeply integrating the engine’s built-in [GAS Plugin](https://docs.unrealengine.com/5.8/en-US/gameplay-ability-system-for-unreal-engine/) with DataTable mechanisms. For example, equipping a certain weapon allows our character to use related skills (GameplayAbility) and increase corresponding attack power (GameplayEffect); using a HealthPotion replenishes lost HP (GameplayEffect).

As mentioned, Gameplay Abilities and Gameplay Effects are the core of these GameItems. To integrate these features more deeply, HorizonAbility extends several core classes of the GAS Plugin, such as providing more convenient AttributeSet initialization and manipulation, additional GameplayEffect initialization methods, and a variety of implementations for GameplayAbilityTargetActor. It also offers more callbacks for customization and integration with EnhancedInput.

The following images illustrate the definition methods:

![GameItemDataTable](./ScreenShot/HorizonRPG_Screenshot_GameItem_GAS.png)

The Inventory System (HorizonInventory) is another highlight of this Plugin, In addition to the game item related definitions, how to manage the storage of ItemInstance is also another key point.

Currently, this Plugin provides the following management methods:

SlotBased: Each ItemInstance occupies one slot (Slot).
![SlotBasedInventory](./ScreenShot/HorizonRPG_Screenshot_Inventory_SlotBased.png)

GridBased: Each ItemInstance occupies multiple slots.
![GridBasedInventory](./ScreenShot/HorizonRPG_Screenshot_Inventory_GridBased.png)

### Gameplay weight showcase

Open `/Game/_HorizonRPGWeightDemo/Map/L_WeightDemo` and Play. The existing MainMenu startup defaults are retained.
For a packaged build, launch `HorizonRPGDemo.exe /Game/_HorizonRPGWeightDemo/Map/L_WeightDemo`.

The two panels show real inventories on separate actors, including current, maximum and remaining weight.
Press **B** to transfer a filled 5,250 g canvas bag into the target: its total becomes **5,750 / 6,000 g**.
Press **1** to attempt a 1 kg transfer and see `WeightCapacityExceeded` without changing either inventory.
Press **Q** to transfer 0.25 kg and reach exactly **6 / 6 kg**, with zero remaining capacity.
The same actions have mouse buttons. Select a row in either inventory and use **Enter / Transfer selected** to
transfer it to the other inventory; change the amount with the +/- buttons or numpad keys. **R / Reset** reloads the map.

Edit item definitions in `Data/DT_WeightDemoItems` and its saved `Data/DR_WeightDemoItems` registry under
`/Game/_HorizonRPGWeightDemo`. Item mass and capacity use integral milligrams: **1 kg = 1,000,000 units**.
The placed actors expose seed quantities, bag contents and budgets. `BP_WeightDemoHUD` exposes presentation defaults;
`BP_WeightDemoGameMode` selects that HUD. Both weight totals and operation feedback come from the public inventory API.

After compiling the Editor target, generate the five new showcase assets with
`UnrealEditor-Cmd.exe HorizonRPGDemo.uproject -run=HorizonRPGDemoEditor.HorizonWeightDemoAssets -Apply -unattended -nop4 -NullRHI`.
The commandlet refuses existing package files; without `-Apply`, it audits the saved assets. Run the audit in a fresh
process after generation. The authored scenario test is `_Game.HorizonRPG.WeightDemo.AuthoredScenario` and is included
by the existing full `Build/Script/win64/editor/test.sh` selector. The map and data directory have explicit cook entries.

Note: 

main branch may be unstable since it is in development, please switch to tags, for example: editor/5.8.0.1


How to Run Demo Project before purchase:(Only for Win64 editor build, no source code)
1. Double click install_game_package_from_nuget_org.cmd or install_game_package_from_nuget_org.sh, and check if UnrealEditor-*.dll are installed to Binaries\Win64 and Plugins\HorizonRPG\Binaries\Win64\
2. Double click HorizonRPGDemo.uproject  



----------------------------------------------
               HorizonRPGDemo
                 5.9.0
          	dorgonman@hotmail.com
----------------------------------------------
   
-----------------------
System Requirements
-----------------------

Current branch Unreal Engine version: 5.9. Use matching release tags for earlier engine versions.
 

-----------------------
Installation Guide
-----------------------

If you want to use plugins in C++, you should add associated module to your project's 
YOUR_PROJECT.Build.cs:
PublicDependencyModuleNames.AddRange(new string[] { 
      "HorizonAbility", 
      "HorizonAnimation", 
      "HorizonEquipItem", 
      "HorizonGameItem", 
      "HorizonInventory",
      "HorizonRPG" ,
      "HorizonRPGBase",
      });




-----------------------
User Guide Introduction: HorizonRPG Module
-----------------------

In the Plugin, several modules are included:

1. HorizonAbility: This module extends the usability of the Game Ability System (GAS) and integrates with EnhancedInput. It provides enhancements for skill systems.

2. HorizonGameItem: Designed to define each game item and how it interacts with the skill system. It offers solutions for inserting customized data based on project requirements.

3. HorizonInventory: Focused on managing game items within the inventory system, including adding, deleting, and using items.

4. HorizonEquipItem: An extension of the item system, this module is responsible for maintaining equipment states, triggering the skill system, and providing relevant callbacks for gameplay.

5. HorizonAnimation: Facilitates user-designed animation features, such as selecting appropriate animations when equipping or unequipping items.

6. HorizonRPG: As the main module of the plugin, it aims to provide integration and convenience features.

7. HorizonRPGBase: Positioned at the top level of all modules, this module oversees the entire plugin architecture. It offers common functionality needed by all modules to assist in their integration.

The dependency relationships among these modules are illustrated in the diagram below:

![ModuleDependency](./Document/Plantuml/HorizonRPG_ModuleDependency.png)

-----------------------
User Guide Introduction: HorizonRPG/GameFramework
-----------------------

Class Implemented in Plugins/HorizonRPG/Source/HorizonRPG/GameFramework, includes HorizonGameMode, HorizonRPGCharacter, HorizonRPGPawn, and HorizonRPGPlayerState,  these classes primarily serve to demonstrate how to integrate the various functionalities provided by the Plugin. They are not recommended for direct use in individual projects, as they are closely tied to game logic, and most game projects will require their own custom-designed versions. However, as a QuickStart template, these classes can still assist users in incorporating related features. For instance, HorizonRPGCharacter, in conjunction with HorizonRPGAttributeSet, showcases how to integrate the Ability system and implements common Callbacks for various performances. Below are some screenshots of the callbacks:

![AttributeSetCallback](./ScreenShot/HorizonRPG_Screenshot_HorizonRPGCharacter_AttributeSetCallback.png)

HorizonRPGCharacter also integrates the equipment system, demonstrating how to play corresponding animations when equipping and unequipping Equippable GameItem, and how to attach a GameItemActor to a predefined SkeletalMesh Socket for the equipment.

![EquipItemManagerAnimation](./ScreenShot/HorizonRPG_Screenshot_EquipItemManager_Animation.png)


-----------------------
User Guide AbilitySystem: Initialize AttributeSet for AbilitySystem
-----------------------

The HorizonAbilitySystemComponent implements several methods for initializing AttributeSets: MetaDataTable, CurveTable, and GameplayEffect.

To check the initialized values at the start of the game, enter the following command in the Console Command:

```
ShowDebug AbilitySystem
```

* MetaDataTable: Initialization of GameplayAttributeData through HorizonAbilitySystemComponent->InitAttributeSet_MetaDataTables is one of the built-in methods of the GAS Plugin. However, this approach is not highly recommended by the official documentation. This implementation is primarily for reference and testing purposes.

![GASInit_MetaDataTable](./ScreenShot/HorizonRPG_Screenshot_GAS_Init_MetaDataTable.png)


* CurveTable: Initialization of GameplayAttributeData is performed through a globally set CurveTable, located in ProjectSettings->Horizon->Ability->GlobalAttributeSetDefaultsTableNames.

CurveTables are generated by importing from an external CSV file. This demo project provides an example for initializing HorizonRPGAttributeSet, found at [RawData/Designer/GameplayAbility/Excel/CT_Character_InitAttributeSet.csv]
(https://github.com/dorgonman/HorizonRPGDemo/blob/main/RawData/Designer/GameplayAbility/Excel/CT_Character_InitAttributeSet.csv).

The first column is RowName followed by character levels. The format of RowName is {CharacterBlueprintName}.{AttributeSetName}.{AttributeDataName}. For example, the following two rows are defined:

| RowName                                                   | 1   | 2   | 3   | 5   | 10   |  
| :------                                                   | -:  | -:  | -:  | -:  | -:   |  
| Default.HorizonRPGAttributeSet.MaxHealth                  | 100 | 200 | 300 | 500 | 1000 |
| BP_QuickStartCharacter.HorizonRPGAttributeSet.MaxHealth   | 10  | 20  | 30  | 50  | 100  |


When initializing AttributeSet for the BP_QuickStartCharacter, if the character’s level is 1, its MaxHealth will first be set to 100 from Default, then adjusted to 10. If the level is 4, since the table does not define it, the values for levels 3 and 5 will be used for Curve Interpolation, resulting in a final value of 40. For levels 6-9, Curve Interpolation values will be used, as the table does not define them. This part of the implementation is carried out by HorizonAbilityAttributeSetInitter. Curve Interpolation can be Constant, Linear, or Cubic, selectable upon CSV import.


* GameplayEffect: Initialization of GameplayAttributeData is conducted through HorizonAbilitySystemComponent->InitAttributeSet_EffectDatas and InitAttributeSet_EffectList. The former allows us to statically specify the level of the GameEffect, while the latter dynamically uses the character’s level. For example, we initialize the Override_MaxMana GameEffect at level 3, and Override_MaxHealth grows with the character’s level. This level-dependent value curve can be achieved by referencing a CurveTable when designing the GameEffect. For instance, at level 3, our MaxMana will be set to 450.

![GameplayEffectWithCurveTableRef](./ScreenShot/HorizonRPG_Screenshot_GAS_Init_GameplayEffectWithCurveTableRef.png)

In summary, using GameplayEffect in conjunction with a reference CurveTable offers the highest flexibility among all methods, as it fully utilizes all the features of GameEffect when initialize AttributeSet. However, depending on the project’s circumstances, such as having a large number of characters, it might be easier to manage by simply using a CurveTable to spread all characters across a single Excel sheet, allowing the system to automatically find the required initialization values based on the character name and current level.


-----------------------
User Guide AbilitySystem: Managing Startup Abilities and Effects
-----------------------

The HorizonAbilitySystemComponent provides two essential features: StartupAbility and StartupEffect. These features are applied at appropriate times after character spawed and are cleared upon character death. They are particularly useful for creating innate abilities and effects that characters possess from the start. Examples include skills like jumping or dodging (GameAbility) and automatic health regeneration over time (GameEffect).

1. StartupAbility:  
	* StartupAbilityDatas: This invokes GiveAbility for abilities that are assigned at specific predefined levels.

	* StartupAbilityList: This triggers GiveAbility by considering the character’s current level.

2. StartupEffect:  
	* StartupEffectDatas: This calls ApplyGameplayEffect for effects that are designated at certain predefined levels.

	* StartupEffectList: This executes ApplyGameplayEffect by taking into account the character’s current level.

![GAS_StartupAbilityAndEffect](./ScreenShot/HorizonRPG_Screenshot_StartupAbilityAndEffect.png)

Additionally, if your game incorporates a leveling system, you can invoke relevant operations during level-ups or level-downs. For example, when a character levels up, you can clear and reapply relevant abilities and effects, ensuring the character applied with GA and GE with Current CharacterLevel.  This implementation can be added to the character class itself, similar to the approach demonstrated in HorizonRPGCharacter:


```
void AHorizonRPGCharacter::DoLevelUpAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, int32 InOldLevel, int32 InNewLevel)
{
	ensure(InCallbackData.Target == this);
	if (InCallbackData.Target == this)
	{
		ClearStartupAbility();
		ApplyStartupAbility();

		ClearStartupEffect();
		ApplyStartupEffect();
		BP_DoLevelUpAction(InCallbackData, InOldLevel, InNewLevel);
	}
}
```


-----------------------
User Guide 4: HorizonAbilitySystemComponent and EnhancedInput
-----------------------


