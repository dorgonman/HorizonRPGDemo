#pragma once

#include "HorizonGameItemUseAction.h"
#include "HorizonRPGDemoHealthAdmissionAction.generated.h"

/** Potion admission belongs to the project, independently of core GAS execution. */
USTRUCT(BlueprintType)
struct HORIZONRPGDEMO_API FHorizonRPGDemoHealthAdmissionParameters : public FHorizonGameItemActionParameters
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health")
    bool bRequireLivingTarget = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health")
    bool bRequireMissingHealth = true;
};

/** Pure health admission step. It owns no gameplay output to retire. */
UCLASS()
class HORIZONRPGDEMO_API UHorizonRPGDemoHealthAdmissionAction : public UHorizonGameItemUseAction
{
    GENERATED_BODY()

public:
    virtual bool CollectContentDependencyPaths(TArray<FSoftObjectPath>& OutPaths) const override;
    virtual UScriptStruct* GetSupportedParametersType() const override;
    virtual bool ValidateAction(const FHorizonGameItemActionContext& Context, const FInstancedStruct& Parameters,
        FHorizonGameItemActionPlan& OutPlan, FString& OutReason) const override;
    virtual bool ExecuteAction(const FHorizonGameItemActionContext& Context, const FInstancedStruct& Parameters,
        FHorizonGameItemActiveEffectHandle& OutHandle, FInstancedStruct& OutState, FString& OutReason) const override;
    virtual bool CompensateAction(const FHorizonGameItemActionContext& Context, const FInstancedStruct& Parameters,
        FInstancedStruct& State, FString& OutReason) const override;
};
