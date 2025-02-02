// Fill out your copyright notice in the Description page of Project Settings.


#include "BTDecorator/BTDecorator_HorizonAI_Base.h"
#include "HorizonAIPrivate.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(BTDecorator_HorizonAI_Base)

UBTDecorator_HorizonAI_Base::UBTDecorator_HorizonAI_Base()
{
	//INIT_DECORATOR_NODE_NOTIFY_FLAGS();
	bShowPropertyDetails = true;

	// all blueprint based nodes must create instances
	bCreateNodeInstance = true;
	const UClass* pStopAtClass = ThisClass::StaticClass();
	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		BlueprintNodeHelpers::CollectPropertyData(this, pStopAtClass, PropertyData);
	}
}

void UBTDecorator_HorizonAI_Base::InitializeFromAsset(UBehaviorTree& InAsset)
{
	Super::InitializeFromAsset(InAsset);
	if (InAsset.BlackboardAsset)
	{
		// Resolve SelectedKeyType for all BBKey
		BlueprintNodeHelpers::ResolveBlackboardSelectors(*this, *ThisClass::StaticClass(), *InAsset.BlackboardAsset);
	}
}

void UBTDecorator_HorizonAI_Base::SetOwner(AActor* InOwner)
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

FString UBTDecorator_HorizonAI_Base::GetStaticDescription() const
{
	return FString::Printf(TEXT("%s: %s"), *UBehaviorTreeTypes::GetShortTypeName(this), *GetStaticDecoratorDescription());
}

FString UBTDecorator_HorizonAI_Base::GetStaticDecoratorDescription() const
{
	return TEXT("");
}

void UBTDecorator_HorizonAI_Base::DescribeRuntimeValues(const UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTDescriptionVerbosity::Type Verbosity, TArray<FString>& Values) const
{
	UBTDecorator_HorizonAI_Base* pCDO = Cast<UBTDecorator_HorizonAI_Base>(GetClass()->GetDefaultObject());
	if (pCDO && pCDO->PropertyData.Num())
	{
		BlueprintNodeHelpers::DescribeRuntimeValues(this, pCDO->PropertyData, Values);
	}
}
