// Fill out your copyright notice in the Description page of Project Settings.


#include "HorizonRPGDemoGameplayCueTranslator.h"
#include "HorizonRPGDemoPrivate.h"
#include "Engine/ObjectLibrary.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Character.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonRPGDemoGameplayCueTranslator)


static TMap<FName, int32> GSwapIndexMap;

void UHorizonRPGDemoGameplayCueTranslator::GetTranslationNameSpawns(TArray<FGameplayCueTranslationNameSwap>& SwapList) const
{
	int32 startIndex = 0;
	GetTranslationNameSpawns_Character(startIndex, SwapList);
}

void UHorizonRPGDemoGameplayCueTranslator::GetTranslationNameSpawns_Character(int& StartIndex, TArray<FGameplayCueTranslationNameSwap>& SwapList) const
{
	static const FString searchPath = FString::Printf(TEXT("/Game/_%s/_Character"), *FString(FApp::GetProjectName()));
	UObjectLibrary* ObjectLibrary = UObjectLibrary::CreateLibrary(ACharacter::StaticClass(), true, GIsEditor);
	if (ObjectLibrary != nullptr)
	{
		int32 numOfAssetDatas = ObjectLibrary->LoadBlueprintAssetDataFromPath(searchPath);

		TArray<FAssetData> assetDatas;
		ObjectLibrary->GetAssetDataList(assetDatas);
		for (int32 i = 0; i < assetDatas.Num(); ++i) {
			auto& item = assetDatas[i];
			FString name = item.AssetName.ToString();
			name.RemoveFromStart(TEXT("BP_"));

			FString tmpStr = item.GetObjectPathString();
			tmpStr.RemoveFromStart(searchPath);
			TArray<FString> folderNameList;
			tmpStr.ParseIntoArray(folderNameList, TEXT("/"));

			FGameplayCueTranslationNameSwap nameSwap;
			nameSwap.FromName = FName(TEXT("_Base"));
			if(folderNameList.Num() >= 2)
			{
	/*			nameSwap.ToNames.Add(FName(TEXT("Character")));*/
				nameSwap.ToNames.Add(*folderNameList[0]);
				nameSwap.ToNames.Add(*folderNameList[1]);
			}
			else
			{
				//nameSwap.ToNames.Add(FName(TEXT("Character")));
				nameSwap.ToNames.Add(*name);
			}
#if WITH_EDITOR
			nameSwap.EditorData.Enabled = true;
			nameSwap.EditorData.EditorDescription = *FString::Printf(TEXT("%s.%s"), TEXT("Character"), *name);
#endif
			SwapList.Add(MoveTemp(nameSwap));
			GSwapIndexMap.FindOrAdd(*name) = i + StartIndex;
		}
		StartIndex += assetDatas.Num();
	}
}


int32 UHorizonRPGDemoGameplayCueTranslator::GameplayCueToTranslationIndex(const FName& TagName, AActor* TargetActor, const FGameplayCueParameters& Parameters) const
{
	int32 result = INDEX_NONE;
	if (TargetActor)
	{
		auto pCharacter = Cast<ACharacter>(TargetActor);
		if (pCharacter)
		{
			auto name = TargetActor->GetClass()->GetName();
			name.RemoveFromStart(TEXT("BP_"));
			name.RemoveFromEnd(TEXT("_C"), ESearchCase::CaseSensitive);
			auto foundIndex = GSwapIndexMap.Find(*name);
			if (foundIndex)
			{
				result = *foundIndex;
			}
		}

		auto pGameState = Cast<AGameStateBase>(TargetActor);
		if (pGameState)
		{
			auto pPhysMat = Parameters.EffectContext.GetHitResult()->PhysMaterial;
			auto name = pPhysMat->GetFName();
			auto foundIndex = GSwapIndexMap.Find(name);
			if (foundIndex)
			{
				result = *foundIndex;
			}
		}
	}



	return result;
}

