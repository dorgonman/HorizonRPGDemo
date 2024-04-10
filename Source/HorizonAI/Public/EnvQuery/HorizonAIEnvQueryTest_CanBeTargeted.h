// Fill out your copyright notice in the Description page of Project Settings.

#pragma once
// Core
#include "CoreMinimal.h"

// AIModule
#include "EnvironmentQuery/EnvQueryTest.h"
#include "GenericTeamAgentInterface.h"

// HorizonAI
#include "HorizonAIEnvQueryTest_CanBeTargeted.generated.h"


class IHorizonAIAgentInterface;
/**
 * 
 */
UCLASS()
class HORIZONAI_API UHorizonAIEnvQueryTest_CanBeTargeted : public UEnvQueryTest
{
	GENERATED_BODY()
public:
	UHorizonAIEnvQueryTest_CanBeTargeted();
protected:
	virtual void RunTest(FEnvQueryInstance& InQueryInstance) const override;
	virtual FText GetDescriptionTitle() const override;
	virtual FText GetDescriptionDetails() const override;
	bool SatisfiesTest(AActor* InQueryOwner, AActor* InItem) const;
public:
	UPROPERTY(EditAnywhere, Category = Test)
	bool bRejectIncompatibleItems = false;

};
