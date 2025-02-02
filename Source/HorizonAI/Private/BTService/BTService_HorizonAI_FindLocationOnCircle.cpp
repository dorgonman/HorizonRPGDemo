// Fill out your copyright notice in the Description page of Project Settings.


#include "BTService/BTService_HorizonAI_FindLocationOnCircle.h"
#include "HorizonAIPrivate.h"


#include UE_INLINE_GENERATED_CPP_BY_NAME(BTService_HorizonAI_FindLocationOnCircle)


UBTService_HorizonAI_FindLocationOnCircle::UBTService_HorizonAI_FindLocationOnCircle()
{
	NodeName = TEXT("Find Location On Circle");
	INIT_SERVICE_NODE_NOTIFY_FLAGS();
	{
		FName propertyName = GET_MEMBER_NAME_CHECKED(ThisClass, BBKey_RelativeToTarget);
		BBKey_RelativeToTarget.AddObjectFilter(this, propertyName, AActor::StaticClass());
		BBKey_RelativeToTarget.AddVectorFilter(this, propertyName);
	}

	{
		FName propertyName = GET_MEMBER_NAME_CHECKED(ThisClass, BBKey_OutLocation);
		BBKey_OutLocation.AddVectorFilter(this, propertyName);
	}

}



void UBTService_HorizonAI_FindLocationOnCircle::TickNode(UBehaviorTreeComponent& InOwnerComp, uint8* InNodeMemory, float InDeltaSeconds)
{
	DECLARE_HORIZONAI_QUICK_SCOPE_CYCLE_COUNTER(UBTService_HorizonAI_FindLocationOnCircle, TickNode)
	
	Super::TickNode(InOwnerComp, InNodeMemory, InDeltaSeconds);
	
	UBlackboardComponent* pBlackBoard = InOwnerComp.GetBlackboardComponent();
	if(OwnerPawn && pBlackBoard)
	{
		bool bHasValidTarget = false;
		FVector relativeToTargetDirection = FVector::ZeroVector;
		FVector relativeToTargetLocation = FVector::ZeroVector;
		if(BBKey_RelativeToTarget.SelectedKeyType == UBlackboardKeyType_Object::StaticClass())
		{ 
			auto pRelativeToTargetActor = Cast<AActor>(pBlackBoard->GetValueAsObject(BBKey_RelativeToTarget.SelectedKeyName));
			if (pRelativeToTargetActor)
			{
				bHasValidTarget = true;
				relativeToTargetLocation = pRelativeToTargetActor->GetActorLocation();
				if(OwnerPawn == pRelativeToTargetActor)
				{ 
					relativeToTargetDirection = OwnerPawn->GetActorForwardVector();
				}
				else
				{
					relativeToTargetDirection = OwnerPawn->GetActorLocation() - relativeToTargetLocation;
				}
			}
		}
		else if (BBKey_RelativeToTarget.SelectedKeyType == UBlackboardKeyType_Vector::StaticClass())
		{
			bHasValidTarget = true;
			relativeToTargetLocation = pBlackBoard->GetValueAsVector(BBKey_RelativeToTarget.SelectedKeyName);
			relativeToTargetDirection = OwnerPawn->GetActorLocation() - relativeToTargetLocation;
		}

		if(bHasValidTarget)
		{	
			relativeToTargetDirection.Normalize();

			float randomRadius = UKismetMathLibrary::RandomFloatInRange(RandomTargetRadiusRange.GetMin(), RandomTargetRadiusRange.GetMax());
			float randomAngleDegree = UKismetMathLibrary::RandomFloatInRange(RandomTargetAngleDegreeRange.GetMin(), RandomTargetAngleDegreeRange.GetMax());
			FVector relativeLocationOnCircle = relativeToTargetDirection * randomRadius;
			if (bRandomDirection)
			{
				randomAngleDegree = randomAngleDegree * (UKismetMathLibrary::RandomBool() ? 1.0f : -1.0f);
			}
			FVector randomRelativeLocationOnCircle = relativeLocationOnCircle.RotateAngleAxis(randomAngleDegree, FVector::UpVector);	
			UE_HORIZONAI_VERBOSE("randomRadius: %f, randomAngleDegree: %f, randomRelativeLocationOnCircle: %s", 
					randomRadius, randomAngleDegree, *randomRelativeLocationOnCircle.ToString());
			// FVector randomLocationOnCircle = randomRelativeLocationOnCircle + relativeToTargetLocation;
			pBlackBoard->SetValue<UBlackboardKeyType_Vector>(BBKey_OutLocation.SelectedKeyName, 
				randomRelativeLocationOnCircle + relativeToTargetLocation);
		}
		else
		{
			pBlackBoard->ClearValue(BBKey_OutLocation.SelectedKeyName);
		}

	}

	

}
