// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"


class IHorizonAIModule : public IModuleInterface
{
	static inline IHorizonAIModule& Get()
	{
		return FModuleManager::LoadModuleChecked< IHorizonAIModule >("HorizonAIModule");
	}

	static inline bool IsAvailable()
	{
		return FModuleManager::Get().IsModuleLoaded("HorizonAIModule");
	}
};

