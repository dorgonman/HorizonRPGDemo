// Fill out your copyright notice in the Description page of Project Settings.

#include "HorizonRPGDemoEditorModule.h"
#include "HorizonRPGDemoEditorPrivate.h"
#include "Containers/UnrealString.h"
#include "Modules/ModuleManager.h"

#define LOCTEXT_NAMESPACE "FHorizonRPGDemoEditor"

void FHorizonRPGDemoEditorModule::StartupModule()
{
	FGetGameplayCuePath& getGameplayCuePathDelegate = IGameplayAbilitiesEditorModule::Get().GetGameplayCueNotifyPathDelegate();
	getGameplayCuePathDelegate.BindRaw(this, &FHorizonRPGDemoEditorModule::GetGameplayCueAssetPath);
}

void FHorizonRPGDemoEditorModule::ShutdownModule()
{
	FGetGameplayCuePath& getGameplayCuePathDelegate = IGameplayAbilitiesEditorModule::Get().GetGameplayCueNotifyPathDelegate();
	if (getGameplayCuePathDelegate.IsBoundToObject(this))
	{
		getGameplayCuePathDelegate.Unbind();
	}
}

FString FHorizonRPGDemoEditorModule::GetGameplayCueAssetPath(FString InGameplayCueTagName)
{
	FString result;

	TArray<FString> tagList;
	InGameplayCueTagName.ParseIntoArray(tagList, TEXT("."), true);

	if (tagList.Num() >= 3)
	{
		FString leftStr;
		FString rightStr = InGameplayCueTagName;
		rightStr.Split(TEXT("."), &leftStr, &rightStr);
		rightStr.Split(TEXT("."), &leftStr, &rightStr);
		rightStr.Split(TEXT("."), &leftStr, &rightStr);
		if (tagList.Num() == 3)
		{
			result = FString::Printf(TEXT("/Game/_%s/_Subsystem/Ability/GC/GC_%s_Base"), FApp::GetProjectName(),  *rightStr);
		}
		else
		{ 
			result = FString::Printf(TEXT("/Game/_%s/_Character/%s/%s/GC/GC_%s"), FApp::GetProjectName(), *tagList[2], *tagList[3], *rightStr);
		}
	}
	else
	{
		result = InGameplayCueTagName.Replace(TEXT("GameplayCue."), TEXT(""), ESearchCase::IgnoreCase);
		result = FString::Printf(TEXT("/Game/GC/GC_%s"), *result);
	}
	
	result.ReplaceInline(TEXT("."), TEXT("_"));
	return result;
}

#undef LOCTEXT_NAMESPACE
DEFINE_LOG_CATEGORY(LogHorizonRPGDemoEditor);
IMPLEMENT_GAME_MODULE(FHorizonRPGDemoEditorModule, HorizonRPGDemoEditor);