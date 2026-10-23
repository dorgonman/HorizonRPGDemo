// Fill out your copyright notice in the Description page of Project Settings.


#include "HorizonRPGDemoLibrary.h"
#include "Type/HorizonGameItemDefinitionValidation.h"
#include "Serialization/HorizonRPGLogicalSnapshot.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/StrongObjectPtr.h"

// StructUtils
#include "StructUtils/InstancedStruct.h"

// CoreUObject
#include "Misc/PackageName.h"

// Engine
#include "Engine/Engine.h"
#include "Engine/World.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonRPGDemoLibrary)

bool UHorizonRPGDemoLibrary::SaveLogicalSnapshotAfterRestore(FHorizonRPGSnapshotRestorePreparation& Restore,
	const UHorizonInventoryBaseManagerComponent* Slot, const UHorizonInventoryBaseManagerComponent* Grid,
	const UHorizonEquipItemManagerComponent* Equipment, const FString& SlotName, int32 UserIndex)
{
	if (!Restore.IsCommittedForLayouts(Slot, Grid, Equipment)) return false;
	TStrongObjectPtr<UHorizonRPGLogicalSaveGame> Save(NewObject<UHorizonRPGLogicalSaveGame>());
	return FHorizonRPGLogicalSnapshotService::CaptureSaveGameForLayouts(Slot, Grid, Equipment, *Save.Get())
		&& Restore.IsCommittedForLayouts(Slot, Grid, Equipment)
		&& UGameplayStatics::SaveGameToSlot(Save.Get(), SlotName, UserIndex);
}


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

float UHorizonRPGDemoLibrary::GetItemPrice(const TArray<FInstancedStruct>& InFragments)
{
	FHorizonGameItemTableRow Row;
	Row.CustomDataFragments = InFragments;
	if (!FHorizonGameItemDefinitionValidation::ValidateRow(Row)) return 0.0f;
	const FHorizonRPGDemoGameItemTableRowFragment* Selected = nullptr;
	for (const FInstancedStruct& Fragment : InFragments)
	{
		if (const auto* Candidate = Fragment.GetPtr<FHorizonRPGDemoGameItemTableRowFragment>())
		{
			if (Selected) return 0.0f;
			Selected = Candidate;
		}
	}
	return Selected ? Selected->ItemPrice : 0.0f;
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
