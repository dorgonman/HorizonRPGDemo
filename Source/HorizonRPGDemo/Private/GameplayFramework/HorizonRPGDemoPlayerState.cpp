// Fill out your copyright notice in the Description page of Project Settings.


#include "GameplayFramework/HorizonRPGDemoPlayerState.h"
#include "HorizonRPGDemoPrivate.h"

void AHorizonRPGDemoPlayerState::SeamlessTravelTo(class APlayerState* NewPlayerState)
{
	Super::SeamlessTravelTo(NewPlayerState);
}

void AHorizonRPGDemoPlayerState::CopyProperties(APlayerState* PlayerState)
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
			FHorizonRPGBaseArchiveData archiveData;
			pInventoryTravelFrom->GetArchiveData(archiveData);
			pInventoryTravelTo->SetArchiveData(archiveData);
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
			FHorizonRPGBaseArchiveData archiveData;
			pInventoryTravelFrom->GetArchiveData(archiveData);
			pInventoryTravelTo->SetArchiveData(archiveData);
		}
	}

	{
		auto pEquipmentTravelFrom =
			UHorizonEquipItemLibrary::GetEquipItemManager(this);
		auto pEquipmentTravelTo =
			UHorizonEquipItemLibrary::GetEquipItemManager(PlayerState);
		if (pEquipmentTravelFrom && pEquipmentTravelTo)
		{
			FHorizonRPGBaseArchiveData archiveData;
			pEquipmentTravelFrom->GetArchiveData(archiveData);
			pEquipmentTravelTo->SetArchiveData(archiveData);
		}
	}
}
