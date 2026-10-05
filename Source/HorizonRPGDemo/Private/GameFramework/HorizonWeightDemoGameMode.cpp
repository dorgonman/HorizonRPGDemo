#include "GameFramework/HorizonWeightDemoGameMode.h"

#include "GameFramework/HorizonWeightDemoHUD.h"
#include "GameFramework/SpectatorPawn.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonWeightDemoGameMode)

AHorizonWeightDemoGameMode::AHorizonWeightDemoGameMode()
{
    DefaultPawnClass = ASpectatorPawn::StaticClass();
    HUDClass = AHorizonWeightDemoHUD::StaticClass();
}
