#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Type/HorizonRPGContentDeactivation.h"
#include "HorizonDemoDLCSessionLibrary.generated.h"

class AHorizonRPGDemoGameModeBase;

UENUM(BlueprintType)
enum class EHorizonDemoDLCSessionProfile : uint8 { BaseOnly, Dlc01Required, Invalid };

/** The bounded Demo session gate. Definition/lifecycle ownership remains in the existing services. */
UCLASS()
class HORIZONRPGDEMO_API UHorizonDemoDLCSessionLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    static EHorizonDemoDLCSessionProfile ParseServerProfile(const FString& Options);
    static FString CheckAdmission(const AHorizonRPGDemoGameModeBase& AuthorityOwner,
        EHorizonDemoDLCSessionProfile Profile, const FString& ClientOptions);
    static bool BuildConnectionURL(UObject* WorldContext, const FString& Address, FString& URL, FString& Detail);

    UFUNCTION(BlueprintCallable, Category = "HorizonDemo|DLC", meta = (WorldContext = "WorldContext"))
    static bool IsOriginalDLCReady(UObject* WorldContext, FString& Detail);

    /** Sends a compatibility declaration, including false, through normal ClientTravel. */
    UFUNCTION(BlueprintCallable, Category = "HorizonDemo|DLC", meta = (WorldContext = "WorldContext"))
    static bool ConnectDLCSession(UObject* WorldContext, const FString& Address, FString& Detail);

    UFUNCTION(BlueprintCallable, Category = "HorizonDemo|DLC", meta = (WorldContext = "WorldContext"))
    static bool RequestDLCActivation(UObject* WorldContext, FString& Detail);

    // Existing result is plain C++; native/console callers do not introduce a Core reflection change.
    static FHorizonRPGContentDeactivationResult RequestDLCDeactivation(UObject* WorldContext);
    static FHorizonRPGContentDeactivationResult GetDLCDeactivationResult(const FGuid& RequestId);
    static bool ReleaseDLCDeactivationResult(const FGuid& RequestId);
};
