// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "HorizonRPGDemoSubsystem.generated.h"

/**
 * 
 */
UCLASS()
class HORIZONRPGDEMO_API UHorizonRPGDemoSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& InCollection) override;
};
