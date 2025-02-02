// Fill out your copyright notice in the Description page of Project Settings.


#include "GameFramework/HorizonRPGDemoCharacter.h"
#include "HorizonRPGDemoPrivate.h"
#include "HorizonRPGDemoAttributeSet.h"


#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonRPGDemoCharacter)


AHorizonRPGDemoCharacter::AHorizonRPGDemoCharacter(const FObjectInitializer& ObjectInitializer /*= FObjectInitializer::Get()*/)
	: Super(ObjectInitializer)
{
    AbilitySystemComponent->AttributeSetClassList.AddUnique(UHorizonRPGDemoAttributeSet::StaticClass());
}


#if 1 // CharacterOverride
void AHorizonRPGDemoCharacter::BeginPlay()
{
	Super::BeginPlay();
    // Delay to initialize ability callback
    FTimerHandle TimerHandle;
    GetWorldTimerManager().SetTimer(TimerHandle, this, &ThisClass::InitializeAbilityCallback, 0.1f, false);
}


void AHorizonRPGDemoCharacter::EndPlay(const EEndPlayReason::Type InEndPlayReason)
{
	UHorizonRPGDemoAttributeSet* pAttributeSet = GetRPGDemoAttributeSet();
	if (pAttributeSet)
	{
		pAttributeSet->DoDirectDamagedActionEventNative.Remove(DoDirectDamagedActionDelegateHandle);
		pAttributeSet->DoPhysicalDamagedActionEventNative.Remove(DoPhysicalDamagedActionDelegateHandle);
		pAttributeSet->DoMagicalDamagedActionEventNative.Remove(DoMagicalDamagedActionDelegateHandle);
		pAttributeSet->DoDamagedActionEventNative.Remove(DoDamagedActionDelegateHandle);
		pAttributeSet->DoDeathActionEventNative.Remove(DoDamagedActionDelegateHandle);
		pAttributeSet->DoHealHealthActionEventNative.Remove(DoHealHealthActionDelegateHandle);
		pAttributeSet->DoHealManaActionEventNative.Remove(DoHealManaActionDelegateHandle);
		pAttributeSet->DoHealStaminaActionEventNative.Remove(DoHealStaminaActionDelegateHandle);
		pAttributeSet->DoLevelUpActionEventNative.Remove(DoLevelUpActionDelegateHandle);
		
	}
	Super::EndPlay(InEndPlayReason);
}




int32 AHorizonRPGDemoCharacter::GetCharacterLevel() const
{
    int32 result = Super::GetCharacterLevel();
    const UHorizonRPGDemoAttributeSet* pAttributeSet = Cast<UHorizonRPGDemoAttributeSet>(GetAttributeSet());
    if (pAttributeSet && pAttributeSet->IsInitialized())
    {
        result = pAttributeSet->GetLevel();
    }
    return result;
}

#endif // CharacterOverride

bool AHorizonRPGDemoCharacter::IsAlive() const
{
	bool bResult = true;
	UHorizonRPGDemoAttributeSet* pAttributeSet = GetRPGDemoAttributeSet();
	if(pAttributeSet)
	{
		bResult = pAttributeSet->IsAlive();
	}
	return bResult;
}

#if 1 // DoCharacterAction

void AHorizonRPGDemoCharacter::InitializeAbilityCallback()
{
    // check if has authority
    if (GetLocalRole() != ROLE_Authority)
    {
        return;
    }
    ApplyStartupEffect();

    UHorizonRPGDemoAttributeSet* pAttributeSet = GetOrCreateRPGDemoAttributeSet();
    if (pAttributeSet)
    {
        DoDirectDamagedActionDelegateHandle =
            pAttributeSet->DoDirectDamagedActionEventNative.AddUObject(this,
                &ThisClass::DoDirectDamagedAction);

        DoPhysicalDamagedActionDelegateHandle =
            pAttributeSet->DoPhysicalDamagedActionEventNative.AddUObject(this,
                &ThisClass::DoPhysicalDamagedAction);

        DoMagicalDamagedActionDelegateHandle =
            pAttributeSet->DoMagicalDamagedActionEventNative.AddUObject(this,
                &ThisClass::DoMagicalDamagedAction);

        DoDamagedActionDelegateHandle =
            pAttributeSet->DoDamagedActionEventNative.AddUObject(this,
                &ThisClass::DoDamagedAction);


        DoDamagedActionDelegateHandle =
            pAttributeSet->DoDeathActionEventNative.AddUObject(this,
                &ThisClass::DoDeathAction);

        DoHealHealthActionDelegateHandle =
            pAttributeSet->DoHealHealthActionEventNative.AddUObject(this,
                &ThisClass::DoHealHealthAction);

        DoHealManaActionDelegateHandle =
            pAttributeSet->DoHealManaActionEventNative.AddUObject(this,
                &ThisClass::DoHealManaAction);

        DoHealStaminaActionDelegateHandle =
            pAttributeSet->DoHealStaminaActionEventNative.AddUObject(this,
                &ThisClass::DoHealStaminaAction);

        DoLevelUpActionDelegateHandle =
            pAttributeSet->DoLevelUpActionEventNative.AddUObject(this,
                &ThisClass::DoLevelUpAction);
    }

}






void AHorizonRPGDemoCharacter::DoDirectDamagedAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDamage)
{
	ensure(InCallbackData.Target == this);
	if (InCallbackData.Target == this)
	{
		BP_DoDirectDamagedAction(InCallbackData, InDamage);
	}
}

void AHorizonRPGDemoCharacter::DoPhysicalDamagedAction(const FHorizonAbilityEffectModCallbackData& InCallbackData,
													float InDamage, float InMetaDamage)
{
	ensure(InCallbackData.Target == this);
	if (InCallbackData.Target == this)
	{
		BP_DoPhysicalDamagedAction(InCallbackData, InDamage, InMetaDamage);
	}
}


void AHorizonRPGDemoCharacter::DoMagicalDamagedAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InDamage)
{
	ensure(InCallbackData.Target == this);
	if (InCallbackData.Target == this)
	{
		BP_DoMagicalDamagedAction(InCallbackData, InDamage);
	}
}


void AHorizonRPGDemoCharacter::DoHealHealthAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal)
{
	ensure(InCallbackData.Target == this);
	if (InCallbackData.Target == this)
	{
		BP_DoHealHealthAction(InCallbackData, InHeal);
	}
}


void AHorizonRPGDemoCharacter::DoHealManaAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal)
{
	ensure(InCallbackData.Target == this);
	if (InCallbackData.Target == this)
	{
		BP_DoHealManaAction(InCallbackData, InHeal);
	}
}


void AHorizonRPGDemoCharacter::DoHealStaminaAction(const FHorizonAbilityEffectModCallbackData& InCallbackData, float InHeal)
{
	ensure(InCallbackData.Target == this);
	if (InCallbackData.Target == this)
	{
		BP_DoHealStaminaAction(InCallbackData, InHeal);
	}
}

#endif // DoCharacterAction


#if 1 // Ability


UHorizonRPGDemoAttributeSet* AHorizonRPGDemoCharacter::GetOrCreateRPGDemoAttributeSet()
{
	return const_cast<UHorizonRPGDemoAttributeSet*>(Cast<UHorizonRPGDemoAttributeSet>(GetOrCreateAttributeSet()));
}

UHorizonRPGDemoAttributeSet* AHorizonRPGDemoCharacter::GetRPGDemoAttributeSet() const
{
	return const_cast<UHorizonRPGDemoAttributeSet*>(Cast<UHorizonRPGDemoAttributeSet>(GetAttributeSet()));
}



#endif // Ability