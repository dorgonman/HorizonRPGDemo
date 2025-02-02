// Created by dorgon, All Rights Reserved. 
// email: dorgonman@hotmail.com
// blog: dorgon.horizon-studio.net

#pragma once


// Engine
#include "Animation/AnimInstance.h"
#include "Components/InputComponent.h"
#include "Components/SphereComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/AssetManager.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/EngineTypes.h"
#include "Engine/ObjectLibrary.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Net/UnrealNetwork.h"
#include "Particles/ParticleSystemComponent.h"
#include "TimerManager.h"
#include "UnrealEngine.h"
#include "WorldCollision.h"

// Core
#include "Algo/AnyOf.h"
#include "Algo/Reverse.h"
#include "Logging/LogMacros.h"
#include "Misc/App.h"
#include "Misc/EngineVersionComparison.h"
#include "Modules/ModuleManager.h"


// AIModule
#include "AIController.h"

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

// HorizonAbility
#include "HorizonAbilityCharacter.h"
#include "HorizonAbilitySetting.h"
#include "HorizonAbilitySystemComponent.h"

// HorizonInventorySlotBased
#include "HorizonInventorySlotBasedLibrary.h"
#include "Component/HorizonInventorySlotBasedManagerComponent.h"

// HorizonInventoryGridBased
#include "HorizonInventoryGridBasedLibrary.h"
#include "Component/HorizonInventoryGridBasedManagerComponent.h"

// HorizonEquipItem
#include "HorizonEquipItemLibrary.h"

// HorizonRPG
#include "HorizonRPGSetting.h"