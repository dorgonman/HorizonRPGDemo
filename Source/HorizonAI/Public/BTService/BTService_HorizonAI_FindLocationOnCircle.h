// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

// AIModule

#include "BehaviorTree/BehaviorTreeTypes.h"

// HorizonAI
#include "BTService_HorizonAI_Base.h"
#include "BTService_HorizonAI_FindLocationOnCircle.generated.h"

// Engine
class AActor;

// AIModule
class AAIController;

/**
 * This class is intend to find a location on a circle around the target.
 */
UCLASS()
class HORIZONAI_API UBTService_HorizonAI_FindLocationOnCircle : public UBTService_HorizonAI_Base
{
	GENERATED_BODY()

public:
	UBTService_HorizonAI_FindLocationOnCircle();





	virtual void TickNode(UBehaviorTreeComponent& InOwnerComp, uint8* InNodeMemory, float InDeltaSeconds) override;
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BBKey")
	FBlackboardKeySelector BBKey_OutLocation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BBKey")
	FBlackboardKeySelector BBKey_RelativeToTarget;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behavior")
	FVector2D RandomTargetAngleDegreeRange = FVector2D(30.0f, 60.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behavior")
	FVector2D RandomTargetRadiusRange = FVector2D(300.0f, 600.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Behavior")
	bool bRandomDirection = true;	





};
