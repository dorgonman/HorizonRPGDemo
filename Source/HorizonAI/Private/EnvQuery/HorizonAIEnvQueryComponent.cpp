// Fill out your copyright notice in the Description page of Project Settings.


#include "EnvQuery/HorizonAIEnvQueryComponent.h"
#include "HorizonAIPrivate.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonAIEnvQueryComponent)

// Sets default values for this component's properties
UHorizonAIEnvQueryComponent::UHorizonAIEnvQueryComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}


// Called when the game starts
void UHorizonAIEnvQueryComponent::BeginPlay()
{
	Super::BeginPlay();
	if (bAutoRunEQSQuery)
	{
		RunEQSQuery();
	}
}



void UHorizonAIEnvQueryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UHorizonAIEnvQueryComponent, QueryResultActors, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UHorizonAIEnvQueryComponent, QueryResultLocations, COND_OwnerOnly);
}

void UHorizonAIEnvQueryComponent::RunEQSQuery()
{
	bool bStartEQSQuery = false;
	if (!bIsEQSQueryRunning && QueryTemplate)
	{
		auto pWorld = GetWorld();
		UAISystemBase* pAISystem = pWorld ? pWorld->GetAISystem() : nullptr;
		if (pWorld && !pAISystem)
		{
			pAISystem = pWorld->CreateAISystem();
		}
		if (pAISystem)
		{
			if (GetOwnerRole() < ROLE_Authority)
			{
				if (bRunEQSQueryOnServer)
				{
					ServerRunEQSQuery();
				}
				if (bRunEQSQueryOnClient)
				{
					bStartEQSQuery = true;
				}
			}
			else if (GetOwnerRole() == ROLE_Authority)
			{
				bStartEQSQuery = true;
			}
		}
		else
		{

			if (bRunEQSQueryOnClient)
			{
				UE_HORIZONAI_WARNING("Please add following setting to DefaultEngine.int to RunEQS on Client:");
				UE_HORIZONAI_WARNING("[/Script/AIModule.AISystemBase] bInstantiateAISystemOnClient = True");
			}

		}
	}

	if (bStartEQSQuery)
	{
		if (!QueryInstanceWrapper)
		{
			QueryInstanceWrapper = UEnvQueryManager::RunEQSQuery(GetOwner(), QueryTemplate, GetOwner(), RunMode, WrapperClass);
			if (ensure(QueryInstanceWrapper))
			{
				bIsEQSQueryRunning = true;
				QueryInstanceWrapper->GetOnQueryFinishedEvent().AddDynamic(this,
					&ThisClass::OnRunEQSQueryFinish);
			}

		}
		else
		{

			UObject* pQuerier = GetOwner();
			AController* Controller = Cast<AController>(pQuerier);
			if (Controller && Controller->GetPawn())
			{
				pQuerier = Controller->GetPawn();
			}
			ensureMsgf(pQuerier, TEXT("pQuerier should be Controller or Pawn"));
			FEnvQueryRequest QueryRequest(QueryTemplate, pQuerier);
			QueryInstanceWrapper->RunQuery(RunMode, QueryRequest);
			bIsEQSQueryRunning = true;

		}
	}

}


void UHorizonAIEnvQueryComponent::ServerRunEQSQuery_Implementation()
{
	RunEQSQuery();
}

bool UHorizonAIEnvQueryComponent::ServerRunEQSQuery_Validate()
{
	return true;
}

const FEnvQueryResult* UHorizonAIEnvQueryComponent::GetQueryResult() const
{
	if (QueryInstanceWrapper)
	{
		return QueryInstanceWrapper->GetQueryResult();
	}
	return nullptr;
}

AActor* UHorizonAIEnvQueryComponent::GetQueryResultItemAsActor(int32 InIndex) const
{
	AActor* pResult = nullptr;

	if (InIndex < QueryResultActors.Num())
	{
		pResult = QueryResultActors[InIndex];
	}

	return pResult;
}



FVector UHorizonAIEnvQueryComponent::GetQueryResultItemAsLocation(int32 InIndex /*= 0*/, bool& bOutIsValid) const
{
	FVector result = FVector::ZeroVector;

	if (InIndex < QueryResultLocations.Num())
	{
		result = QueryResultLocations[InIndex];
		bOutIsValid = true;
	}
	else
	{
		bOutIsValid = false;
	}

	return result;
}

int32 UHorizonAIEnvQueryComponent::GetNumQueryResult() const
{
	int32 result = 0;
	auto pQueryResult = GetQueryResult();
	if (pQueryResult)
	{
		result = pQueryResult->Items.Num();
	}
	else
	{
		result = QueryResultActors.Num();
		if (0 == result)
		{
			result = QueryResultLocations.Num();
		}
	}
	return result;
}

void UHorizonAIEnvQueryComponent::OnRunEQSQueryFinish(
	UEnvQueryInstanceBlueprintWrapper* InQueryInstance,
	EEnvQueryStatus::Type InQueryStatus)
{
	bIsEQSQueryRunning = false;

	if (GetIsReplicated())
	{
		auto pQueryResult = GetQueryResult();
		if (pQueryResult)
		{
			QueryResultActors.Empty();
			pQueryResult->GetAllAsActors(QueryResultActors);
			QueryResultLocations.Empty();
			pQueryResult->GetAllAsLocations(QueryResultLocations);
		}
	}

	if (bAutoRunEQSQuery)
	{
		RunEQSQuery();
	}

}

void UHorizonAIEnvQueryComponent::OnRep_QueryResultActors()
{

}

void UHorizonAIEnvQueryComponent::OnRep_QueryResultLocations()
{

}

