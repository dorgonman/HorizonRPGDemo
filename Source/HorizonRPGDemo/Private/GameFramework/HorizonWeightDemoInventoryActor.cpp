#include "GameFramework/HorizonWeightDemoInventoryActor.h"

#include "Component/HorizonInventoryBaseManagerComponent.h"
#include "Component/HorizonInventoryWeightBasedManagerComponent.h"
#include "HorizonInventoryItemInstance.h"
#include "DataTable/HorizonGameItemTableRow.h"
#include "DataRegistry.h"
#include "DataRegistrySubsystem.h"
#include "Components/SceneComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(HorizonWeightDemoInventoryActor)

AHorizonWeightDemoInventoryActor::AHorizonWeightDemoInventoryActor()
{
    PrimaryActorTick.bCanEverTick = false;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Inventory = CreateDefaultSubobject<UHorizonInventoryWeightBasedManagerComponent>(TEXT("Inventory"));
}

void AHorizonWeightDemoInventoryActor::BeginPlay()
{
    Super::BeginPlay();
    InitializeInventory();
}

UHorizonInventoryBaseManagerComponent* AHorizonWeightDemoInventoryActor::GetInventory() const
{
    return Inventory;
}

FHorizonGameItemDefinition AHorizonWeightDemoInventoryActor::MakeDefinition(FName RowName) const
{
    FHorizonGameItemDefinition Definition;
    Definition.RegistryId.RegistryType = LoadedRegistry ? LoadedRegistry->GetRegistryType() : NAME_None;
    Definition.RegistryId.ItemName = RowName;
    return Definition;
}

UHorizonInventoryBaseManagerComponent* AHorizonWeightDemoInventoryActor::FindOwnedInventory(
    const UHorizonInventoryItemInstance* OwnerItem, FName ContainerKey) const
{
    if (!IsValid(OwnerItem) || ContainerKey.IsNone()) { return nullptr; }
    TArray<UHorizonInventoryBaseManagerComponent*> Managers;
    GetComponents(Managers);
    UHorizonInventoryBaseManagerComponent* Found = nullptr;
    for (UHorizonInventoryBaseManagerComponent* Manager : Managers)
    {
        if (!IsValid(Manager) || !Manager->IsRegistered() || !Manager->IsInventoryContainerGraphParticipant())
        {
            continue;
        }
        const auto Reference = Manager->GetInventoryContainerReference();
        if (Reference.OwnerItemInstanceId == OwnerItem->GetInstanceId() && Reference.ContainerKey == ContainerKey)
        {
            if (Found || Manager->IsOwnedContainerStaged()) { return nullptr; }
            Found = Manager;
        }
    }
    return Found;
}

