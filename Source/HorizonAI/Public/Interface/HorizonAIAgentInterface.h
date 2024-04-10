// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "HorizonAIAgentInterface.generated.h"

// This class does not need to be modified.
UINTERFACE(MinimalAPI)
class UHorizonAIAgentInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * 
 */
class HORIZONAI_API IHorizonAIAgentInterface
{
	GENERATED_BODY()

	// Add interface functions to this class. This is the class that will be inherited to implement this interface.
public:
	UFUNCTION(BlueprintNativeEvent, Category = "HorizonPlugin|AI")
	bool CanBeTargeted(AActor* InSourceActor) const;
};
