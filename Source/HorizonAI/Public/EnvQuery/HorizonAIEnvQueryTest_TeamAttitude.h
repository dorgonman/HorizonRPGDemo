// Fill out your copyright notice in the Description page of Project Settings.

#pragma once
// Core
#include "CoreMinimal.h"

// AIModule
#include "EnvironmentQuery/EnvQueryTest.h"
#include "GenericTeamAgentInterface.h"

// HorizonAI
#include "HorizonAIEnvQueryTest_TeamAttitude.generated.h"

/**
 * 
 */
UCLASS()
class HORIZONAI_API UHorizonAIEnvQueryTest_TeamAttitude : public UEnvQueryTest
{
	GENERATED_BODY()
public:
	UHorizonAIEnvQueryTest_TeamAttitude();
protected:
	virtual void RunTest(FEnvQueryInstance& InQueryInstance) const override;
	virtual FText GetDescriptionTitle() const override;
	virtual FText GetDescriptionDetails() const override;
	bool SatisfiesTest(const AActor* InQueryOwner, const IGenericTeamAgentInterface* InItem) const;
public:
	UPROPERTY(EditAnywhere, Category = Test)
	TEnumAsByte<ETeamAttitude::Type> TeamAttitude = ETeamAttitude::Hostile;
	UPROPERTY(EditAnywhere, Category = Test)
	bool bRejectIncompatibleItems = false;

};
