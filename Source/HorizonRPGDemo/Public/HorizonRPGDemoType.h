#pragma once

// HorizonGameItem
#include "DataTable/HorizonGameItemTableRow.h"
#include "DataTable/HorizonGameItemTableRowFragment.h"

// HorizonInventory
#include "DataTable/HorizonInventoryTableRowFragment.h"

// HorizonRPG
#include "HorizonRPGDemoType.generated.h"


USTRUCT()
struct HORIZONRPGDEMO_API FHorizonRPGDemoGameItemTableRowFragment : public FHorizonGameItemTableRowFragment
{
	GENERATED_BODY()


public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data")
	float ItemPrice = 1.f;

};


USTRUCT()
struct FHorizonRPGDemoGameItemTableRow : public FHorizonGameItemTableRow
{
	GENERATED_BODY()
public:
	FHorizonRPGDemoGameItemTableRow()
	{
		CustomDataFragment.InitializeAs(FHorizonRPGDemoGameItemTableRowFragment::StaticStruct());


		InventoryDataFragments.Add(
			FInstancedStruct(FHorizonInventoryItemTableRowFragment_SlotBased::StaticStruct()));
		InventoryDataFragments.Add(
			FInstancedStruct(FHorizonInventoryItemTableRowFragment_GridBased::StaticStruct()));
		InventoryDataFragments.Add(
			FInstancedStruct(FHorizonInventoryItemTableRowFragment_WeightBased::StaticStruct()));
	};
};