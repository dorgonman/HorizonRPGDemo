#include "HorizonDemoDLCSessionLibrary.h"

#include "Engine/Engine.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Containers/Ticker.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "GameFeaturePluginOperationResult.h"
#include "GameFeaturesSubsystem.h"
#include "GameFeatureTypes.h"
#include "GameFramework/Actor.h"
#include "GameFramework/HorizonRPGDemoGameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HorizonDemoDefinitionAvailabilitySubsystem.h"
#include "Misc/PackageName.h"
#include "Type/HorizonGameItemInventoryDefinition.h"
#include "UObject/StrongObjectPtr.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonDemoDLCSessionLibrary)

namespace HorizonDemoDLCSession
{
const TCHAR* TablePath = TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01");
const TCHAR* WeaponPath = TEXT("/HorizonRPGDemoDLC01/BP_WeaponItem_Melee_DLC01_Weapon01.BP_WeaponItem_Melee_DLC01_Weapon01_C");
// Native completion owns this process-wide request, including across world travel.
bool bActivationPending = false;
bool bDefinitionPreparationPending = false;
bool bClassPreparationPending = false;
uint64 ActivationSerial = 0;

bool ServerAddress(const FString& Address)
{
    FString Host, Port;
    if (Address.Len() > 256 || !Address.Split(TEXT(":"), &Host, &Port) || Host.IsEmpty() ||
        Host.Len() > 253 || Port.IsEmpty() || Port.Len() > 5) return false;
    int32 Number = 0;
    for (TCHAR C : Port)
    {
        if (C < '0' || C > '9') return false;
        Number = Number * 10 + C - '0';
    }
    if (Number < 1 || Number > 65535) return false;
    bool bNumeric = true;
    for (TCHAR C : Host)
    {
        const bool bDigit = C >= '0' && C <= '9';
        bNumeric &= bDigit || C == '.';
        if (!(bDigit || (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || C == '-' || C == '.'))
            return false;
    }
    TArray<FString> Labels; Host.ParseIntoArray(Labels, TEXT("."), false);
    if (bNumeric && Labels.Num() != 4) return false;
    for (const FString& Label : Labels)
    {
        if (Label.IsEmpty() || Label.Len() > 63 || Label[0] == '-' || Label.EndsWith(TEXT("-"))) return false;
        if (bNumeric && (Label.Len() > 3 || FCString::Atoi(*Label) > 255)) return false;
    }
    return true;
}

bool OriginalProviderTransitioning()
{
    if (bActivationPending || bClassPreparationPending) return true;
    auto* Features = GEngine ? GEngine->GetEngineSubsystem<UGameFeaturesSubsystem>() : nullptr;
    FString URL;
    if (!Features || !Features->GetPluginURLByName(FStringView(TEXT("HorizonRPGDemoDLC01")), URL)) return false;
    const auto State = Features->GetPluginState(URL);
    return State != EGameFeaturePluginState::Registered && State != EGameFeaturePluginState::Loaded &&
        State != EGameFeaturePluginState::Installed && State != EGameFeaturePluginState::Uninstalled;
}

bool SingleOption(const FString& Options, const TCHAR* Key, FString& Value, bool& bPresent)
{
    Value.Reset(); bPresent = false;
    if (Options.Len() > 4096) return false;
    TArray<FString> Parts; Options.ParseIntoArray(Parts, TEXT("?"), true);
    for (const auto& Part : Parts)
    {
        FString Name, Candidate;
        const bool bHasValue = Part.Split(TEXT("="), &Name, &Candidate);
        if (!bHasValue) Name = Part;
        if (!Name.Equals(Key, ESearchCase::IgnoreCase)) continue;
        if (bPresent || !bHasValue || Candidate.IsEmpty() || Candidate.Len() > 32) return false;
        bPresent = true; Value = MoveTemp(Candidate);
    }
    return true;
}

bool ConnectedOrTravelling(const UWorld& World)
{
    const FWorldContext* Context = GEngine ? GEngine->GetWorldContextFromWorld(&World) : nullptr;
    return !Context || World.GetNetMode() == NM_Client || Context->PendingNetGame || !Context->TravelURL.IsEmpty();
}

struct FClassPreparation
{
    TSharedPtr<FStreamableHandle> Handle;
    TSharedPtr<FHorizonGameItemContentWork> Work;
    TStrongObjectPtr<UClass> PreparedClass;
    bool bNativeDone = false;
    bool bIORetired = false;
};

void PrepareClass(uint64 Serial, TWeakObjectPtr<UObject> Owner, TWeakObjectPtr<UWorld> World,
    const FHorizonGameItemInventoryDefinitionView& View)
{
    using FResolver = FHorizonGameItemInventoryDefinitionResolver;
    FHorizonGameItemDefinition Definition; Definition.RegistryId = View.Provenance.RegistryId;
    auto* IOOwner = GEngine ? GEngine->GetEngineSubsystem<UHorizonDemoDefinitionAvailabilitySubsystem>() : nullptr;
    if (Serial != ActivationSerial || !Owner.IsValid() || !World.IsValid() || World->bIsTearingDown ||
        Owner->GetWorld() != World.Get() || ConnectedOrTravelling(*World) || !IOOwner ||
        !FResolver::IsCurrent(View) || !FResolver::CanStartContentWork(*Owner.Get(), &Definition)) return;
    auto State = MakeShared<FClassPreparation>();
    // The actual consumer admits the work. The existing engine owner retains the IO token across world loss.
    State->Work = FResolver::BeginContentWork(*IOOwner, &Definition);
    if (!State->Work) return;
    bClassPreparationPending = true;
    const auto Provenance = View.Provenance;
    State->Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(FSoftObjectPath(WeaponPath),
        FStreamableDelegate::CreateLambda([State, Serial, Owner, World, Provenance]
        {
            State->bNativeDone = true;
            UClass* Class = FSoftClassPath(WeaponPath).ResolveClass();
            const bool bCurrent = Serial == ActivationSerial && Owner.IsValid() && World.IsValid() &&
                !World->bIsTearingDown && Owner->GetWorld() == World.Get() && !ConnectedOrTravelling(*World) &&
                FHorizonGameItemInventoryDefinitionResolver::IsProviderCurrent(Provenance) && Class && Class->IsChildOf(AActor::StaticClass());
            if (bCurrent) State->PreparedClass.Reset(Class);
            UE_LOG(LogTemp, Display, TEXT("DLC31.TypePreparation|NativeCompleted=1|CurrentOwnerProvider=%d|ReadinessMustBeRechecked=1"), int32(bCurrent));
        }));
    if (!State->Handle) State->bNativeDone = true;
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([State, Serial, Owner, World, Provenance](float)
    {
        // No local cancellation, world teardown, or timeout is treated as native asset IO completion.
        if (!State->bNativeDone) return true;
        if (!State->bIORetired)
        {
            State->Handle.Reset(); State->Work.Reset(); State->bIORetired = true;
            if (Serial == ActivationSerial) bClassPreparationPending = false;
        }
        // One world/provider-bound pin keeps completed readiness stable across GC, without retaining IO work.
        const bool bKeep = Serial == ActivationSerial && Owner.IsValid() && World.IsValid() && !World->bIsTearingDown &&
            Owner->GetWorld() == World.Get() && FHorizonGameItemInventoryDefinitionResolver::IsProviderCurrent(Provenance);
        if (!bKeep) State->PreparedClass.Reset();
        return bKeep && State->PreparedClass.IsValid();
    }));
}

bool Ready(const UObject& Owner, FString& Detail)
{
    if (!IsInGameThread()) { Detail = TEXT("GameThreadRequired"); return false; }
    const UWorld* World = Owner.GetWorld();
    if (Owner.HasAnyFlags(RF_ClassDefaultObject) || !World || !World->IsGameWorld() || World->bIsTearingDown)
    { Detail = TEXT("LiveLocalWorldRequired"); return false; }
    for (const TCHAR* Package : {TEXT("/HorizonRPGDemoDLC01/HorizonRPGDemoDLC01"),
        TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01"), TEXT("/HorizonRPGDemoDLC01/BP_WeaponItem_Melee_DLC01_Weapon01")})
        if (!FPackageName::DoesPackageExist(Package)) { Detail = TEXT("RequiredPackageUnresolvable"); return false; }
    FHorizonGameItemDefinition Definition;
    Definition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("DLC01_Weapon01")));
    using FResolver = FHorizonGameItemInventoryDefinitionResolver;
    const auto View = FResolver::GetDefinitionView(Definition);
    if (View.Availability != EHorizonGameItemDefinitionAvailability::Available || !View.Row || !View.Owner)
    { Detail = View.Availability == EHorizonGameItemDefinitionAvailability::Pending ? TEXT("DefinitionPending") : TEXT("DefinitionUnavailable"); return false; }
    if (!View.Provenance.bSourceVerified || View.Provenance.ProviderRegistrationId == 0 ||
        View.Provenance.RegistryId != Definition.RegistryId || View.Provenance.TablePath != TablePath || !FResolver::IsCurrent(View))
    { Detail = TEXT("OriginalSourceNotCurrent"); return false; }
    if (bClassPreparationPending) { Detail = TEXT("RequiredTypePreparationPending"); return false; }
    UClass* Weapon = FSoftClassPath(WeaponPath).ResolveClass();
    if (!Weapon || !Weapon->IsChildOf(AActor::StaticClass())) { Detail = TEXT("RequiredTypeNotPrepared"); return false; }
    if (!Weapon || !FResolver::IsCurrent(View) ||
        !FResolver::GetProviderAvailability(FSoftObjectPath(TablePath)).bAvailable ||
        !FResolver::CanStartContentWork(Owner, &Definition, Weapon))
    { Detail = TEXT("RequiredTypeProviderOrAdmissionNotCurrent"); return false; }
    Detail = TEXT("ReadyOriginalCurrentSource"); return true;
}

UHorizonDemoDefinitionAvailabilitySubsystem* Bridge()
{ return GEngine ? GEngine->GetEngineSubsystem<UHorizonDemoDefinitionAvailabilitySubsystem>() : nullptr; }
}

