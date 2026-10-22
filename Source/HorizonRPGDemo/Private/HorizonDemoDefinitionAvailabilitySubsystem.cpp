#include "HorizonDemoDefinitionAvailabilitySubsystem.h"

#include "GameFeaturesSubsystem.h"
#include "GameFeatureTypes.h"
#include "GameFeaturePluginOperationResult.h"
#include "Subsystems/SubsystemCollection.h"
#include "Type/HorizonGameItemInventoryDefinition.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace
{
const TCHAR* OriginalPluginName = TEXT("HorizonRPGDemoDLC01");
const TCHAR* OriginalMountRoot = TEXT("/HorizonRPGDemoDLC01/");
}

void UHorizonDemoDefinitionAvailabilitySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Features = Collection.InitializeDependency<UGameFeaturesSubsystem>();
    BlockProvider();
    QueryRegistration = FHorizonGameItemInventoryDefinitionResolver::InstallProviderQuery(*this,
        TArray<FName>{FName(OriginalMountRoot)},
        FHorizonGameItemProviderQuery::CreateUObject(this,
            &UHorizonDemoDefinitionAvailabilitySubsystem::QueryProvider));
    if (UGameFeaturesSubsystem* Subsystem = Features.Get())
    {
        Subsystem->GetPluginURLByName(FStringView(OriginalPluginName), OriginalPluginURL);
        // Current-state replay is needed when this subsystem initializes after the feature subsystem.
        Subsystem->AddObserver(this, UGameFeaturesSubsystem::EObserverPluginStateUpdateMode::CurrentAndFuture);
    }
}

