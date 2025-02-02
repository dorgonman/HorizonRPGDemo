// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

// HorizonAbility
#include "HorizonAbilityAttributeSet.h"
#include "HorizonAbillityType.h"

// HorizonRPGDemo
#include "HorizonRPGDemoAttributeSet.generated.h"

/**
 * 
 */
UCLASS()
class HORIZONRPGDEMO_API UHorizonRPGDemoAttributeSet : public UHorizonAbilityAttributeSet
{
	GENERATED_BODY()
    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDoDamagedActionEvent, const FHorizonAbilityEffectModCallbackData&, InCallbackData);
    DECLARE_MULTICAST_DELEGATE_OneParam(FDoDamagedActionEventNative, const FHorizonAbilityEffectModCallbackData&);

    DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDoDeathActionEvent, const FHorizonAbilityEffectModCallbackData&, InCallbackData);
    DECLARE_MULTICAST_DELEGATE_OneParam(FDoDeathActionEventNative, const FHorizonAbilityEffectModCallbackData&);

    DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDoDirectDamagedActionEvent, const FHorizonAbilityEffectModCallbackData&, InCallbackData, float, InDirectDamage);
    DECLARE_MULTICAST_DELEGATE_TwoParams(FDoDirectDamagedActionEventNative, const FHorizonAbilityEffectModCallbackData&, float);

    DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDoPhysicalDamagedActionEvent, const FHorizonAbilityEffectModCallbackData&, InCallbackData, float, InDirectDamage, float, InMetaDamage);
    DECLARE_MULTICAST_DELEGATE_ThreeParams(FDoPhysicalDamagedActionEventNative, const FHorizonAbilityEffectModCallbackData&, float, float);

    DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDoMagicalDamagedActionEvent, const FHorizonAbilityEffectModCallbackData&, InCallbackData, float, InDirectDamage);
    DECLARE_MULTICAST_DELEGATE_TwoParams(FDoMagicalDamagedActionEventNative, const FHorizonAbilityEffectModCallbackData&, float);



    DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDoHealHealthActionEvent, const FHorizonAbilityEffectModCallbackData&, InCallbackData, float, InHeal);
    DECLARE_MULTICAST_DELEGATE_TwoParams(FDoHealHealthActionEventNative, const FHorizonAbilityEffectModCallbackData&, float);


    DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDoHealManaActionEvent, const FHorizonAbilityEffectModCallbackData&, InCallbackData, float, InHeal);
    DECLARE_MULTICAST_DELEGATE_TwoParams(FDoHealManaActionEventNative, const FHorizonAbilityEffectModCallbackData&, float);

    DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDoHealStaminaActionEvent, const FHorizonAbilityEffectModCallbackData&, InCallbackData, float, InHeal);
    DECLARE_MULTICAST_DELEGATE_TwoParams(FDoHealStaminaActionEventNative, const FHorizonAbilityEffectModCallbackData&, float);


    DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDoLevelUpActionEvent, const FHorizonAbilityEffectModCallbackData&, InCallbackData, int32, InOldLevel, int32, InNewLevel);
    DECLARE_MULTICAST_DELEGATE_ThreeParams(FDoLevelUpActionEventNative, const FHorizonAbilityEffectModCallbackData&, int32, int32);

public:
	UPROPERTY(BlueprintAssignable)
	FDoDamagedActionEvent DoDamagedActionEvent;
	FDoDamagedActionEventNative DoDamagedActionEventNative;


	UPROPERTY(BlueprintAssignable)
	FDoDeathActionEvent DoDeathActionEvent;
	FDoDeathActionEventNative DoDeathActionEventNative;

	UPROPERTY(BlueprintAssignable)
	FDoDirectDamagedActionEvent DoDirectDamagedActionEvent;
	FDoDirectDamagedActionEventNative DoDirectDamagedActionEventNative;

	UPROPERTY(BlueprintAssignable)
	FDoPhysicalDamagedActionEvent DoPhysicalDamagedActionEvent;
	FDoPhysicalDamagedActionEventNative DoPhysicalDamagedActionEventNative;

	UPROPERTY(BlueprintAssignable)
	FDoMagicalDamagedActionEvent DoMagicalDamagedActionEvent;
	FDoMagicalDamagedActionEventNative DoMagicalDamagedActionEventNative;



	UPROPERTY(BlueprintAssignable)
	FDoHealHealthActionEvent DoHealHealthActionEvent;
	FDoHealHealthActionEventNative DoHealHealthActionEventNative;


	UPROPERTY(BlueprintAssignable)
	FDoHealManaActionEvent DoHealManaActionEvent;
	FDoHealManaActionEventNative DoHealManaActionEventNative;


	UPROPERTY(BlueprintAssignable)
	FDoHealStaminaActionEvent DoHealStaminaActionEvent;
	FDoHealStaminaActionEventNative DoHealStaminaActionEventNative;

	UPROPERTY(BlueprintAssignable)
	FDoLevelUpActionEvent DoLevelUpActionEvent;
	FDoLevelUpActionEventNative DoLevelUpActionEventNative;