EHorizonDemoDLCSessionProfile UHorizonDemoDLCSessionLibrary::ParseServerProfile(const FString& Options)
{
    FString Value; bool bPresent = false;
    if (!HorizonDemoDLCSession::SingleOption(Options, TEXT("HrrDlcSession"), Value, bPresent))
        return EHorizonDemoDLCSessionProfile::Invalid;
    if (!bPresent || Value == TEXT("BaseOnly")) return EHorizonDemoDLCSessionProfile::BaseOnly;
    return Value == TEXT("Dlc01Required") ? EHorizonDemoDLCSessionProfile::Dlc01Required : EHorizonDemoDLCSessionProfile::Invalid;
}

bool UHorizonDemoDLCSessionLibrary::IsOriginalDLCReady(UObject* WorldContext, FString& Detail)
{
    if (!IsValid(WorldContext)) { Detail = TEXT("LiveLocalOwnerRequired"); return false; }
    return HorizonDemoDLCSession::Ready(*WorldContext, Detail);
}

FString UHorizonDemoDLCSessionLibrary::CheckAdmission(const AHorizonRPGDemoGameModeBase& AuthorityOwner,
    EHorizonDemoDLCSessionProfile Profile, const FString& ClientOptions)
{
    using namespace HorizonDemoDLCSession;
    const UWorld* World = IsInGameThread() ? AuthorityOwner.GetWorld() : nullptr;
    if (!World || !World->IsGameWorld() || World->bIsTearingDown || !AuthorityOwner.HasAuthority() ||
        World->GetNetMode() == NM_Client || World->GetAuthGameMode() != &AuthorityOwner)
        return TEXT("HRR_DLC_AUTHORITY_CONTEXT_INVALID");
    if (Profile == EHorizonDemoDLCSessionProfile::Invalid) return TEXT("HRR_DLC_SESSION_PROFILE_INVALID");
    FString Value; bool bPresent = false;
    if (!SingleOption(ClientOptions, TEXT("HrrDlcReady"), Value, bPresent) ||
        (bPresent && Value != TEXT("0") && Value != TEXT("1"))) return TEXT("HRR_DLC_CLIENT_DECLARATION_INVALID");
    if (Profile == EHorizonDemoDLCSessionProfile::BaseOnly)
    {
        if (FHorizonGameItemInventoryDefinitionResolver::GetProviderAvailability(FSoftObjectPath(TablePath)).bAvailable)
            return TEXT("HRR_DLC_BASE_PROFILE_PROVIDER_ACTIVE");
        return OriginalProviderTransitioning() ? TEXT("HRR_DLC_BASE_PROFILE_PROVIDER_TRANSITION") : FString();
    }
    FString Detail;
    if (!Ready(AuthorityOwner, Detail)) return TEXT("HRR_DLC_SERVER_CONTENT_NOT_READY");
    return bPresent && Value == TEXT("1") ? FString() : TEXT("HRR_DLC_CLIENT_NOT_READY");
}