void UHorizonDemoDefinitionAvailabilitySubsystem::Deinitialize()
{
    // Block the optional root before removing the observer or its weak Core query registration.
    BlockProvider();
    ReleaseAdmission();
    if (DeactivationTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(DeactivationTicker);
    DeactivationTicker.Reset();
    if (ActiveDeactivationId.IsValid())
        FinishDeactivation(ActiveDeactivationId, EHorizonRPGContentDeactivationOutcome::Unsupported,
            TEXT("Coordinator teardown; an already submitted Engine request cannot be cancelled locally"));
    FHorizonGameItemInventoryDefinitionResolver::RemoveProviderQuery(*this, QueryRegistration);
    QueryRegistration = 0;
    if (UGameFeaturesSubsystem* Subsystem = Features.Get()) { Subsystem->RemoveObserver(this); }
    Features.Reset();
    DeactivationCompletions.Reset();
    DeactivationResults.Reset();
    OriginalPluginURL.Reset();
    Super::Deinitialize();
}

bool UHorizonDemoDefinitionAvailabilitySubsystem::IsOriginalPlugin(const FString& PluginURL) const
{
    return !OriginalPluginURL.IsEmpty() && PluginURL == OriginalPluginURL;
}

void UHorizonDemoDefinitionAvailabilitySubsystem::BlockProvider()
{
    bActivationComplete = false;
    ++ProviderEpoch;
}

void UHorizonDemoDefinitionAvailabilitySubsystem::OnGameFeatureRegistering(
    const UGameFeatureData* Data, const FString& PluginName, const FString& PluginURL)
{
    if (PluginName == OriginalPluginName)
    {
        OriginalPluginURL = PluginURL;
        BlockProvider();
    }
}

void UHorizonDemoDefinitionAvailabilitySubsystem::OnGameFeatureActivating(
    const UGameFeatureData* Data, const FString& PluginURL)
{
    if (!IsOriginalPlugin(PluginURL)) return;
    const auto* Subsystem = Features.Get();
    // UE replays only Activating for LoadAndActivate on an already Active provider.
    // It does not run actions or send Activated again; preserve the proven activation.
    if (bActivationComplete && Subsystem && Subsystem->GetPluginState(PluginURL) == EGameFeaturePluginState::Active) return;
    BlockProvider();
}

void UHorizonDemoDefinitionAvailabilitySubsystem::OnGameFeatureActivated(
    const UGameFeatureData* Data, const FString& PluginURL)
{
    if (IsOriginalPlugin(PluginURL))
    {
        ++ProviderEpoch;
        bActivationComplete = true;
    }
}

void UHorizonDemoDefinitionAvailabilitySubsystem::OnGameFeatureDeactivating(
    const UGameFeatureData* Data, FGameFeatureDeactivatingContext& Context, const FString& PluginURL)
{
    // Engine observers run before DataRegistrySource actions withdraw their runtime source.
    if (IsOriginalPlugin(PluginURL))
    {
        if (!bDeactivationSubmitted)
        {
            UE_LOG(LogTemp, Warning, TEXT("DLC29.UnsupportedEngineBypass: raw Engine deactivation does not use the cooperative dependency guard"));
            if (auto* Prepared = DeactivationResults.Find(ActiveDeactivationId))
            {
                bUnexpectedDeactivation = true;
                Prepared->Outcome = EHorizonRPGContentDeactivationOutcome::Unsupported;
                Prepared->Detail = TEXT("Raw Engine deactivation interrupted preparation; admission remains owned until a stable state is observed");
            }
        }
        BlockProvider();
        // Keep our own admission token until the correlated native terminal callback.
    }
}

void UHorizonDemoDefinitionAvailabilitySubsystem::OnGameFeatureUnregistering(
    const UGameFeatureData* Data, const FString& PluginName, const FString& PluginURL)
{
    if (IsOriginalPlugin(PluginURL)) { BlockProvider(); }
}

void UHorizonDemoDefinitionAvailabilitySubsystem::OnGameFeatureTerminating(const FString& PluginURL)
{
    if (IsOriginalPlugin(PluginURL)) { BlockProvider(); }
}

FHorizonGameItemProviderAvailability UHorizonDemoDefinitionAvailabilitySubsystem::QueryProvider(
    const FSoftObjectPath& SourceAssetPath) const
{
    FHorizonGameItemProviderAvailability Result;
    Result.ProviderEpoch = ProviderEpoch;
    const UGameFeaturesSubsystem* Subsystem = Features.Get();
    Result.bAvailable = IsInGameThread() && QueryRegistration != 0 && bActivationComplete && Subsystem
        && SourceAssetPath.GetLongPackageName().StartsWith(OriginalMountRoot)
        && !OriginalPluginURL.IsEmpty()
        && Subsystem->GetPluginState(OriginalPluginURL) == EGameFeaturePluginState::Active;
    return Result;
}

FHorizonRPGContentDeactivationResult UHorizonDemoDefinitionAvailabilitySubsystem::RequestCooperativeDeactivation(
    UObject* AuthorityContext, const FGuid& RequestId, FHorizonRPGContentDeactivationComplete Complete)
{
    const auto Prepared = PrepareCooperativeDeactivation(AuthorityContext, RequestId);
    if (Prepared.Outcome == EHorizonRPGContentDeactivationOutcome::Ready)
        return SubmitCooperativeDeactivation(RequestId, MoveTemp(Complete));
    // Same-ID repeats replay their current status once; they never resubmit or replace an observer.
    if (Complete) Complete(Prepared);
    return Prepared;
}

FHorizonRPGContentDeactivationResult UHorizonDemoDefinitionAvailabilitySubsystem::PrepareCooperativeDeactivation(
    UObject* AuthorityContext, const FGuid& RequestId)
{
    FHorizonRPGContentDeactivationResult Result;
    Result.RequestId = RequestId;
    Result.ProviderRoot = FName(OriginalMountRoot);
    UGameFeaturesSubsystem* Subsystem = Features.Get();
    if (!IsInGameThread()) { Result.Detail = TEXT("Game thread required"); return Result; }
    // Stable observation can release a previous unsupported request even after its world ended.
    // This does not submit Engine work or authorize the caller's new preparation.
    SettleUnexpectedDeactivation();
    UWorld* World = IsValid(AuthorityContext) ? AuthorityContext->GetWorld() : nullptr;
    const auto* Actor = Cast<AActor>(AuthorityContext);
    if (!World || !World->IsGameWorld() || World->bIsTearingDown || World->GetNetMode() == NM_Client
        || (Actor && !Actor->HasAuthority()))
    {
        Result.Detail = TEXT("A live authoritative gameplay context is required");
        FHorizonRPGContentDependency Blocker; Blocker.Kind = EHorizonRPGContentDependencyKind::Authority;
        Blocker.ObjectPath = GetPathNameSafe(AuthorityContext); Blocker.Reason = Result.Detail;
        Result.Blockers.Add(MoveTemp(Blocker));
        return Result;
    }
    if (const auto* Existing = DeactivationResults.Find(RequestId)) return *Existing;
    if (!RequestId.IsValid() || !Subsystem || OriginalPluginURL.IsEmpty())
    { Result.Detail = TEXT("Invalid cooperative deactivation request"); return Result; }
    if (ActiveDeactivationId.IsValid() || DeactivationResults.Num() >= 64)
    { Result.Outcome = EHorizonRPGContentDeactivationOutcome::Busy; Result.Detail = TEXT("A request is active or the bounded receipt owner is full"); return Result; }
    if (!bActivationComplete || Subsystem->GetPluginState(OriginalPluginURL) != EGameFeaturePluginState::Active)
    { Result.Outcome = EHorizonRPGContentDeactivationOutcome::Busy; Result.Detail = TEXT("Provider is not stably Active"); return Result; }
    AdmissionToken = FHorizonGameItemInventoryDefinitionResolver::CloseContentAdmission(*this, Result.ProviderRoot,
        FHorizonGameItemContentAdmissionQuery::CreateLambda([](const UObject& Owner,
            const FHorizonGameItemDefinition* Definition, const UClass* CreatedClass, const FInstancedStruct* ProposedFragment)
        { return FHorizonRPGContentDeactivation::CanAdmitNewWork(FName(OriginalMountRoot), Owner, Definition, CreatedClass, ProposedFragment); }));
    if (!AdmissionToken)
    { Result.Outcome = EHorizonRPGContentDeactivationOutcome::Busy; Result.Detail = TEXT("Provider admission is owned by another request"); return Result; }
    Result = FHorizonRPGContentDeactivation::Inspect(Result.ProviderRoot);
    Result.RequestId = RequestId;
    DeactivationResults.Add(RequestId, Result);
    if (Result.Outcome != EHorizonRPGContentDeactivationOutcome::Ready)
    { ReleaseAdmission(); return Result; }
    ActiveDeactivationId = RequestId; DeactivationAuthority = AuthorityContext;
    DeactivationDeadline = FPlatformTime::Seconds() + 30.0;
    DeactivationTicker = FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateUObject(this, &ThisClass::TickDeactivation));
    return Result;
}

