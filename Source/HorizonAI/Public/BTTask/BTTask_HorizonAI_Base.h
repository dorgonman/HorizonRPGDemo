// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BTTask_HorizonAI_Base.generated.h"

/**
 * 
 */
UCLASS(Abstract)
class HORIZONAI_API UBTTask_HorizonAI_Base : public UBTTaskNode
{
	GENERATED_BODY()
public:
	UBTTask_HorizonAI_Base();

	virtual void InitializeFromAsset(UBehaviorTree& InAsset) override;
	virtual void SetOwner(AActor* InOwner) override;



protected:
	// Gets the description for our service
	virtual FString GetStaticDescription() const override;
	virtual FString GetStaticTaskDescription() const;
	virtual void DescribeRuntimeValues(const UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTDescriptionVerbosity::Type Verbosity, TArray<FString>& Values) const override;



protected:
	UPROPERTY(EditInstanceOnly, Category=Description)
	uint32 bShowPropertyDetails : 1;
#if WITH_EDITORONLY_DATA
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = Description)
	FString CustomDescription;
#endif // WITH_EDITORONLY_DATA
protected:
	/** Cached AIController owner of BehaviorTreeComponent. */
	UPROPERTY(Transient)
	TObjectPtr<AAIController> AIOwner = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<APawn> OwnerPawn = nullptr;

	/** Cached actor owner of BehaviorTreeComponent. */
	UPROPERTY(Transient)
	TObjectPtr<AActor> ActorOwner = nullptr;

	/** properties that should be copied */
	TArray<FProperty*> PropertyData;	


};
