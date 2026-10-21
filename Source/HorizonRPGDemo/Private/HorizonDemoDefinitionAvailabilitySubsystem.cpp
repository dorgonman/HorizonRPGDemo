#include "HorizonDemoDefinitionAvailabilitySubsystem.h"

#include "GameFeaturesSubsystem.h"
#include "GameFeatureTypes.h"
#include "Subsystems/SubsystemCollection.h"
#include "Type/HorizonGameItemInventoryDefinition.h"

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
    FHorizonGameItemInventoryDefinitionResolver::RemoveProviderQuery(*this, QueryRegistration);
    QueryRegistration = 0;
    if (UGameFeaturesSubsystem* Subsystem = Features.Get()) { Subsystem->RemoveObserver(this); }
    Features.Reset();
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
    if (IsOriginalPlugin(PluginURL)) { BlockProvider(); }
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
    if (IsOriginalPlugin(PluginURL)) { BlockProvider(); }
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
