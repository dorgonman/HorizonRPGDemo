// Fill out your copyright notice in the Description page of Project Settings.

#include "HorizonAIModule.h"
#include "HorizonAIPrivate.h"

#define LOCTEXT_NAMESPACE "FHorizonAI"


class FHorizonAIModule : public IHorizonAIModule
{
public:

	/** IModuleInterface implementation */
	void StartupModule() override;
	void ShutdownModule() override;
	
};


void FHorizonAIModule::StartupModule()
{
}

void FHorizonAIModule::ShutdownModule()
{
	
}

#undef LOCTEXT_NAMESPACE
DEFINE_LOG_CATEGORY(LogHorizonAI);
IMPLEMENT_GAME_MODULE(FHorizonAIModule, HorizonAI);