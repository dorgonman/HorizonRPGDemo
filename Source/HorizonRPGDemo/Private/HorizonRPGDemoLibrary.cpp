// Fill out your copyright notice in the Description page of Project Settings.


#include "HorizonRPGDemoLibrary.h"
#include "Blueprint/DragDropOperation.h"
#include "Component/HorizonInventoryBaseManagerComponent.h"
#include "HorizonInventoryDragDropPayload.h"
#include "HorizonInventoryItemInstance.h"
#include "Type/HorizonGameItemDefinitionValidation.h"
#include "Serialization/HorizonRPGLogicalSnapshot.h"
#include "Widget/HorizonInventoryGridBasedPanelWidget.h"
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

bool UHorizonRPGDemoLibrary::HandleWarehouseSlotDrop(UDragDropOperation* InOperation,
	UHorizonInventoryBaseManagerComponent* InSourceInventory, int32 InSourceSlotID,
	UHorizonInventoryBaseManagerComponent* InTargetInventory, int32 InTargetSlotID)
{
	if (!IsValid(InSourceInventory))
	{
		return false;
	}

	const UWidget* DragVisual = IsValid(InOperation) ? InOperation->DefaultDragVisual.Get() : nullptr;
	auto* GridPanel = IsValid(DragVisual) ? Cast<UHorizonInventoryGridBasedPanelWidget>(DragVisual->GetOuter()) : nullptr;
	if (!IsValid(GridPanel))
	{
		return InSourceInventory->StackOrSwapItemInstanceWithTargetInventory(InSourceSlotID, InTargetInventory, InTargetSlotID);
	}

	const auto* Payload = Cast<UHorizonInventoryDragDropPayload>(InOperation->Payload);
	const bool bValidTarget = IsValid(InTargetInventory) && InTargetInventory != InSourceInventory &&
		InTargetInventory->GetInventoryItemSlotDatas().IsValidIndex(InTargetSlotID);
	const bool bValidSource = GridPanel->GetCachedLayoutInventoryManager() == InSourceInventory &&
		IsValid(Payload) && Payload->InventoryManager == InSourceInventory && Payload->InventorySlotID == InSourceSlotID &&
		IsValid(Payload->ItemInstance) && InSourceInventory->GetItemInstanceBySlotID(InSourceSlotID) == Payload->ItemInstance;
	FHorizonInventoryOperationResult Result;
	if (bValidSource && bValidTarget)
	{
		Result = InSourceInventory->SubmitStackOrSwapItemOperation(InSourceSlotID, InTargetInventory, InTargetSlotID);
	}
	else
	{
		Result.Operation = EHorizonInventoryOperationType::Move;
		Result.Status = EHorizonInventoryOperationStatus::Rejected;
		Result.Error = bValidTarget ? EHorizonInventoryOperationError::InvalidItem : EHorizonInventoryOperationError::InvalidRequest;
	}
	if (IsValid(GridPanel) && GridPanel->GetCachedLayoutInventoryManager() == InSourceInventory)
	{
		GridPanel->SetOperationFeedback(Result);
	}

	// Consume the routed drop even on refusal, so a parent handler cannot submit it again.
	return true;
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
