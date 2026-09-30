// Fill out your copyright notice in the Description page of Project Settings.


#include "HorizonRPGDemoAttributeSet.h"
#include "HorizonRPGDemoPrivate.h"

void UHorizonRPGDemoAttributeSet::OnInitialized()
{
    auto pOwningActor = Cast<AHorizonAbilityCharacter>(GetOwningActor());
    auto pAbilityComponent = GetOwningAbilitySystemComponent();
    if (pOwningActor && pAbilityComponent)
    {
        pAbilityComponent->SetNumericAttributeBase(GetLevelAttribute(), pOwningActor->InitialCharacterLevel);
        pAbilityComponent->SetNumericAttributeBase(GetMaxLevelAttribute(), pOwningActor->InitialMaxCharacterLevel);
    }
    Super::OnInitialized();
}

void UHorizonRPGDemoAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, Level, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, MaxLevel, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, Health, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, HealthRegenRate, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, HealthRegenAmount, COND_None, REPNOTIFY_Always);

    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, Mana, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, MaxMana, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, ManaRegenRate, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, ManaRegenAmount, COND_None, REPNOTIFY_Always);

    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, Stamina, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, MaxStamina, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, StaminaRegenRate, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, StaminaRegenAmount, COND_None, REPNOTIFY_Always);

    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, AttackDamage, COND_None, REPNOTIFY_Always);


    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, CriticalAttackDamageChance, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, CriticalAttackDamageRatio, COND_None, REPNOTIFY_Always);

    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, MagicDamage, COND_None, REPNOTIFY_Always);

    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, Defense, COND_None, REPNOTIFY_Always);


    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, Shield, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, MaxShield, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, ShieldRegenRate, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, ShieldRegenAmount, COND_None, REPNOTIFY_Always);


    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, Armor, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, ArmorPenetrationRatio, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, MaxArmor, COND_None, REPNOTIFY_Always);


    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, MagicPenetration, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, MagicResistance, COND_None, REPNOTIFY_Always);



    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, LevelExp, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, MaxLevelExp, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, KillerExpBounty, COND_None, REPNOTIFY_Always);

    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, InventorySlotSize, COND_None, REPNOTIFY_Always);
    DOREPLIFETIME_CONDITION_NOTIFY(UHorizonRPGDemoAttributeSet, MaxInventorySlotSize, COND_None, REPNOTIFY_Always);
}

void UHorizonRPGDemoAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& InAttribute, float& OutNewValue) const
{

    Super::PreAttributeBaseChange(InAttribute, OutNewValue);
    if (InAttribute == GetHealthAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetBaseMaxHealth());
    }
    else if (InAttribute == GetManaAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetBaseMaxMana());
    }
    else if (InAttribute == GetStaminaAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetBaseMaxStamina());
    }
    else if (InAttribute == GetShieldAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetBaseMaxShield());
    }
    else if (InAttribute == GetArmorAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetBaseMaxArmor());
    }
    else if (InAttribute == GetLevelExpAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetBaseMaxLevelExp());
    }
    else if (InAttribute == GetIncomingHealHealthAttribute())
    {
        OutNewValue = FMath::CeilToFloat(OutNewValue);
        if (GetBaseHealth() == GetBaseMaxHealth())
        {
            OutNewValue = 0.0f;
        }
    }
    else if (InAttribute == GetIncomingHealManaAttribute())
    {
        OutNewValue = FMath::CeilToFloat(OutNewValue);
        if (GetBaseMana() == GetBaseMaxMana())
        {
            OutNewValue = 0.0f;
        }
    }
    else if (InAttribute == GetIncomingHealStaminaAttribute())
    {
        OutNewValue = FMath::CeilToFloat(OutNewValue);
        if (GetBaseStamina() == GetBaseMaxStamina())
        {
            OutNewValue = 0.0f;
        }
    }
    else if (InAttribute == GetIncomingExpGainAttribute())
    {
        OutNewValue = FMath::CeilToFloat(OutNewValue);
        if (GetLevel() == GetMaxLevel())
        {
            OutNewValue = 0.0f;
        }
    }
    else if (InAttribute == GetInventorySlotSizeAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetBaseMaxInventorySlotSize());
    }
    else if (InAttribute == GetIncomingDirectDamageAttribute() ||
        InAttribute == GetIncomingPhysicalDamageAttribute() ||
        InAttribute == GetIncomingMagicalDamageAttribute())
    {
        OutNewValue = FMath::CeilToFloat(OutNewValue);
        if (!GetDefault<UHorizonRPGSetting>()->bApplyDamageToDyingTarget)
        {
            // Apply IncomingDamage only if Character is Alive, or remove damage value here.
            if (!IsAlive())
            {
                OutNewValue = 0.0f;
            }
        }
    }
    //else
    //{
    //	const FGameplayAttributeData* pAttributeData = InAttribute.GetGameplayAttributeData(this);
    //	if(pAttributeData)
    //	{
    //		OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, pAttributeData->GetBaseValue());
    //	}
    //}
}



