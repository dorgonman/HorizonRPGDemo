#pragma once

#include "Type/HorizonGameItemIntrinsicFragment.h"
#include "DlcSnapshotIntrinsic.generated.h"

/** Actual optional native state; consumers do not link this module or include this header. */
USTRUCT()
struct HORIZONDLCSNAPSHOTFIXTURE_API FDlcSnapshotIntrinsic : public FHorizonGameItemIntrinsicFragment
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 Durability = 37;

    UPROPERTY(SaveGame)
    double Calibration = 1.25;
};
