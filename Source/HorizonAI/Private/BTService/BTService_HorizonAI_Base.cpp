// Fill out your copyright notice in the Description page of Project Settings.


#include "BTService/BTService_HorizonAI_Base.h"
#include "HorizonAIPrivate.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(BTService_HorizonAI_Base)

UBTService_HorizonAI_Base::UBTService_HorizonAI_Base()
{
	UClass* pStopAtClass = UBTService_HorizonAI_Base::StaticClass();
	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		BlueprintNodeHelpers::CollectPropertyData(this, pStopAtClass, PropertyData);
	}

	
	// SetOwner need NodeInstance 
	bCreateNodeInstance = true;
	bShowPropertyDetails = true;
}

void UBTService_HorizonAI_Base::InitializeFromAsset(UBehaviorTree& InAsset)
{
	Super::InitializeFromAsset(InAsset);
	if (InAsset.BlackboardAsset)
	{
		// Resolve SelectedKeyType for all BBKey
		BlueprintNodeHelpers::ResolveBlackboardSelectors(*this, *ThisClass::StaticClass(), *InAsset.BlackboardAsset);
	}
}

void UBTService_HorizonAI_Base::SetOwner(AActor* InOwner)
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

FString UBTService_HorizonAI_Base::GetStaticServiceDescription() const
{
	FString ReturnDesc
#if WITH_EDITORONLY_DATA
		= CustomDescription
#endif // WITH_EDITORONLY_DATA
		;

	auto pCDO = Cast<UBTService_HorizonAI_Base>(GetClass()->GetDefaultObject());
	if (pCDO)
	{
		if (bShowPropertyDetails)
		{
			UClass* pStopAtClass = ThisClass::StaticClass();
			FString propertyDesc = BlueprintNodeHelpers::CollectPropertyDescription(this, pStopAtClass, pCDO->PropertyData);
			if (propertyDesc.Len())
			{
				ReturnDesc += TEXT("\n");
				ReturnDesc += propertyDesc;
			}
		}
	}

	return ReturnDesc;
}

void UBTService_HorizonAI_Base::DescribeRuntimeValues(const UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTDescriptionVerbosity::Type Verbosity, TArray<FString>& Values) const
{
	UBTService_HorizonAI_Base* pCDO = Cast<UBTService_HorizonAI_Base>(GetClass()->GetDefaultObject());
	if (pCDO && pCDO->PropertyData.Num())
	{
		BlueprintNodeHelpers::DescribeRuntimeValues(this, pCDO->PropertyData, Values);
	}
}

