// Observes availability of the original DLC source without owning its registration.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "GameFeatureStateChangeObserver.h"
#include "Subsystems/EngineSubsystem.h"
#include "UObject/SoftObjectPath.h"
#include "Type/HorizonRPGContentDeactivation.h"
#include "HorizonDemoDefinitionAvailabilitySubsystem.generated.h"

class UGameFeaturesSubsystem;
struct FHorizonGameItemProviderAvailability;

/** The Engine DataRegistrySource action remains the sole owner of source registration. */
UCLASS()
class HORIZONRPGDEMO_API UHorizonDemoDefinitionAvailabilitySubsystem final
    : public UEngineSubsystem, public IGameFeatureStateChangeObserver
{
    GENERATED_BODY()

public:
    void Initialize(FSubsystemCollectionBase& Collection) override;
    void Deinitialize() override;

    FHorizonRPGContentDeactivationResult RequestCooperativeDeactivation(UObject* AuthorityContext,
        const FGuid& RequestId, FHorizonRPGContentDeactivationComplete Complete);
    FHorizonRPGContentDeactivationResult PrepareCooperativeDeactivation(UObject* AuthorityContext, const FGuid& RequestId);
    FHorizonRPGContentDeactivationResult SubmitCooperativeDeactivation(const FGuid& RequestId,
        FHorizonRPGContentDeactivationComplete Complete);
    FHorizonRPGContentDeactivationResult CancelCooperativeDeactivation(const FGuid& RequestId);
    FHorizonRPGContentDeactivationResult GetCooperativeDeactivationResult(const FGuid& RequestId) const;
    /** Forget a settled receipt only. Use a new request ID after release; active ownership is never released here. */
    bool ReleaseCooperativeDeactivationResult(const FGuid& RequestId);

    void OnGameFeatureRegistering(const UGameFeatureData* Data, const FString& PluginName,
        const FString& PluginURL) override;
    void OnGameFeatureActivating(const UGameFeatureData* Data, const FString& PluginURL) override;
    void OnGameFeatureActivated(const UGameFeatureData* Data, const FString& PluginURL) override;
    void OnGameFeatureDeactivating(const UGameFeatureData* Data, FGameFeatureDeactivatingContext& Context,
        const FString& PluginURL) override;
    void OnGameFeatureUnregistering(const UGameFeatureData* Data, const FString& PluginName,
        const FString& PluginURL) override;
    void OnGameFeatureTerminating(const FString& PluginURL) override;

private:
    FHorizonGameItemProviderAvailability QueryProvider(const FSoftObjectPath& SourceAssetPath) const;
    void BlockProvider();
    bool IsOriginalPlugin(const FString& PluginURL) const;
    void ReleaseAdmission();
    void FinishDeactivation(const FGuid& RequestId, EHorizonRPGContentDeactivationOutcome Outcome, FString Detail);
    bool TickDeactivation(float);
    bool SettleUnexpectedDeactivation();

    TWeakObjectPtr<UGameFeaturesSubsystem> Features;
    FString OriginalPluginURL;
    uint64 QueryRegistration = 0;
    uint64 ProviderEpoch = 1;
    bool bActivationComplete = false;
    TMap<FGuid, FHorizonRPGContentDeactivationResult> DeactivationResults;
    TMap<FGuid, FHorizonRPGContentDeactivationComplete> DeactivationCompletions;
    FGuid ActiveDeactivationId;
    TWeakObjectPtr<UObject> DeactivationAuthority;
    uint64 AdmissionToken = 0;
    bool bDeactivationSubmitted = false;
    bool bUnexpectedDeactivation = false;
    double DeactivationDeadline = 0.0;
    FTSTicker::FDelegateHandle DeactivationTicker;
};
