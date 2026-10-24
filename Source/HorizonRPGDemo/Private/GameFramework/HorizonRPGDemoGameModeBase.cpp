// Copyright Epic Games, Inc. All Rights Reserved.


#include "GameFramework/HorizonRPGDemoGameModeBase.h"
#include "HorizonRPGDemoPrivate.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonRPGDemoGameModeBase)

#if WITH_DEV_AUTOMATION_TESTS
AHorizonRPGDemoGameModeBase::FDLCAdmissionObserved AHorizonRPGDemoGameModeBase::OnDLCAdmissionObserved;
#endif

void AHorizonRPGDemoGameModeBase::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    DLCSessionProfile = UHorizonDemoDLCSessionLibrary::ParseServerProfile(Options);
    Super::InitGame(MapName, Options, ErrorMessage);
    UE_LOG(LogTemp, Display, TEXT("DLC31.SessionPolicy|Profile=%d|ServerOwned=1|World=%s"),
        int32(DLCSessionProfile), *GetPathNameSafe(GetWorld()));
}

void AHorizonRPGDemoGameModeBase::PreLogin(const FString& Options, const FString& Address,
    const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
#if WITH_DEV_AUTOMATION_TESTS
    OnDLCAdmissionObserved.Broadcast(*this, true, FString());
#endif
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    const int32 BeforePlayers = GetNumPlayers();
    if (ErrorMessage.IsEmpty()) ErrorMessage = UHorizonDemoDLCSessionLibrary::CheckAdmission(*this, DLCSessionProfile, Options);
    UE_LOG(LogTemp, Display, TEXT("DLC31.Admission|Profile=%d|Result=%s|BeforePlayers=%d|AfterPlayers=%d|BeforeWelcome=1"),
        int32(DLCSessionProfile), ErrorMessage.IsEmpty() ? TEXT("Accepted") : *ErrorMessage,
        BeforePlayers, GetNumPlayers());
#if WITH_DEV_AUTOMATION_TESTS
    OnDLCAdmissionObserved.Broadcast(*this, false, ErrorMessage);
#endif
}
