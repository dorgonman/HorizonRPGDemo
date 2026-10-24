// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HorizonRPGGameModeBase.h"
#include "HorizonDemoDLCSessionLibrary.h"
#include "HorizonRPGDemoGameModeBase.generated.h"

/**
 * 
 */
UCLASS()
class HORIZONRPGDEMO_API AHorizonRPGDemoGameModeBase : public AHorizonRPGGameModeBase
{
	GENERATED_BODY()
public:
#if WITH_DEV_AUTOMATION_TESTS
    DECLARE_MULTICAST_DELEGATE_ThreeParams(FDLCAdmissionObserved, AHorizonRPGDemoGameModeBase&, bool, const FString&);
    static FDLCAdmissionObserved OnDLCAdmissionObserved;
#endif
    void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId,
        FString& ErrorMessage) override;
    EHorizonDemoDLCSessionProfile GetDLCSessionProfile() const { return DLCSessionProfile; }
private:
    // Fixed per-world policy. Required-profile server travel must propagate its map option.
    EHorizonDemoDLCSessionProfile DLCSessionProfile = EHorizonDemoDLCSessionProfile::Invalid;
};
