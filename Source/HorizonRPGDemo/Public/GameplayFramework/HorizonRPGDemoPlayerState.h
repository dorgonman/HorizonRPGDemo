// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "HorizonRPGDemoPlayerState.generated.h"

/**
 * 
 */
UCLASS()
class HORIZONRPGDEMO_API AHorizonRPGDemoPlayerState : public APlayerState
{
	GENERATED_BODY()
public:
	virtual void SeamlessTravelTo(class APlayerState* NewPlayerState) override;
	virtual void CopyProperties(APlayerState* PlayerState) override;
	
};
