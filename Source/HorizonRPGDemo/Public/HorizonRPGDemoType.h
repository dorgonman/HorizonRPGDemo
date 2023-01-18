#pragma once

#include "DataTable/HorizonGameItemTableRow.h"
#include "DataTable/HorizonGameItemTableRowFragment.h"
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
	};
};