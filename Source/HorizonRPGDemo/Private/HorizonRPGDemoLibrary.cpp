// Fill out your copyright notice in the Description page of Project Settings.


#include "HorizonRPGDemoLibrary.h"
#include "InstancedStruct.h"

bool UHorizonRPGDemoLibrary::GetItemFragment(const FInstancedStruct& InInstancedStruct, FHorizonRPGDemoGameItemTableRowFragment& OutFragment)
{
	bool bResult = false;
	const auto pFragment = InInstancedStruct.GetPtr<FHorizonRPGDemoGameItemTableRowFragment>();
	if(pFragment)
	{
		OutFragment = *pFragment;
		bResult = true;
	}
	return bResult;
}

float UHorizonRPGDemoLibrary::GetItemPrice(const FInstancedStruct& InInstancedStruct)
{
	float result = 0.0f;
	FHorizonRPGDemoGameItemTableRowFragment fragment;
	bool bSuccess = GetItemFragment(InInstancedStruct, fragment);
	if(bSuccess)
	{
		result = fragment.ItemPrice;
	}

	return result;
}