void UHorizonRPGDemoAttributeSet::PreAttributeChange(const FGameplayAttribute& InAttribute, float& OutNewValue)
{
    Super::PreAttributeChange(InAttribute, OutNewValue);
    if (InAttribute == GetHealthAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetMaxHealth());
    }
    else if (InAttribute == GetManaAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetMaxMana());
    }
    else if (InAttribute == GetStaminaAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetMaxStamina());
    }
    else if (InAttribute == GetShieldAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetMaxShield());
    }
    else if (InAttribute == GetArmorAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetMaxArmor());
    }
    else if (InAttribute == GetInventorySlotSizeAttribute())
    {
        OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, GetMaxInventorySlotSize());
    }
    //const FGameplayAttributeData* pAttributeData = InAttribute.GetGameplayAttributeData(this);
    //if (pAttributeData)
    //{
    //	OutNewValue = FMath::Clamp(FMath::CeilToFloat(OutNewValue), 0.0f, pAttributeData->GetCurrentValue());
    //}

}

void UHorizonRPGDemoAttributeSet::PostAttributeChange(const FGameplayAttribute& InAttribute, float InOldValue, float InNewValue)
{
    Super::PostAttributeChange(InAttribute, InOldValue, InNewValue);

    EHorizonAbilityAttributeChangePolicy currentValueInitPolicy = EHorizonAbilityAttributeChangePolicy::CurrentValueResetToNewMax;
    if (IsInitialized())
    {
        currentValueInitPolicy = GetDefault<UHorizonAbilitySetting>()->CurrentValueInitPolicy;
    }

    if (InAttribute == GetMaxHealthAttribute())
    {
        SetHealth(GetAdjustedCurrentValue(currentValueInitPolicy, GetHealth(), InOldValue, InNewValue));
    }
    else if (InAttribute == GetMaxManaAttribute())
    {
        SetMana(GetAdjustedCurrentValue(currentValueInitPolicy, GetMana(), InOldValue, InNewValue));
    }
    else if (InAttribute == GetMaxStaminaAttribute())
    {
        SetStamina(GetAdjustedCurrentValue(currentValueInitPolicy, GetStamina(), InOldValue, InNewValue));
    }
    else if (InAttribute == GetMaxArmorAttribute())
    {
        SetArmor(GetAdjustedCurrentValue(currentValueInitPolicy, GetArmor(), InOldValue, InNewValue));
    }
    else if (InAttribute == GetMaxShieldAttribute())
    {
        SetShield(GetAdjustedCurrentValue(currentValueInitPolicy, GetShield(), InOldValue, InNewValue));
    }
    else if (InAttribute == GetMaxLevelExpAttribute())
    {
        SetLevelExp(0);
    }
    else if (InAttribute == GetInventorySlotSizeAttribute())
    {
        UHorizonInventorySlotBasedManagerComponent* pInventoryManager = nullptr;
        auto pOwningPawn = Cast<APawn>(GetOwningActor());
        if (pOwningPawn)
        {
            // Try to find InventoryManager from PlayerState
            pInventoryManager = UHorizonInventorySlotBasedLibrary::GetInventoryManager(pOwningPawn->GetPlayerState());
        }
        else
        {
            // Try to find InventoryManager from Owner
            pInventoryManager = UHorizonInventorySlotBasedLibrary::GetInventoryManager(GetOwningActor());
        }

        if (pInventoryManager)
        {
			// The attribute has already changed. Controlled equipment requests admit
			// capacity before the effect; other GAS changes are reconciliation only.
			pInventoryManager->ObserveEffectiveInventorySlotSize(GetInventorySlotSize());
        }

    }

}


void UHorizonRPGDemoAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& InData)
{

    if (IsIncomingAttribute(InData))
    {
        FHorizonAbilityEffectModCallbackData callbackData;
        const FGameplayEffectContextHandle& effectContext = InData.EffectSpec.GetEffectContext();
        callbackData.InstigatorAbilitySystemComponent = effectContext.GetInstigatorAbilitySystemComponent();
        callbackData.TargetAbilitySystemComponent = &InData.Target;
        callbackData.Target = callbackData.TargetAbilitySystemComponent->AbilityActorInfo->AvatarActor.Get();
        callbackData.Instigator = effectContext.GetInstigator();
        callbackData.EvaluatedData = InData.EvaluatedData;
        callbackData.EffectSpec = InData.EffectSpec;

        if (callbackData.Instigator)
        {
            callbackData.InstigatorController = callbackData.Instigator->GetInstigatorController();

            // if InstigatorAbilitySystemComponent not exits, try find one from DamageCauser
            if (!callbackData.InstigatorAbilitySystemComponent)
            {
                callbackData.InstigatorAbilitySystemComponent =
                    UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(callbackData.Instigator, true);
            }
        }

        if (InData.EvaluatedData.Attribute == GetIncomingPhysicalDamageAttribute())
        {
            DealPhysicalDamage(callbackData, InData);
        }
        else if (InData.EvaluatedData.Attribute == GetIncomingMagicalDamageAttribute())
        {
            DealMagicalDamage(callbackData, InData);
        }
        else if (InData.EvaluatedData.Attribute == GetIncomingDirectDamageAttribute())
        {
            DealDirectDamage(callbackData, InData);
        }
        else if (InData.EvaluatedData.Attribute == GetIncomingHealHealthAttribute())
        {
            DealHealHealth(callbackData, InData);
        }
        else if (InData.EvaluatedData.Attribute == GetIncomingHealManaAttribute())
        {
            DealHealMana(callbackData, InData);
        }
        else if (InData.EvaluatedData.Attribute == GetIncomingHealStaminaAttribute())
        {
            DealHealStamina(callbackData, InData);
        }
        else if (InData.EvaluatedData.Attribute == GetIncomingExpGainAttribute())
        {
            DealGainExp(callbackData, InData);
        }
    }
}


float UHorizonRPGDemoAttributeSet::GetArmorPenetrationRatioFromAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent) const
{
    float result = 0.0f;
    auto pInstigatorAbilitySystemComponent = Cast<UHorizonAbilitySystemComponent>(InAbilitySystemComponent);
    ensure(pInstigatorAbilitySystemComponent);
    if (pInstigatorAbilitySystemComponent)
    {
        auto pAttributeSet = Cast<UHorizonRPGDemoAttributeSet>(pInstigatorAbilitySystemComponent->GetOrCreateAttributeSet());
        ensure(pAttributeSet);
        if (pAttributeSet)
        {
            result = pAttributeSet->GetArmorPenetrationRatio();
        }
    }
    return result;
}

bool UHorizonRPGDemoAttributeSet::IsIncomingAttribute(const FGameplayEffectModCallbackData& InData) const
{
    return InData.EvaluatedData.Attribute == GetIncomingPhysicalDamageAttribute() ||
        InData.EvaluatedData.Attribute == GetIncomingMagicalDamageAttribute() ||
        InData.EvaluatedData.Attribute == GetIncomingDirectDamageAttribute() ||
        InData.EvaluatedData.Attribute == GetIncomingHealHealthAttribute() ||
        InData.EvaluatedData.Attribute == GetIncomingHealManaAttribute() ||
        InData.EvaluatedData.Attribute == GetIncomingHealStaminaAttribute() ||
        InData.EvaluatedData.Attribute == GetIncomingExpGainAttribute();
}


void UHorizonRPGDemoAttributeSet::DealDirectDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData,
    const FGameplayEffectModCallbackData& InRawCallbackData)
{
    const float incomingDamage = GetIncomingDirectDamage();
    SetIncomingDirectDamage(0.f);

    if (InCallbackData.Target)
    {
        FDamageEvent damageEvent{ UDamageType::StaticClass() };
        float directDamage = InCallbackData.Target->TakeDamage(incomingDamage, damageEvent, InCallbackData.InstigatorController, InCallbackData.Instigator);

        if (directDamage > 0)
        {
            const float newHealth = GetHealth() - directDamage;
            SetHealth(FMath::Clamp(newHealth, 0.0f, GetMaxHealth()));
            OnDealDirectDamage(InCallbackData, directDamage);
        }
    }
}

