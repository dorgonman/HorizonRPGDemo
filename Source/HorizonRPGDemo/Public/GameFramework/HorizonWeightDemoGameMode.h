#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "HorizonWeightDemoGameMode.generated.h"

/** Isolated local showcase; the existing RPG Demo GameMode and startup maps remain available. */
UCLASS(Blueprintable)
class HORIZONRPGDEMO_API AHorizonWeightDemoGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    AHorizonWeightDemoGameMode();
};
