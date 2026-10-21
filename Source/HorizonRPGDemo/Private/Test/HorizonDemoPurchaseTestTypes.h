#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "HorizonDemoPurchaseTestTypes.generated.h"

/** Receives the saved PlayerState's real currency notification during purchase tests. */
UCLASS()
class UHorizonDemoPurchaseCurrencyObserver : public UObject
{
    GENERATED_BODY()

public:
    TArray<int32> ObservedBalances;
    TArray<FName> EventOrder;

    UFUNCTION()
    void OnCurrencyChanged(int32 InAmount)
    {
        ObservedBalances.Add(InAmount);
        EventOrder.Add(TEXT("CurrencyChanged"));
    }
};