public:
    virtual void OnInitialized() override;
    virtual void GetLifetimeReplicatedProps(TArray< class FLifetimeProperty >& OutLifetimeProps) const override;
    virtual void PreAttributeBaseChange(const FGameplayAttribute& InAttribute, float& OutNewValue) const override;
    virtual void PreAttributeChange(const FGameplayAttribute& InAttribute, float& OutNewValue) override;
    virtual void PostAttributeChange(const FGameplayAttribute& InAttribute, float InOldValue, float InNewValue) override;
    virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& InData) override;

    

public:
	virtual bool IsIncomingAttribute(const FGameplayEffectModCallbackData& InData) const;

protected:


	virtual void DealDirectDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData, const FGameplayEffectModCallbackData& InRawCallbackData);
	virtual void OnDealDirectDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDirectDamage);
	virtual void DealPhysicalDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData, const FGameplayEffectModCallbackData& InRawCallbackData);
	virtual void OnDealPhysicalDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDirectDamage, float InMetaDamage);
	virtual void DealMagicalDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData, const FGameplayEffectModCallbackData& InRawCallbackData);
	virtual void OnDealMagicalDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDirectDamage);
	
	virtual void OnDealDamagedAction(const FHorizonAbilityEffectModCallbackData& InCallbackData) ;

	virtual void DealHealHealth(const FHorizonAbilityEffectModCallbackData& InCallbackData, const FGameplayEffectModCallbackData& InRawCallbackData);
	virtual void DoDealHealHealth(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal);
	virtual void DealHealMana(const FHorizonAbilityEffectModCallbackData& InCallbackData, const FGameplayEffectModCallbackData& InRawCallbackData);
	virtual void DoDealHealMana(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal);
	virtual void DealHealStamina(const FHorizonAbilityEffectModCallbackData& InCallbackData, const FGameplayEffectModCallbackData& InRawCallbackData);
	virtual void DoDealHealStamina(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal);


	virtual void DealGainExp(const FHorizonAbilityEffectModCallbackData& InCallbackData, const FGameplayEffectModCallbackData& InRawCallbackData);
	virtual void DealGainExpRecursively(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InGainExp);

