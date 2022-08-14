// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// Core
#include "Containers/UnrealString.h"
#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FHorizonRPGDemoEditorModule : public IModuleInterface
{
public:

	/** IModuleInterface implementation */
	void StartupModule() override;
	void ShutdownModule() override;
private:
	FString GetGameplayCueAssetPath(FString InGameplayCueTagName);
};