bool UHorizonDemoDLCSessionLibrary::BuildConnectionURL(UObject* WorldContext, const FString& Address, FString& URL, FString& Detail)
{
    URL.Reset();
    if (!HorizonDemoDLCSession::ServerAddress(Address)) { Detail = TEXT("IPv4OrDnsHostAndValidPortRequired"); return false; }
    const bool bReady = IsOriginalDLCReady(WorldContext, Detail);
    URL = Address + (bReady ? TEXT("?HrrDlcReady=1") : TEXT("?HrrDlcReady=0"));
    return true;
}

bool UHorizonDemoDLCSessionLibrary::ConnectDLCSession(UObject* WorldContext, const FString& Address, FString& Detail)
{
    if (!IsInGameThread()) { Detail = TEXT("GameThreadRequired"); return false; }
    UWorld* World = IsValid(WorldContext) ? WorldContext->GetWorld() : nullptr;
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    if (!World || !World->IsGameWorld() || World->bIsTearingDown || !IsValid(Player) || !Player->IsLocalController() || Player->GetWorld() != World)
    { Detail = TEXT("LocalGamePlayerRequired"); return false; }
    FString URL;
    if (!BuildConnectionURL(Player, Address, URL, Detail)) return false;
    UE_LOG(LogTemp, Display, TEXT("DLC31.Connect|Readiness=%s|Declaration=%d|ServerAuthorityStillRequired=1"), *Detail, URL.EndsWith(TEXT("=1")) ? 1 : 0);
    Player->ClientTravel(URL, TRAVEL_Absolute); return true;
}

