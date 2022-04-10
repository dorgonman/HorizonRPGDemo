// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayCueTranslator.h"
#include "HorizonRPGDemoGameplayCueTranslator.generated.h"

/**
 * 
 */
UCLASS()
class HORIZONRPGDEMO_API UHorizonRPGDemoGameplayCueTranslator : public UGameplayCueTranslator
{
	GENERATED_BODY()
public:

	virtual void GetTranslationNameSpawns(TArray<FGameplayCueTranslationNameSwap>& InSwapList) const override;
	virtual int32 GameplayCueToTranslationIndex(const FName& InTagName, AActor* InTargetActor, const FGameplayCueParameters& InParameters) const;
	virtual bool IsEnabled() const override { return true; }

protected:
	virtual void GetTranslationNameSpawns_Character(int& StartIndex, TArray<FGameplayCueTranslationNameSwap>& SwapList) const;


};
