// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// Core
#include "CoreMinimal.h"

// Engine
#include "Kismet/BlueprintFunctionLibrary.h"

// StructUtils
#include "StructUtils/InstancedStruct.h"

// HorizonRPGDemo
#include "HorizonRPGDemoType.h"
#include "HorizonRPGDemoLibrary.generated.h"

class FHorizonRPGSnapshotRestorePreparation;
class UDragDropOperation;
class UHorizonInventoryBaseManagerComponent;
class UHorizonEquipItemManagerComponent;

/**
 * 
 */
UCLASS()
class HORIZONRPGDEMO_API UHorizonRPGDemoLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/** Project caller policy: failed/pending restore never authorizes replacing an existing slot. */
	static bool SaveLogicalSnapshotAfterRestore(FHorizonRPGSnapshotRestorePreparation& Restore,
		const UHorizonInventoryBaseManagerComponent* Slot, const UHorizonInventoryBaseManagerComponent* Grid,
		const UHorizonEquipItemManagerComponent* Equipment, const FString& SlotName, int32 UserIndex = 0);

	/** Handles a Warehouse row drop and reports Grid-origin results in the source footer. */
	UFUNCTION(BlueprintCallable, Category = "Horizon|RPGDemo|Inventory")
	static bool HandleWarehouseSlotDrop(UDragDropOperation* InOperation,
		UHorizonInventoryBaseManagerComponent* InSourceInventory, int32 InSourceSlotID,
		UHorizonInventoryBaseManagerComponent* InTargetInventory, int32 InTargetSlotID);

	UFUNCTION(BlueprintPure, Category = "Horizon|RPGDemo|Library")
	static bool GetItemFragment(const FInstancedStruct& InInstancedStruct, FHorizonRPGDemoGameItemTableRowFragment& OutFragment);



	UFUNCTION(BlueprintPure, Category = "Horizon|RPGDemo|Library")
	static float GetItemPrice(const TArray<FInstancedStruct>& InFragments);


	UFUNCTION(BlueprintPure, Category = "Horizon|RPGDemo|Library")
	static bool IsChunkInstalled(int32 InChunkID, bool bIsPersistentDownloadDir);


	UFUNCTION(BlueprintCallable, Category = "HorizonPlugin|RPGDemo|Library", meta = (WorldContext = "InWorldContextObject"))
	static void SeamlessTravelToMap(UObject* InWorldContextObject, const TSoftObjectPtr<UWorld> InLevel, bool bInAbsolute = false);
	

};
