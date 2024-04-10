[Marketplace](https://www.unrealengine.com/marketplace/en-US/product/horizon-rpg) 

[![Build Status](https://dev.azure.com/hsgame/UEHorizonPlugin/_apis/build/status/HorizonRPGDemo-Shipping-CI?repoName=HorizonRPGDemo&branchName=main)](https://dev.azure.com/hsgame/UEHorizonPlugin/_build/latest?definitionId=54&repoName=HorizonRPGDemo&branchName=main)

public feed: nuget.org  

[![nuget.org package in feed in ](https://img.shields.io/nuget/v/HorizonRPGDemo.svg)](https://www.nuget.org/packages/HorizonRPGDemo/)



Introduction:

This Plugin mainly implements the following three systems: Item System (HorizonGameItem), Ability System (HorizonAbility), and Inventory System (HorizonInventory). The purpose is to construct a RPG framework that can integrate various game systems closely together.

In this framework, all items are called GameItem, Each GameItem can trigger the effects defined on the item by using UseItem. These effects are set by deeply integrating the engine’s built-in [GAS Plugin](https://docs.unrealengine.com/5.3/en-US/gameplay-ability-system-for-unreal-engine/) and DataTable related mechanisms. For example, after equipping a certain weapon, our character can use the corresponding skills (GameplayAbility) and increase the corresponding attack power (GameplayEffect); after using HealthPotion, the lost HP (GameplayEffect) can be replenished. The relevant definition method can be referred to the following figure:

![GameItemDataTable](./ScreenShot/HorizonRPG_Screenshot_GameItem_GAS.png)


The Inventory System (HorizonInventory) is another highlight of this Plugin, In addition to the game item related definitions, how to manage the storage of ItemInstance is also another key point.

Currently, this Plugin provides the following management methods:

SlotBased: Each ItemInstance occupies one slot (Slot).
![SlotBasedInventory](./ScreenShot/HorizonRPG_Screenshot_Inventory_SlotBased.png)

GridBased: Each ItemInstance occupies multiple slots.
![GridBasedInventory](./ScreenShot/HorizonRPG_Screenshot_Inventory_GridBased.png)


簡介：

本Plugin主要實現了以下三個系統：道具系統(HorizonGameItem)、技能系統(HorizonAbility)以及倉庫系統(HorizonInventory)，
其目的是建構一套簡潔的RPG框架能夠將各種遊戲系統緊密的整合在一起。

在這個框架中，所有的道具都都統稱為GameItem，
每個GameItem都可以籍由UseItem觸發定義在該道具上的效果。
而這些效果的設定是透過深度整合引擎內建的[GAS Plugin](https://docs.unrealengine.com/5.3/en-US/gameplay-ability-system-for-unreal-engine/)與DataTable相關機制進行管理。
例如在裝備某個武器後，我們的角色就可以使用相關技能(GameplayAbility)以及提升對應的攻擊力(GameplayEffect)；在使用了HealthPotion後，可以補充損失的HP(GameplayEffect)。

相關定義方式可以參考下圖：

![GameItemDataTable](./ScreenShot/HorizonRPG_Screenshot_GameItem_GAS.png)

倉庫系統(HorizonInventory)是這套Plugin的另外一個重點，
除了遊戲道具相關定義之外，如何管理ItemInstance的倉儲也是另外一個重點。

目前這個Plugin提供以下幾種管理方式：
* SlotBased：每個ItemInstance佔據一個格子(Slot)。
![SlotBasedInventory](./ScreenShot/HorizonRPG_Screenshot_Inventory_SlotBased.png)

* GridBased：每個ItemInstance佔據多個格子。
![GridBasedInventory](./ScreenShot/HorizonRPG_Screenshot_Inventory_GridBased.png)



Note: 

main branch may be unstable since it is in development, please switch to tags, for example: editor/5.2.0.1

  

How to Run Demo Project before purchase:(Only for Win64 editor build, no source code)
1. Double click install_game_package_from_nuget_org.cmd or install_game_package_from_nuget_org.sh, and check if UnrealEditor-*.dll are installed to Binaries\Win64 and Plugins\HorizonRPG\Binaries\Win64\
2. Double click HorizonRPGDemo.uproject  



----------------------------------------------
               HorizonRPGDemo
                 5.3.0
          	dorgonman@hotmail.com
----------------------------------------------
   
-----------------------
System Requirements
-----------------------

Supported UnrealEngine version: 5.3-
 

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
User Guide 1: HorizonRPGCharacter Introduction
-----------------------

由於這個Plugin是由複數系統組合而成，其本質是一套面向RPG的開發框架，
最快將功能導入專案中的方法，便是直接使用Plugin提供的HorizonRPGCharacter。
這個Character整合了遊戲中幾個常見的系統，如AI、技能(GAS)、裝備以及動畫，
目的是作為一個開箱即用的範本，並提供適當的callback以及可覆寫的事件供客製化以滿足大部份的使用情境。

HorizonRPGCharacter上整合了HorizonAbilitySystemComponent，該元件擴充自AbilitySystemComponent，主要是增加了跟EnhancedInput的整合，並實作了幾個常見的AttributeSet初始化方法。另外為了在不修改Engine的前提下支援AttributeSet上GameplayAttributeData的Serialize，所以也實作了相關的配套以達成支援讀存檔的機制。

HorizonRPGCharacter在實作上是以搭配使用HorizonRPGAttributeSet為前提，不過由於這個AttributeSet雖然試圖實作RPG中各種常見的各種Attribute，
但可能還是會有無法滿足各別專案需求的時候，此時我們可以選擇替換AbilitySystemComponent上的AttributeSetClass。

![GASInit](./ScreenShot/HorizonRPG_Screenshot_GAS_AttributeSetClass.png)

HorizonRPGCharacter提供以下幾個跟HorizonRPGAttributeSet相關的BlueprintImplementableEvent供各種演出使用，但需注意若不是使用HorizonRPGAttributeSet或其子類別時，相關的事件將不會被觸發。

![AttributeSetCallback](./ScreenShot/HorizonRPG_Screenshot_HorizonRPGCharacter_AttributeSetCallback.png)

-----------------------
User Guide 2: Initialize AttributeSet for AbilitySystem
-----------------------

HorizonAbilitySystemComponent實作了以下幾個常見的AttributeSet初始化方法：MetaDataTable、CurveTable、GameplayEffect。

可以在遊戲開始的時候於Console Command中輸入以下指令以檢查初始化後的數值：
```
ShowDebug AbilitySystem
```


![GASInit_Init_AttributeSetResult](./ScreenShot/HorizonRPG_Screenshot_GAS_Init_AttributeSet_Result.png)

* MetaDataTable：GameplayAttributeData的初始化透過HorizonAbilitySystemComponent->InitAttributeSet_MetaDataTables進行，為GAS Plugin內建的初始化方式之一，但官方其實也並不是很推薦這個做法。見以下程式碼中的註解：

```
Initializes starting attributes from a data table. Not well supported, a gameplay effect with curve table references may be a better solution.
```

這邊的實作主要是作為參考測試用方法。

![GASInit_MetaDataTable](./ScreenShot/HorizonRPG_Screenshot_GAS_Init_MetaDataTable.png)

* CurveTable：GameplayAttributeData的初始化透過全域設定好的CurveTable進行，該設定位於ProjectSettings->Horizon->Ability->GlobalAttributeSetDefaultsTableNames。

![GASInit_CurveTable](./ScreenShot/HorizonRPG_Screenshot_GAS_Init_CurveTable.png)

CurveTable的產生方式是從外部csv匯入，這個Demo專案有提供用來初始化HorizonRPGAttributeSet的範例，檔案位於
[RawData/Designer/GameplayAbility/Excel/CT_Character_InitAttributeSet.csv]
(https://github.com/dorgonman/HorizonRPGDemo/blob/main/RawData/Designer/GameplayAbility/Excel/CT_Character_InitAttributeSet.csv)。

![GASInit_CSV](./ScreenShot/HorizonRPG_Screenshot_GAS_Init_csv.png)

第一欄是RowName後面則是角色等級，RowName的格式為{CharacterBlueprintName}.{AttributeSetName}.{AttributeDataName}，例如上圖定義了以下二個Row：

| RowName                                                   | 1   | 2   | 3   | 5   | 10   |  
| :------                                                   | -:  | -:  | -:  | -:  | -:   |  
| Default.HorizonRPGAttributeSet.MaxHealth                  | 100 | 200 | 300 | 500 | 1000 |
| BP_QuickStartCharacter.HorizonRPGAttributeSet.MaxHealth   | 10  | 20  | 30  | 50  | 100  |

當我們在幫BP_QuickStartCharacter這個角色進行AttributeSet初始化時，若角色的等級為1時，其MaxHealth會先設成Default上的100，然後再被設成10；若等級為4時，由於表中沒有定義，因此會使用等級3跟等級5的數值進行Curve Interpolation，最終數值會被設成40；等級為6~9時，同樣表中沒有定義，會使用Curve Interpolation的數值，這部份相關的實作是由HorizonAbilityAttributeSetInitter來進行。Curve Interpolation有Constant、Linear、Cubic三種，可以在Import csv的時候選擇：

![GASInit_ImportAsCurveTable](./ScreenShot/HorizonRPG_Screenshot_GAS_Init_csv_ImportAsCurveTable.png)

* GameplayEffect： GameplayAttributeData的初始化透過HorizonAbilitySystemComponent->InitAttributeSet_EffectDatas以及InitAttributeSet_EffectList進行。前者我們可以靜態指定這個GameEffect的等級，後者則是動態使用角色的等級。如下圖，我們用等級3初始化了Override_MaxMana這個GameEffect，而Override_MaxHealth則是會跟著角色的等級進行成長，這個隨著等級而變化的數值曲線，我們可以籍由在設計GameEffect的時候，讓操作的Attribute去參考某張CurveTable來達成。例如等級3的時候，我們的MaxMana將會設成定450。官方在介紹MetaDataTable機制時也有簡短的提到這個方法。

![GameplayEffectWithCurveTableRef](./ScreenShot/HorizonRPG_Screenshot_GAS_Init_GameplayEffectWithCurveTableRef.png)

-------------------------------------------------

總結來說，使用GameplayEffect搭配一張參考用的CurveTable擁有所有方法中最高的彈性，因為其完全利用了GameEffect在操作AttributeSet時的所有特性，但根據專案的狀況，例如有非常多角色的情況下，可能單純使用CurveTable讓所有的角色攤在一張excel表上，並讓系統自動根據角色名稱以及目前的角色等級去找到需要的初始化數值會更容易管理。

-----------------------
User Guide 3: StartupAbility and StartupEffect
-----------------------

HorizonAbilitySystemComponent提供了StartupAbility跟StartupEffect，會在角色生成後合適的時間點套用、死亡後清除，適合拿來製作角色原生擁有的技能跟效果，例如角色跳躍或閃躲技能(GameAbility)或隨時間自動回復的效果(GameEffect)。

* StartupAbility: 分為StartupAbilityDatas跟StartupAbilityList，前者是在指定Level的狀態下呼叫GiveAbility、後者則會跟隨角色等級。

* StartupEffect: 分為StartupEffectDatas跟StartupEffectList，前者是在指定Level的狀態下呼叫ApplyGameplayEffect、後者則是使用CharacterLevel。

![GAS_StartupAbilityAndEffect](./ScreenShot/HorizonRPG_Screenshot_StartupAbilityAndEffect.png)

此外若角色有等級概念的話，則需要在升、降級的時候呼叫Clear跟Apply相關操作，這部份在HorizonRPGCharacter中已經有相關實作，如下：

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

預設GA跟InputComponent的整合是透過InputID進行，因此HorizonRPGCharacter會在相關初始化完成後透過
BindAbilityActivationToInputComponent將EHorizonAbilityInputID進行綁定。
只是這部份引擎實作支援的是舊的Input綁定邏輯，而不是新版引擎推薦的EnhancedInput機制。

為了支援這部份的整合，我們需要額外做以下幾件事：

1. 設置AbilityInputActionMap：這張Map總共存在於3個地方，用來定義InputAction跟AbilityInputID之間的關係：ProjectSetting中的AbilityInputActionMap、AbilityInputActionOverride以及HorizonAbilitySystemComponent中的AbilityInputAction，後面的設定會蓋掉前面的。
![GAS_StartupAbilityAndEffect](./ScreenShot/HorizonRPG_Screenshot_AbilityAndEnhancedInput.png)
2. 設置HorizonAbility：指定這個Ability所對應的InputAction，並實作InputPressed跟InputReleased以觸發該能力的實作，下圖是Ability Jump實作的範例：

![GAS_StartupAbilityAndEffect](./ScreenShot/HorizonRPG_Screenshot_AbilityAndEnhancedInputImplementation.png)


-----------------------
User Guide 5: Create GameItem DataTable
-----------------------

我們可以透過DataTable來定義遊戲中的道具，其RowType是HorizonGameItemTableRow：

![GameItem_Definition](./ScreenShot/HorizonRPG_Screenshot_GameItem_Definition.png)

主要分為以下5種設定：

* DisplayData：道具顯示相關的設定，目前有道具名稱(Title)、描述(Description)，用在UI上的Icon以及用來幫忙生成Actor實例的GameItemClass。
GameItemClass生成的實例同時也可以用在裝備系統上，例如HorizonRPGCharacter上有個EquipItemAnimationDatas，可以設定裝備在Equip跟Unequip後，這個GameItemActor要Attach到SkeletalMesh上的哪個Socket上。

* UsageData：道具使用方式與分類的相關設定，其中UsageType跟UsageTypeTag主要是用來搭配InventoryManager跟EquipItemManager使用。ConsumableItem比較單純，會在呼叫UseItem之後將該道具從InventoryManager中移除；而EquippableItem則是會在EquipItemManager根據目前道具的UsageTypeTag中記錄目前裝備的狀態(Active或Inactive)，如下圖，其顯示了Backpack跟Hand.Right在EquipItemManager中的狀態。

![EquipItemManager_State](./ScreenShot/HorizonRPG_Screenshot_EquipItemManager_HandleContainer_State.png)

* InventoryData:倉庫系統相關設定。

* ActionData:道具使用後相關行為的設定，例如該道具在使用後要套用哪些GameAbility跟GameEffect。

* CustomData:個別專案有額外需要儲存的資料使用。


這邊我想要特別介紹DataFragment，該機制是基於引擎提供的InstancedStruct相關功能，目的是在每個TableRow Instance層級提供資料客製化的能力，這樣我們就不需要在TableRow Struct中預先定義出所有可能的資料，由於每個遊戲設計都不太一樣的緣故，這不僅難以達成，而且多出來沒用到的資料也會造成使用者的困擾，而且資料量一多的時候還會造成記憶體的浪費。特別是Plugin的目標通常是想要最大化提供給各種不同專案使用的情況下，怎麼使用DataFragment來進行資料的客制化就變成了個別專案在使用上的一個重點。

在這裡，InventoryData跟CustomData都有提供DataFragment供個別專案使用。其中InventoryDataFragment目的是用來提供不同類型Inventory需要的資料，目前只有實作給GridBasedInventory使用，隨著各種不同Inventory類型的實作，未來會提供更多的DataFragment；CustomDataFragment則是用來提供個別專案需要的資料，例如我們可以在CustomDataFragment中增加ItemPrice供遊戲中商店買賣使用。

-----------------------
User Guide 6: Query GameItem DataTable With DataRegistry
-----------------------

HorizonGameItemLibrary中實作了許多方便取出GameItemTableRow的方法，但為了整合作為UE5主要系統之一的[Game Features以及Modular Gameplay plugins](https://docs.unrealengine.com/5.3/en-US/game-features-and-modular-gameplay-in-unreal-engine/)，這邊設計成必須先將DataTable作為DataSource加入DataRegistry才行，相關操作可以參考官方的[Data Registries Quick Start](https://docs.unrealengine.com/5.3/en-US/quick-start-guide-for-unreal-engine-data-registries/)。以下是設定完成後的截圖：

![DataRegistry_DataTableSource](./ScreenShot/HorizonRPG_Screenshot_GameItem_DataRegistry_DataTableSource.png)

若DataSource的TableRule有勾選PrecacheTable的話，就可以使用GetGameItemTableRow取得GameItemTableRow的內容，否則會需要先呼叫AcquireGameItemTable：

![GetGameItemTableRow](./ScreenShot/HorizonRPG_Screenshot_GameItem_GetTableRow.png)

-----------------------
User Guide 7: UseItem By ItemDefinition
-----------------------

我們可以直接呼叫UseItem來套用定義在道具上的效果，使用方法如下圖：

![GameItemUseByDefinition](./ScreenShot/HorizonRPG_Screenshot_GameItem_UseByDefinition.png)

其中ItemDefinition會透過DataRegistry去尋找GameItemTableRow，
並透過IHorizonGameItemContextInterface取得ItemOwner跟ItemTarget身上的UAbilitySystemComponent，
接著就可以取出相關需要的參數並執行定義在道具上面的GameAbility跟GameEffect。

例如下圖，這裡使用的是LifeEssense這個道具，觸發一個GameEffect效果，該效果會增加ItemTarget上AttributeSet的MaxHealth 10點。

![GameItem_Definition](./ScreenShot/HorizonRPG_Screenshot_GameItem_Definition.png)

-----------------------
User Guide 8: Inventory System Introduction
-----------------------

每個遊戲需要的倉庫系統不太相同，因此這個Plugin的目標是提供一套易於擴充與明確的架構設計，
並且能夠讓不同的倉庫系統裡面的GameItem可以透過相同的API設計互相流通。

目前Plugin提供以下幾種倉庫系統：
* SlotBased(HorizonInventorySlotBasedManagerComponent)：每個GameItem佔據一個Slot。
* GridBased(HorizonInventoryGridBasedManagerComponent)：每個GameItem佔據多個Slot，可以在DataTable中設定佔用格數。

根據不同遊戲設計，InventoryComponent建議放在以下幾個地方：
* Character：倉庫內的道具跟著角色的生命週期，倉庫內的道具會隨著角色的死亡或切換地圖而重新初始化，通常會使用在不需要保存道具狀態的角色上，例如NPC。
* PlayerState：倉庫內的道具跟著World的生命週期，玩家道具狀態在角色死亡後仍會保留。
* GameState:倉庫內的道具跟著World的生命週期，所有的玩家都可以存取上面的道具，通常使用在多人遊戲需要共用倉庫的設計。

-----------------------
User Guide 9: SlotBased Inventory QuickStart
-----------------------

第一步：將HorizonInventorySlotBasedManagerComponent加入到PlayerState中。
第二步：從PlayerState中拿出InventoryManager，並呼叫AddItem，若沒有指定SlotID，則會自動加入第一個空的SlotID，在這裡由於我們的Inventory還沒有任何GameItem，所以會是SlotID 0。
第三步：使用同個InventoryManager呼叫UseItemBySlotID使用剛剛加入的Item。

接著我們就可以透過ShowDebug AbilitySystem這個Console來檢查角色的AttributeSet是否有被正確的修改。

例如下圖我們試圖去使用LifeEssense，這個道具帶有一個增加MaxHealth 10點的GameEffect：
![Inventory_SlotBased_AddItem_UseItem](./ScreenShot/HorizonRPG_Screenshot_Inventory_SlotBased_AddItem_UseItem.png)


-----------------------
User Guide 10: GridBased Inventory QuickStart
-----------------------

相關操作跟SlotBased Inventory QuickStart中介紹的相同，
只是我們可以在DataTable中利用InventoryDataFragment設定每個GameItem怎麼佔用Slot。

目前這個佔用方式實作了二種SizeMode：Rectangle跟ExplicitSlotID。
若該GameItem沒有特別設定，則會預設佔用1x1的格子。

如下圖我們設定了一個ItemGrid，其中SizeMode使用了ExplicitSlotID，指的是該道具佔據了4x4格子中某些指定成1的格子：

![Inventory_GridBased_ItemDefine](./ScreenShot/HorizonRPG_Screenshot_Inventory_GridBased_ItemDefine.png)

所有的Grid資料都是另外存放在HorizonInventoryGridBasedDataAsset中，
這樣的設計是為了方便設計者在設計道具的時候可以重複利用已經設定好的Grid資料，而不需要每個道具都重新設定一次。

-----------------------
User Guide 11: Save/Load Inventory System
-----------------------

由於相關的UPROPERTY已經標記成SaveGame，因此我們可以透過Serialize相關機制搭配[Unreal SaveGame system](https://docs.unrealengine.com/4.26/en-US/InteractiveExperiences/SaveGame/)來達成存讀檔的目的，例如想要存標的話，可以把World上所有的Actor拿出來呼叫Serialize，該Function會將標記成SaveGame的UPROPERTY寫出成TArray<uint8>，之後就可以這份資料存到USaveGame中以保存玩家的進度，想要讀檔的話可以用相反的邏輯達成。不過完整存檔系統機制並不屬於這個Plugin的範圍，若有相關需求的專案可以循著這個思路自己實作，或者是上Marketplace上看有沒有合適的SaveSystem Plugin選購，不過若是不想涉及複雜存檔系統的使用者，InventoryManager上也提供了GetArchiveData/SetArchiveData供使用。 如下圖，我們的BP_DemoSaveGameSlotData繼承自USaveGame，並將取出的ArchiveData寫入到SaveSlot中我們定義好的ArchiveData中，之後就可以透過LoadGameFromSlot來讀取存檔並將資料寫回InventoryManager中。

![Inventory_SaveLoad](./ScreenShot/HorizonRPG_Screenshot_Inventory_SaveLoad.png)


-----------------------
User Guide 12: Equipment System Introduction
-----------------------

裝備系統的目的是用來記錄角色身上裝備的狀態，並根據裝備的狀態來決定是否套用或清除相對應的GameAbility跟GameEffect。
HorizonEquipItemManagerComponent負責管理裝備的狀態，並提供Callback供其他系統整合。目前有以下幾個Callback：
OnPreEquipItemSuccessEvent、OnEquipItemSuccessEvent、
OnPreUnequipItemSuccessEvent、OnUnequipItemSuccessEvent、OnUnequipItemFailedEvent、
OnPreEquipItemStateChangedEvent、OnEquipItemStateChangedEvent、
OnNetworkReplicatedEvent。

InventoryManager在UseItem時會判斷GameItem的UsageType是否是Equippable，若是的話會轉發給EquipItemManager的EquipItem，這個方法會根據GameItem的UsageTypeTag來決定裝備的位置，並會套用GameItem的ActionData上設定的GameAbility跟GameEffect來觸發該裝備的效果。

根據不同遊戲設計，EquipItemManagerComponent建議放在以下幾個地方：
* Character：裝備系統跟著角色的生命週期，裝備系統會隨著角色的死亡或切換地圖而重新初始化，通常會使用在不需要保存裝備狀態的角色上，例如NPC。
* PlayerState：裝備系統跟著World的生命週期，玩家道具裝備狀態在角色死亡後仍會保留。

若使用的Character繼承自HorizonRPGCharacter，則跟角色動畫整合的部份不需要自己實作EquipItemManager相關的Callback，只需要在InventoryManager中使用Equippable的GameItem，並設定EquipItemAnimationDatas，裡面的SocketData可以設定裝備在角色身上的位置、MontageData可以設定裝備Active跟Inactive時要播放的Montage。例如裝備刀在狀態Active的時候要播放DrawSword，狀態在Inactive收刀的時候要播放SheathSword。下圖是AnimationData的設定範例：

![EquipItemManagerAnimation](./ScreenShot/HorizonRPG_Screenshot_EquipItemManager_Animation.png)

-----------------------
User Guide 13: Equipment System QuickStart
-----------------------

第一步：將HorizonEquipItemManagerComponent加入到PlayerState中。
第二步：將一個Equippable的GameItem加入到InventoryManager中。
第三步：設定EquipItemAnimationDatas。
第四步：透過InventoryManager的UseItem來裝備道具。

觀察裝備是否正確的被Attach到指定的Socket上，並且我們可以透過ShowDebug AbilitySystem來檢查角色的AttributeSet是否有被正確的修改。
由於Runtime時裝備狀態會被記錄在EquipManager上的EquipItemHandleContainer這個容器中，因此在未實作相關UI前我們可以在Editor中透過World Outliner來檢查角色目前裝備的狀態，如下圖：

![EquipItemManagerHandleContainer](./ScreenShot/HorizonRPG_Screenshot_EquipItemManager_HandleContainer_State.png)

-----------------------
User Guide 14: Save/Load Equipment System
-----------------------

相關機制如同User Guide 11: Save/Load Inventory System描述，只是在存檔的時候需要將EquipItemHandleContainer的資料也一併存進SaveGame中，之後在讀檔的時候再將資料寫回EquipItemManager中。

-----------------------
User Guide 15: SeamlessTravel between Maps
-----------------------

若InventoryManager以及EquipItemManager放在PlayerState上，則我們在SeamlessTravel中需要將ArchiveData帶到下一個Map中，我們可以直接使用AHorizonRPGPlayerState或者是參考其CopyProperties中的實作自己實現。

-----------------------
User Guide 16: AccumulateGameItemGEAttribute_Diff
-----------------------

TODO:  Unable to find DefaultAttributeSet Group BP_Quinn_Player. Falling back to Defaults






定義在GameItem上需要套用的裝備效果，並在適當的時機點提供Callback供整合其他系統使用。

透過InventoryManager使用道具的話，若UsageType是Equippable的話，則會觸發裝備系統相關流程。

會試著找出EquipItemManager，並呼叫EquipItemManager->EquipItem，這個方法會根據GameItem的UsageTypeTag來決定裝備的位置，並且會根據GameItem的ActionData來套用GameAbility跟GameEffect。

例如當Item進

GameAbility跟GameEffect。


GameItemUsageType若是Equippable的話，會試著找出EquipItemManager，並呼叫EquipItemManager->EquipItem，這個方法會根據GameItem的UsageTypeTag來決定裝備的位置，並且會根據GameItem的ActionData來套用GameAbility跟GameEffect。


3. 怎麼定義武器以及GA

4. 裝備與動畫

5. Best Equip

6. Custom Column using TableRowFragment










-----------------------
User Guide 9: Preserving Inventory And Equips Across Maps
-----------------------

當Map切換時整個World會根據目標Map所使用的GameMode以及設定重新生成需要的Actor，因此為了保存玩家道具相關資訊，根據InventoryComponent放置的位置不同，會有不同的處理方式：

1. Character：不建議將會需要保存的道具放在Character上，通常
2. PlayerState：

若InventoryComponent放在Character上







支援Save/Load，我們可以透過GetArchiveData/SetArchiveData與[Unreal SaveGame system](https://docs.unrealengine.com/4.26/en-US/InteractiveExperiences/SaveGame/)來Save/Load玩家的GameItem。

It also support Serialization, so we can Save/Load player's GameItem using GetArchiveData/SetArchiveData with [Unreal SaveGame system](https://docs.unrealengine.com/4.26/en-US/InteractiveExperiences/SaveGame/).




由於GameState跟PlayerState



若遊戲在設計上有跨Map後仍需要保存倉庫內道具的需求，
這邊建議透過SeamlessTravel相關機制來將




這邊不建議把InventoryComponent直接放在Character身上，而是透過SeamlessTravel相關機制，




由於InventoryComponent跨Map保存他的狀態，因此



在設計上這二個倉庫系統中的GameItem是可以互通的。




由於各別遊戲的設計目標不同，
因此這個Plugin的目標並不是提供一套通用的倉庫系統，
相對的會把重點放在系統的擴充能力，讓各別遊戲能夠根據設計需求自行擴充。
相對的，希望能夠替

沒辦法設計一套適用於所有不同情境的倉庫系統。
因此這個Plugin希望提供一套清楚且易於擴充的系統，
並籍由實作各種不同Inventory的變體，
讓不同的遊戲可以選擇適合需求的倉儲機制。

但相對的會專注在怎麼跟



因此這個Plugin試著提供各種不同倉庫系統的變種
因此這裡的設計目標是保留足夠的彈性，讓實現各種倉庫系統的實作成為可能，並且不同的倉庫之間的道具能夠互通。






根據不同的遊戲設計可能會需要不同的倉庫系統，


可供不同遊戲機制的倉儲系統使用。
每個Inventory都繼承自HorizonInventoryBaseManagerComponent，作為所有倉庫系統的抽象層，目的是定義所有倉庫系統共通的操作與API。


如下圖，我們可以利用DataFragment來設計每個不同GameItem的格子佔用方式。


倉庫系統是這個Plugin設計目的之一，
UHorizonInventoryBaseManagerComponent
HorizonInventorySlotBasedManagerComponent
HorizonInventoryGridBasedManagerComponent

一套通用的倉庫系統，不過由於

每個遊戲都有不同的倉庫系統，

倉庫系統目的是用來對道具系統進行倉儲相關的管理，這個Plugin

我們除了可以透過ItemDefinition直接使用道具之外，還可以先將道具放進Inventory，並在

我們除了可以直接使用道具，也可以先將道具放到


ItemInstance放進Inventory後，再使用

在有了套用定義在道具上效果的方法之後，
接著要介紹的是相關倉儲的管理機制
這個Plugin設計了





4. 角色身上的裝備狀態管理是透過EquipItemManager，當裝備狀態改變時會試圖去尋找EquipItemAnimationDatas上的設定並播放相關動畫，每個裝備有Active跟Inactive二種狀態，可以分別設定不同的裝備動畫，例如下圖是拔刀(Active)跟收刀(Inactive)時的設定：

![EquipItemManager_Animation](./ScreenShot/HorizonRPG_Screenshot_EquipItemManager_Animation.png)

5. How to set up Initial Ability

2. 引導怎麼定義Item DataTable，加入一個使用後可以增加最大HP的道具，





-----------------------
Tutorial 3: Invenotry Seup
-----------------------
2. 怎麼加入InventoryComponent以及UI




-----------------------
User Guide 2: SeamlessTravel Between maps
-----------------------

當玩家需要在map之間移動，意即走SeamlessTravel的機制時，為了保留玩家身上裝備以及道具相關資訊，相關元件必須要放在PlayerState上，
例如InventoryManager、EquipItemManager，這樣才有辦法在流程中執行Serialize相關功能，具體實作方法詳見AHorizonRPGPlayerState::CopyPropertie。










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

![ModuleDependency](./Document/Plantuml/HorizonRPG_ModuleDependency.png)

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
