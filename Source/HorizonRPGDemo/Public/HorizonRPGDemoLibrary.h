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

/**
 * 
 */
UCLASS()
class HORIZONRPGDEMO_API UHorizonRPGDemoLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintPure, Category = "Horizon|RPGDemo|Library")
	static bool GetItemFragment(const FInstancedStruct& InInstancedStruct, FHorizonRPGDemoGameItemTableRowFragment& OutFragment);



	UFUNCTION(BlueprintPure, Category = "Horizon|RPGDemo|Library")
	static float GetItemPrice(const TArray<FInstancedStruct>& InFragments);


	UFUNCTION(BlueprintPure, Category = "Horizon|RPGDemo|Library")
	static bool IsChunkInstalled(int32 InChunkID, bool bIsPersistentDownloadDir);


	UFUNCTION(BlueprintCallable, Category = "HorizonPlugin|RPGDemo|Library", meta = (WorldContext = "InWorldContextObject"))
	static void SeamlessTravelToMap(UObject* InWorldContextObject, const TSoftObjectPtr<UWorld> InLevel, bool bInAbsolute = false);
	

};
