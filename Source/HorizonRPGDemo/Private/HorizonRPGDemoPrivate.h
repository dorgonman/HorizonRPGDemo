// Created by dorgon, All Rights Reserved. 
// email: dorgonman@hotmail.com
// blog: dorgon.horizon-studio.net

#pragma once


// Engine
#include "UnrealEngine.h"
#include "Engine/EngineTypes.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/ObjectLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/KismetMathLibrary.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/DamageType.h"
#include "Components/InputComponent.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Character.h"
#include "Animation/AnimInstance.h"
#include "Particles/ParticleSystemComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "WorldCollision.h"
#include "DrawDebugHelpers.h"



// Core
#include "Algo/AnyOf.h"
#include "Algo/Reverse.h"
#include "Logging/LogMacros.h"
#include "Misc/App.h"
#include "Misc/EngineVersionComparison.h"
#include "Modules/ModuleManager.h"

// GameplayAbilities
#include "Abilities/GameplayAbility.h"
#include "Abilities/GameplayAbilityTargetActor_Radius.h"
#include "Abilities/Tasks/AbilityTask_WaitTargetData.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemInterface.h"
#include "AbilitySystemStats.h"
#include "GameplayAbilitiesModule.h"
#include "GameplayEffect.h"
#include "GameplayEffectAggregator.h"
#include "GameplayEffectExtension.h"
#include "GameplayEffectTypes.h"
#include "GameplayModMagnitudeCalculation.h"




// UMG
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"


// HorizonRPGBase
#include "Serialization/HorizonRPGBaseArchive.h"


// HorizonInventorySlotBased
#include "HorizonInventorySlotBasedLibrary.h"
#include "Component/HorizonInventorySlotBasedManagerComponent.h"

// HorizonInventoryGridBased
#include "HorizonInventoryGridBasedLibrary.h"
#include "Component/HorizonInventoryGridBasedManagerComponent.h"

// HorizonEquipItem
#include "HorizonEquipItemLibrary.h"