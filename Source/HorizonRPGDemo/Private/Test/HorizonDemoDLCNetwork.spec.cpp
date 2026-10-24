// Native contract checks and finite separate-process DLC consumer driver.
#if WITH_DEV_AUTOMATION_TESTS
#include "HorizonDemoDLCSessionLibrary.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCAddressContract,
    "Plugin.HorizonRPGDemo.DLCSession.AddressContract",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHorizonDemoDLCAddressContract::RunTest(const FString&)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!TestTrue(TEXT("Actual local game context"), World && World->IsGameWorld())) return false;
    const FString BeforeTravel = GEngine->GetWorldContextFromWorldChecked(World).TravelURL;
    for (const TCHAR* Bad : {TEXT("/Game/Map:7777"), TEXT("host=other:7777"), TEXT("host;other:7777"),
        TEXT("localhost:abc"), TEXT("localhost:7777:8888"), TEXT(":7777"), TEXT("localhost:0"),
        TEXT("localhost:65536"), TEXT("http://localhost:7777"), TEXT("127.0.0.999:7777")})
    {
        FString URL, Detail;
        const bool bBuilt = UHorizonDemoDLCSessionLibrary::BuildConnectionURL(World, Bad, URL, Detail);
        TestFalse(FString(TEXT("Reject non-server address ")) + Bad, bBuilt);
        TestTrue(TEXT("Rejected address publishes no travel URL"), URL.IsEmpty());
        // Do not dispatch the known-unsafe path during RED. GREEN checks the actual caller too.
        if (!bBuilt)
            TestFalse(TEXT("Invalid address never submits ClientTravel"),
                UHorizonDemoDLCSessionLibrary::ConnectDLCSession(World, Bad, Detail));
        TestEqual(TEXT("Address validation did not schedule map/connection travel"),
            GEngine->GetWorldContextFromWorldChecked(World).TravelURL, BeforeTravel);
    }
    for (const TCHAR* Good : {TEXT("127.0.0.1:7777"), TEXT("localhost:38601"), TEXT("demo-server.example:61000")})
    {
        FString URL, Detail;
        TestTrue(TEXT("IPv4/DNS host with bounded port builds a declaration"),
            UHorizonDemoDLCSessionLibrary::BuildConnectionURL(World, Good, URL, Detail));
        TestTrue(TEXT("Only one compatibility declaration is appended"),
            URL == FString(Good) + TEXT("?HrrDlcReady=0") || URL == FString(Good) + TEXT("?HrrDlcReady=1"));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCProfileContract,
    "Plugin.HorizonRPGDemo.DLCSession.ProfileContract",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHorizonDemoDLCProfileContract::RunTest(const FString&)
{
    using P = EHorizonDemoDLCSessionProfile;
    TestTrue(TEXT("Absent policy is base-only"), UHorizonDemoDLCSessionLibrary::ParseServerProfile(TEXT("?listen")) == P::BaseOnly);
    TestTrue(TEXT("Explicit base policy"), UHorizonDemoDLCSessionLibrary::ParseServerProfile(TEXT("?HrrDlcSession=BaseOnly")) == P::BaseOnly);
    TestTrue(TEXT("Explicit required policy"), UHorizonDemoDLCSessionLibrary::ParseServerProfile(TEXT("?HrrDlcSession=Dlc01Required")) == P::Dlc01Required);
    for (const TCHAR* Invalid : {TEXT("?HrrDlcSession"), TEXT("?HrrDlcSession="), TEXT("?HrrDlcSession=Typo"),
        TEXT("?HrrDlcSession=BaseOnly?HrrDlcSession=Dlc01Required"), TEXT("?HrrDlcSession=BaseOnly?hrrdlcsession=BaseOnly")})
        TestTrue(TEXT("Explicit malformed/duplicate policy fails closed"),
            UHorizonDemoDLCSessionLibrary::ParseServerProfile(Invalid) == P::Invalid);
    return true;
}

#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"
#include "Component/HorizonInventoryGridBasedManagerComponent.h"
#include "Component/HorizonInventorySlotBasedManagerComponent.h"
#include "Containers/Ticker.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "EngineUtils.h"
#include "GameFramework/HorizonRPGDemoGameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HorizonEquipItemLibrary.h"
#include "HorizonEquipItemManagerComponent.h"
#include "HorizonGameItem.h"
#include "HorizonInventoryGridBasedLibrary.h"
#include "HorizonInventorySlotBasedLibrary.h"
#include "HorizonInventoryItemInstance.h"
#include "HorizonInventoryOperation.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Modules/ModuleManager.h"
#include "Misc/OutputDevice.h"
#include "Type/HorizonInventoryLogicalSnapshot.h"
#include "Type/HorizonGameItemInventoryDefinition.h"
#include "UObject/UnrealType.h"

namespace HorizonDemoDLCNetwork
{
// Test coordination files carry observations only. Login, travel, RPC and object replication use UE transport.
class FRun : public FOutputDevice
{
public:
    FString Role, Case, Backend, Output, Peer, Address, LastNetworkError;
    FString AdmissionBefore, LastAdmission, ItemId, LastProjection, EngineLog, LastReadyDetail;
    TWeakObjectPtr<UWorld> InitialWorld;
    TWeakObjectPtr<UWorld> GameplayWorld;
    TWeakObjectPtr<UHorizonInventoryBaseManagerComponent> Inventory;
    TWeakObjectPtr<UHorizonEquipItemManagerComponent> Equipment;
    TWeakObjectPtr<UHorizonInventoryItemInstance> Item;
    FDelegateHandle AdmissionHandle, NetworkHandle, TravelHandle, CleanupHandle;
    FDelegateHandle TickStartHandle, PreActorTickHandle, PostDispatchHandle;
    TWeakObjectPtr<UWorld> DispatchWorld;
    FString DispatchBefore, RPCBefore, RPCAfter;
    uint64 DispatchFrame = MAX_uint64, RejectedRPCFrame = MAX_uint64;
    bool bRPCEvidenceReady = false;
    int32 Phase = 0, Admissions = 0, Refusals = 0, Cycle = 1, Cleanups = 0, GameplayCleanups = 0;
    int32 CleanupBeforeDisconnect = 0, ServerBaselinePlayers = 0;
    double Deadline = 0, PhaseAt = 0;
    bool bFinished = false, bFailed = false, bActivationRequested = false;
    bool bReadyLogged = false, bRPCSent = false, bWithdrawalRequested = false;
    int32 LastLogoutCycle = 0;
    FGuid WithdrawalId;
    uint64 ControlledProviderRegistration = 0;
    TWeakObjectPtr<UObject> ControlledProviderOwner;
    bool bWithdrawalReceiptReleased = false;

    bool IsBase() const { return Case == TEXT("Base"); }
    bool IsReject() const { return Case == TEXT("AbsentClient") || Case == TEXT("ServerUnavailable"); }
    bool RequiredServer() const { return !IsBase(); }
    FString ExpectedError() const
    { return Case == TEXT("ServerUnavailable") ? TEXT("HRR_DLC_SERVER_CONTENT_NOT_READY") : TEXT("HRR_DLC_CLIENT_NOT_READY"); }

    void Write(const FString& Line)
    {
        UE_LOG(LogTemp, Display, TEXT("DLC31.Net|%s|%s"), *Role, *Line);
        if (!FFileHelper::SaveStringToFile(Line + TEXT("\n"), *Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
            &IFileManager::Get(), FILEWRITE_Append | FILEWRITE_AllowRead))
        { bFailed = bFinished = true; UE_LOG(LogTemp, Error, TEXT("DLC31.Net report write failed")); FPlatformMisc::RequestExit(false); }
    }
    bool PeerHas(const FString& Line) const
    { FString Text; return FFileHelper::LoadFileToString(Text, *Peer, FFileHelper::EHashOptions::None, FILEREAD_AllowWrite) && Text.Contains(Line + TEXT("\n")); }
    FString PeerValue(const FString& Key) const
    {
        FString Text; TArray<FString> Lines;
        if (!FFileHelper::LoadFileToString(Text, *Peer, FFileHelper::EHashOptions::None, FILEREAD_AllowWrite)) return FString();
        Text.ParseIntoArrayLines(Lines);
        for (const FString& Line : Lines) if (Line.StartsWith(Key + TEXT("|"))) return Line.Mid(Key.Len() + 1);
        return FString();
    }
    void Next(int32 InPhase) { Phase = InPhase; PhaseAt = FPlatformTime::Seconds(); }
    void Finish(bool bPass, const FString& Reason)
    {
        if (bFinished) return;
        bFailed |= !bPass;
        Write(FString::Printf(TEXT("RESULT|Pass=%d|Reason=%s|Admissions=%d|Refusals=%d|Cleanups=%d"),
            int32(!bFailed), *Reason, Admissions, Refusals, Cleanups));
        bFinished = true;
        AHorizonRPGDemoGameModeBase::OnDLCAdmissionObserved.Remove(AdmissionHandle);
        GEngine->OnNetworkFailure().Remove(NetworkHandle); GEngine->OnTravelFailure().Remove(TravelHandle);
        FWorldDelegates::OnWorldCleanup.Remove(CleanupHandle);
        FWorldDelegates::OnWorldTickStart.Remove(TickStartHandle);
        FWorldDelegates::OnWorldPreActorTick.Remove(PreActorTickHandle);
        if (DispatchWorld.IsValid()) DispatchWorld->OnPostTickDispatch().Remove(PostDispatchHandle);
        GLog->RemoveOutputDevice(this);
        if (ControlledProviderRegistration && ControlledProviderOwner.IsValid())
            FHorizonGameItemInventoryDefinitionResolver::RemoveProviderQuery(*ControlledProviderOwner.Get(), ControlledProviderRegistration);
        FPlatformMisc::RequestExit(false);
    }
    bool Require(bool bValue, const FString& Why)
    { if (!bValue) Finish(false, Why); return bValue; }

    bool CanBeUsedOnAnyThread() const override { return true; }
    bool CanBeUsedOnMultipleThreads() const override { return true; }

    void Serialize(const TCHAR* Message, ELogVerbosity::Type, const FName& Category) override
    {
        // Observe the existing authority rejection inside the real network dispatch, without logging recursively.
        // Unbuffered observation; other logging threads never inspect mutable gameplay state.
        if (IsInGameThread() && !bFinished && Role == TEXT("Server") && Case == TEXT("Withdrawal") &&
            Phase == 21 && Inventory.IsValid() && Category == FName(TEXT("LogHorizonInventory")) &&
            FString(Message).Contains(TEXT("Rejected inventory server command SubmitInventoryOperation on ") +
                Inventory->GetPathName() + TEXT(": InvalidDefinition")))
        {
            RejectedRPCFrame = GFrameCounter;
        }
    }

    void ObserveAfterDispatch(UWorld& Value)
    {
        if (Role == TEXT("Server") && Phase == 21 && !bRPCEvidenceReady && Inventory.IsValid() &&
            Inventory->GetWorld() == &Value && DispatchFrame == GFrameCounter && RejectedRPCFrame == GFrameCounter)
        { RPCBefore = DispatchBefore; RPCAfter = Projection(Value); bRPCEvidenceReady = true; }
    }

    FString Projection(UWorld& World)
    {
        TArray<FString> Lines;
        for (TActorIterator<AActor> It(&World); It; ++It)
        {
            TArray<UHorizonInventoryBaseManagerComponent*> Managers; It->GetComponents(Managers);
            for (auto* Manager : Managers)
            {
                FHorizonInventoryLogicalSnapshot Snapshot;
                const bool bCaptured = Manager->CaptureLogicalSnapshot(TEXT("Dlc31Projection"), Snapshot);
                FString Text; FHorizonInventoryLogicalSnapshot::StaticStruct()->ExportText(Text, &Snapshot, nullptr, nullptr, PPF_None, nullptr);
                Lines.Add(FString::Printf(TEXT("Inventory|%s|Capture=%d|%s"), *Manager->GetPathName(), int32(bCaptured), *Text));
                TArray<UHorizonInventoryItemInstance*> Items; Manager->GetItemInstances(Items);
                for (auto* Value : Items) if (Value)
                    Lines.Add(FString::Printf(TEXT("Item|%s|%s|%s|%d|Custody=%s"), *Manager->GetPathName(),
                        *Value->GetInstanceId().ToString(), *Value->GetGameItemDefinition().RegistryId.ToString(),
                        Value->GetGameItemAmount(), *GetPathNameSafe(Value->GetInventoryManager())));
            }
            TArray<UHorizonEquipItemManagerComponent*> Loadouts; It->GetComponents(Loadouts);
            for (auto* Loadout : Loadouts)
                for (const auto& Handle : Loadout->GetEquipItemHandlesConst())
                    Lines.Add(FString::Printf(TEXT("Equipment|%s|%s|State=%d"), *Loadout->GetPathName(),
                        *GetPathNameSafe(Handle.GameItemInstance), int32(Handle.State)));
            TArray<UAbilitySystemComponent*> ASCs; It->GetComponents(ASCs);
            for (auto* ASC : ASCs)
            {
                Lines.Add(FString::Printf(TEXT("GAS|%s|Effects=%d|Abilities=%d"), *ASC->GetPathName(),
                    ASC->GetNumActiveGameplayEffects(), ASC->GetActivatableAbilities().Num()));
                for (const auto& Spec : ASC->GetActivatableAbilities())
                    Lines.Add(FString::Printf(TEXT("Ability|%s|Class=%s|Source=%s|Level=%d"), *ASC->GetPathName(),
                        *GetPathNameSafe(Spec.Ability), *GetPathNameSafe(Spec.SourceObject.Get()), Spec.Level));
                for (const auto Handle : ASC->GetActiveEffects(FGameplayEffectQuery()))
                    if (const auto* Effect = ASC->GetActiveGameplayEffect(Handle))
                        Lines.Add(FString::Printf(TEXT("Effect|%s|Class=%s|Source=%s|Level=%.9g|Stacks=%d"),
                            *ASC->GetPathName(), *GetPathNameSafe(Effect->Spec.Def),
                            *GetPathNameSafe(Effect->Spec.GetContext().GetSourceObject()), Effect->Spec.GetLevel(), Effect->Spec.GetStackCount()));
                TArray<FGameplayAttribute> Attributes; ASC->GetAllAttributes(Attributes);
                for (const auto& Attribute : Attributes)
                    Lines.Add(FString::Printf(TEXT("Attribute|%s|%s|Base=%.9g|Current=%.9g"), *ASC->GetPathName(),
                        *Attribute.GetName(), ASC->GetNumericAttributeBase(Attribute), ASC->GetNumericAttribute(Attribute)));
            }
        }
        Lines.Sort(); return FString::Join(Lines, TEXT("\n"));
    }
    void Admission(AHorizonRPGDemoGameModeBase& Mode, bool bBefore, const FString& Error)
    {
        if (Role != TEXT("Server") || bFinished) return;
        UWorld* World = Mode.GetWorld();
        if (bBefore) { AdmissionBefore = Projection(*World); return; }
        const FString After = Projection(*World);
        ++Admissions; LastAdmission = Error; if (!Error.IsEmpty()) ++Refusals;
        const FString Stem = Output + FString::Printf(TEXT(".admission%d"), Admissions);
        if (!FFileHelper::SaveStringToFile(AdmissionBefore, *(Stem + TEXT(".before.txt"))) ||
            !FFileHelper::SaveStringToFile(After, *(Stem + TEXT(".after.txt")))) bFailed = true;
        const bool bSame = AdmissionBefore == After;
        bFailed |= !bSame;
        Write(FString::Printf(TEXT("ADMISSION|%d|%s|Unchanged=%d|Before=%s|After=%s|Players=%d|BeforeWelcome=1"),
            Admissions, Error.IsEmpty() ? TEXT("Accepted") : *Error, int32(bSame),
            *FMD5::HashAnsiString(*AdmissionBefore), *FMD5::HashAnsiString(*After), Mode.GetNumPlayers()));
    }
    UWorld* World() const
    {
        if (!GEngine) return nullptr;
        UWorld* Found = nullptr;
        for (const auto& Context : GEngine->GetWorldContexts())
            if (Context.WorldType == EWorldType::Game && Context.World() && !Context.World()->bIsTearingDown)
            {
                if (Found) return nullptr; // This finite packaged consumer supports exactly one game context.
                Found = Context.World();
            }
        return Found;
    }
    bool Start()
    {
        FParse::Value(FCommandLine::Get(), TEXT("HrrDlcNetRole="), Role);
        if (Role.IsEmpty()) return false;
        FParse::Value(FCommandLine::Get(), TEXT("HrrDlcNetCase="), Case);
        FParse::Value(FCommandLine::Get(), TEXT("HrrDlcNetBackend="), Backend);
        FParse::Value(FCommandLine::Get(), TEXT("HrrDlcNetOutput="), Output);
        FParse::Value(FCommandLine::Get(), TEXT("HrrDlcNetPeer="), Peer);
        FParse::Value(FCommandLine::Get(), TEXT("HrrDlcNetAddress="), Address);
        FParse::Value(FCommandLine::Get(), TEXT("abslog="), EngineLog);
        const TArray<FString> Cases = {TEXT("Base"), TEXT("Matched"), TEXT("AbsentClient"), TEXT("Retry"),
            TEXT("ServerUnavailable"), TEXT("Withdrawal"), TEXT("Reconnect")};
        if ((Role != TEXT("Server") && Role != TEXT("Client")) || !Cases.Contains(Case) ||
            (Backend != TEXT("Legacy") && Backend != TEXT("Iris")) || FPaths::IsRelative(Output) ||
            FPaths::IsRelative(Peer) || FPaths::FileExists(Output) || !FPaths::DirectoryExists(FPaths::GetPath(Output)))
        { UE_LOG(LogTemp, Error, TEXT("DLC31.Net invalid or stale driver arguments")); FPlatformMisc::RequestExit(false); return false; }
        Deadline = FPlatformTime::Seconds() + 180;
        AdmissionHandle = AHorizonRPGDemoGameModeBase::OnDLCAdmissionObserved.AddRaw(this, &FRun::Admission);
        NetworkHandle = GEngine->OnNetworkFailure().AddLambda([this](UWorld*, UNetDriver*, ENetworkFailure::Type Type, const FString& Message)
        { LastNetworkError = Message; Write(FString::Printf(TEXT("NETWORK_FAILURE|Type=%d|%s"), int32(Type), *Message)); });
        TravelHandle = GEngine->OnTravelFailure().AddLambda([this](UWorld*, ETravelFailure::Type Type, const FString&)
        { Write(FString::Printf(TEXT("TRAVEL_FAILURE|Type=%d"), int32(Type))); bFailed = true; });
        CleanupHandle = FWorldDelegates::OnWorldCleanup.AddLambda([this](UWorld* Value, bool, bool)
        {
            if (Value == InitialWorld.Get()) { ++Cleanups; Write(TEXT("INITIAL_WORLD_CLEANUP")); }
            if (Value == GameplayWorld.Get())
            { ++GameplayCleanups; Write(FString::Printf(TEXT("GAMEPLAY_WORLD_CLEANUP%d"), Cycle)); }
        });
        TickStartHandle = FWorldDelegates::OnWorldTickStart.AddLambda([this](UWorld* Value, ELevelTick, float)
        {
            if (Role == TEXT("Server") && Case == TEXT("Withdrawal") && Phase == 21 &&
                Inventory.IsValid() && Inventory->GetWorld() == Value && !bRPCEvidenceReady)
            {
                if (!PostDispatchHandle.IsValid())
                {
                    DispatchWorld = Value;
                    PostDispatchHandle = Value->OnPostTickDispatch().AddLambda([this]
                    { if (DispatchWorld.IsValid()) ObserveAfterDispatch(*DispatchWorld.Get()); });
                }
                DispatchBefore = Projection(*Value); DispatchFrame = GFrameCounter;
            }
        });
        PreActorTickHandle = FWorldDelegates::OnWorldPreActorTick.AddLambda([this](UWorld* Value, ELevelTick, float)
        { if (Value) ObserveAfterDispatch(*Value); });
        GLog->AddOutputDevice(this);
        Write(TEXT("START|Case=") + Case + TEXT("|Backend=") + Backend);
        return true;
    }
    bool BackendMatches(UWorld& Value)
    {
        auto* Driver = Value.GetNetDriver(); if (!Driver) return false;
        const bool bIris = Driver->IsUsingIrisReplication();
        if (!Require(bIris == (Backend == TEXT("Iris")) &&
            (Driver->GetReplicationSystem() != nullptr) == bIris, TEXT("ActualNetDriverBackendMismatch"))) return false;
        Write(FString::Printf(TEXT("NETDRIVER|Class=%s|Iris=%d|NetMode=%d"), *Driver->GetClass()->GetPathName(), int32(bIris), int32(Value.GetNetMode())));
        return true;
    }
    bool Activate(UWorld& Value)
    {
        FString Detail;
        if (!bActivationRequested)
        {
            bActivationRequested = true;
            if (!Require(UHorizonDemoDLCSessionLibrary::RequestDLCActivation(&Value, Detail), TEXT("ActivationRequest:") + Detail)) return false;
            Write(TEXT("ACTIVATION_REQUESTED"));
        }
        const bool bReady = UHorizonDemoDLCSessionLibrary::IsOriginalDLCReady(&Value, Detail);
        if (Detail != LastReadyDetail)
        { LastReadyDetail = Detail; Write(FString::Printf(TEXT("READINESS|Ready=%d|Detail=%s"), int32(bReady), *Detail)); }
        return bReady;
    }
    APlayerController* RemotePlayer(UWorld& Value) const
    {
        for (auto It = Value.GetPlayerControllerIterator(); It; ++It)
            if (It->IsValid() && (*It)->GetNetConnection()) return It->Get();
        return nullptr;
    }
    bool Managers(APlayerController& PC)
    {
        // Use the original authored owners: base stack in Grid; original DLC equipment in Slot.
        // The Grid's enabled weight policy correctly refuses the legacy unweighted DLC row.
        // Never disable that policy or change the definition merely to make this fixture pass.
        Inventory = IsBase() ? static_cast<UHorizonInventoryBaseManagerComponent*>(
            UHorizonInventoryGridBasedLibrary::GetInventoryManager(PC.PlayerState)) :
            static_cast<UHorizonInventoryBaseManagerComponent*>(UHorizonInventorySlotBasedLibrary::GetInventoryManager(PC.PlayerState));
        Equipment = UHorizonEquipItemLibrary::GetEquipItemManager(PC.PlayerState);
        if (!Equipment.IsValid()) Equipment = UHorizonEquipItemLibrary::GetEquipItemManager(PC.GetPawn());
        return Inventory.IsValid() && (IsBase() || Equipment.IsValid());
    }
    bool AddItem()
    {
        FHorizonInventoryOperationRequest Request; Request.OperationId = FGuid::NewGuid(); Request.Amount = IsBase() ? 2 : 1;
        Request.ItemDefinition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(IsBase() ? TEXT("HealingPotion01") : TEXT("DLC01_Weapon01")));
        Request.bPreferExistingStacks = false;
        const auto Result = Inventory->SubmitInventoryOperation(Request);
        if (!Require(Result.Status == EHorizonInventoryOperationStatus::Committed, FString::Printf(TEXT("AuthorityAdd:%d:%d"), int32(Result.Status), int32(Result.Error)))) return false;
        for (const auto& Delta : Result.ItemDeltas) if (Delta.Item && Delta.AfterAmount > 0) Item = Delta.Item;
        if (!Require(Item.IsValid(), TEXT("AuthorityAddNoItem"))) return false;
        ItemId = Item->GetInstanceId().ToString();
        if (!IsBase())
        {
            FHorizonInventoryOperationRequest Equip; Equip.OperationId = FGuid::NewGuid(); Equip.Operation = EHorizonInventoryOperationType::Equip;
            Equip.SourceItem = Item.Get(); Equip.EquipmentRequest.OperationId = Equip.OperationId;
            Equip.EquipmentRequest.EquipmentManager = Equipment.Get(); Equip.EquipmentRequest.Item = Item.Get();
            Equip.EquipmentRequest.UsageTypeTag = Equipment->GetEquipItemUsageTypeTag(Item.Get());
            if (!Require(Inventory->SubmitInventoryOperation(Equip).Status == EHorizonInventoryOperationStatus::Committed, TEXT("AuthorityEquipRejected"))) return false;
        }
        Write(FString::Printf(TEXT("ITEM%d|%s"), Cycle, *ItemId)); return true;
    }
    bool SendRPC()
    {
        FHorizonInventoryOperationRequest Request; Request.OperationId = FGuid::NewGuid(); Request.SourceItem = Item.Get();
        Request.Operation = IsBase() ? EHorizonInventoryOperationType::Remove : EHorizonInventoryOperationType::SetEquipState;
        if (!IsBase())
        {
            Request.EquipmentRequest.OperationId = Request.OperationId; Request.EquipmentRequest.Kind = EHorizonEquipmentOperationKind::SetState;
            Request.EquipmentRequest.EquipmentManager = Equipment.Get(); Request.EquipmentRequest.Item = Item.Get();
            Request.EquipmentRequest.UsageTypeTag = Equipment->GetEquipItemUsageTypeTag(Item.Get());
            Request.EquipmentRequest.TargetState = EHorizonEquipItemState::Inactive;
        }
        const auto Result = Inventory->SubmitInventoryOperation(Request);
        if (!Require(Result.Status == EHorizonInventoryOperationStatus::QueuedForAuthority, TEXT("ActualClientRPCNotQueued"))) return false;
        Write(FString::Printf(TEXT("RPC_SENT%d|Operation=%d|Id=%s"), Cycle, int32(Request.Operation), *Result.OperationId.ToString())); return true;
    }
    bool TickServer(UWorld& Value)
    {
        auto* Mode = Value.GetAuthGameMode<AHorizonRPGDemoGameModeBase>();
        if (!Mode || !Value.GetMapName().EndsWith(TEXT("RPGDemo_Main"))) return true;
        if (Phase == 0)
        {
            if (!Require(Mode->GetDLCSessionProfile() == (RequiredServer() ? EHorizonDemoDLCSessionProfile::Dlc01Required : EHorizonDemoDLCSessionProfile::BaseOnly), TEXT("ServerProfileMismatch"))) return false;
            if (RequiredServer() && Case != TEXT("ServerUnavailable") && !Activate(Value)) return !bFinished;
            if (!BackendMatches(Value)) return !bFinished;
            ServerBaselinePlayers = Mode->GetNumPlayers();
            Write(FString::Printf(TEXT("SERVER_BASELINE|Players=%d|GameMode=%s"), ServerBaselinePlayers, *Mode->GetClass()->GetPathName()));
            Write(TEXT("SERVER_READY")); Next(1);
        }
        if (IsReject())
        {
            if (PeerHas(TEXT("CLIENT_REJECT_VERIFIED")))
                Finish(Admissions == 1 && Refusals == 1 && LastAdmission == ExpectedError() &&
                    Mode->GetNumPlayers() == ServerBaselinePlayers && !RemotePlayer(Value), TEXT("ExpectedGateBeforeWelcome"));
            return !bFinished;
        }
        if (Phase == 1)
        {
            APlayerController* PC = RemotePlayer(Value); if (!PC || !PC->GetPawn() || !Managers(*PC)) return true;
            if (Case == TEXT("Withdrawal")) { Next(20); return true; }
            if (!AddItem()) return false;
            Next(2);
        }
        if (Phase == 2 && Item.IsValid())
        {
            const bool bChanged = IsBase() ? Item->GetGameItemAmount() == 1 :
                Equipment->GetEquipItemState(Equipment->GetEquipItemUsageTypeTag(Item.Get())) == EHorizonEquipItemState::Inactive;
            if (bChanged) { Write(FString::Printf(TEXT("AUTHORITY_RPC_COMMIT%d"), Cycle)); Next(3); }
        }
        if (Phase == 3 && PeerHas(FString::Printf(TEXT("REPLICATED_RPC%d"), Cycle))) Next(4);
        if (Phase == 4 && Mode->GetNumPlayers() == ServerBaselinePlayers && !RemotePlayer(Value))
        {
            if (LastLogoutCycle != Cycle)
            {
                LastLogoutCycle = Cycle;
                Write(FString::Printf(TEXT("LOGOUT%d|RemotePlayers=0|BaselinePlayers=%d"), Cycle, ServerBaselinePlayers));
            }
            if (Case == TEXT("Reconnect") && Cycle == 1)
            { ++Cycle; Item.Reset(); Inventory.Reset(); Equipment.Reset(); Next(1); }
            else if (PeerHas(TEXT("CLIENT_TEARDOWN_VERIFIED")))
                Finish(Admissions == (Case == TEXT("Retry") || Case == TEXT("Reconnect") ? 2 : 1) && Refusals == (Case == TEXT("Retry") ? 1 : 0), TEXT("TransportReplicationAndTeardown"));
        }
        if (Phase == 20)
        {
            if (!bWithdrawalRequested)
            {
                bWithdrawalRequested = true;
                const FString Before = Projection(Value);
                const auto Result = UHorizonDemoDLCSessionLibrary::RequestDLCDeactivation(Mode); WithdrawalId = Result.RequestId;
                Write(FString::Printf(TEXT("WITHDRAW_REQUEST|Outcome=%d|Detail=%s"), int32(Result.Outcome), *Result.Detail));
                if (!Require(WithdrawalId.IsValid(), TEXT("NoNativeWithdrawalReceipt"))) return false;
                if (Result.Outcome == EHorizonRPGContentDeactivationOutcome::Blocked)
                {
                    if (!Require(Before == Projection(Value), TEXT("BlockedShutdownChangedLogicalState"))) return false;
                    Write(TEXT("COOPERATIVE_REFUSAL|Unchanged=1|NoForcedShutdown=1"));
                    for (const auto& Blocker : Result.Blockers)
                        Write(FString::Printf(TEXT("SHUTDOWN_BLOCKER|Kind=%d|Path=%s|Reason=%s"), int32(Blocker.Kind), *Blocker.DependencyPath, *Blocker.Reason));
                    if (!Require(UHorizonDemoDLCSessionLibrary::ReleaseDLCDeactivationResult(WithdrawalId), TEXT("BlockedOwnedReceiptReleaseFailed"))) return false;
                    bWithdrawalReceiptReleased = true;
                    // Reuse DLC28's bounded provider-query withdrawal fixture in this fresh process.
                    // This is source availability revocation, never native deactivation/unmount proof.
                    ControlledProviderOwner = Mode;
                    ControlledProviderRegistration = FHorizonGameItemInventoryDefinitionResolver::InstallProviderQuery(*Mode,
                        {FName(TEXT("/HorizonRPGDemoDLC01/"))}, FHorizonGameItemProviderQuery::CreateLambda([](const FSoftObjectPath&)
                        { FHorizonGameItemProviderAvailability Status; Status.ProviderEpoch = 1; return Status; }));
                    if (!Require(ControlledProviderRegistration != 0, TEXT("ControlledWithdrawalNotInstalled"))) return false;
                    Write(TEXT("CONTROLLED_SOURCE_WITHDRAWAL|NativeFeatureNotDeactivated=1|FreshProcessFixture=1"));
                }
            }
            // A released Blocked receipt has no native completion; controlled revocation is its separate lane.
            const auto Result = bWithdrawalReceiptReleased ? FHorizonRPGContentDeactivationResult() :
                UHorizonDemoDLCSessionLibrary::GetDLCDeactivationResult(WithdrawalId);
            if (Result.Outcome == EHorizonRPGContentDeactivationOutcome::Completed || ControlledProviderRegistration != 0)
            {
                const FString Before = Projection(Value);
                FHorizonInventoryOperationRequest Request; Request.OperationId = FGuid::NewGuid();
                Request.ItemDefinition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("DLC01_Weapon01")));
                const auto Rejected = Inventory->SubmitInventoryOperation(Request);
                const FString After = Projection(Value);
                if (!Require(Rejected.Status == EHorizonInventoryOperationStatus::Rejected &&
                    Rejected.Error == EHorizonInventoryOperationError::InvalidDefinition && Before == After,
                    TEXT("WithdrawnAuthorityMustRejectInvalidDefinitionWithoutMutation"))) return false;
                LastProjection = After;
                if (!bWithdrawalReceiptReleased && !Require(UHorizonDemoDLCSessionLibrary::ReleaseDLCDeactivationResult(WithdrawalId), TEXT("OwnedReceiptReleaseFailed"))) return false;
                Write(FString::Printf(TEXT("SERVER_SOURCE_UNAVAILABLE|PublicAddStatus=%d|InvalidDefinition=1|Unchanged=1|ControlledQuery=%d"),
                    int32(Rejected.Status), int32(ControlledProviderRegistration != 0)));
                Next(21);
            }
        }
        if (Phase == 21 && PeerHas(TEXT("WITHDRAW_RPC_SENT")) && bRPCEvidenceReady)
        {
            if (!Require(FFileHelper::SaveStringToFile(RPCBefore, *(Output + TEXT(".rpc.before.txt"))) &&
                FFileHelper::SaveStringToFile(RPCAfter, *(Output + TEXT(".rpc.after.txt"))), TEXT("RPCProjectionWriteFailed"))) return false;
            if (!Require(RPCBefore == RPCAfter, TEXT("WithdrawnRPCChangedLogicalStateDuringDispatch"))) return false;
            Write(TEXT("WITHDRAW_RPC_REFUSED|InvalidDefinition|Unchanged=1|SameDispatchFrame=1")); Next(4);
        }
        return !bFinished;
    }
    bool TickClient(UWorld& Value)
    {
        auto* PC = Value.GetFirstPlayerController(); if (!PC || !PC->IsLocalController()) return true;
        auto& Context = GEngine->GetWorldContextFromWorldChecked(&Value);
        if (Phase == 0)
        {
            if (!PeerHas(TEXT("SERVER_READY"))) return true;
            InitialWorld = &Value;
            FString Detail; const bool bInitial = UHorizonDemoDLCSessionLibrary::IsOriginalDLCReady(PC, Detail);
            const bool bPackage = FPackageName::DoesPackageExist(TEXT("/HorizonRPGDemoDLC01/BP_WeaponItem_Melee_DLC01_Weapon01"));
            Write(FString::Printf(TEXT("INITIAL_CONTENT|Package=%d|Ready=%d|Detail=%s|World=%s"), int32(bPackage), int32(bInitial), *Detail, *Value.GetMapName()));
            if (Case == TEXT("AbsentClient") && !Require(!bPackage && !bInitial, TEXT("AbsentClientActuallyContainsDLC"))) return false;
            if (Case != TEXT("AbsentClient") && !IsBase() && !Require(bPackage, TEXT("FullClientPackageMissing"))) return false;
            Next(1);
        }
        if (Phase == 1)
        {
            if (!IsBase() && Case != TEXT("AbsentClient") && Case != TEXT("Retry") && !Activate(Value)) return !bFinished;
            FString Detail;
            if (!Require(UHorizonDemoDLCSessionLibrary::ConnectDLCSession(PC, Address, Detail), TEXT("ConnectNotSubmitted:") + Detail)) return false;
            // The same-frame TravelURL must already fence supported content changes.
            FString Fence;
            if (!Require(!UHorizonDemoDLCSessionLibrary::RequestDLCActivation(PC, Fence) && Fence == TEXT("DisconnectAndFinishTravelBeforeContentTransition"), TEXT("ConnectingActivationNotFenced"))) return false;
            Write(TEXT("CONNECTING_TRANSITION_REFUSED")); Next(2);
        }
        if (Phase == 2 && !LastNetworkError.IsEmpty())
        {
            if (!Require(LastNetworkError.Contains(ExpectedError()), TEXT("UnexpectedNetworkFailure"))) return false;
            if (Context.PendingNetGame || !Context.TravelURL.IsEmpty()) return true;
            if (!Require(Value.GetNetMode() == NM_Standalone && Value.GetMapName().EndsWith(TEXT("MainMenu")), TEXT("RefusalExposedGameplayWorld"))) return false;
            if (IsReject()) { Write(TEXT("CLIENT_REJECT_VERIFIED")); Finish(true, TEXT("ExpectedGateBeforeWelcome")); return false; }
            if (Case == TEXT("Retry"))
            {
                LastNetworkError.Reset(); bActivationRequested = false; Next(5); return true;
            }
            Finish(false, TEXT("UnexpectedLoginRejection")); return false;
        }
        if (Phase == 5)
        {
            if (!Activate(Value)) return !bFinished;
            FString Detail;
            if (!Require(UHorizonDemoDLCSessionLibrary::ConnectDLCSession(PC, Address, Detail), TEXT("ExplicitReadyRetryNotSubmitted"))) return false;
            Write(Case == TEXT("Reconnect") ? TEXT("EXPLICIT_RECONNECT") : TEXT("EXPLICIT_READY_RETRY")); Next(2);
        }
        if (Phase == 2 && Value.GetNetMode() == NM_Client && Value.GetMapName().EndsWith(TEXT("RPGDemo_Main")) && PC->PlayerState && PC->GetPawn())
        {
            if (!Managers(*PC)) return true;
            if (!BackendMatches(Value)) return false;
            FString Fence;
            const auto Refused = UHorizonDemoDLCSessionLibrary::RequestDLCDeactivation(PC);
            if (!Require(Refused.Outcome == EHorizonRPGContentDeactivationOutcome::Blocked &&
                !UHorizonDemoDLCSessionLibrary::RequestDLCActivation(PC, Fence), TEXT("ConnectedContentTransitionAllowed"))) return false;
            Write(FString::Printf(TEXT("CONNECTED%d|ContentTransitionBlocked=1"), Cycle));
            InitialWorld = &Value;
            GameplayWorld = &Value;
            Next(Case == TEXT("Withdrawal") ? 20 : 3);
        }
        if (Phase == 3)
        {
            ItemId = PeerValue(FString::Printf(TEXT("ITEM%d"), Cycle)); if (ItemId.IsEmpty()) return true;
            TArray<UHorizonInventoryItemInstance*> Items; Inventory->GetItemInstances(Items);
            for (auto* Candidate : Items) if (Candidate && Candidate->GetInstanceId().ToString() == ItemId) Item = Candidate;
            if (!Item.IsValid() || Item->GetGameItemAmount() != (IsBase() ? 2 : 1) || Item->GetInventoryManager() != Inventory.Get()) return true;
            if (!IsBase())
            {
                const auto Tag = Equipment->GetEquipItemUsageTypeTag(Item.Get());
                AActor* Weapon = Equipment->FindAttachedEquipItemActorByTag(Tag);
                if (Equipment->GetEquipItemByTag(Tag) != Item.Get() || !Weapon ||
                    Weapon->GetClass()->GetPathName() != TEXT("/HorizonRPGDemoDLC01/BP_WeaponItem_Melee_DLC01_Weapon01.BP_WeaponItem_Melee_DLC01_Weapon01_C")) return true;
                Write(TEXT("OPTIONAL_ACTOR|CorrectOriginalClass=1|CustodyRetained=1"));
            }
            Write(FString::Printf(TEXT("REPLICATED_ITEM%d|%s|Quantity=%d|Custody=%s"), Cycle, *ItemId, Item->GetGameItemAmount(), *Inventory->GetPathName()));
            if (!SendRPC()) return false;
            Next(4);
        }
        if (Phase == 4 && PeerHas(FString::Printf(TEXT("AUTHORITY_RPC_COMMIT%d"), Cycle)))
        {
            const bool bChanged = IsBase() ? Item->GetGameItemAmount() == 1 :
                Equipment->GetEquipItemState(Equipment->GetEquipItemUsageTypeTag(Item.Get())) == EHorizonEquipItemState::Inactive;
            if (!bChanged) return true;
            Write(FString::Printf(TEXT("REPLICATED_RPC%d"), Cycle)); Next(6);
        }
        if (Phase == 20 && !PeerValue(TEXT("SERVER_SOURCE_UNAVAILABLE")).IsEmpty())
        {
            FHorizonInventoryOperationRequest Request; Request.OperationId = FGuid::NewGuid();
            Request.ItemDefinition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("DLC01_Weapon01")));
            if (!Require(Inventory->SubmitInventoryOperation(Request).Status == EHorizonInventoryOperationStatus::QueuedForAuthority, TEXT("WithdrawalRPCNotTransported"))) return false;
            Write(TEXT("WITHDRAW_RPC_SENT")); Next(21);
        }
        if (Phase == 21 && PeerHas(TEXT("WITHDRAW_RPC_REFUSED|InvalidDefinition|Unchanged=1|SameDispatchFrame=1"))) Next(6);
        if (Phase == 6)
        {
            CleanupBeforeDisconnect = GameplayCleanups;
            PC->ClientTravel(TEXT("/Game/_HorizonRPGDemoMinimal/Map/MainMenu"), TRAVEL_Absolute);
            Write(FString::Printf(TEXT("DISCONNECT_REQUEST%d"), Cycle)); Next(7); return true;
        }
        if (Phase == 7 && Value.GetNetMode() == NM_Standalone && Value.GetMapName().EndsWith(TEXT("MainMenu")) &&
            !Value.GetNetDriver() && !Context.PendingNetGame && Context.TravelURL.IsEmpty() &&
            GameplayCleanups == CleanupBeforeDisconnect + 1)
        {
            if (PeerValue(FString::Printf(TEXT("LOGOUT%d"), Cycle)).IsEmpty()) return true;
            Item.Reset(); Inventory.Reset(); Equipment.Reset();
            if (Case == TEXT("Reconnect") && Cycle == 1)
            {
                ++Cycle; bActivationRequested = false; Next(5);
            }
            else { Write(TEXT("CLIENT_TEARDOWN_VERIFIED")); Finish(true, TEXT("ActualTransportAndWorldCleanup")); }
        }
        return !bFinished;
    }
    bool Tick()
    {
        if (bFinished) return false;
        if (!GEngine) return true;
        if (Role.IsEmpty() && !Start()) return false;
        if (FPlatformTime::Seconds() > Deadline) { Finish(false, FString::Printf(TEXT("DeadlinePhase%d"), Phase)); return false; }
        UWorld* Value = World(); if (!Value) return true;
        return Role == TEXT("Server") ? TickServer(*Value) : TickClient(*Value);
    }
};
static FRun Run;
// Same opt-in Iris module loading as the existing real-transport Core tests, before map/driver creation.
static FDelegateHandle IrisBootstrap = FCoreDelegates::GetOnPostEngineInit().AddLambda([]
    {
        FString Role, Backend;
        if (FParse::Value(FCommandLine::Get(), TEXT("HrrDlcNetRole="), Role) &&
            FParse::Value(FCommandLine::Get(), TEXT("HrrDlcNetBackend="), Backend) && Backend == TEXT("Iris"))
            FModuleManager::LoadModuleChecked<IModuleInterface>(TEXT("IrisCore"));
    });
static FTSTicker::FDelegateHandle Ticker = FTSTicker::GetCoreTicker().AddTicker(
    FTickerDelegate::CreateLambda([](float) { return Run.Tick(); }));
}
#endif
