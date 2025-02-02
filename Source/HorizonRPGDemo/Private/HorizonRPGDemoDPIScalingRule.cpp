// Fill out your copyright notice in the Description page of Project Settings.


#include "HorizonRPGDemoDPIScalingRule.h"
#include "Engine/UserInterfaceSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonRPGDemoDPIScalingRule)

float UHorizonRPGDemoDPIScalingRule::GetDPIScaleBasedOnSize(FIntPoint Size) const
{
	if (Size.X > 0 && Size.Y > 0)
	{
		auto pSetting = GetDefault<UUserInterfaceSettings>();
		float ax = Size.X / (float)pSetting->DesignScreenSize.X;
		float ay = Size.Y / (float)pSetting->DesignScreenSize.Y;
		return FMath::Min(ax, ay);
	}
	return 1.f;
}
