// Fill out your copyright notice in the Description page of Project Settings.


#include "HorizonRPGDemoAbilityEEC.h"
#include "HorizonRPGDemoPrivate.h"
#include "HorizonRPGDemoAttributeSet.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonRPGDemoAbilityEEC)

struct FHorizonRPGDemoDamageStatics
{
	DECLARE_ATTRIBUTE_CAPTUREDEF(Defense);
	DECLARE_ATTRIBUTE_CAPTUREDEF(IncomingPhysicalDamage);

	FHorizonRPGDemoDamageStatics()
	{
		// Snapshot happens at time of GESpec creation

		// We're not capturing anything from the Source in this example, but there could be like AttackPower attributes that you might want.

		// Capture optional Damage set on the damage GE as a CalculationModifier under the ExecutionCalculation
		DEFINE_ATTRIBUTE_CAPTUREDEF(UHorizonRPGDemoAttributeSet, IncomingPhysicalDamage, Source, true);

		// Capture the Target's Armor. Don't snapshot.
		DEFINE_ATTRIBUTE_CAPTUREDEF(UHorizonRPGDemoAttributeSet, Defense, Target, false);
	}
};
static const FHorizonRPGDemoDamageStatics& DamageStatics()
{
	static FHorizonRPGDemoDamageStatics damageStatics;
	return damageStatics;
}


UHorizonRPGDemoAbilityEEC::UHorizonRPGDemoAbilityEEC()
{
	RelevantAttributesToCapture.Add(DamageStatics().IncomingPhysicalDamageDef);
	RelevantAttributesToCapture.Add(DamageStatics().DefenseDef);
}


void UHorizonRPGDemoAbilityEEC::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& InExecutionParams,
																FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{

	const FGameplayEffectSpec& spec = InExecutionParams.GetOwningSpec();

	// Gather the tags from the source and target as that can affect which buffs should be used
	const FGameplayTagContainer* SourceTags = spec.CapturedSourceTags.GetAggregatedTags();
	const FGameplayTagContainer* TargetTags = spec.CapturedTargetTags.GetAggregatedTags();

	FAggregatorEvaluateParameters EvaluationParameters;
	EvaluationParameters.SourceTags = SourceTags;
	EvaluationParameters.TargetTags = TargetTags;

	float defense = 0.0f;
	InExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DamageStatics().DefenseDef, EvaluationParameters, defense);
	defense = FMath::Max<float>(defense, 0.0f);

	float damage = 0.0f;
	// Capture optional damage value set on the damage GE as a CalculationModifier under the ExecutionCalculation
	InExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DamageStatics().IncomingPhysicalDamageDef, EvaluationParameters, damage);


	if (damage > 0.f)
	{
		// Set the Target's damage meta attribute
		OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(DamageStatics().IncomingPhysicalDamageProperty, EGameplayModOp::Additive, damage));
	}
}