void UHorizonRPGDemoAttributeSet::OnDealDirectDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDirectDamage)
{
    if (InDirectDamage > 0)
    {
        DoDirectDamagedActionEvent.Broadcast(InCallbackData, InDirectDamage);
        DoDirectDamagedActionEventNative.Broadcast(InCallbackData, InDirectDamage);
        OnDealDamagedAction(InCallbackData);
    }
}

void UHorizonRPGDemoAttributeSet::DealPhysicalDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData, const FGameplayEffectModCallbackData& InRawCallbackData)
{
    const float incomingDamage = GetIncomingPhysicalDamage();
    SetIncomingPhysicalDamage(0.f);

    if (InCallbackData.Target)
    {
        FDamageEvent damageEvent{ UDamageType::StaticClass() };
        float actualDamage = InCallbackData.Target->TakeDamage(incomingDamage, damageEvent,
            InCallbackData.InstigatorController, InCallbackData.Instigator);

        if (actualDamage > 0)
        {
            // Apply Damage to Shield first
            float shieldDamage = actualDamage;
            {
                float currentShield = GetShield();
                float newShield = currentShield - shieldDamage;
                if (newShield >= 0)
                {
                    SetShield(newShield);
                }
                else
                {
                    // damage larger than currentShiled, so remain damage goes into directDamage
                    shieldDamage = currentShield;
                    float remainingDamage = FMath::Abs(newShield);
                    actualDamage = remainingDamage;
                    SetShield(0);
                }

            }




            float armorDamage = 0.0f;
            // Then apply damage to armor
            {
                float currentArmor = GetArmor();
                float armorPenetrationRatio = GetArmorPenetrationRatioFromAbilitySystem(InCallbackData.InstigatorAbilitySystemComponent);
                if (currentArmor > 0 && armorPenetrationRatio <= 1.0)
                {
                    armorDamage = FMath::Floor((actualDamage * armorPenetrationRatio) + 0.5f);
                    actualDamage -= armorDamage;
                }


                if (armorDamage > 0)
                {
                    float newArmor = currentArmor - armorDamage;
                    if (newArmor >= 0)
                    {
                        SetArmor(newArmor);
                    }
                    else
                    {
                        // armorDamage larger than currentArmor, so remain damage goes into directDamage
                        armorDamage = currentArmor;
                        float remainingDamage = FMath::Abs(newArmor);
                        actualDamage += remainingDamage;
                        SetArmor(0);
                    }
                }
            }

            if (actualDamage > 0)
            {
                float newHealth = GetHealth() - actualDamage;
                SetHealth(FMath::Clamp(newHealth, 0.0f, GetMaxHealth()));
            }

            if (actualDamage > 0 || shieldDamage > 0 || armorDamage > 0)
            {
                OnDealPhysicalDamage(InCallbackData, actualDamage, shieldDamage + armorDamage);
            }

        }
    }
}

void UHorizonRPGDemoAttributeSet::OnDealPhysicalDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData,
    float InDirectDamage, float InMetaDamage)
{
    if (InDirectDamage > 0 || InMetaDamage > 0)
    {
        DoPhysicalDamagedActionEvent.Broadcast(InCallbackData, InDirectDamage, InMetaDamage);
        DoPhysicalDamagedActionEventNative.Broadcast(InCallbackData, InDirectDamage, InMetaDamage);
        OnDealDamagedAction(InCallbackData);
    }
}

void UHorizonRPGDemoAttributeSet::DealMagicalDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData, const FGameplayEffectModCallbackData& InRawCallbackData)
{

    const float incomingDamage = GetIncomingMagicalDamage();
    SetIncomingMagicalDamage(0.f);

    if (InCallbackData.Target)
    {
        // TODO: Implement DamageType: FPointDamageEvent, FRadialDamageEvent
        FDamageEvent damageEvent{ UDamageType::StaticClass() };
        float actualDamage = InCallbackData.Target->TakeDamage(incomingDamage, damageEvent,
            InCallbackData.InstigatorController, InCallbackData.Instigator);
        if (actualDamage > 0)
        {
            float magicPenetration = 0.0f;
            float magicResistance = GetMagicResistance();

            auto pInstigatorAbilitySystemComponent =
                Cast<UHorizonAbilitySystemComponent>(InCallbackData.InstigatorAbilitySystemComponent);
            ensure(pInstigatorAbilitySystemComponent);
            if (pInstigatorAbilitySystemComponent)
            {
                auto pAttributeSet = Cast<UHorizonRPGDemoAttributeSet>(pInstigatorAbilitySystemComponent->GetOrCreateAttributeSet());
                ensure(pAttributeSet);
                if (pAttributeSet)
                {
                    magicPenetration = pAttributeSet->GetMagicPenetration();
                }
            }

            if (magicResistance > magicPenetration)
            {
                actualDamage = actualDamage * 0.5f;
            }


            if (actualDamage > 0)
            {
                float newHealth = GetHealth() - actualDamage;
                SetHealth(FMath::Clamp(newHealth, 0.0f, GetMaxHealth()));
                OnDealMagicalDamage(InCallbackData, actualDamage);
            }


        }

    }
}

