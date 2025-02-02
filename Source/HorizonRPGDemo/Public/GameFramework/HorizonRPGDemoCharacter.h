// Fill out your copyright notice in the Description page of Project Settings.

#pragma once


// HorizonRPG
#include "GameFramework/HorizonRPGCharacter.h"
// HorizonRPGDemo
#include "HorizonRPGDemoCharacter.generated.h"

class UHorizonRPGDemoAttributeSet;

/**
 * 
 */
UCLASS()
class HORIZONRPGDEMO_API AHorizonRPGDemoCharacter : public AHorizonRPGCharacter
{
	GENERATED_BODY()
public:
    AHorizonRPGDemoCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

#if 1 // CharacterOverride
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type InEndPlayReason) override;
#endif // CharacterOverride
#if 1 // Ability
public:
    virtual bool IsAlive() const override;
    virtual int32 GetCharacterLevel() const override;
protected:
    virtual void InitializeAbilityCallback();
public:


	UFUNCTION(BlueprintCallable, Category = "HorizonPlugin|RPG|Character")
	void DoDirectDamagedAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDamage);

	UFUNCTION(BlueprintCallable, Category = "HorizonPlugin|RPG|Character")
	void DoPhysicalDamagedAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDamage, float InMetaDamage);

	UFUNCTION(BlueprintCallable, Category = "HorizonPlugin|RPG|Character")
	void DoMagicalDamagedAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDamage);

	UFUNCTION(BlueprintCallable, Category = "HorizonPlugin|RPG|Character")
	void DoHealHealthAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal);

	UFUNCTION(BlueprintCallable, Category = "HorizonPlugin|RPG|Character")
	void DoHealManaAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal);

	UFUNCTION(BlueprintCallable, Category = "HorizonPlugin|RPG|Character")
	void DoHealStaminaAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal);
protected:

	UFUNCTION(BlueprintImplementableEvent, Category = "HorizonPlugin|RPG|Character", meta = (DisplayName = "DoDirectDamagedAction"))
		void BP_DoDirectDamagedAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDamage);


	UFUNCTION(BlueprintImplementableEvent, Category = "HorizonPlugin|RPG|Character", meta = (DisplayName = "DoPhysicalDamagedAction"))
		void BP_DoPhysicalDamagedAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDamage, float InMetaDamage);


	UFUNCTION(BlueprintImplementableEvent, Category = "HorizonPlugin|RPG|Character", meta = (DisplayName = "DoMagicalDamagedAction"))
		void BP_DoMagicalDamagedAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDamage);

	UFUNCTION(BlueprintImplementableEvent, Category = "HorizonPlugin|RPG|Character", meta = (DisplayName = "DoHealHealthAction"))
		void BP_DoHealHealthAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal);


	UFUNCTION(BlueprintImplementableEvent, Category = "HorizonPlugin|RPG|Character", meta = (DisplayName = "DoHealManaAction"))
		void BP_DoHealManaAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal);

	UFUNCTION(BlueprintImplementableEvent, Category = "HorizonPlugin|RPG|Character", meta = (DisplayName = "DoHealStaminaAction"))
		void BP_DoHealStaminaAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal);

#endif // DoAttributeCallbackAction


#if 1 // Ability
public:
	UFUNCTION(BlueprintPure, Category = "HorizonPlugin|RPG|Ability")
	virtual UHorizonRPGDemoAttributeSet* GetOrCreateRPGDemoAttributeSet();
	UFUNCTION(BlueprintPure, Category = "HorizonPlugin|RPG|Ability")
	virtual UHorizonRPGDemoAttributeSet* GetRPGDemoAttributeSet() const;
private:
	FDelegateHandle DoDirectDamagedActionDelegateHandle;
	FDelegateHandle DoPhysicalDamagedActionDelegateHandle;
	FDelegateHandle DoMagicalDamagedActionDelegateHandle;
	FDelegateHandle DoDamagedActionDelegateHandle;
	FDelegateHandle DoHealHealthActionDelegateHandle;
	FDelegateHandle DoHealManaActionDelegateHandle;
	FDelegateHandle DoHealStaminaActionDelegateHandle;
	FDelegateHandle DoLevelUpActionDelegateHandle;
#endif // Ability

};
