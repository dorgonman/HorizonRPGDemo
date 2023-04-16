[Marketplace](https://www.unrealengine.com/marketplace/en-US/product/horizon-rpg) 

[![Build Status](https://dev.azure.com/hsgame/UEHorizonPlugin/_apis/build/status/HorizonRPGDemo-Shipping-CI?repoName=HorizonRPGDemo&branchName=main)](https://dev.azure.com/hsgame/UEHorizonPlugin/_build/latest?definitionId=54&repoName=HorizonRPGDemo&branchName=main)

public feed: nuget.org  

[![nuget.org package in feed in ](https://img.shields.io/nuget/v/HorizonRPGDemo.svg)](https://www.nuget.org/packages/HorizonRPGDemo/)
  


Note: 

main branch may be unstable since it is in development, please switch to tags, for example: editor/5.2.0.1

  

How to Run Demo Project before purchase:(Only for Win64 editor build, no source code)
1. Double click install_game_package_from_nuget_org.cmd or install_game_package_from_nuget_org.sh, and check if UnrealEditor-*.dll are installed to Binaries\Win64 and Plugins\HorizonRPG\Binaries\Win64\
2. Double click HorizonRPGDemo.uproject  



----------------------------------------------
               HorizonRPGDemo
                 5.2.0
          	dorgonman@hotmail.com
----------------------------------------------
   
-----------------------
System Requirements
-----------------------

Supported UnrealEngine version: 4.27-5.2
 

-----------------------
Installation Guide
-----------------------

If you want to use plugins in C++, you should add associated module to your project's 
YOUR_PROJECT.Build.cs:
PublicDependencyModuleNames.AddRange(new string[] { 
      "HorizonAI", 
      "HorizonAbility", 
      "HorizonAnimation", 
      "HorizonEquipItem", 
      "HorizonGameItem", 
      "HorizonInventory",
      "HorizonRPG" ,
      "HorizonRPGBase",
      });



-----------------------
User Guide 1: Setup Character with AbilitySystemComponent
-----------------------

This plugin only contains C++ code. All the uassets used in the tutorial can be found in the demo project on Github.

1. 建立一個ThirdPerson Template project

Setup BP_QuickStartCharacter and show Ability

Showdebug AbilitySystem


-----------------------
User Guide 2: Create item DataTable and UseItem
-----------------------

2. 引導怎麼定義Item DataTable，加入一個使用後可以增加最大HP的道具，



-----------------------
User Guide 3: Invenotry Seup
-----------------------
2. 怎麼加入InventoryComponent以及UI


-----------------------
User Guide 3: EquipItemManager
-----------------------

3. 怎麼定義武器以及GA

4. 裝備與動畫

5. Best Equip

6. Custom Column using TableRowFragment




-----------------------
User Guide: Listen/Dedicated Server support
-----------------------

This plugin is designed to use with network game in mind, but it didn't worked out of box, since it is very difficult to handle all use case without knowing project design. You can check this demo game to see how to make your own games with this plugin, it trying to implement minimum required RPC functions using Blueprint for demo purpose


-----------------------
User Guide: Enable Fast TArray Replication(FTR)
-----------------------

[Fast TArray Replication](https://docs.unrealengine.com/en-US/API/Runtime/Engine/Engine/FNetFastTArrayBaseState/) is the feature that are recommanded officially for optimize TArray replication in network games. Althought this plugin implement the feature, but it didn't enbled by default for following reasons:

1. Using this feature without knowing how it works is dangerous.
2. Not all game need it. For some games, it may not have obvious advantage, but introduce some usage limitation.

It is not easy to document the best practice when the feature enabled, but here are some tips:

-----------------------
Technical Details
-----------------------

Code Modules:

HorizonRPG (Runtime)
HorizonRPGEditor (Editor)

Network Replicated: True  

Supported Development Platforms: Win64, Mac, Linux  

Supported Target Build Platforms: All Platforms  

Tested Platform: Win64  

Documentation and Example: https://github.com/dorgonman/HorizonRPGDemo

[DemoVideo](https://youtu.be/)  
[QuickStartVideo](https://youtu.be/)

-----------------------
What does your plugin do/What is the intent of your plugin
-----------------------  

The goal of this plugin is to provide an integrated RPG system that includes features such as GameplayAbilities, GameItem, Equip and Inventory.

-----------------------
Contact and Support
-----------------------

email: dorgonman@hotmail.com

-----------------------
 Version History
-----------------------

*5.2.0