bool AHorizonWeightDemoInventoryActor::InitializeInventory()
{
    if (bReady) { return true; }
    if (bInitializing) { return false; }
    TGuardValue<bool> Initializing(bInitializing, true);
    auto Fail = [this](const FString& Message)
    {
        InitializationError = Message;
        UE_LOG(LogTemp, Error, TEXT("Weight Demo %s: %s"), *GetName(), *Message);
        return false;
    };
    if (!HasAuthority() || !Inventory) { return Fail(TEXT("An authoritative inventory actor is required.")); }
    if (Inventory->GetNumOccupiedInventorySlot() != 0)
    {
        return Fail(TEXT("Initialization requires a fresh inventory; reload the map after a failed seed."));
    }
    LoadedRegistry = ItemRegistry.LoadSynchronous();
    UDataRegistrySubsystem* Subsystem = UDataRegistrySubsystem::Get();
    if (!LoadedRegistry || !Subsystem || LoadedRegistry->GetRegistryType().IsNone() ||
        !LoadedRegistry->GetItemStruct() ||
        !LoadedRegistry->GetItemStruct()->IsChildOf(FHorizonGameItemTableRow::StaticStruct()))
    {
        return Fail(TEXT("The authored item registry is missing or has the wrong row struct."));
    }
    if (Subsystem->GetRegistryForType(LoadedRegistry->GetRegistryType()) != LoadedRegistry &&
        !Subsystem->LoadRegistryPath(ItemRegistry.ToSoftObjectPath()))
    {
        return Fail(TEXT("The authored item registry could not be initialized."));
    }
    if (Subsystem->GetRegistryForType(LoadedRegistry->GetRegistryType()) != LoadedRegistry)
    {
        return Fail(TEXT("The registry type resolves to a different asset."));
    }
    if (InitialItems.IsEmpty()) { return Fail(TEXT("This map actor has no authored seed items.")); }
    for (const auto& Seed : InitialItems)
    {
        if (Seed.Amount <= 0 || !MakeDefinition(Seed.RowName).GetGameItemTableRow())
        {
            return Fail(FString::Printf(TEXT("Authored seed row '%s' is unavailable."), *Seed.RowName.ToString()));
        }
        for (const auto& Content : Seed.Contents)
        {
            if (Content.ContainerKey.IsNone() || Content.Amount <= 0 ||
                !MakeDefinition(Content.RowName).GetGameItemTableRow())
            {
                return Fail(TEXT("An authored child-container seed is invalid or unavailable."));
            }
        }
    }
    Inventory->InitInventorySlot(0, false);
    FHorizonInventoryWeightPolicyConfig Policy;
    Policy.bEnabled = true;
    Policy.bHasLimit = true;
    Policy.MaxWeightUnits = MaxWeightUnits;
    LastOperation = Inventory->SetInventoryWeightPolicyWithResult(Policy);
    if (!LastOperation.IsCommitted()) { return Fail(TEXT("The authored weight budget was rejected.")); }

    for (const auto& Seed : InitialItems)
    {
        FHorizonInventoryOperationRequest Request;
        Request.Operation = EHorizonInventoryOperationType::Add;
        Request.ItemDefinition = MakeDefinition(Seed.RowName);
        Request.Amount = Seed.Amount;
        Request.AmountPolicy = EHorizonInventoryAmountPolicy::AllOrNothing;
        LastOperation = Inventory->ExecuteInventoryOperation(Request);
        if (!LastOperation.IsCommitted())
        {
            return Fail(FString::Printf(TEXT("Public Add rejected '%s': %s."), *Seed.RowName.ToString(),
                *StaticEnum<EHorizonInventoryOperationError>()->GetNameStringByValue(int64(LastOperation.Error))));
        }
        if (Seed.Contents.IsEmpty()) { continue; }
        const auto* Added = LastOperation.ItemDeltas.FindByPredicate([this](const auto& Delta)
        {
            return Delta.AfterInventory == Inventory && Delta.BeforeAmount == 0 && Delta.AfterAmount == 1;
        });
        if (!Added || !Added->Item) { return Fail(TEXT("The seeded bag did not publish one physical item.")); }
        UHorizonInventoryItemInstance* OwnerItem = Added->Item;
        for (const auto& Content : Seed.Contents)
        {
            UHorizonInventoryBaseManagerComponent* Child = FindOwnedInventory(OwnerItem, Content.ContainerKey);
            if (!Child) { return Fail(TEXT("Public Add did not publish the bag's declared child container.")); }
            FHorizonInventoryOperationRequest Fill;
            Fill.Operation = EHorizonInventoryOperationType::Add;
            Fill.ItemDefinition = MakeDefinition(Content.RowName);
            Fill.Amount = Content.Amount;
            Fill.AmountPolicy = EHorizonInventoryAmountPolicy::AllOrNothing;
            LastOperation = Child->ExecuteInventoryOperation(Fill);
            if (!LastOperation.IsCommitted()) { return Fail(TEXT("Public Add rejected the authored bag contents.")); }
        }
    }
    const auto Query = Inventory->QueryInventoryWeight();
    if (!Query.IsWithinCapacity()) { return Fail(TEXT("The completed authored seed has an invalid weight query.")); }
    InitializationError.Reset();
    bReady = true;
    return true;
}

FHorizonInventoryOperationResult AHorizonWeightDemoInventoryActor::TransferItem(
    UHorizonInventoryItemInstance* Item, AHorizonWeightDemoInventoryActor* Target, int32 Amount)
{
    if (!bReady || !IsValid(Target) || !Target->IsReady() || Target == this)
    {
        LastOperation = FHorizonInventoryOperationResult{};
        LastOperation.Operation = EHorizonInventoryOperationType::Transfer;
        LastOperation.Error = EHorizonInventoryOperationError::InvalidRequest;
        LastOperation.RequestedAmount = Amount;
        LastOperation.RemainderAmount = Amount;
        return LastOperation;
    }
    FHorizonInventoryOperationRequest Request;
    Request.Operation = EHorizonInventoryOperationType::Transfer;
    Request.SourceItem = Item;
    Request.TargetInventory = Target->GetInventory();
    Request.Amount = Amount;
    Request.AmountPolicy = EHorizonInventoryAmountPolicy::AllOrNothing;
    LastOperation = Inventory->ExecuteInventoryOperation(Request);
    return LastOperation;
}
