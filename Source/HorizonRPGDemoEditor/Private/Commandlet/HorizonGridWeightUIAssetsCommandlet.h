#pragma once

#include "Commandlets/Commandlet.h"
#include "HorizonGridWeightUIAssetsCommandlet.generated.h"

// Read-only audit by default. -Apply requires the exact panel's -ExpectedFileBlake3 fingerprint.
UCLASS()
class UHorizonGridWeightUIAssetsCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UHorizonGridWeightUIAssetsCommandlet();
    virtual int32 Main(const FString& Params) override;
};
