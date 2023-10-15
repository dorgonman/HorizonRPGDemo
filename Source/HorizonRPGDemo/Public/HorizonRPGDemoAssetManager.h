// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetManager.h"
#include "HorizonRPGDemoAssetManager.generated.h"

/**
 * 
 */
UCLASS()
class HORIZONRPGDEMO_API UHorizonRPGDemoAssetManager : public UAssetManager
{
	GENERATED_BODY()
#if WITH_EDITOR
public:
	virtual bool GetPackageChunkIds(FName InPackageName,
		const class ITargetPlatform* InTargetPlatform,
		TArrayView<const int32> InExistingChunkList,
		TArray<int32>& OutChunkList, TArray<int32>* OutOverrideChunkList = nullptr) const;
#endif // WITH_EDITOR
};