bool UHorizonDemoDLCSessionLibrary::RequestDLCActivation(UObject* WorldContext, FString& Detail)
{
    if (!IsInGameThread()) { Detail = TEXT("GameThreadRequired"); return false; }
    UWorld* World = IsValid(WorldContext) ? WorldContext->GetWorld() : nullptr;
    if (!World || !World->IsGameWorld() || World->bIsTearingDown) { Detail = TEXT("LiveGameContextRequired"); return false; }
    if (HorizonDemoDLCSession::ConnectedOrTravelling(*World)) { Detail = TEXT("DisconnectAndFinishTravelBeforeContentTransition"); return false; }
    if (World->GetNetMode() != NM_Standalone)
    {
        const auto* Mode = World->GetAuthGameMode<AHorizonRPGDemoGameModeBase>();
        if (!Mode || Mode->GetDLCSessionProfile() != EHorizonDemoDLCSessionProfile::Dlc01Required)
        { Detail = TEXT("StartDlc01RequiredSessionBeforeActivation"); return false; }
    }
    auto* Features = GEngine ? GEngine->GetEngineSubsystem<UGameFeaturesSubsystem>() : nullptr;
    FString URL;
    if (!Features || !Features->GetPluginURLByName(FStringView(TEXT("HorizonRPGDemoDLC01")), URL))
    { Detail = TEXT("OriginalProviderUnresolvable"); return false; }
    if (HorizonDemoDLCSession::bActivationPending || HorizonDemoDLCSession::bDefinitionPreparationPending ||
        HorizonDemoDLCSession::bClassPreparationPending)
    { Detail = TEXT("ActivationOrDefinitionPreparationPending"); return false; }
    HorizonDemoDLCSession::bActivationPending = true;
    const uint64 Serial = ++HorizonDemoDLCSession::ActivationSerial;
    const TWeakObjectPtr<UObject> WeakOwner(WorldContext);
    const TWeakObjectPtr<UWorld> WeakWorld(World);
    Features->LoadAndActivateGameFeaturePlugin(URL, FGameFeaturePluginLoadComplete::CreateLambda([Serial, WeakOwner, WeakWorld](const auto& Result)
    {
        if (Serial == HorizonDemoDLCSession::ActivationSerial) HorizonDemoDLCSession::bActivationPending = false;
        UE_LOG(LogTemp, Display, TEXT("DLC31.Activation|NativeCompleted=%d|ReadinessMustBeRechecked=1"), int32(Result.HasValue()));
        if (!Result.HasValue() || Serial != HorizonDemoDLCSession::ActivationSerial || !WeakOwner.IsValid() ||
            !WeakWorld.IsValid() || WeakWorld->bIsTearingDown || WeakOwner->GetWorld() != WeakWorld.Get() ||
            HorizonDemoDLCSession::ConnectedOrTravelling(*WeakWorld)) return;
        // Activation registers the source; it does not guarantee a warm definition cache.
        // The existing request owns epoch/provenance and consumer/world cancellation fences.
        FHorizonGameItemDefinition Definition;
        Definition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("DLC01_Weapon01")));
        HorizonDemoDLCSession::bDefinitionPreparationPending = true;
        auto Lease = FHorizonGameItemInventoryDefinitionResolver::RequestDefinition(Definition, *WeakOwner, WeakWorld.Get(),
            FHorizonGameItemDefinitionComplete::CreateLambda([Serial, WeakOwner, WeakWorld](const auto& View)
            {
                const bool bCurrent = View.Availability == EHorizonGameItemDefinitionAvailability::Available &&
                    View.Provenance.bSourceVerified && View.Provenance.ProviderRegistrationId != 0 &&
                    View.Provenance.TablePath == HorizonDemoDLCSession::TablePath &&
                    FHorizonGameItemInventoryDefinitionResolver::IsCurrent(View);
                UE_LOG(LogTemp, Display, TEXT("DLC31.Preparation|CurrentOriginalDefinition=%d|ReadinessMustBeRechecked=1"), int32(bCurrent));
                if (bCurrent) HorizonDemoDLCSession::PrepareClass(Serial, WeakOwner, WeakWorld, View);
            }));
        // Keep inline callbacks safe, and retire only this caller's lease on a later tick.
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Lease, Serial, WeakOwner, WeakWorld](float)
        {
            const bool bAlive = WeakOwner.IsValid() && WeakWorld.IsValid() && !WeakWorld->bIsTearingDown &&
                WeakOwner->GetWorld() == WeakWorld.Get();
            if (!bAlive) Lease->Cancel(); // Local cancellation does not complete native registry IO.
            const bool bPending = bAlive && Lease->GetResult().Availability == EHorizonGameItemDefinitionAvailability::Pending;
            if (!bPending && Serial == HorizonDemoDLCSession::ActivationSerial)
                HorizonDemoDLCSession::bDefinitionPreparationPending = false;
            return bPending;
        }));
    }));
    Detail = TEXT("ActivationRequested"); return true;
}