public:
#if 1 // Level
	UPROPERTY(BlueprintReadOnly, Category = "Ability|AttributeSet|Level", SaveGame, ReplicatedUsing = OnRep_Level)
	FGameplayAttributeData Level = 1.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, Level)
	UFUNCTION()
	virtual void OnRep_Level(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Level")
	int32 GetLevel() const { return (int32)Level.GetCurrentValue(); };
#endif // Level


#if 1 // MaxLevel
	UPROPERTY(BlueprintReadOnly, Category = "Ability|AttributeSet|Level", SaveGame, ReplicatedUsing = OnRep_MaxLevel)
		FGameplayAttributeData MaxLevel = -1.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, MaxLevel)
		UFUNCTION()
		virtual void OnRep_MaxLevel(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Level")
		int32 GetMaxLevel() const { return (int32)MaxLevel.GetCurrentValue(); };

#endif // Level


#if 1 // Health
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Health", ReplicatedUsing = OnRep_Health)
	FGameplayAttributeData Health = 1.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, Health)
	UFUNCTION()
	virtual void OnRep_Health(const FGameplayAttributeData& InOldValue);

	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Health")
	float GetBaseHealth() const { return Health.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Health")
	float GetHealth() const { return Health.GetCurrentValue(); };
#endif // Health


#if 1 // MaxHealth
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Health", ReplicatedUsing = OnRep_MaxHealth)
	FGameplayAttributeData MaxHealth = 1.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, MaxHealth)
	UFUNCTION()
	virtual void OnRep_MaxHealth(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Health")
	float GetBaseMaxHealth() const { return MaxHealth.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Health")
	float GetMaxHealth() const { return MaxHealth.GetCurrentValue(); };
#endif // MaxHealth


#if 1 // HealthRegenRate
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Health", ReplicatedUsing = OnRep_HealthRegenRate)
	FGameplayAttributeData HealthRegenRate;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, HealthRegenRate)
	UFUNCTION()
	virtual void OnRep_HealthRegenRate(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Health")
	float GetBaseHealthRegenRate() const { return HealthRegenRate.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Health")
	float GetHealthRegenRate() const { return HealthRegenRate.GetCurrentValue(); };
#endif // HealthRegenRate


#if 1 // HealthRegenAmount
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Health", ReplicatedUsing = OnRep_HealthRegenAmount)
	FGameplayAttributeData HealthRegenAmount;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, HealthRegenAmount)
	UFUNCTION()
	virtual void OnRep_HealthRegenAmount(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Health")
	float GetBaseHealthRegenAmount() const { return HealthRegenAmount.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Health")
	float GetHealthRegenAmount() const { return HealthRegenAmount.GetCurrentValue(); };
#endif // HealthRegenAmount

#if 1 // Mana
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Mana", ReplicatedUsing = OnRep_Mana)
	FGameplayAttributeData Mana = 1.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, Mana)
	UFUNCTION()
	virtual void OnRep_Mana(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Mana")
	float GetBaseMana() const { return Mana.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Mana")
	float GetMana() const { return Mana.GetCurrentValue(); };
#endif // Mana


#if 1 // MaxMana
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Mana", ReplicatedUsing = OnRep_MaxMana)
	FGameplayAttributeData MaxMana = 1.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, MaxMana)
	UFUNCTION()
	virtual void OnRep_MaxMana(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Mana")
	float GetBaseMaxMana() const { return MaxMana.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Mana")
	float GetMaxMana() const { return MaxMana.GetCurrentValue(); };
#endif // MaxMana


#if 1 // ManaRegenRate

	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Mana", ReplicatedUsing = OnRep_ManaRegenRate)
	FGameplayAttributeData ManaRegenRate = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, ManaRegenRate)
	UFUNCTION()
	virtual void OnRep_ManaRegenRate(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Mana")
	float GetBaseManaRegenRate() const { return ManaRegenRate.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Mana")
	float GetManaRegenRate() const { return ManaRegenRate.GetCurrentValue(); };
#endif // ManaRegenRate


#if 1 // ManaRegenAmount

	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Mana", ReplicatedUsing = OnRep_ManaRegenAmount)
	FGameplayAttributeData ManaRegenAmount = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, ManaRegenAmount)
	UFUNCTION()
	virtual void OnRep_ManaRegenAmount(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Mana")
	float GetBasManaRegenAmount() const { return ManaRegenAmount.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Mana")
	float GetManaRegenAmount() const { return ManaRegenAmount.GetCurrentValue(); };
#endif // ManaRegenAmount


#if 1 // Stamina
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Stamina", ReplicatedUsing = OnRep_Stamina)
	FGameplayAttributeData Stamina = 1.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, Stamina)
	UFUNCTION()
	virtual void OnRep_Stamina(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Stamina")
	float GetBaseStamina() const { return Stamina.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Stamina")
	float GetStamina() const { return Stamina.GetCurrentValue(); };
#endif // Stamina



#if 1 // MaxStamina
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Stamina", ReplicatedUsing = OnRep_MaxStamina)
	FGameplayAttributeData MaxStamina = 1.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, MaxStamina)
	UFUNCTION()
	virtual void OnRep_MaxStamina(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Stamina")
	float GetBaseMaxStamina() const { return MaxStamina.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Stamina")
	float GetMaxStamina() const { return MaxStamina.GetCurrentValue(); };
#endif // MaxStamina

#if 1 // StaminaRegenRate
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Stamina", ReplicatedUsing = OnRep_StaminaRegenRate)
	FGameplayAttributeData StaminaRegenRate;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, StaminaRegenRate)
	UFUNCTION()
	virtual void OnRep_StaminaRegenRate(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Stamina")
	float GetBaseStaminaRegenRate() const { return StaminaRegenRate.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Stamina")
	float GetStaminaRegenRate() const { return StaminaRegenRate.GetCurrentValue(); };
#endif // StaminaRegenRate


#if 1 // StaminaRegenAmount
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Stamina", ReplicatedUsing = OnRep_StaminaRegenAmount)
	FGameplayAttributeData StaminaRegenAmount;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, StaminaRegenAmount)
	UFUNCTION()
	virtual void OnRep_StaminaRegenAmount(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Stamina")
	float GetBaseStaminaRegenAmount() const { return StaminaRegenAmount.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Stamina")
	float GetStaminaRegenAmount() const { return StaminaRegenAmount.GetCurrentValue(); };
#endif // StaminaRegenAmount


#if 1 // AttackDamage
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Attack", ReplicatedUsing = OnRep_AttackDamage)
	FGameplayAttributeData AttackDamage = 1.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, AttackDamage)
	UFUNCTION()
	virtual void OnRep_AttackDamage(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Attack")
	float GetBaseAttackDamage() const { return AttackDamage.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Attack")
	float GetAttackDamage() const { return AttackDamage.GetCurrentValue(); };
#endif // AttackDamage


#if 1 // CriticalAttackDamageChance
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Attack", ReplicatedUsing = OnRep_CriticalAttackDamageChance)
	FGameplayAttributeData CriticalAttackDamageChance = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, CriticalAttackDamageChance)
	UFUNCTION()
	virtual void OnRep_CriticalAttackDamageChance(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Attack")
	float GetBaseCriticalAttackDamageChance() const { return CriticalAttackDamageChance.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Attack")
	float GetCriticalAttackDamageChance() const { return CriticalAttackDamageChance.GetCurrentValue(); };
#endif // CriticalAttackDamageChance


#if 1 // CriticalAttackDamageRatio
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Attack", ReplicatedUsing = OnRep_CriticalAttackDamageRatio)
	FGameplayAttributeData CriticalAttackDamageRatio = 1.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, CriticalAttackDamageRatio)
	UFUNCTION()
	virtual void OnRep_CriticalAttackDamageRatio(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Attack")
	float GetBaseCriticalAttackDamageRatio() const { return CriticalAttackDamageRatio.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Attack")
	float GetCriticalAttackDamageRatio() const { return CriticalAttackDamageRatio.GetCurrentValue(); };
#endif // CriticalAttackDamageRatio


#if 1 // MagicDamage
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Magic", ReplicatedUsing = OnRep_MagicDamage)
	FGameplayAttributeData MagicDamage = 1.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, MagicDamage)
	UFUNCTION()
	virtual void OnRep_MagicDamage(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Magic")
	float GetBaseMagicDamage() const { return MagicDamage.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Magic")
	float GetMagicDamage() const { return MagicDamage.GetCurrentValue(); };
#endif // MagicDamage

#if 1 // Defense
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Defense", ReplicatedUsing = OnRep_Defense)
	FGameplayAttributeData Defense = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, Defense)
	UFUNCTION()
	virtual void OnRep_Defense(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetBaseDefense() const { return Defense.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetDefense() const { return Defense.GetCurrentValue(); };
#endif // Defense

#if 1 // Armor
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Defense", ReplicatedUsing = OnRep_Armor)
	FGameplayAttributeData Armor = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, Armor)
	UFUNCTION()
	virtual void OnRep_Armor(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetBaseArmor() const { return Armor.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetArmor() const { return Armor.GetCurrentValue(); };
#endif // Armor


#if 1 // MaxArmor
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Defense", ReplicatedUsing = OnRep_MaxArmor)
	FGameplayAttributeData MaxArmor = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, MaxArmor)
	UFUNCTION()
	virtual void OnRep_MaxArmor(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetBaseMaxArmor() const { return MaxArmor.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetMaxArmor() const { return MaxArmor.GetCurrentValue(); };
#endif // MaxArmor


#if 1 // ArmorPenetrationRatio
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Defense", ReplicatedUsing = OnRep_ArmorPenetrationRatio)
	FGameplayAttributeData ArmorPenetrationRatio = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, ArmorPenetrationRatio)
	UFUNCTION()
	virtual void OnRep_ArmorPenetrationRatio(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetBaseArmorPenetrationRatio() const { return ArmorPenetrationRatio.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetArmorPenetrationRatio() const { return ArmorPenetrationRatio.GetCurrentValue(); };

#endif // ArmorPenetrationRatio

#if 1 // Shield
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Defense", ReplicatedUsing = OnRep_Shield)
	FGameplayAttributeData Shield = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, Shield)
	UFUNCTION()
	virtual void OnRep_Shield(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetBaseShield() const { return Shield.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetShield() const { return Shield.GetCurrentValue(); };
#endif // Shield


#if 1 // MaxShield
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Defense", ReplicatedUsing = OnRep_MaxShield)
	FGameplayAttributeData MaxShield = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, MaxShield)
	UFUNCTION()
	virtual void OnRep_MaxShield(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetBaseMaxShield() const { return MaxShield.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetMaxShield() const { return MaxShield.GetCurrentValue(); };
#endif // MaxShield

#if 1 // ShieldRegenRate
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Defense", ReplicatedUsing = OnRep_ShieldRegenRate)
	FGameplayAttributeData ShieldRegenRate;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, ShieldRegenRate)
	UFUNCTION()
	virtual void OnRep_ShieldRegenRate(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetBaseShieldRegenRate() const { return ShieldRegenRate.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetShieldRegenRate() const { return ShieldRegenRate.GetCurrentValue(); };
#endif // ShieldRegenRate

#if 1 // ShieldRegenAmount
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Defense", ReplicatedUsing = OnRep_ShieldRegenAmount)
		FGameplayAttributeData ShieldRegenAmount;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, ShieldRegenAmount)
	UFUNCTION()
	virtual void OnRep_ShieldRegenAmount(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetBaseShieldRegenAmount() const { return ShieldRegenAmount.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetShieldRegenAmount() const { return ShieldRegenAmount.GetCurrentValue(); };
#endif // ShieldRegenRate


#if 1 // MagicPenetration
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Defense", ReplicatedUsing = OnRep_MagicPenetration)
	FGameplayAttributeData MagicPenetration = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, MagicPenetration)
	UFUNCTION()
	virtual void OnRep_MagicPenetration(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetBaseMagicPenetration() const { return MagicPenetration.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetMagicPenetration() const { return MagicPenetration.GetCurrentValue(); };
#endif // MagicPenetration


#if 1 // MagicResistance
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Defense", ReplicatedUsing = OnRep_MagicResistance)
	FGameplayAttributeData MagicResistance = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, MagicResistance)
	UFUNCTION()
	virtual void OnRep_MagicResistance(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetBaseMagicResistancen() const { return MagicResistance.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Defense")
	float GetMagicResistance() const { return MagicResistance.GetCurrentValue(); };
#endif // MagicResistance



#if 1 // LevelExp
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Exp", ReplicatedUsing = OnRep_LevelExp)
		FGameplayAttributeData LevelExp = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, LevelExp)
		UFUNCTION()
		virtual void OnRep_LevelExp(const FGameplayAttributeData& InOldValue);

	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Exp")
		float GetLevelExp() const { return LevelExp.GetCurrentValue(); };
#endif // LevelExp


#if 1 // MaxLevelExp
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Exp", ReplicatedUsing = OnRep_MaxLevelExp)
		FGameplayAttributeData MaxLevelExp = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, MaxLevelExp)
		UFUNCTION()
		virtual void OnRep_MaxLevelExp(const FGameplayAttributeData& InOldValue);
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Exp")
		float GetBaseMaxLevelExp() const { return MaxLevelExp.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Exp")
		float GetMaxLevelExp() const { return MaxLevelExp.GetCurrentValue(); };
#endif // MaxLevelExp



#if 1 // KillerExpBounty
	
	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|Exp", ReplicatedUsing = OnRep_KillerExpBounty)
		FGameplayAttributeData KillerExpBounty = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, KillerExpBounty)
		UFUNCTION()
		virtual void OnRep_KillerExpBounty(const FGameplayAttributeData& InOldValue);

	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Exp")
		float GetBaseKillerExpBounty() const { return KillerExpBounty.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Exp")
		float GetKillerExpBounty() const { return KillerExpBounty.GetCurrentValue(); };
#endif // KillerExpBounty



#if 1 // InventorySlotSize

	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|InventorySlot", 
			ReplicatedUsing = OnRep_InventorySlotSize)
		FGameplayAttributeData InventorySlotSize = 4.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, InventorySlotSize)
		UFUNCTION()
		virtual void OnRep_InventorySlotSize(const FGameplayAttributeData& InOldValue);

	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Inventory")
		float GetBaseInventorySlotSize() const { return InventorySlotSize.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Inventory")
		float GetInventorySlotSize() const { return InventorySlotSize.GetCurrentValue(); };
#endif // InventorySlotSize



#if 1 // MaxInventorySlotSize

	UPROPERTY(BlueprintReadOnly, SaveGame, Category = "Ability|AttributeSet|InventorySlot", 
		ReplicatedUsing = OnRep_MaxInventorySlotSize)
		FGameplayAttributeData MaxInventorySlotSize = 1024.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, MaxInventorySlotSize)
		UFUNCTION()
		virtual void OnRep_MaxInventorySlotSize(const FGameplayAttributeData& InOldValue);

	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Inventory")
		float GetBaseMaxInventorySlotSize() const { return MaxInventorySlotSize.GetBaseValue(); };
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Inventory")
		float GetMaxInventorySlotSize() const { return MaxInventorySlotSize.GetCurrentValue(); };
#endif // MaxInventorySlotSize



#if 1 // IncomingAttributes, which only exists in server for DealDamage Calculation in PostGameplayEffectExecute
public:
	// Damage that ignore armor
	UPROPERTY(BlueprintReadOnly, Category = "Ability|AttributeSet|Incoming")
	FGameplayAttributeData IncomingDirectDamage = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, IncomingDirectDamage)
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Incoming")
	float GetIncomingDirectDamage() const { return IncomingDirectDamage.GetCurrentValue(); };

	UPROPERTY(BlueprintReadOnly, Category = "Ability|AttributeSet|Incoming")
	FGameplayAttributeData IncomingPhysicalDamage = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, IncomingPhysicalDamage)
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Incoming")
	float GetIncomingPhysicalDamage() const { return IncomingPhysicalDamage.GetCurrentValue(); };


	UPROPERTY(BlueprintReadOnly, Category = "Ability|AttributeSet|Incoming")
	FGameplayAttributeData IncomingMagicalDamage = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, IncomingMagicalDamage)
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Incoming")
	float GetIncomingMagicalDamage() const { return IncomingMagicalDamage.GetCurrentValue(); };


	UPROPERTY(BlueprintReadOnly, Category = "Ability|AttributeSet|Incoming")
	FGameplayAttributeData IncomingHealHealth = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, IncomingHealHealth)
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Incoming")
	float GetIncomingHealHealth() const { return IncomingHealHealth.GetCurrentValue(); };

	UPROPERTY(BlueprintReadOnly, Category = "Ability|AttributeSet|Incoming")
	FGameplayAttributeData IncomingHealMana = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, IncomingHealMana)
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Incoming")
	float GetIncomingHealMana() const { return IncomingHealMana.GetCurrentValue(); };


	UPROPERTY(BlueprintReadOnly, Category = "Ability|AttributeSet|Incoming")
	FGameplayAttributeData IncomingHealStamina = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, IncomingHealStamina)
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Incoming")
	float GetIncomingHealStamina() const { return IncomingHealStamina.GetCurrentValue(); };



	UPROPERTY(BlueprintReadOnly, Category = "Ability|AttributeSet|Incoming")
	FGameplayAttributeData IncomingExpGain = 0.0f;
	HORIZONABILITY_ATRIBUTE_ACCESSORS(UHorizonRPGDemoAttributeSet, IncomingExpGain)
	UFUNCTION(BlueprintPure, Category = "Ability|AttributeSet|Incoming")
	float GetIncomingExpGain() const { return IncomingExpGain.GetCurrentValue(); };

#endif // IncomingAttributes


private:
	float GetArmorPenetrationRatioFromAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent) const;
 public:
    virtual bool IsAlive() const { return bAlive; }
    virtual void SetAlive(bool bInAlive) { bAlive = bInAlive; }
 private:
    UPROPERTY(SaveGame)
	bool bAlive = true;
};
