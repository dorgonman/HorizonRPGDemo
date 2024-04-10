// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// Engine
#include "AI/AISystemBase.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Net/UnrealNetwork.h"

// Core
#include "Logging/LogMacros.h"
#include "Modules/ModuleManager.h"


// AIModule
#include "AIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Vector.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BlueprintNodeHelpers.h"
#include "EnvironmentQuery/EnvQueryManager.h"
#include "EnvironmentQuery/Items/EnvQueryItemType_ActorBase.h"


// HorizonRPGBase
#include "HorizonRPGBaseLibrary.h"


DECLARE_LOG_CATEGORY_EXTERN(LogHorizonAI, Log, All);
#define UE_HORIZONAI_FATAL(msg, ...) UE_LOG(LogHorizonAI, Fatal, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONAI_ERROR(msg, ...) UE_LOG(LogHorizonAI, Error, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONAI_WARNING(msg, ...) UE_LOG(LogHorizonAI, Warning, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONAI_DISPLAY(msg, ...) UE_LOG(LogHorizonAI, Display, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONAI_LOG(msg, ...) UE_LOG(LogHorizonAI, Log, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONAI_VERBOSE(msg, ...) UE_LOG(LogHorizonAI, Verbose, TEXT(msg), ##__VA_ARGS__)
#define UE_HORIZONAI_VERY_VERBOSE(msg, ...) UE_LOG(LogHorizonAI, VeryVerbose, TEXT(msg), ##__VA_ARGS__) 

#define HORIZONAI_STRINGIZE_NX(A) #A
#define HORIZONAI_STRINGIZE(A) HORIZONAI_STRINGIZE_NX(A)

DECLARE_STATS_GROUP(TEXT("HorizonAI"), STATGROUP_HorizonAI, STATCAT_Advanced);

#define DECLARE_HORIZONAI_SCOPE_CYCLE_COUNTER(CounterName,Stat) \
	DECLARE_SCOPE_CYCLE_COUNTER(TEXT(CounterName), Stat, STATGROUP_HorizonAI);


#define DECLARE_HORIZONAI_QUICK_SCOPE_CYCLE_COUNTER(ClassName,FunctionName) \
	SCOPED_NAMED_EVENT_TEXT(HORIZONAI_STRINGIZE(ClassName::)HORIZONAI_STRINGIZE(FunctionName), FColor::Magenta); \
	DECLARE_HORIZONAI_SCOPE_CYCLE_COUNTER(HORIZONAI_STRINGIZE(ClassName::)HORIZONAI_STRINGIZE(FunctionName), \
	STAT##_##ClassName##_##FunctionName)