FHorizonRPGContentDeactivationResult UHorizonDemoDefinitionAvailabilitySubsystem::SubmitCooperativeDeactivation(
    const FGuid& RequestId, FHorizonRPGContentDeactivationComplete Complete)
{
    auto Result = GetCooperativeDeactivationResult(RequestId);
    if (!IsInGameThread() || RequestId != ActiveDeactivationId || bDeactivationSubmitted
        || Result.Outcome != EHorizonRPGContentDeactivationOutcome::Ready) return Result;
    if (!DeactivationAuthority.IsValid() || !DeactivationAuthority->GetWorld()
        || DeactivationAuthority->GetWorld()->bIsTearingDown || DeactivationAuthority->GetWorld()->GetNetMode() == NM_Client)
    { CancelCooperativeDeactivation(RequestId); return GetCooperativeDeactivationResult(RequestId); }
    // Recheck while the same gate is held; no cached empty proof crosses a public caller gap.
    auto Checked = FHorizonRPGContentDeactivation::Inspect(Result.ProviderRoot);
    if (Checked.Outcome != EHorizonRPGContentDeactivationOutcome::Ready)
    {
        Checked.RequestId = RequestId; DeactivationResults[RequestId] = Checked;
        ReleaseAdmission();
        FinishDeactivation(RequestId, Checked.Outcome, Checked.Detail);
        if (Complete) Complete(Checked);
        return Checked;
    }
    UGameFeaturesSubsystem* Subsystem = Features.Get();
    if (!Subsystem || !bActivationComplete || Subsystem->GetPluginState(OriginalPluginURL) != EGameFeaturePluginState::Active)
    { CancelCooperativeDeactivation(RequestId); return GetCooperativeDeactivationResult(RequestId); }
    Result.Outcome = EHorizonRPGContentDeactivationOutcome::Pending;
    Result.NativeOutcome = EHorizonRPGContentDeactivationOutcome::Pending;
    DeactivationResults[RequestId] = Result;
    DeactivationCompletions.Add(RequestId, MoveTemp(Complete));
    bDeactivationSubmitted = true;
    const TWeakObjectPtr<UHorizonDemoDefinitionAvailabilitySubsystem> WeakThis(this);
    Subsystem->DeactivateGameFeaturePlugin(OriginalPluginURL,
        FGameFeaturePluginDeactivateComplete::CreateLambda([WeakThis, RequestId](const UE::GameFeatures::FResult& Native)
    {
        auto* Self = WeakThis.Get();
        if (!Self || Self->ActiveDeactivationId != RequestId) return;
        if (auto* Stored = Self->DeactivationResults.Find(RequestId))
        {
            Stored->bEngineSettled = true;
            Stored->NativeOutcome = Native.HasValue() ? EHorizonRPGContentDeactivationOutcome::Completed
                : EHorizonRPGContentDeactivationOutcome::Failed;
            Stored->NativeDetail = Native.HasError() ? Native.GetError() : TEXT("Engine deactivation completed");
        }
        Self->ReleaseAdmission();
        Self->FinishDeactivation(RequestId, Native.HasValue() ? EHorizonRPGContentDeactivationOutcome::Completed
            : EHorizonRPGContentDeactivationOutcome::Failed,
            Native.HasError() ? Native.GetError() : TEXT("Engine deactivation completed"));
    }));
    return GetCooperativeDeactivationResult(RequestId);
}