void UHorizonRPGDemoAttributeSet::OnDealMagicalDamage(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDirectDamage)
{
    if (InDirectDamage > 0)
    {

        DoMagicalDamagedActionEvent.Broadcast(InCallbackData, InDirectDamage);
        DoMagicalDamagedActionEventNative.Broadcast(InCallbackData, InDirectDamage);
        OnDealDamagedAction(InCallbackData);
    }

}

void UHorizonRPGDemoAttributeSet::OnDealDamagedAction(const FHorizonAbilityEffectModCallbackData& InCallbackData)
{
    DoDamagedActionEvent.Broadcast(InCallbackData);
    DoDamagedActionEventNative.Broadcast(InCallbackData);

    if (GetHealth() <= 0)
    {

        DoDeathActionEvent.Broadcast(InCallbackData);
        DoDeathActionEventNative.Broadcast(InCallbackData);
        SetAlive(false);
    }

}

void UHorizonRPGDemoAttributeSet::DealHealHealth(const FHorizonAbilityEffectModCallbackData& InCallbackData,
    const FGameplayEffectModCallbackData& InRawCallbackData)
{

    const float incomingHeal = GetIncomingHealHealth();
    SetIncomingHealHealth(0.f);

    if (InCallbackData.Target)
    {

        if (incomingHeal > 0)
        {
            const float oldValue = GetHealth();
            SetHealth(FMath::Clamp(oldValue + incomingHeal, 0.0f, GetMaxHealth()));
            const float newValue = GetHealth();
            const float healing = newValue - oldValue;
            DoDealHealHealth(InCallbackData, healing);

        }
    }

}



void UHorizonRPGDemoAttributeSet::DoDealHealHealth(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal)
{
    if (InHeal > 0)
    {
        auto pTarget = InCallbackData.Target;
        if (IsAlive())
        {
            DoHealHealthActionEvent.Broadcast(InCallbackData, InHeal);
            DoHealHealthActionEventNative.Broadcast(InCallbackData, InHeal);
        }


    }
}

void UHorizonRPGDemoAttributeSet::DealHealMana(const FHorizonAbilityEffectModCallbackData& InCallbackData,
    const FGameplayEffectModCallbackData& InRawCallbackData)
{
    const float incomingHeal = GetIncomingHealMana();
    SetIncomingHealMana(0.f);

    if (InCallbackData.Target)
    {

        if (incomingHeal > 0)
        {
            const float oldValue = GetMana();
            SetMana(FMath::Clamp(oldValue + incomingHeal, 0.0f, GetMaxMana()));
            const float newValue = GetMana();
            const float healing = newValue - oldValue;
            DoDealHealMana(InCallbackData, healing);

        }
    }
}

void UHorizonRPGDemoAttributeSet::DoDealHealMana(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal)
{
    if (InHeal > 0)
    {
        auto pTarget = InCallbackData.Target;
        if (IsAlive())
        {
            DoHealManaActionEvent.Broadcast(InCallbackData, InHeal);
            DoHealManaActionEventNative.Broadcast(InCallbackData, InHeal);
        }

    }
}

void UHorizonRPGDemoAttributeSet::DealHealStamina(const FHorizonAbilityEffectModCallbackData& InCallbackData,
    const FGameplayEffectModCallbackData& InRawCallbackData)
{
    const float incomingHeal = GetIncomingHealStamina();
    SetIncomingHealStamina(0.f);

    if (InCallbackData.Target)
    {

        if (incomingHeal > 0)
        {
            const float oldValue = GetStamina();
            SetStamina(FMath::Clamp(oldValue + incomingHeal, 0.0f, GetMaxStamina()));
            const float newValue = GetStamina();
            const float healing = newValue - oldValue;
            DoDealHealStamina(InCallbackData, healing);

        }
    }
}



