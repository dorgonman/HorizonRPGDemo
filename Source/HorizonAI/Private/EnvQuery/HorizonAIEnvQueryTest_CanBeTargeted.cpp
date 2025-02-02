// Fill out your copyright notice in the Description page of Project Settings.


#include "EnvQuery/HorizonAIEnvQueryTest_CanBeTargeted.h"
#include "HorizonAIPrivate.h"
#include "Interface/HorizonAIAgentInterface.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonAIEnvQueryTest_CanBeTargeted)



UHorizonAIEnvQueryTest_CanBeTargeted::UHorizonAIEnvQueryTest_CanBeTargeted()
{
	ValidItemType = UEnvQueryItemType_ActorBase::StaticClass();
	Cost = EEnvTestCost::Low;
	SetWorkOnFloatValues(false);
}


bool UHorizonAIEnvQueryTest_CanBeTargeted::SatisfiesTest(
				AActor* InQueryOwner,
				AActor* InItem) const
{
	bool bResult = false;
	if (InItem && InItem->GetClass()->ImplementsInterface(UHorizonAIAgentInterface::StaticClass()))
	{
		bResult = IHorizonAIAgentInterface::Execute_CanBeTargeted(InItem, InQueryOwner);
	}
	return bResult;
}

void UHorizonAIEnvQueryTest_CanBeTargeted::RunTest(FEnvQueryInstance& InQueryInstance) const
{
	AActor* pQueryOwner = Cast<AActor>(InQueryInstance.Owner.Get());
	if (!pQueryOwner)
	{
		return;
	}

	BoolValue.BindData(pQueryOwner, InQueryInstance.QueryID);
	bool bWantsValid = BoolValue.GetValue();

	const EEnvItemStatus::Type incompatibleStatus = bRejectIncompatibleItems ? EEnvItemStatus::Failed : EEnvItemStatus::Passed;

	for (FEnvQueryInstance::ItemIterator it(this, InQueryInstance); it; ++it)
	{
		AActor* pItemActor = GetItemActor(InQueryInstance, it.GetIndex());
		if (auto pAgentInterface = Cast<const IHorizonAIAgentInterface>(pItemActor))
		{
			bool bSatisfiesTest = SatisfiesTest(pQueryOwner, pItemActor);

			it.SetScore(TestPurpose, FilterType, bSatisfiesTest, bWantsValid);
		}
		else
		{
			it.ForceItemState(incompatibleStatus);
		}
	}
}

FText UHorizonAIEnvQueryTest_CanBeTargeted::GetDescriptionTitle() const
{
	return FText::FromString(FString::Printf(TEXT("%s"),
		BoolValue.GetValue() ? TEXT("CanBeTarget") : TEXT("CanNotBeTarget")));
}

FText UHorizonAIEnvQueryTest_CanBeTargeted::GetDescriptionDetails() const
{
	return DescribeBoolTestParams(TEXT(""));
}

