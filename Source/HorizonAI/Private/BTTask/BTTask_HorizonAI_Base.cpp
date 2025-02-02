// Fill out your copyright notice in the Description page of Project Settings.


#include "BTTask/BTTask_HorizonAI_Base.h"
#include "HorizonAIPrivate.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(BTTask_HorizonAI_Base)

UBTTask_HorizonAI_Base::UBTTask_HorizonAI_Base()
{
	//INIT_TASK_NODE_NOTIFY_FLAGS();
	bShowPropertyDetails = true;

	// all blueprint based nodes must create instances
	bCreateNodeInstance = true;
	const UClass* pStopAtClass = ThisClass::StaticClass();
	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		BlueprintNodeHelpers::CollectPropertyData(this, pStopAtClass, PropertyData);
	}
}

void UBTTask_HorizonAI_Base::InitializeFromAsset(UBehaviorTree& InAsset)
{
	Super::InitializeFromAsset(InAsset);
	if (InAsset.BlackboardAsset)
	{
		// Resolve SelectedKeyType for all BBKey
		BlueprintNodeHelpers::ResolveBlackboardSelectors(*this, *ThisClass::StaticClass(), *InAsset.BlackboardAsset);
	}
}

void UBTTask_HorizonAI_Base::SetOwner(AActor* InOwner)
{
	Super::SetOwner(InOwner);
	ActorOwner = InOwner;
	AIOwner = Cast<AAIController>(InOwner);
	if (AIOwner)
	{
		OwnerPawn = AIOwner->GetPawn();
	}
	else
	{
		OwnerPawn = Cast<APawn>(InOwner);
	}
}

FString UBTTask_HorizonAI_Base::GetStaticDescription() const
{
	return FString::Printf(TEXT("%s: %s"), *UBehaviorTreeTypes::GetShortTypeName(this), *GetStaticTaskDescription());
}

FString UBTTask_HorizonAI_Base::GetStaticTaskDescription() const
{
	return TEXT("");
}

void UBTTask_HorizonAI_Base::DescribeRuntimeValues(const UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTDescriptionVerbosity::Type Verbosity, TArray<FString>& Values) const
{
	UBTTask_HorizonAI_Base* pCDO = Cast<UBTTask_HorizonAI_Base>(GetClass()->GetDefaultObject());
	if (pCDO && pCDO->PropertyData.Num())
	{
		BlueprintNodeHelpers::DescribeRuntimeValues(this, pCDO->PropertyData, Values);
	}
}
