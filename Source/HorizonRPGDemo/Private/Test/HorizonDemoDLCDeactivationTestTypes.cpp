#include "HorizonDemoDLCDeactivationTestTypes.h"

UHorizonDemoDLCDeactivationAbility::UHorizonDemoDLCDeactivationAbility()
{
    bAutoActivation = false;
    OptionalContent = FSoftObjectPath(TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01"));
}

UHorizonDemoDLCDeactivationEffect::UHorizonDemoDLCDeactivationEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Infinite;
    OptionalContent = FSoftObjectPath(TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01"));
}

UScriptStruct* UHorizonDemoDLCObservedAction::GetSupportedParametersType() const
{ return FHorizonDemoDLCActionParameters::StaticStruct(); }

bool UHorizonDemoDLCObservedAction::ValidateAction(const FHorizonGameItemActionContext& Context,
    const FInstancedStruct& Parameters, FHorizonGameItemActionPlan& Plan, FString& Reason) const
{
    const auto* Value = Parameters.GetPtr<FHorizonDemoDLCActionParameters>();
    if (!Value || !IsValid(Value->Witness)) { Reason = TEXT("Missing fixture witness"); return false; }
    Plan.Policy = EHorizonGameItemActionPolicy::Reversible;
    if (Value->Witness->Observe) Value->Witness->Observe(Context, false);
    return true;
}

bool UHorizonDemoDLCObservedAction::ExecuteAction(const FHorizonGameItemActionContext& Context,
    const FInstancedStruct& Parameters, FHorizonGameItemActiveEffectHandle&, FInstancedStruct& State, FString& Reason) const
{
    const auto* Value = Parameters.GetPtr<FHorizonDemoDLCActionParameters>();
    if (!Value || !IsValid(Value->Witness)) { Reason = TEXT("Missing fixture witness"); return false; }
    if (Value->bRejectExecution) { Reason = TEXT("Fixture-owned execution rejection"); return false; }
    if (Value->Witness->Observe) Value->Witness->Observe(Context, true);
    auto& Output = State.InitializeAs<FHorizonDemoDLCActionState>();
    Output.Witness = Value->Witness; Output.BeforeValue = Value->Witness->Value;
    Output.AfterValue = Output.BeforeValue + 1; Output.bApplied = true;
    Output.Witness->Value = Output.AfterValue;
    return true;
}

bool UHorizonDemoDLCObservedAction::CompensateAction(const FHorizonGameItemActionContext&,
    const FInstancedStruct&, FInstancedStruct& State, FString& Reason) const
{
    auto* Value = State.GetMutablePtr<FHorizonDemoDLCActionState>();
    if (!Value || !Value->bApplied) return true;
    if (!IsValid(Value->Witness) || Value->Witness->bRejectCompensation || Value->Witness->Value != Value->AfterValue)
    { Reason = TEXT("Fixture retains its owned output for recovery"); return false; }
    Value->Witness->Value = Value->BeforeValue; Value->bApplied = false;
    return true;
}
