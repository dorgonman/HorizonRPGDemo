#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HorizonInventoryOperation.h"
#include "HorizonWeightDemoInventoryActor.generated.h"

class UDataRegistry;
class UHorizonInventoryBaseManagerComponent;
class UHorizonInventoryItemInstance;
class UHorizonInventoryWeightBasedManagerComponent;

UENUM(BlueprintType)
enum class EHorizonWeightDemoInventoryRole : uint8
{
    Source,
    Target,
};

USTRUCT(BlueprintType)
struct HORIZONRPGDEMO_API FHorizonWeightDemoSeedContent
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weight Demo")
    FName ContainerKey;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weight Demo")
    FName RowName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weight Demo", meta = (ClampMin = "1"))
    int32 Amount = 1;
};

USTRUCT(BlueprintType)
struct HORIZONRPGDEMO_API FHorizonWeightDemoSeedItem
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weight Demo")
    FName RowName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weight Demo", meta = (ClampMin = "1"))
    int32 Amount = 1;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weight Demo")
    TArray<FHorizonWeightDemoSeedContent> Contents;
};

/** A real actor-owned inventory initialized from saved registry rows and map properties. */
UCLASS(Blueprintable)
class HORIZONRPGDEMO_API AHorizonWeightDemoInventoryActor : public AActor
{
    GENERATED_BODY()

public:
    AHorizonWeightDemoInventoryActor();
    virtual void BeginPlay() override;

    bool InitializeInventory();
    bool IsReady() const { return bReady; }
    const FString& GetInitializationError() const { return InitializationError; }
    UHorizonInventoryBaseManagerComponent* GetInventory() const;
    FHorizonGameItemDefinition MakeDefinition(FName RowName) const;
    UHorizonInventoryBaseManagerComponent* FindOwnedInventory(
        const UHorizonInventoryItemInstance* OwnerItem, FName ContainerKey) const;
    FHorizonInventoryOperationResult TransferItem(UHorizonInventoryItemInstance* Item,
        AHorizonWeightDemoInventoryActor* Target, int32 Amount = 1);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weight Demo")
    EHorizonWeightDemoInventoryRole InventoryRole = EHorizonWeightDemoInventoryRole::Source;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weight Demo")
    FText InventoryTitle;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weight Demo")
    TSoftObjectPtr<UDataRegistry> ItemRegistry;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weight Demo", meta = (ClampMin = "0"))
    int64 MaxWeightUnits = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weight Demo")
    TArray<FHorizonWeightDemoSeedItem> InitialItems;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weight Demo")
    FHorizonInventoryOperationResult LastOperation;

private:
    UPROPERTY(VisibleAnywhere, Category = "Weight Demo")
    TObjectPtr<UHorizonInventoryWeightBasedManagerComponent> Inventory;

    UPROPERTY(Transient)
    TObjectPtr<UDataRegistry> LoadedRegistry;

    bool bReady = false;
    bool bInitializing = false;
    FString InitializationError;
};
