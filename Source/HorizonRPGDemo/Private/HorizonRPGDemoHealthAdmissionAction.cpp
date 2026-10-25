#include "HorizonRPGDemoHealthAdmissionAction.h"

#include "GameFramework/HorizonRPGDemoCharacter.h"
#include "HorizonRPGDemoAttributeSet.h"

bool UHorizonRPGDemoHealthAdmissionAction::CollectContentDependencyPaths(TArray<FSoftObjectPath>& OutPaths) const
{
    // Do not grant this reviewed declaration to a future subclass with different executable behavior.
    if (GetClass() != StaticClass()) return false;
    // Audited native-only predicate: casts DemoCharacter, reads DemoAttributeSet/ASC and bool parameters.
    // It never loads/uses content assets or accesses a target class's default object.
    OutPaths.Reset();
    return true;
}

UScriptStruct* UHorizonRPGDemoHealthAdmissionAction::GetSupportedParametersType() const
{
    return FHorizonRPGDemoHealthAdmissionParameters::StaticStruct();
}

bool UHorizonRPGDemoHealthAdmissionAction::ValidateAction(
    const FHorizonGameItemActionContext& Context, const FInstancedStruct& Parameters,
    FHorizonGameItemActionPlan& OutPlan, FString& OutReason) const
{
    if (Parameters.GetScriptStruct() != GetSupportedParametersType())
    {
        OutReason = TEXT("Healing potion requires Demo health admission parameters");
        return false;
    }
    const auto* Configuration = Parameters.GetPtr<FHorizonRPGDemoHealthAdmissionParameters>();
    const auto* Target = Cast<AHorizonRPGDemoCharacter>(Context.ItemTarget.GetObject());
    const UHorizonRPGDemoAttributeSet* Attributes = Target ? Target->GetRPGDemoAttributeSet() : nullptr;
    if (!Configuration || !Attributes || !Target->GetAbilitySystemComponent())
    {
        OutReason = TEXT("Healing potion requires a Demo character with initialized health attributes");
        return false;
    }
    const float Health = Attributes->GetHealth();
    const float MaxHealth = Attributes->GetMaxHealth();
    if (!FMath::IsFinite(Health) || !FMath::IsFinite(MaxHealth) || MaxHealth <= 0.0f)
    {
        OutReason = TEXT("Healing potion target has invalid health capacity");
        return false;
    }
    if (Configuration->bRequireLivingTarget && (!Attributes->IsAlive() || Health <= 0.0f))
    {
        OutReason = TEXT("Healing potion cannot revive a dead target");
        return false;
    }
    if (Configuration->bRequireMissingHealth && Health >= MaxHealth)
    {
        OutReason = TEXT("Healing potion target is already at full health");
        return false;
    }
    OutPlan.Policy = EHorizonGameItemActionPolicy::Reversible;
    OutPlan.bChangesAdmissionState = false;
    OutPlan.bRequiresInitialState = true;
    return true;
}

bool UHorizonRPGDemoHealthAdmissionAction::ExecuteAction(
    const FHorizonGameItemActionContext& Context, const FInstancedStruct& Parameters,
    FHorizonGameItemActiveEffectHandle& OutHandle, FInstancedStruct& OutState, FString& OutReason) const
{
    FHorizonGameItemActionPlan Plan;
    OutState.Reset();
    // Recheck mutable health immediately before the final healing step. This
    // action never grants abilities, applies effects, or consumes the source.
    return ValidateAction(Context, Parameters, Plan, OutReason);
}

bool UHorizonRPGDemoHealthAdmissionAction::CompensateAction(
    const FHorizonGameItemActionContext& Context, const FInstancedStruct& Parameters,
    FInstancedStruct& State, FString& OutReason) const
{
    if (State.IsValid())
    {
        OutReason = TEXT("Pure health admission unexpectedly retained an owned output");
        return false;
    }
    return true;
}