void UHorizonDemoDefinitionAvailabilitySubsystem::ReleaseAdmission()
{
    if (AdmissionToken && FHorizonGameItemInventoryDefinitionResolver::OpenContentAdmission(*this, AdmissionToken))
        AdmissionToken = 0;
}

void UHorizonDemoDefinitionAvailabilitySubsystem::FinishDeactivation(const FGuid& RequestId,
    EHorizonRPGContentDeactivationOutcome Outcome, FString Detail)
{
    auto* Stored = DeactivationResults.Find(RequestId);
    if (!Stored) return;
    const bool TimedOut = Stored->Outcome == EHorizonRPGContentDeactivationOutcome::TimedOut;
    if (!TimedOut) { Stored->Outcome = Outcome; Stored->Detail = MoveTemp(Detail); }
    const auto Snapshot = *Stored;
    FHorizonRPGContentDeactivationComplete Callback;
    if (auto* Entry = DeactivationCompletions.Find(RequestId)) Callback = MoveTemp(*Entry);
    DeactivationCompletions.Remove(RequestId);
    ActiveDeactivationId.Invalidate(); DeactivationAuthority.Reset(); bDeactivationSubmitted = false;
    bUnexpectedDeactivation = false;
    if (DeactivationTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(DeactivationTicker);
    DeactivationTicker.Reset();
    if (Callback) Callback(Snapshot);
}

FHorizonRPGContentDeactivationResult UHorizonDemoDefinitionAvailabilitySubsystem::CancelCooperativeDeactivation(const FGuid& RequestId)
{
    auto Result = GetCooperativeDeactivationResult(RequestId);
    if (!IsInGameThread() || ActiveDeactivationId != RequestId) return Result;
    if (bUnexpectedDeactivation)
    {
        if (SettleUnexpectedDeactivation()) return GetCooperativeDeactivationResult(RequestId);
        Result.Outcome = EHorizonRPGContentDeactivationOutcome::TooLate;
        Result.Detail = TEXT("Unsupported raw Engine transition is not stably settled; local cancellation cannot release its admission");
        return Result;
    }
    if (bDeactivationSubmitted)
    { Result.Outcome = EHorizonRPGContentDeactivationOutcome::TooLate; Result.Detail = TEXT("Engine request already submitted; local cancellation cannot roll it back"); return Result; }
    ReleaseAdmission();
    FinishDeactivation(RequestId, EHorizonRPGContentDeactivationOutcome::Cancelled, TEXT("Preparation cancelled before Engine submission"));
    return GetCooperativeDeactivationResult(RequestId);
}

bool UHorizonDemoDefinitionAvailabilitySubsystem::TickDeactivation(float)
{
    if (!ActiveDeactivationId.IsValid()) { DeactivationTicker.Reset(); return false; }
    if (bUnexpectedDeactivation)
    {
        if (SettleUnexpectedDeactivation()) return false;
        if (FPlatformTime::Seconds() < DeactivationDeadline) return true;
        DeactivationResults.FindChecked(ActiveDeactivationId).Detail =
            TEXT("Unsupported raw Engine transition has no verified stable state; bounded observation stopped and admission remains owned");
        DeactivationTicker.Reset();
        return false;
    }
    if (FPlatformTime::Seconds() < DeactivationDeadline && DeactivationAuthority.IsValid()) return true;
    const FGuid RequestId = ActiveDeactivationId;
    if (!bDeactivationSubmitted)
    {
        ReleaseAdmission();
        FinishDeactivation(RequestId, EHorizonRPGContentDeactivationOutcome::TimedOut, TEXT("Preparation expired before Engine submission"));
        return false;
    }
    auto& Stored = DeactivationResults.FindChecked(RequestId);
    Stored.Outcome = EHorizonRPGContentDeactivationOutcome::TimedOut;
    Stored.Detail = TEXT("Local deadline elapsed; native transition ownership remains until actual completion");
    const auto Snapshot = Stored;
    FHorizonRPGContentDeactivationComplete Callback;
    if (auto* Entry = DeactivationCompletions.Find(RequestId)) Callback = MoveTemp(*Entry);
    DeactivationCompletions.Remove(RequestId); DeactivationTicker.Reset();
    if (Callback) Callback(Snapshot);
    return false;
}

bool UHorizonDemoDefinitionAvailabilitySubsystem::SettleUnexpectedDeactivation()
{
    if (!bUnexpectedDeactivation || !ActiveDeactivationId.IsValid()) return false;
    const auto* Subsystem = Features.Get();
    if (!Subsystem) return false;
    const auto State = Subsystem->GetPluginState(OriginalPluginURL);
    if (State != EGameFeaturePluginState::Loaded && State != EGameFeaturePluginState::Registered
        && State != EGameFeaturePluginState::Installed && State != EGameFeaturePluginState::Terminal
        && !(State == EGameFeaturePluginState::Active && bActivationComplete)) return false;
    const FGuid RequestId = ActiveDeactivationId;
    ReleaseAdmission();
    FinishDeactivation(RequestId, EHorizonRPGContentDeactivationOutcome::Unsupported,
        TEXT("Observed a stable Engine state after unsupported raw deactivation; no cooperative native completion is claimed"));
    return true;
}

bool UHorizonDemoDefinitionAvailabilitySubsystem::ReleaseCooperativeDeactivationResult(const FGuid& RequestId)
{
    if (!IsInGameThread() || RequestId == ActiveDeactivationId || DeactivationCompletions.Contains(RequestId)) return false;
    const auto* Stored = DeactivationResults.Find(RequestId);
    if (!Stored) return false;
    switch (Stored->Outcome)
    {
    case EHorizonRPGContentDeactivationOutcome::Blocked:
    case EHorizonRPGContentDeactivationOutcome::Busy:
    case EHorizonRPGContentDeactivationOutcome::Completed:
    case EHorizonRPGContentDeactivationOutcome::Failed:
    case EHorizonRPGContentDeactivationOutcome::Cancelled:
    case EHorizonRPGContentDeactivationOutcome::TimedOut:
    case EHorizonRPGContentDeactivationOutcome::Unsupported:
        return DeactivationResults.Remove(RequestId) == 1;
    default:
        return false;
    }
}

FHorizonRPGContentDeactivationResult UHorizonDemoDefinitionAvailabilitySubsystem::GetCooperativeDeactivationResult(
    const FGuid& RequestId) const
{
    if (const auto* Existing = DeactivationResults.Find(RequestId)) { return *Existing; }
    FHorizonRPGContentDeactivationResult Result;
    Result.RequestId = RequestId;
    Result.ProviderRoot = FName(OriginalMountRoot);
    Result.Detail = TEXT("Unknown cooperative deactivation request");
    return Result;
}