void UHorizonRPGDemoAttributeSet::DoDealHealStamina(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal)
{
    if (InHeal > 0)
    {
        auto pTarget = InCallbackData.Target;
        if (IsAlive())
        {
            DoHealStaminaActionEvent.Broadcast(InCallbackData, InHeal);
            DoHealStaminaActionEventNative.Broadcast(InCallbackData, InHeal);

        }
    }
}

void UHorizonRPGDemoAttributeSet::DealGainExp(const FHorizonAbilityEffectModCallbackData& InCallbackData, const FGameplayEffectModCallbackData& InRawCallbackData)
{
    float incomingExpGain = GetIncomingExpGain();
    SetIncomingExpGain(0);
    int32 oldLevel = GetLevel();
    DealGainExpRecursively(InCallbackData, incomingExpGain);
    int32 newLevel = GetLevel();

    if (oldLevel != newLevel)
    {
        DoLevelUpActionEvent.Broadcast(InCallbackData, oldLevel, newLevel);
        DoLevelUpActionEventNative.Broadcast(InCallbackData, oldLevel, newLevel);

    }

}

void UHorizonRPGDemoAttributeSet::DealGainExpRecursively(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InGainExp)
{
    if (InGainExp > 0)
    {
        const float oldValue = GetLevelExp();
        SetLevelExp(FMath::Clamp(oldValue + InGainExp, 0.0f, GetMaxLevelExp()));
        const float newValue = GetLevelExp();
        const float consumedExp = newValue - oldValue;
        float remainGainExp = InGainExp - consumedExp;
        if (GetLevel() == GetMaxLevel())
        {
            remainGainExp = 0.0f;
        }
        else
        {
            if (newValue == GetMaxLevelExp())
            {
                SetLevelExp(0);
                auto pAbilitySystem = Cast<UHorizonAbilitySystemComponent>(InCallbackData.TargetAbilitySystemComponent);
                if (pAbilitySystem)
                {
                    pAbilitySystem->InitializeAttributes(GetLevel() + 1, GetMaxLevel());
                }
            }

            if (remainGainExp != 0)
            {
                DealGainExpRecursively(InCallbackData, remainGainExp);
            }
        }
    }
}



void UHorizonRPGDemoAttributeSet::OnRep_Level(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, Level, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_MaxLevel(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, MaxLevel, InOldValue);
}


void UHorizonRPGDemoAttributeSet::OnRep_Health(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, Health, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, MaxHealth, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_HealthRegenRate(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, HealthRegenRate, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_HealthRegenAmount(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, HealthRegenAmount, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_Mana(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, Mana, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_MaxMana(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, MaxMana, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_ManaRegenRate(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, ManaRegenRate, InOldValue);
}


void UHorizonRPGDemoAttributeSet::OnRep_ManaRegenAmount(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, ManaRegenAmount, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_Stamina(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, Stamina, InOldValue);
}


void UHorizonRPGDemoAttributeSet::OnRep_MaxStamina(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, MaxStamina, InOldValue);
}


void UHorizonRPGDemoAttributeSet::OnRep_StaminaRegenRate(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, StaminaRegenRate, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_StaminaRegenAmount(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, StaminaRegenAmount, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_AttackDamage(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, AttackDamage, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_CriticalAttackDamageChance(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, CriticalAttackDamageChance, InOldValue);
}


void UHorizonRPGDemoAttributeSet::OnRep_CriticalAttackDamageRatio(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, CriticalAttackDamageRatio, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_MagicDamage(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, MagicDamage, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_Defense(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, Defense, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_Armor(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, Armor, InOldValue);
}


void UHorizonRPGDemoAttributeSet::OnRep_MaxArmor(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, MaxArmor, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_ArmorPenetrationRatio(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, ArmorPenetrationRatio, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_Shield(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, Shield, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_MaxShield(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, MaxShield, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_ShieldRegenRate(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, ShieldRegenRate, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_ShieldRegenAmount(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, ShieldRegenAmount, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_MagicPenetration(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, MagicPenetration, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_MagicResistance(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, MagicResistance, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_LevelExp(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, LevelExp, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_MaxLevelExp(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, MaxLevelExp, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_KillerExpBounty(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, KillerExpBounty, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_InventorySlotSize(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, InventorySlotSize, InOldValue);
}

void UHorizonRPGDemoAttributeSet::OnRep_MaxInventorySlotSize(const FGameplayAttributeData& InOldValue)
{
    GAMEPLAYATTRIBUTE_REPNOTIFY(UHorizonRPGDemoAttributeSet, MaxInventorySlotSize, InOldValue);
}
