#pragma once

#include "Commandlets/Commandlet.h"
#include "HorizonWeightDemoAssetsCommandlet.generated.h"

// Audits the five saved Weight Demo packages. Explicit -Apply creates only absent packages.
UCLASS()
class UHorizonWeightDemoAssetsCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UHorizonWeightDemoAssetsCommandlet();
    virtual int32 Main(const FString& Params) override;
};
