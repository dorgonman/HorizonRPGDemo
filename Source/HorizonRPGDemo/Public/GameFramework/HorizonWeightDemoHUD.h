#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "HorizonInventoryOperation.h"
#include "HorizonWeightDemoHUD.generated.h"

class AHorizonWeightDemoInventoryActor;
class UHorizonInventoryItemInstance;

/** Editable presentation over real inventories; both mouse and keys execute the same operations. */
UCLASS(Blueprintable)
class HORIZONRPGDEMO_API AHorizonWeightDemoHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void BeginPlay() override;
    virtual void DrawHUD() override;
    virtual void NotifyHitBoxClick(FName BoxName) override;

    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Weight Demo|Appearance")
    FText Heading = FText::FromString(TEXT("Gameplay weight"));

    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Weight Demo|Appearance", meta = (ClampMin = "8"))
    float Margin = 24.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Weight Demo|Appearance", meta = (ClampMin = "0.5"))
    float TextScale = 1.25f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Weight Demo|Appearance")
    FLinearColor BackgroundColor = FLinearColor(0.025f, 0.035f, 0.055f, 1.0f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Weight Demo|Appearance")
    FLinearColor PanelColor = FLinearColor(0.065f, 0.085f, 0.12f, 1.0f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Weight Demo|Appearance")
    FLinearColor TextColor = FLinearColor(0.9f, 0.94f, 1.0f, 1.0f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Weight Demo|Appearance")
    FLinearColor AccentColor = FLinearColor(0.2f, 0.72f, 0.65f, 1.0f);

private:
    struct FItemHitBox
    {
        FName Name;
        TWeakObjectPtr<AHorizonWeightDemoInventoryActor> Owner;
        TWeakObjectPtr<UHorizonInventoryItemInstance> Item;
    };

    void DrawInventory(AHorizonWeightDemoInventoryActor* Actor, float X, float Y, float Width);
    void DrawButton(FName Name, const FString& Label, float X, float Y, float Width);
    void TransferSelected();
    void TransferBag();
    void TransferCargo();
    void TransferQuarter();
    void TransferSourceRow(FName RowName);
    void IncreaseAmount();
    void DecreaseAmount();
    void ResetScenario();

    TWeakObjectPtr<AHorizonWeightDemoInventoryActor> Source;
    TWeakObjectPtr<AHorizonWeightDemoInventoryActor> Target;
    TWeakObjectPtr<AHorizonWeightDemoInventoryActor> SelectedOwner;
    TWeakObjectPtr<UHorizonInventoryItemInstance> SelectedItem;
    TArray<FItemHitBox> ItemHitBoxes;
    FHorizonInventoryOperationResult LastResult;
    bool bHasResult = false;
    int32 TransferAmount = 1;
};
