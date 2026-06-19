// Fill out your copyright notice in the Description page of Project Settings.


#include "HorizonRPGDemoLibrary.h"

// StructUtils
#include "StructUtils/InstancedStruct.h"

// CoreUObject
#include "Misc/PackageName.h"

// Engine
#include "Engine/Engine.h"
#include "Engine/World.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonRPGDemoLibrary)


bool UHorizonRPGDemoLibrary::GetItemFragment(const FInstancedStruct& InInstancedStruct, FHorizonRPGDemoGameItemTableRowFragment& OutFragment)
{
	bool bResult = false;
	const auto pFragment = InInstancedStruct.GetPtr<FHorizonRPGDemoGameItemTableRowFragment>();
	if(pFragment)
	{
		OutFragment = *pFragment;
		bResult = true;
	}
	return bResult;
}

float UHorizonRPGDemoLibrary::GetItemPrice(const FInstancedStruct& InInstancedStruct)
{
	float result = 0.0f;
	FHorizonRPGDemoGameItemTableRowFragment fragment;
	bool bSuccess = GetItemFragment(InInstancedStruct, fragment);
	if(bSuccess)
	{
		result = fragment.ItemPrice;
	}

	return result;
}

bool UHorizonRPGDemoLibrary::IsChunkInstalled(int32 InChunkID, bool bIsPersistentDownloadDir)
{

#if WITH_EDITOR
	return true;
#else
	bool bResult = false;
	FString platformName = FPlatformProperties::PlatformName();

	if (platformName == TEXT("WindowsNoEditor"))
	{
		platformName = TEXT("Windows");
	}
	FString pakFilePath;
	if(bIsPersistentDownloadDir)
	{
		pakFilePath = FString::Printf(TEXT("%s/PakCache/pakchunk%d-%s"),
			*FPaths::ProjectPersistentDownloadDir(), InChunkID, *platformName);
	}
	else
	{
		pakFilePath = FString::Printf(TEXT("%s/Paks/pakchunk%d-%s.pak"),
			*FPaths::ProjectContentDir(), InChunkID, *platformName);
	}
	bResult = FPlatformFileManager::Get().GetPlatformFile().FileExists(*pakFilePath);
	return bResult;
#endif
}

void UHorizonRPGDemoLibrary::SeamlessTravelToMap(UObject* InWorldContextObject,
				const TSoftObjectPtr<UWorld> InLevel, bool bInAbsolute /*= false*/)
{

	FString levelName = FPackageName::ObjectPathToPackageName(InLevel.ToString());
	levelName = UWorld::RemovePIEPrefix(levelName);
	auto pWorld = GEngine->GetWorldFromContextObject(InWorldContextObject, EGetWorldErrorMode::LogAndReturnNull);
	if (pWorld)
	{
		pWorld->SeamlessTravel(levelName, bInAbsolute);
	}
}
