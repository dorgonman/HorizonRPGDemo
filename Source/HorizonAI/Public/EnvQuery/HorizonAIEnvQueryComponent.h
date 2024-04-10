// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

// AIModule
#include "EnvironmentQuery/EnvQueryTypes.h"

// HorizonAI
#include "HorizonAIEnvQueryComponent.generated.h"


struct FEnvQueryResult;

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class HORIZONAI_API UHorizonAIEnvQueryComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UHorizonAIEnvQueryComponent();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
public:

	UFUNCTION(BlueprintCallable, Category = "HorizonPlugin|AI|EQS")
		virtual void RunEQSQuery();

	UFUNCTION(Reliable, Server, WithValidation)
		virtual void ServerRunEQSQuery();

	UFUNCTION(BlueprintPure, Category = "HorizonPlugin|AI|EQS")
		UEnvQueryInstanceBlueprintWrapper* GetQueryInstanceWrapper() { return QueryInstanceWrapper; };


	const FEnvQueryResult* GetQueryResult() const;

	UFUNCTION(BlueprintPure, Category = "HorizonPlugin|AI|EQS")
		AActor* GetQueryResultItemAsActor(int32 InIndex) const;


	UFUNCTION(BlueprintPure, Category = "HorizonPlugin|AI|EQS")
		FVector GetQueryResultItemAsLocation(int32 InIndex, UPARAM(ref) bool& bOutIsValid) const;

	UFUNCTION(BlueprintPure, Category = "HorizonPlugin|AI|EQS")
		int32 GetNumQueryResult() const;
protected:
	UFUNCTION()
		virtual void OnRunEQSQueryFinish(UEnvQueryInstanceBlueprintWrapper* InQueryInstance,
			EEnvQueryStatus::Type InQueryStatus);

protected:
	UFUNCTION()
		virtual void OnRep_QueryResultActors();
	UFUNCTION()
		virtual void OnRep_QueryResultLocations();

public:

	UPROPERTY(EditAnywhere, Category = EQS)
		TObjectPtr<UEnvQuery> QueryTemplate = nullptr;

	UPROPERTY(EditAnywhere, Category = EQS)
		TEnumAsByte<EEnvQueryRunMode::Type> RunMode = EEnvQueryRunMode::AllMatching;

	UPROPERTY(EditAnywhere, Category = EQS)
		TSubclassOf<UEnvQueryInstanceBlueprintWrapper> WrapperClass;

	UPROPERTY(EditAnywhere, Category = EQS)
		bool bAutoRunEQSQuery = true;
	UPROPERTY(EditAnywhere, Category = EQS)
		bool bRunEQSQueryOnClient = false;
	UPROPERTY(EditAnywhere, Category = EQS)
		bool bRunEQSQueryOnServer = true;


private:
	UPROPERTY()
	TObjectPtr<UEnvQueryInstanceBlueprintWrapper> QueryInstanceWrapper = nullptr;

	bool bIsEQSQueryRunning = false;

	UPROPERTY(ReplicatedUsing = OnRep_QueryResultActors)
		TArray<AActor*> QueryResultActors;

	UPROPERTY(ReplicatedUsing = OnRep_QueryResultLocations)
		TArray<FVector> QueryResultLocations;
		
};
