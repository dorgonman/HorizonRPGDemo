// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "HorizonRPGDemoAbilityEffectExecCal.generated.h"

/**
 * 
 */
UCLASS()
class HORIZONRPGDEMO_API UHorizonRPGDemoAbilityEffectExecCal : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()
public:
	UHorizonRPGDemoAbilityEffectExecCal();
	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& InExecutionParams, 
							FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};
