// Observes availability of the original DLC source without owning its registration.
#pragma once

#include "CoreMinimal.h"
#include "GameFeatureStateChangeObserver.h"
#include "Subsystems/EngineSubsystem.h"
#include "UObject/SoftObjectPath.h"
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

    TWeakObjectPtr<UGameFeaturesSubsystem> Features;
    FString OriginalPluginURL;
    uint64 QueryRegistration = 0;
    uint64 ProviderEpoch = 1;
    bool bActivationComplete = false;
};