FHorizonRPGContentDeactivationResult UHorizonDemoDLCSessionLibrary::RequestDLCDeactivation(UObject* WorldContext)
{
    FHorizonRPGContentDeactivationResult Refused;
    if (!IsInGameThread()) { Refused.Detail = TEXT("GameThreadRequired"); return Refused; }
    UWorld* World = IsValid(WorldContext) ? WorldContext->GetWorld() : nullptr;
    auto* Bridge = HorizonDemoDLCSession::Bridge();
    if (!Bridge || !World || !World->IsGameWorld() || World->bIsTearingDown)
    { Refused.Detail = TEXT("LiveGameContextRequired"); return Refused; }
    if (HorizonDemoDLCSession::ConnectedOrTravelling(*World))
    { Refused.Outcome = EHorizonRPGContentDeactivationOutcome::Blocked; Refused.Detail = TEXT("DisconnectAndFinishTravelBeforeContentTransition"); return Refused; }
    if (HorizonDemoDLCSession::bActivationPending)
    { Refused.Outcome = EHorizonRPGContentDeactivationOutcome::Blocked; Refused.Detail = TEXT("ActivationNativeCompletionPending"); return Refused; }
    if (HorizonDemoDLCSession::bClassPreparationPending)
    { Refused.Outcome = EHorizonRPGContentDeactivationOutcome::Blocked; Refused.Detail = TEXT("RequiredTypeNativeCompletionPending"); return Refused; }
    return Bridge->RequestCooperativeDeactivation(WorldContext, FGuid::NewGuid(), {});
}

