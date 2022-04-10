// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "HorizonRPGDemoAbilityEEC.generated.h"

/**
 * 
 */
UCLASS()
class HORIZONRPGDEMO_API UHorizonRPGDemoAbilityEEC : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()
public:
	UHorizonRPGDemoAbilityEEC();
	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& InExecutionParams, 
							FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};
