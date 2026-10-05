#include "GameFramework/HorizonWeightDemoHUD.h"

#include "GameFramework/HorizonWeightDemoInventoryActor.h"
#include "Component/HorizonInventoryBaseManagerComponent.h"
#include "DataTable/HorizonGameItemTableRow.h"
#include "HorizonInventoryItemInstance.h"
#include "Type/HorizonInventoryWeightTypes.h"
#include "Components/InputComponent.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonWeightDemoHUD)

namespace
{
FString Kilograms(int64 Units)
{
    return FString::Printf(TEXT("%.2f"), FHorizonInventoryWeightUnits::ToKilograms(Units));
}

FString OperationSummary(const FHorizonInventoryOperationResult& Result)
{
    return FString::Printf(TEXT("%s / %s | accepted %d of %d | remainder %d"),
        *StaticEnum<EHorizonInventoryOperationStatus>()->GetNameStringByValue(int64(Result.Status)),
        *StaticEnum<EHorizonInventoryOperationError>()->GetNameStringByValue(int64(Result.Error)),
        Result.AcceptedAmount, Result.RequestedAmount, Result.RemainderAmount);
}
}

void AHorizonWeightDemoHUD::BeginPlay()
{
    Super::BeginPlay();
    APlayerController* Controller = GetOwningPlayerController();
    if (!Controller) { return; }
    Controller->bShowMouseCursor = true;
    Controller->bEnableClickEvents = true;
    FInputModeGameAndUI Mode;
    Mode.SetHideCursorDuringCapture(false);
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    Controller->SetInputMode(Mode);
    EnableInput(Controller);
    if (!InputComponent) { return; }
    InputComponent->BindKey(EKeys::B, IE_Pressed, this, &ThisClass::TransferBag);
    InputComponent->BindKey(EKeys::One, IE_Pressed, this, &ThisClass::TransferCargo);
    InputComponent->BindKey(EKeys::Q, IE_Pressed, this, &ThisClass::TransferQuarter);
    InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &ThisClass::TransferSelected);
    InputComponent->BindKey(EKeys::Add, IE_Pressed, this, &ThisClass::IncreaseAmount);
    InputComponent->BindKey(EKeys::Subtract, IE_Pressed, this, &ThisClass::DecreaseAmount);
    InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ThisClass::ResetScenario);
}

void AHorizonWeightDemoHUD::DrawButton(FName Name, const FString& Label, float X, float Y, float Width)
{
    const float Height = 36.0f * TextScale;
    DrawRect(PanelColor, X, Y, Width, Height);
    DrawText(Label, TextColor, X + 10.0f, Y + 10.0f, nullptr, TextScale);
    AddHitBox(FVector2D(X, Y), FVector2D(Width, Height), Name, true);
}

