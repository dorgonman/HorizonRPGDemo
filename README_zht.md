[Marketplace](https://www.unrealengine.com/marketplace/en-US/product/horizon-rpg) 

[![Build Status](https://dev.azure.com/hsgame/UEHorizonPlugin/_apis/build/status/HorizonRPGDemo-Shipping-CI?repoName=HorizonRPGDemo&branchName=main)](https://dev.azure.com/hsgame/UEHorizonPlugin/_build/latest?definitionId=54&repoName=HorizonRPGDemo&branchName=main)

public feed: nuget.org  

[![nuget.org package in feed in ](https://img.shields.io/nuget/v/HorizonRPGDemo.svg)](https://www.nuget.org/packages/HorizonRPGDemo/)

簡介：

HorizonRPG是由複數高度整合的系統組合而成，目的是提供開發RPG時需要的基礎架構。
道具系統(HorizonGameItem)、技能系統(HorizonAbility)、倉庫系統(HorizonInventory)為這個Plugin的核心。
這些系統怎麼跟Unreal GameplayFramework進行交互以及客製化，則是整個架構設計的重點。

在這個Plugin中，所有的道具統稱為GameItem，
每個GameItem都可以籍由UseItem觸發定義在該道具上的效果。
而這些效果的設定是透過深度整合引擎內建的[GAS Plugin](https://docs.unrealengine.com/5.3/en-US/gameplay-ability-system-for-unreal-engine/)與DataTable相關機制進行管理。例如在裝備某個武器後，我們的角色就可以使用相關技能(GameplayAbility)以及提升對應的攻擊力(GameplayEffect)；在使用了HealthPotion後，可以補充損失的HP(GameplayEffect)。

如上所提，遊戲技能(GameplayAbility)跟遊戲效果(GameplayEffect)是這些GameItem的核心，為了更深度的整合各項功能，技能系統(HorizonAbility)針對GAS Plugin中幾個核心類別進行了相關的擴充，例如提供更便利AttributeSet初始化與操作方式、更多的GameplayEffect初始化方式、更多樣的GameplayAbilityTargetActor的實作等等。另外也提供了更多的Callback供客製化與跟EnhancedInput的整合。

相關定義方式可以參考下圖：

![GameItemDataTable](./ScreenShot/HorizonRPG_Screenshot_GameItem_GAS.png)

倉庫系統(HorizonInventory)是這套Plugin的另外一個重點，
除了遊戲道具相關定義之外，如何管理ItemInstance的倉儲也是另外一個重點。

目前這個Plugin提供以下幾種管理方式：
* SlotBased：每個ItemInstance佔據一個格子(Slot)。
![SlotBasedInventory](./ScreenShot/HorizonRPG_Screenshot_Inventory_SlotBased.png)

* GridBased：每個ItemInstance佔據多個格子。
![GridBasedInventory](./ScreenShot/HorizonRPG_Screenshot_Inventory_GridBased.png)

注意：

main branch 可能因為正在開發中而不穩定，請切換到tags，例如：editor/5.2.0.1


可在購買前運行Demo專案以評估Plugin是否合用：（僅適用於Win64編輯器構建，無原始程式碼）
1. 按兩下install_game_package_from_nuget_org.cmd或install_game_package_from_nuget_org.sh，檢查UnrealEditor-*.dll是否安裝到Binaries\Win64和Plugins\HorizonRPG\Binaries\Win64\
2. 按兩下 HorizonRPGDemo.uproject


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

若想要在C++中使用相關功能，請在YOUR_PROJECT.Build.cs中加入以下模組：

```c++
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
```


-----------------------
User Guide 1: HorizonRPG Modules Overview
-----------------------

Plugin中包含了許多模組，具體如下：

1. HorizonAbility：對技能系統(GAS)進行一些易用性的擴充並整合了EnhancedInput。
2. HorizonGameItem針對每個遊戲道具的定義方式以及如何與技能系統搭配進行設計，並提供根據專案插入客製化資料的解決方案。
3. HorizonInventory專注在遊戲道具怎麼在倉庫系統中新增刪除與使用。
4. HorizonEquipItem是道具系統的延伸，目的是用來保存裝備的狀態並觸發技能系統以及提供相關的回呼機制供演出使用。
5. HorizonAnimation方便使用者設計相關動畫功能，例如裝上與脫下裝備時如何選到需要的動畫。
6. HorizonRPG作為Plugin的主模組，目的是用來提供開箱即用的範本，並整合所有模組。
7. HorizonRPGBase位於所有模組的最上層，目的是用來提供所有模組都需要的共通功能。

這些模組的相依關係如下圖所示。

![ModuleDependency](./Document/Plantuml/HorizonRPG_ModuleDependency.png)

-----------------------
User Guide 2: HorizonRPG/GameFramework
-----------------------

Plugins/HorizonRPG/Source/HorizonRPG/GameFramework包含了HorizonGameMode、HorizonRPGCharacter、HorizonRPGPawn、HorizonRPGPlayerState，主要是展示怎麼整合Plugin提供的各別功能，並不推薦直接在個別專案中使用，因為這些類別已經是非常接近遊戲邏輯的部份，大部份遊戲專案都會需要自己設計一份。不過作為QuickStart的範本，這些類別還是可以幫助使用者的將相關功能導入。例如HorizonRPGCharacter搭配HorizonRPGAttributeSet，展示了怎麼整合技能系統，並在其中實作一些常見的Callback供各種演出使用，以下是一些截圖：

![AttributeSetCallback](./ScreenShot/HorizonRPG_Screenshot_HorizonRPGCharacter_AttributeSetCallback.png)

HorizonRPGCharacter還整合了裝備系統，展示了怎麼在裝上與脫下裝備時播放對應的動畫，並怎麼把一個GameItemActor Attach到預先定義好該裝備的SkeletalMesh Socket上。

![EquipItemManagerAnimation](./ScreenShot/HorizonRPG_Screenshot_EquipItemManager_Animation.png)


-----------------------
User Guide 3: HorizonAbility Introduction
-----------------------

HorizonAbility主要是針對技能系統(GAS)進行一些易用性的擴充：

1. AttributeSet初始化方法的易用性。
2. StartupAbility以及StartupEffect。
3. EnhancedInput的整合，讓我們可以更輕鬆地處理玩家輸入和技能觸發。

這些功能的實現主要是透過以下幾個擴充自GAS Plugin的類別：
* HorizonAbilitySystemComponent
* HorizonAbility
* HorizonAbilitySystemGlobal

根據不同的遊戲設計，HorizonAbilitySystemComponent可以放在PlayerState或Character/Pawn中，這邊並沒有一個明確的建議，但大方向是，若角色在死亡重生後不需要保留施放GameplayEffect的狀態，例如NPC，則放在Character/Pawn中；若需要保留，則放在PlayerState中。HorizonAbilityCharacter實作了一個可開箱即用並整合了相關功能的範本。此外，HorizonAbility模組還實現了一些方便用戶設計自己技能的功能，例如更多的GameplayAbilityTargetActor、AbilityTask和AnimNotify。

-----------------------
User Guide 3: Initialize AttributeSet for AbilitySystem
-----------------------

HorizonAbilitySystemComponent實作了以下幾個AttributeSet初始化方法：MetaDataTable、CurveTable、GameplayEffect。

可以在遊戲開始的時候於Console Command中輸入以下指令以檢查初始化後的數值：
```
ShowDebug AbilitySystem
```

![GASInit_Init_AttributeSetResult](./ScreenShot/HorizonRPG_Screenshot_GAS_Init_AttributeSet_Result.png)

* MetaDataTable：GameplayAttributeData的初始化透過HorizonAbilitySystemComponent->InitAttributeSet_MetaDataTables進行，為GAS Plugin內建的初始化方式之一，但官方其實也並不是很推薦這個做法。

這邊的實作主要是作為參考測試用。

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

* GameplayEffect： GameplayAttributeData的初始化透過HorizonAbilitySystemComponent->InitAttributeSet_EffectDatas以及InitAttributeSet_EffectList進行。前者我們可以靜態指定這個GameEffect的等級，後者則是動態使用角色的等級。如下圖，我們用等級3初始化了Override_MaxMana這個GameEffect，而Override_MaxHealth則是會跟著角色的等級進行成長，這個隨著等級而變化的數值曲線，我們可以籍由在設計GameEffect的時候，讓操作的Attribute去參考某張CurveTable來達成。例如等級3的時候，我們的MaxMana將會設成定450。

![GameplayEffectWithCurveTableRef](./ScreenShot/HorizonRPG_Screenshot_GAS_Init_GameplayEffectWithCurveTableRef.png)

-------------------------------------------------

總結來說，使用GameplayEffect搭配一張參考用的CurveTable擁有所有方法中最高的彈性，因為其完全利用了GameEffect在操作AttributeSet時的所有特性，但根據專案的狀況，例如有非常多角色的情況下，單純使用CurveTable讓所有的角色攤在一張excel表上並讓系統自動根據角色名稱以及目前的角色等級去找到需要的初始化數值會更容易管理。

-----------------------
User Guide 3: StartupAbility and StartupEffect
-----------------------

HorizonAbilitySystemComponent提供了StartupAbility跟StartupEffect，會在角色生成後合適的時間點套用、死亡後清除，適合拿來製作角色原生擁有的技能跟效果，例如角色跳躍或閃躲技能(GameAbility)或隨時間自動回復的效果(GameEffect)。

* StartupAbility: 分為StartupAbilityDatas跟StartupAbilityList，前者是在指定Level的狀態下呼叫GiveAbility、後者則會跟隨角色等級。

* StartupEffect: 分為StartupEffectDatas跟StartupEffectList，前者是在指定Level的狀態下呼叫ApplyGameplayEffect、後者則會跟隨角色等級。

![GAS_StartupAbilityAndEffect](./ScreenShot/HorizonRPG_Screenshot_StartupAbilityAndEffect.png)

此外若角色有等級概念的話，則可以在升、降級的時候呼叫Clear跟Apply相關操作，
這部份可以實作在Character身上，參考HorizonRPGCharacter：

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

預設GA跟InputComponent的整合是透過InputID進行，因此角色需要在InputComponent初始化完成後透過
BindAbilityActivationToInputComponent跟InputID進行綁定，如下：

```
void AHorizonAbilityCharacter::SetupPlayerInputComponent(UInputComponent* InPlayerInputComponent)
{
	Super::SetupPlayerInputComponent(InPlayerInputComponent);
	...
	{
		auto pAbilityComponent = GetAbilitySystemComponent();
		if (pAbilityComponent)
		{
			pAbilityComponent->BindAbilityActivationToInputComponent(InPlayerInputComponent,
				FGameplayAbilityInputBinds(FHorizonAbilityName::ConfirmInput.ToString(), FHorizonAbilityName::CancelInput.ToString(),
					FTopLevelAssetPath(StaticEnum<EHorizonAbilityInputID>()),
					(int32)EHorizonAbilityInputID::Confirm, (int32)EHorizonAbilityInputID::Cancel));
		}
	}
}

```

上面機制的實作主要是為了支援舊版的InputSystem，很可惜的是截至5.4版本為止，GAS Plugin並沒有支援EnhancedInput，因此這個Plugin提供了相關擴充機制來支援。

首先InputID是整個AbilitySystem的Input機制的核心，因此我們需要需要一些方式定義EnhancedInput.InputAction怎麼跟Ability以及InputID進行對應。
這層對應關系主要是透過AbilityInputActionMap來定義的，我們可以在ProjectSetting中設定AbilityInputActionMap或AbilityInputActionOverride針對全局進行設定，也可以在HorizonAbilitySystemComponent中設定AbilityInputAction針對個別角色進行設定，後者的設定會蓋掉前者的設定。這樣的話就可以讓設計者可以選擇只有一個全局的InputAction的設定方便管理，也可以為了遊戲體驗上的考量而針對角色設計不同的操作方式。下圖是Ability Jump實作的範例：

![GAS_AbilityAndEnhancedInput](./ScreenShot/HorizonRPG_Screenshot_AbilityAndEnhancedInput.png)

從例子中我們可以看到，我們使用了擴充自GameplayAbility的HorizonAbility，在上面指定EnhancedInput.InputAction，並且於Ability上實作InputPressed跟InputReleased以觸發該能力的實作。對於個別Ability需要對應到哪個InputAction，我們是擴充自GameplayAbility，另外實作了HorizonAbility增加了EnhancedInput.InputAction，並在Ability上實作InputPressed跟InputReleased以觸發該能力的實作。

-----------------------
User Guide 5: Create GameItem DataTable
-----------------------

這個Plugin是透過DataTable來定義遊戲道具，其RowType是HorizonGameItemTableRow：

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

第一步：將HorizonInventoryGridBasedManagerComponent加入到PlayerState中。
第二步：從PlayerState中拿出InventoryManager，並呼叫AddItem，若沒有指定SlotID，則會自動加入第一個空的SlotID，我們可以在DataTable中利用InventoryDataFragment設定每個GameItem怎麼佔用Slot。
第三步：使用同個InventoryManager呼叫UseItemBySlotID使用剛剛加入的Item。

目前這個佔用方式實作了二種SizeMode：Rectangle跟ExplicitSlotID，若該GameItem沒有特別設定，則會預設佔用1x1的格子。
如下圖我們設定了一個ItemGrid，其中SizeMode使用了ExplicitSlotID，指的是該道具佔據了4x4格子中某些指定成1的格子：

![Inventory_GridBased_ItemDefine](./ScreenShot/HorizonRPG_Screenshot_Inventory_GridBased_ItemDefine.png)

所有的Grid資料都是另外存放在HorizonInventoryGridBasedDataAsset中，
這樣的設計是為了方便設計者在設計道具的時候可以重複利用已經設定好的Grid資料，而不需要每個道具都重新設定一次。

-----------------------
User Guide 11: Save/Load Inventory System
-----------------------

由於相關的UPROPERTY已經標記成SaveGame，因此我們可以透過Serialize相關機制搭配[Unreal SaveGame system](https://docs.unrealengine.com/4.26/en-US/InteractiveExperiences/SaveGame/)來達成存讀檔的目的，例如想要存檔的話，可以把World上所有的Actor跟Component拿出來呼叫Serialize，該Function會將標記成SaveGame的UPROPERTY透過FMemoryReader寫出成TArray<uint8>，之後就可以這份資料存到USaveGame中以保存玩家的進度，想要讀檔的話則是需要實作Deserialize相關的邏輯，透過FMemoryWriter把資料寫回個別Actor跟Component。不過完整存檔系統機制並不屬於這個Plugin的範圍，若有相關需求的專案可以循著這個思路自己實作，或者是上Marketplace上看有沒有合適的SaveSystem Plugin選購，這邊就不再深入討論。

對於不想涉及複雜存檔系統的使用者，InventoryManager上也提供了GetSaveData/SetSaveData供使用，如下圖，我們的BP_DemoSaveGameSlotData繼承自USaveGame，並將取出的SaveData寫入到SaveSlot中我們定義好的SaveData中，之後就可以透過LoadGameFromSlot來讀取存檔並將資料寫回InventoryManager中。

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
User Guide 15: SeamlessTravel PlayerState between Maps
-----------------------

若有跨Map的需求，並且希望在不同Map之間保留玩家的道具狀態，一個簡單的方法是透過SeamlessTravel的流程來實現。
主要的idea是override APlayerState::CopyProperties，在裡面取出InventoryManager以及EquipItemManager的SaveData後，再將其寫回到下一個Map的PlayerState中。
參考以下範例：

```
void AHorizonRPGPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	// Serialize SlotBasedInventory
	{
		auto pInventoryTravelFrom =
			UHorizonInventorySlotBasedLibrary::GetInventoryManager(this);
		auto pInventoryTravelTo =
			UHorizonInventorySlotBasedLibrary::GetInventoryManager(PlayerState);
		if (pInventoryTravelFrom && pInventoryTravelTo)
		{
			FHorizonRPGBaseSaveData SaveData;
			pInventoryTravelFrom->GetSaveData(SaveData);
			pInventoryTravelTo->SetSaveData(SaveData);
		}
	}

	// Serialize GridBasedInventory
	{
		auto pInventoryTravelFrom =
			UHorizonInventoryGridBasedLibrary::GetInventoryManager(this);
		auto pInventoryTravelTo =
			UHorizonInventoryGridBasedLibrary::GetInventoryManager(PlayerState);
		if (pInventoryTravelFrom && pInventoryTravelTo)
		{
			FHorizonRPGBaseSaveData SaveData;
			pInventoryTravelFrom->GetSaveData(SaveData);
			pInventoryTravelTo->SetSaveData(SaveData);
		}
	}

	{
		auto pEquipmentTravelFrom =
			UHorizonEquipItemLibrary::GetEquipItemManager(this);
		auto pEquipmentTravelTo =
			UHorizonEquipItemLibrary::GetEquipItemManager(PlayerState);
		if (pEquipmentTravelFrom && pEquipmentTravelTo)
		{
			FHorizonRPGBaseSaveData SaveData;
			pEquipmentTravelFrom->GetSaveData(SaveData);
			pEquipmentTravelTo->SetSaveData(SaveData);
		}
	}

}
```


-----------------------
User Guide 16: SeamlessTravel GameState between Maps
-----------------------


```
void AHorizonRPGGameMode::GetSeamlessTravelActorList(bool bToTransition, TArray<AActor*>& ActorList)
{
    Super::GetSeamlessTravelActorList(bToTransition, ActorList);

    if (!bToTransition)
    {
        ActorList.Add(this);
        ActorList.Add(GameState);
        ActorList.Add(GameSession);
    }
}
```


-----------------------
User Guide 17: Check AttributeSet Change before UseItem/EquipItem
-----------------------
透過HorizonInventoryLibrary::AccumulateGameItemGEAttribute_Diff這個Function，
我們可以在使用道具或裝備前，我們可以檢查AttributeSet的變化，這樣可以讓我們在使用道具或裝備前可以提前知道AttributeSet的變化，並且可以在這個時機點進行一些額外的處理，例如在使用道具前檢查角色的生命值是否已經滿了，或者新的裝備是否有比較好的屬性。
使用方法可以參考DemoProject中的/Game/_HorizonRPGDemo/_Subsystem/InventorySlotBased/UI/Widget/WBP_Inventory_SlotBased_ItemDetail 實作。

![InventoryUseItemGEAttributeDiff](./ScreenShot/HorizonRPG_Screenshot_Inventory_UseItem_GEAttribute_Diff.png)

![InventoryUseItemGEAttributeDiff_BP](./ScreenShot/HorizonRPG_Screenshot_Inventory_UseItem_GEAttribute_Diff_BP.png)


作為這個功能的延伸，InventorySystem也提供了EquipBestItem來自動找出擁有最好屬性的裝備。

-----------------------
User Guide: Listen/Dedicated Server support
-----------------------

This plugin is designed to use with network game in mind, but it didn't worked out of box, since it is very difficult to handle all use case without knowing project design. You can check this demo game to see how to make your own games with this plugin, it trying to implement minimum required RPC functions using Blueprint for demo purpose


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

*5.3.0
