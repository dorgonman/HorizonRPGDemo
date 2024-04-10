// Fill out your copyright notice in the Description page of Project Settings.


#include "HorizonRPGDemoSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Widget/HorizonInventoryGridBasedPanelWidget.h"

// Engine.Engine
#include "UnrealClient.h"

// Engine.CoreUObject
#include "UObject/UObjectIterator.h"

void UHorizonRPGDemoSubsystem::Initialize(FSubsystemCollectionBase& InCollection)
{
	Super::Initialize(InCollection);
	FViewport::ViewportResizedEvent.AddWeakLambda(this, [](FViewport* InViewport, uint32 ResizeCode)
	{
		// Resize GameItemWidget
		for (TObjectIterator<UHorizonInventoryGridBasedPanelWidget> it; it; ++it)
		{
			it->SynchronizeProperties();
		}
	});

}
