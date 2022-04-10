// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FHorizonRPGDemoEditorModule : public IModuleInterface
{
public:

	/** IModuleInterface implementation */
	void StartupModule() override;
	void ShutdownModule() override;
private:
	UFUNCTION()
	FString GetGameplayCueAssetPath(FString InGameplayCueTagName);
};