FHorizonRPGContentDeactivationResult UHorizonDemoDLCSessionLibrary::GetDLCDeactivationResult(const FGuid& RequestId)
{
    auto* Bridge = IsInGameThread() ? HorizonDemoDLCSession::Bridge() : nullptr;
    return Bridge ? Bridge->GetCooperativeDeactivationResult(RequestId) : FHorizonRPGContentDeactivationResult();
}

bool UHorizonDemoDLCSessionLibrary::ReleaseDLCDeactivationResult(const FGuid& RequestId)
{
    auto* Bridge = IsInGameThread() ? HorizonDemoDLCSession::Bridge() : nullptr;
    return Bridge && Bridge->ReleaseCooperativeDeactivationResult(RequestId);
}

namespace HorizonDemoDLCSession
{
static FAutoConsoleCommandWithWorldAndArgs Status(TEXT("Hrr.Dlc.Status"), TEXT("Query actual local original DLC readiness."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    { FString Detail; const bool bReady = UHorizonDemoDLCSessionLibrary::IsOriginalDLCReady(World, Detail);
      UE_LOG(LogTemp, Display, TEXT("DLC31.Status|Ready=%d|Detail=%s"), int32(bReady), *Detail); }));
static FAutoConsoleCommandWithWorldAndArgs Activate(TEXT("Hrr.Dlc.Activate"), TEXT("Request supported original DLC activation."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    { FString Detail; const bool bRequested = UHorizonDemoDLCSessionLibrary::RequestDLCActivation(World, Detail);
      UE_LOG(LogTemp, Display, TEXT("DLC31.Activate|Requested=%d|Detail=%s"), int32(bRequested), *Detail); }));
static FAutoConsoleCommandWithWorldAndArgs Connect(TEXT("Hrr.Dlc.Connect"), TEXT("Connect <host:port> with actual local readiness."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    { FString Detail; const bool bRequested = Args.Num() == 1 && UHorizonDemoDLCSessionLibrary::ConnectDLCSession(World, Args[0], Detail);
      UE_LOG(LogTemp, Display, TEXT("DLC31.ConnectRequest|Submitted=%d|Detail=%s"), int32(bRequested), *Detail); }));
static FAutoConsoleCommandWithWorldAndArgs Deactivate(TEXT("Hrr.Dlc.Deactivate"), TEXT("Request guarded shutdown; retain ID for result/release."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    { const auto Result = UHorizonDemoDLCSessionLibrary::RequestDLCDeactivation(World);
      UE_LOG(LogTemp, Display, TEXT("DLC31.Deactivate|Id=%s|Outcome=%d|Detail=%s"), *Result.RequestId.ToString(), int32(Result.Outcome), *Result.Detail); }));
static FAutoConsoleCommandWithWorldAndArgs Result(TEXT("Hrr.Dlc.Result"), TEXT("Query guarded shutdown <request-guid>."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
    { FGuid Id; if (Args.Num() != 1 || !FGuid::Parse(Args[0], Id)) return;
      const auto Value = UHorizonDemoDLCSessionLibrary::GetDLCDeactivationResult(Id);
      UE_LOG(LogTemp, Display, TEXT("DLC31.DeactivationResult|Outcome=%d|Detail=%s|Blockers=%d"), int32(Value.Outcome), *Value.Detail, Value.Blockers.Num());
      UE_LOG(LogTemp, Display, TEXT("DLC32.Coverage|RequestId=%s|Nodes=%d|NativeNodes=%lld|MemoReuse=%d|PrimitiveLeaves=%d|Depth=%d|TraversalComplete=%d|CoverageComplete=%d|BudgetExhausted=%d|TotalBlockers=%d|Returned=%d|Truncated=%d"),
          *Id.ToString(), Value.InspectedNodeCount, static_cast<long long>(Value.NativeInspectedNodeCount),
          Value.ReusedObjectValueCount, Value.ReviewedPrimitiveValueCount, Value.MaxInspectedDepth, int32(Value.bTraversalComplete),
          int32(Value.bCoverageComplete), int32(Value.bTraversalBudgetExhausted), Value.TotalBlockerCount,
          Value.Blockers.Num(), int32(Value.bBlockersTruncated));
      for (int32 Index = 0; Index < Value.Blockers.Num(); ++Index)
      {
          const auto& Blocker = Value.Blockers[Index];
          UE_LOG(LogTemp, Display, TEXT("DLC31.DeactivationBlocker|RequestId=%s|Index=%d|Kind=%d|ItemInstanceId=%s")
              TEXT("|OperationId=%s|Object=%s|World=%s|Dependency=%s|Reason=%s"),
              *Id.ToString(), Index, int32(Blocker.Kind), *Blocker.ItemInstanceId.ToString(),
              *Blocker.OperationId.ToString(), *Blocker.ObjectPath, *Blocker.WorldPath,
              *Blocker.DependencyPath, *Blocker.Reason);
          UE_LOG(LogTemp, Display, TEXT("DLC32.BlockerPath|RequestId=%s|Index=%d|Property=%s|ReferencedObject=%s|Definition=%s|Source=%s|Registration=%llu|Epoch=%llu"),
              *Id.ToString(), Index, *Blocker.PropertyPath, *Blocker.ReferencedObjectPath,
              *Blocker.DefinitionId, *Blocker.SourceTablePath,
              static_cast<unsigned long long>(Blocker.ProviderRegistrationId), static_cast<unsigned long long>(Blocker.ProviderEpoch));
      } }));
static FAutoConsoleCommandWithWorldAndArgs Release(TEXT("Hrr.Dlc.Release"), TEXT("Release only a terminal owned shutdown receipt <request-guid>."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
    { FGuid Id; if (Args.Num() != 1 || !FGuid::Parse(Args[0], Id)) return;
      UE_LOG(LogTemp, Display, TEXT("DLC31.Release|Released=%d"), int32(UHorizonDemoDLCSessionLibrary::ReleaseDLCDeactivationResult(Id))); }));
}
