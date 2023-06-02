// Created by dorgon, All Rights Reserved. 
// email: dorgonman@hotmail.com
// blog: dorgon.horizon-studio.net

#pragma once

// Engine

#include "Engine/EngineTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/GameplayStatics.h"

// Core
#include "Algo/AnyOf.h"
#include "Algo/Reverse.h"
#include "Logging/LogMacros.h"
#include "Modules/ModuleManager.h"
#include "Containers/UnrealString.h"
#include "Misc/App.h"


// GameplayTags
#include "GameplayTagContainer.h"

// GameplayAbilitiesEditor
#include "GameplayAbilitiesEditorModule.h"



DECLARE_LOG_CATEGORY_EXTERN(LogHorizonRPGDemoEditor, Log, All);
#define UE_HORIZONRPGDEMOEDITOR_FATAL(msg, ...) UE_LOG(LogHorizonRPGDemoEditor, Fatal, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONRPGDEMOEDITOR_ERROR(msg, ...) UE_LOG(LogHorizonRPGDemoEditor, Error, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONRPGDEMOEDITOR_WARNING(msg, ...) UE_LOG(LogHorizonRPGDemoEditor, Warning, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONRPGDEMOEDITOR_DISPLAY(msg, ...) UE_LOG(LogHorizonRPGDemoEditor, Display, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONRPGDEMOEDITOR_LOG(msg, ...) UE_LOG(LogHorizonRPGDemoEditor, Log, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONRPGDEMOEDITOR_VERBOSE(msg, ...) UE_LOG(LogHorizonRPGDemoEditor, Verbose, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONRPGDEMOEDITOR_VERY_VERBOSE(msg, ...) UE_LOG(LogHorizonRPGDemoEditor, VeryVerbose, TEXT(msg), ##__VA_ARGS__) 


namespace FHorizonRPGDemoEditorInputActionName
{

};



namespace FHorizonRPGDemoEditorName
{

};

#define HORIZONRPGDEMOEDITOR_STRINGIZE_NX(A) #A
#define HORIZONRPGDEMOEDITOR_STRINGIZE(A) HORIZONRPGDEMOEDITOR_STRINGIZE_NX(A)

DECLARE_STATS_GROUP(TEXT("HorizonRPGDemoEditor"), STATGROUP_HorizonRPGDemoEditor, STATCAT_Advanced);

#define DECLARE_HORIZONRPGDEMOEDITOR_SCOPE_CYCLE_COUNTER(CounterName,Stat) \
	DECLARE_SCOPE_CYCLE_COUNTER(TEXT(CounterName), Stat, STATGROUP_HorizonRPGDemoEditor);


#define DECLARE_HORIZONRPGDEMOEDITOR_QUICK_SCOPE_CYCLE_COUNTER(ClassName,FunctionName) \
	SCOPED_NAMED_EVENT_TEXT(HORIZONRPGDEMOEDITOR_STRINGIZE(ClassName::)HORIZONRPGDEMOEDITOR_STRINGIZE(FunctionName), FColor::Magenta); \
	DECLARE_HORIZONRPGDEMOEDITOR_SCOPE_CYCLE_COUNTER(HORIZONRPGDEMOEDITOR_STRINGIZE(ClassName::)HORIZONRPGDEMOEDITOR_STRINGIZE(FunctionName), \
	STAT##_##ClassName##_##FunctionName)
