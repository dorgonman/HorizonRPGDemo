// Fill out your copyright notice in the Description page of Project Settings.


#include "HorizonRPGDemoAssetManager.h"

#if WITH_EDITOR
// DeveloperToolSettings
#include "Settings/ProjectPackagingSettings.h"
#endif // WITH_EDITOR

// Core
#include "Misc/App.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonRPGDemoAssetManager)

#if WITH_EDITOR
bool UHorizonRPGDemoAssetManager::GetPackageChunkIds(FName InPackageName,
	const class ITargetPlatform* InTargetPlatform, TArrayView<const int32> InExistingChunkList, 
	TArray<int32>& OutChunkList, TArray<int32>* OutOverrideChunkList /*= nullptr*/) const
{
	bool bResult = Super::GetPackageChunkIds(InPackageName, InTargetPlatform, InExistingChunkList, OutChunkList, OutOverrideChunkList);
	// /HorizonRPGDemoDLC01/HorizonRPGDemoDLC01.HorizonRPGDemoDLC01

	FString gameMinimalFolder =
		FString::Printf(TEXT("/Game/_%sMinimal/"), FApp::GetProjectName());
	FString gameFolder = 
		FString::Printf(TEXT("/Game/_%s/"), FApp::GetProjectName());

	if (InPackageName.ToString().StartsWith(gameMinimalFolder, ESearchCase::CaseSensitive))
	{
		if (!OutChunkList.Contains(0))
		{
			ensureMsgf(false, TEXT("%s should always be in chunk 0"), *InPackageName.ToString());
		}
	}
	else if (InPackageName.ToString().StartsWith(gameFolder, ESearchCase::CaseSensitive))
	{
		if (OutChunkList.Contains(0))
		{
			UE_LOG(LogTemp, Warning, TEXT("%s should not be in chunk 0"), *InPackageName.ToString());
		}
	}
	else if (InPackageName.ToString().StartsWith(TEXT("/HorizonRPGDemoDLC01/"), ESearchCase::CaseSensitive))
	{
		if (OutChunkList.Contains(0))
		{
			UE_LOG(LogTemp, Warning, TEXT("%s should not be in chunk 0"), *InPackageName.ToString());
		}
	}

	// bForceOneChunkPerFile not works for ShaderCodeLibrary, 
	// so we need to sort the chunk list and set the num to 1 as workaround
	if (GetDefault<UProjectPackagingSettings>()->bForceOneChunkPerFile)
	{
		OutChunkList.Sort([](auto& left, auto& right)
			{
				return left < right;
			});
		OutChunkList.SetNum(1);
	}
	return bResult;
}

#endif // WITH_EDITOR

