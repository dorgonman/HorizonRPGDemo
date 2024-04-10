// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BTService_HorizonAI_Base.generated.h"

/**
 * 
 */
UCLASS(Abstract)
class HORIZONAI_API UBTService_HorizonAI_Base : public UBTService
{
	GENERATED_BODY()
public:
	UBTService_HorizonAI_Base();

	virtual void InitializeFromAsset(UBehaviorTree& InAsset) override;
	virtual void SetOwner(AActor* InOwner) override;



protected:
	// Gets the description for our service
	virtual FString GetStaticServiceDescription() const override;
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