void AHorizonWeightDemoHUD::DrawInventory(AHorizonWeightDemoInventoryActor* Actor, float X, float Y, float Width)
{
    if (!Actor || !Actor->GetInventory()) { return; }
    DrawRect(PanelColor, X, Y, Width, 280.0f * TextScale);
    const float Line = 26.0f * TextScale;
    float RowY = Y + 12.0f;
    DrawText(Actor->InventoryTitle.ToString(), AccentColor, X + 12.0f, RowY, nullptr, TextScale);
    RowY += Line;
    const auto Query = Actor->GetInventory()->QueryInventoryWeight();
    const FString QueryStatus = StaticEnum<EHorizonInventoryWeightQueryStatus>()->GetNameStringByValue(
        int64(Query.Status));
    const FString Budget = Query.IsValid() ? FString::Printf(TEXT("%s / %s kg | %s kg remaining"),
        *Kilograms(Query.CurrentWeightUnits), *Kilograms(Query.MaxWeightUnits), *Kilograms(Query.RemainingWeightUnits))
        : FString::Printf(TEXT("Weight unavailable: %s"), *QueryStatus);
    DrawText(Budget, TextColor, X + 12.0f, RowY, nullptr, TextScale);
    RowY += Line;
    DrawText(TEXT("Status: ") + QueryStatus, TextColor, X + 12.0f, RowY, nullptr, TextScale);
    RowY += Line;
    if (!Actor->IsReady())
    {
        DrawText(Actor->GetInitializationError(), FLinearColor::Red, X + 12.0f, RowY, nullptr, TextScale);
        return;
    }
    TArray<UHorizonInventoryItemInstance*> Items;
    Actor->GetInventory()->GetItemInstances(Items);
    if (Items.IsEmpty()) { DrawText(TEXT("Empty inventory"), TextColor, X + 12.0f, RowY, nullptr, TextScale); }
    for (UHorizonInventoryItemInstance* Item : Items)
    {
        if (!IsValid(Item)) { continue; }
        const auto* Row = Item->GetGameItemDefinition().GetGameItemTableRow();
        const FString Title = Row ? Row->Title.ToString()
            : Item->GetGameItemDefinition().RegistryId.ItemName.ToString();
        const bool bSelected = SelectedItem.Get() == Item;
        DrawText(FString::Printf(TEXT("%s%s x%d"), bSelected ? TEXT("> ") : TEXT(""), *Title,
            Item->GetGameItemAmount()), bSelected ? AccentColor : TextColor, X + 12.0f, RowY, nullptr, TextScale);
        const FName HitName(*FString::Printf(TEXT("Item_%d"), ItemHitBoxes.Num()));
        ItemHitBoxes.Add({HitName, Actor, Item});
        AddHitBox(FVector2D(X + 8.0f, RowY), FVector2D(Width - 16.0f, Line), HitName, true);
        RowY += Line;
        TArray<UHorizonInventoryBaseManagerComponent*> Managers;
        Actor->GetComponents(Managers);
        for (UHorizonInventoryBaseManagerComponent* Child : Managers)
        {
            if (!IsValid(Child) || !Child->IsRegistered() || !Child->IsInventoryContainerGraphParticipant())
            {
                continue;
            }
            const auto Reference = Child->GetInventoryContainerReference();
            if (Reference.OwnerItemInstanceId != Item->GetInstanceId()) { continue; }
            const auto ChildQuery = Child->QueryInventoryWeight();
            DrawText(FString::Printf(TEXT("  %s: %s kg contents"), *Reference.ContainerKey.ToString(),
                ChildQuery.IsValid() ? *Kilograms(ChildQuery.CurrentWeightUnits) : TEXT("unavailable")),
                TextColor, X + 12.0f, RowY, nullptr, TextScale * 0.85f);
            RowY += Line;
            TArray<UHorizonInventoryItemInstance*> Contents;
            Child->GetItemInstances(Contents);
            for (const auto* Content : Contents)
            {
                if (!IsValid(Content)) { continue; }
                const auto* ContentRow = Content->GetGameItemDefinition().GetGameItemTableRow();
                const FString ContentTitle = ContentRow ? ContentRow->Title.ToString() : TEXT("Unavailable definition");
                DrawText(FString::Printf(TEXT("    %s x%d"), *ContentTitle, Content->GetGameItemAmount()),
                    TextColor, X + 12.0f, RowY, nullptr, TextScale * 0.85f);
                RowY += Line;
            }
        }
    }
}

