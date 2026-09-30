#pragma once

#include "Commandlets/Commandlet.h"
#include "HorizonProvisionalDropGuardCommandlet.generated.h"

// Audits the shipped provisional-drop interaction boundary. Asset writes require
// an explicit apply switch and are limited to the lifecycle-guard allowlist.
UCLASS()
class UHorizonProvisionalDropGuardCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UHorizonProvisionalDropGuardCommandlet();
    virtual int32 Main(const FString& Params) override;
};
