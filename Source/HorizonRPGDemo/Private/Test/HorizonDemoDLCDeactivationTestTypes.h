#pragma once

#include "HorizonAbility.h"
#include "GameplayEffect.h"
#include "Type/HorizonGameItemIntrinsicFragment.h"
#include "HorizonGameItemUseAction.h"
#include "HorizonDemoDLCDeactivationTestTypes.generated.h"

USTRUCT()
struct FHorizonDemoDLCDeactivationFragment : public FHorizonGameItemIntrinsicFragment
{
    GENERATED_BODY()
    UPROPERTY() FSoftObjectPath OptionalContent;
};

/** Real GAS witnesses whose reflected payload depends on the original optional content. */
UCLASS()
class UHorizonDemoDLCDeactivationAbility : public UHorizonAbility
{
    GENERATED_BODY()
public:
    UHorizonDemoDLCDeactivationAbility();
    UPROPERTY() FSoftObjectPath OptionalContent;
};

UCLASS()
class UHorizonDemoDLCDeactivationEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UHorizonDemoDLCDeactivationEffect();
    UPROPERTY() FSoftObjectPath OptionalContent;
};

UCLASS()
class UHorizonDemoDLCDeactivationForeignAbility : public UHorizonAbility
{
    GENERATED_BODY()
};

/** Fixture-owned action output; callbacks observe public operations synchronously. */
UCLASS()
class UHorizonDemoDLCActionWitness : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY() int32 Value = 0;
    bool bRejectCompensation = false;
    TFunction<void(const FHorizonGameItemActionContext&, bool)> Observe;
};

USTRUCT()
struct FHorizonDemoDLCActionParameters : public FHorizonGameItemActionParameters
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UHorizonDemoDLCActionWitness> Witness = nullptr;
    UPROPERTY() bool bRejectExecution = false;
};

USTRUCT()
struct FHorizonDemoDLCActionState
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UHorizonDemoDLCActionWitness> Witness = nullptr;
    UPROPERTY() int32 BeforeValue = 0;
    UPROPERTY() int32 AfterValue = 0;
    UPROPERTY() bool bApplied = false;
};

UCLASS()
class UHorizonDemoDLCObservedAction : public UHorizonGameItemUseAction
{
    GENERATED_BODY()
public:
    virtual UScriptStruct* GetSupportedParametersType() const override;
    virtual bool ValidateAction(const FHorizonGameItemActionContext&, const FInstancedStruct&,
        FHorizonGameItemActionPlan&, FString&) const override;
    virtual bool ExecuteAction(const FHorizonGameItemActionContext&, const FInstancedStruct&,
        FHorizonGameItemActiveEffectHandle&, FInstancedStruct&, FString&) const override;
    virtual bool CompensateAction(const FHorizonGameItemActionContext&, const FInstancedStruct&,
        FInstancedStruct&, FString&) const override;
};