void AHorizonWeightDemoHUD::DrawHUD()
{
    Super::DrawHUD();
    if (!Canvas) { return; }
    Source.Reset();
    Target.Reset();
    bool bDuplicateRole = false;
    for (TActorIterator<AHorizonWeightDemoInventoryActor> It(GetWorld()); It; ++It)
    {
        auto& RoleActor = It->InventoryRole == EHorizonWeightDemoInventoryRole::Source ? Source : Target;
        if (RoleActor.IsValid()) { bDuplicateRole = true; }
        RoleActor = *It;
    }
    DrawRect(BackgroundColor, 0.0f, 0.0f, Canvas->SizeX, Canvas->SizeY);
    DrawText(Heading.ToString(), AccentColor, Margin, Margin, nullptr, TextScale * 1.5f);
    if (bDuplicateRole || !Source.IsValid() || !Target.IsValid())
    {
        DrawText(TEXT("The map must contain exactly one Source and one Target inventory actor."),
            FLinearColor::Red, Margin, Margin + 50.0f, nullptr, TextScale);
        Source.Reset();
        Target.Reset();
        return;
    }
    ItemHitBoxes.Reset();
    const float Width = (Canvas->SizeX - 3.0f * Margin) * 0.5f;
    const float PanelY = Margin + 55.0f * TextScale;
    DrawInventory(Source.Get(), Margin, PanelY, Width);
    DrawInventory(Target.Get(), Margin * 2.0f + Width, PanelY, Width);
    float Y = PanelY + 292.0f * TextScale;
    DrawText(TEXT("Try B: filled bag, 1: 1 kg cargo, then Q: 0.25 kg exact fit."),
        TextColor, Margin, Y, nullptr, TextScale);
    Y += 30.0f * TextScale;
    const float ButtonWidth = (Canvas->SizeX - 5.0f * Margin) * 0.25f;
    DrawButton(TEXT("Bag"), TEXT("B  Transfer bag"), Margin, Y, ButtonWidth);
    DrawButton(TEXT("Cargo"), TEXT("1  Transfer 1 kg"), Margin * 2.0f + ButtonWidth, Y, ButtonWidth);
    DrawButton(TEXT("Quarter"), TEXT("Q  Transfer 0.25 kg"), Margin * 3.0f + ButtonWidth * 2.0f, Y, ButtonWidth);
    DrawButton(TEXT("Reset"), TEXT("R  Reset"), Margin * 4.0f + ButtonWidth * 3.0f, Y, ButtonWidth);
    Y += 46.0f * TextScale;
    DrawButton(TEXT("Transfer"), TEXT("Enter  Transfer selected"), Margin, Y, ButtonWidth * 1.5f);
    DrawButton(TEXT("Less"), TEXT("-"), Margin * 2.0f + ButtonWidth * 1.5f, Y, 45.0f);
    DrawButton(TEXT("More"), TEXT("+"), Margin * 2.0f + ButtonWidth * 1.5f + 55.0f, Y, 45.0f);
    DrawText(FString::Printf(TEXT("Amount: %d"), TransferAmount), TextColor,
        Margin * 2.0f + ButtonWidth * 1.5f + 120.0f, Y + 10.0f, nullptr, TextScale);
    Y += 48.0f * TextScale;
    if (bHasResult)
    {
        DrawText(OperationSummary(LastResult), LastResult.IsCommitted() ? AccentColor : FLinearColor::Yellow,
            Margin, Y, nullptr, TextScale);
    }
}

void AHorizonWeightDemoHUD::NotifyHitBoxClick(FName BoxName)
{
    Super::NotifyHitBoxClick(BoxName);
    if (BoxName == TEXT("Bag")) { TransferBag(); }
    else if (BoxName == TEXT("Cargo")) { TransferCargo(); }
    else if (BoxName == TEXT("Quarter")) { TransferQuarter(); }
    else if (BoxName == TEXT("Transfer")) { TransferSelected(); }
    else if (BoxName == TEXT("Less")) { DecreaseAmount(); }
    else if (BoxName == TEXT("More")) { IncreaseAmount(); }
    else if (BoxName == TEXT("Reset")) { ResetScenario(); }
    else if (const auto* Hit = ItemHitBoxes.FindByPredicate(
        [BoxName](const auto& Entry) { return Entry.Name == BoxName; }))
    {
        SelectedOwner = Hit->Owner;
        SelectedItem = Hit->Item;
    }
}

void AHorizonWeightDemoHUD::TransferSelected()
{
    if (!SelectedOwner.IsValid()) { return; }
    AHorizonWeightDemoInventoryActor* Destination = SelectedOwner == Source ? Target.Get() : Source.Get();
    LastResult = SelectedOwner->TransferItem(SelectedItem.Get(), Destination, TransferAmount);
    bHasResult = true;
    if (LastResult.IsCommitted()) { SelectedItem.Reset(); SelectedOwner.Reset(); }
}

void AHorizonWeightDemoHUD::TransferSourceRow(FName RowName)
{
    if (!Source.IsValid()) { return; }
    TArray<UHorizonInventoryItemInstance*> Items;
    Source->GetInventory()->GetItemInstancesByDefinition(Source->MakeDefinition(RowName), false, Items);
    LastResult = Source->TransferItem(Items.IsEmpty() ? nullptr : Items[0], Target.Get(), 1);
    bHasResult = true;
}

void AHorizonWeightDemoHUD::TransferBag() { TransferSourceRow(TEXT("CanvasBag")); }
void AHorizonWeightDemoHUD::TransferCargo() { TransferSourceRow(TEXT("Cargo")); }
void AHorizonWeightDemoHUD::TransferQuarter() { TransferSourceRow(TEXT("QuarterMass")); }
void AHorizonWeightDemoHUD::IncreaseAmount() { TransferAmount = FMath::Min(TransferAmount, MAX_int32 - 1) + 1; }
void AHorizonWeightDemoHUD::DecreaseAmount() { TransferAmount = FMath::Max(1, TransferAmount - 1); }
void AHorizonWeightDemoHUD::ResetScenario()
{
    UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)));
}
