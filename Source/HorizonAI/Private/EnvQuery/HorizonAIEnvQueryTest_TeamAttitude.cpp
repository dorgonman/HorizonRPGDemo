// Fill out your copyright notice in the Description page of Project Settings.


#include "EnvQuery/HorizonAIEnvQueryTest_TeamAttitude.h"
#include "HorizonAIPrivate.h"


#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonAIEnvQueryTest_TeamAttitude)


UHorizonAIEnvQueryTest_TeamAttitude::UHorizonAIEnvQueryTest_TeamAttitude()
{
	ValidItemType = UEnvQueryItemType_ActorBase::StaticClass();
	Cost = EEnvTestCost::Low;
	SetWorkOnFloatValues(false);
}


bool UHorizonAIEnvQueryTest_TeamAttitude::SatisfiesTest(
				const AActor* InQueryOwner,
				const IGenericTeamAgentInterface* InItem) const
{
	bool bResult = false;
	if (InQueryOwner && InItem)
	{
		bResult = (InItem->GetTeamAttitudeTowards(*InQueryOwner) == TeamAttitude);
	}
	return bResult;
}

void UHorizonAIEnvQueryTest_TeamAttitude::RunTest(FEnvQueryInstance& InQueryInstance) const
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
		if (auto pAgentInterface = Cast<const IGenericTeamAgentInterface>(pItemActor))
		{
			bool bSatisfiesTest = SatisfiesTest(pQueryOwner, pAgentInterface);

			it.SetScore(TestPurpose, FilterType, bSatisfiesTest, bWantsValid);
		}
		else
		{
			it.ForceItemState(incompatibleStatus);
		}
	}
}

FText UHorizonAIEnvQueryTest_TeamAttitude::GetDescriptionTitle() const
{
	return FText::FromString(FString::Printf(TEXT("TeamAttitude: %s %s"),
		BoolValue.GetValue() ? TEXT("") : TEXT("Not"), *UHorizonRPGBaseLibrary::GetEnumValueAsString(TeamAttitude)));
}

FText UHorizonAIEnvQueryTest_TeamAttitude::GetDescriptionDetails() const
{
	return DescribeBoolTestParams(TEXT(""));
}

