#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"

#include "GameFramework/HorizonWeightDemoInventoryActor.h"
#include "Component/HorizonInventoryBaseManagerComponent.h"
#include "Component/HorizonInventoryWeightBasedManagerComponent.h"
#include "DataTable/HorizonGameItemTableRow.h"
#include "DataTable/HorizonInventoryWeightTableRowFragment.h"
#include "HorizonInventoryItemInstance.h"

#include "DataRegistry.h"
#include "DataRegistrySource_DataTable.h"
#include "DataRegistrySubsystem.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "StructUtils/InstancedStruct.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
const TCHAR* WeightMapPath = TEXT("/Game/_HorizonRPGWeightDemo/Map/L_WeightDemo.L_WeightDemo");
const TCHAR* WeightTablePath = TEXT("/Game/_HorizonRPGWeightDemo/Data/DT_WeightDemoItems.DT_WeightDemoItems");
const TCHAR* WeightRegistryPath = TEXT("/Game/_HorizonRPGWeightDemo/Data/DR_WeightDemoItems.DR_WeightDemoItems");
const FName BagRow(TEXT("CanvasBag"));
const FName CargoRow(TEXT("Cargo"));
const FName QuarterRow(TEXT("QuarterMass"));
const FName BagContentsKey(TEXT("BagContents"));

template<typename T>
const T* FindUniqueFragment(const FHorizonGameItemTableRow& Row)
{
    const T* Found = Row.InventoryDataFragment.GetPtr<T>();
    for (const FInstancedStruct& Fragment : Row.InventoryDataFragments)
    {
        if (const T* Candidate = Fragment.GetPtr<T>())
        {
            if (Found) { return nullptr; }
            Found = Candidate;
        }
    }
    return Found;
}

const FHorizonWeightDemoSeedItem* FindUniqueSeed(
    const AHorizonWeightDemoInventoryActor* Actor, FName RowName)
{
    const FHorizonWeightDemoSeedItem* Found = nullptr;
    for (const FHorizonWeightDemoSeedItem& Seed : Actor->InitialItems)
    {
        if (Seed.RowName != RowName) { continue; }
        if (Found) { return nullptr; }
        Found = &Seed;
    }
    return Found;
}

FString CaptureAuthoredConfiguration(const AHorizonWeightDemoInventoryActor* Actor)
{
    FString Configuration = FString::Printf(TEXT("%d|%s|%s|%lld"), int32(Actor->InventoryRole),
        *Actor->InventoryTitle.ToString(), *Actor->ItemRegistry.ToSoftObjectPath().ToString(),
        Actor->MaxWeightUnits);
    for (const FHorizonWeightDemoSeedItem& Seed : Actor->InitialItems)
    {
        Configuration += FString::Printf(TEXT("|%s:%d"), *Seed.RowName.ToString(), Seed.Amount);
        for (const FHorizonWeightDemoSeedContent& Content : Seed.Contents)
        {
            Configuration += FString::Printf(TEXT("[%s:%s:%d]"),
                *Content.ContainerKey.ToString(), *Content.RowName.ToString(), Content.Amount);
        }
    }
    return Configuration;
}

TArray<UHorizonInventoryBaseManagerComponent*> GetManagers(const AHorizonWeightDemoInventoryActor* Actor)
{
    TArray<UHorizonInventoryBaseManagerComponent*> Managers;
    Actor->GetComponents(Managers);
    Managers.RemoveAll([](const UHorizonInventoryBaseManagerComponent* Manager)
    {
        return !IsValid(Manager) || !Manager->IsRegistered() ||
            !Manager->IsInventoryContainerGraphParticipant();
    });
    return Managers;
}

UHorizonInventoryItemInstance* FindUniqueItem(UHorizonInventoryBaseManagerComponent* Manager, FName RowName)
{
    TArray<UHorizonInventoryItemInstance*> Items;
    Manager->GetItemInstances(Items);
    UHorizonInventoryItemInstance* Found = nullptr;
    for (UHorizonInventoryItemInstance* Item : Items)
    {
        if (!IsValid(Item) || Item->GetGameItemDefinition().RegistryId.ItemName != RowName) { continue; }
        if (Found) { return nullptr; }
        Found = Item;
    }
    return Found;
}

UHorizonInventoryItemInstance* FindUniqueItem(const AHorizonWeightDemoInventoryActor* Actor, const FGuid& Id)
{
    UHorizonInventoryItemInstance* Found = nullptr;
    for (UHorizonInventoryBaseManagerComponent* Manager : GetManagers(Actor))
    {
        TArray<UHorizonInventoryItemInstance*> Items;
        Manager->GetItemInstances(Items);
        for (UHorizonInventoryItemInstance* Item : Items)
        {
            if (!IsValid(Item) || Item->GetInstanceId() != Id) { continue; }
            if (Found) { return nullptr; }
            Found = Item;
        }
    }
    return Found;
}

bool CheckWeight(FAutomationTestBase& Test, const TCHAR* Label,
    const UHorizonInventoryBaseManagerComponent* Manager, int64 Current, int64 Maximum)
{
    const FHorizonInventoryWeightQueryResult Query = Manager->QueryInventoryWeight();
    return Test.TestTrue(Label, Query.Status == EHorizonInventoryWeightQueryStatus::Valid &&
        Query.bHasLimit && Query.CurrentWeightUnits == Current && Query.MaxWeightUnits == Maximum &&
        Query.RemainingWeightUnits == Maximum - Current);
}

struct FItemIdentity
{
    FGuid Id;
    FHorizonGameItemDefinition Definition;
    int32 Amount;
    FDateTime Created;
    FDateTime Modified;

    explicit FItemIdentity(const UHorizonInventoryItemInstance* Item)
        : Id(Item->GetInstanceId()), Definition(Item->GetGameItemDefinition()),
          Amount(Item->GetGameItemAmount()), Created(Item->CreatedTime), Modified(Item->LastModifiedTime)
    {
    }

    bool Check(FAutomationTestBase& Test, const TCHAR* Label, const UHorizonInventoryItemInstance* Item,
        bool bAllowModifiedChange = false) const
    {
        return Test.TestTrue(Label, IsValid(Item) && Item->GetInstanceId() == Id &&
            Item->GetGameItemDefinition() == Definition && Item->GetGameItemAmount() == Amount &&
            Item->CreatedTime == Created && (bAllowModifiedChange
                ? Item->LastModifiedTime >= Modified : Item->LastModifiedTime == Modified));
    }
};

bool CheckMembership(FAutomationTestBase& Test,
    const AHorizonWeightDemoInventoryActor* Source, const AHorizonWeightDemoInventoryActor* Target)
{
    TSet<FGuid> Ids;
    TSet<const UHorizonInventoryItemInstance*> Objects;
    for (const AHorizonWeightDemoInventoryActor* Actor : {Source, Target})
    {
        for (UHorizonInventoryBaseManagerComponent* Manager : GetManagers(Actor))
        {
            if (!Test.TestTrue(TEXT("Every active container belongs to its inventory actor"),
                Manager->GetOwner() == Actor && !Manager->IsOwnedContainerStaged())) { return false; }
            TArray<UHorizonInventoryItemInstance*> Items;
            Manager->GetItemInstances(Items);
            for (UHorizonInventoryItemInstance* Item : Items)
            {
                if (!Test.TestTrue(TEXT("Every item has one GUID, object, placement and component owner"),
                    IsValid(Item) && Item->GetInstanceId().IsValid() &&
                    !Ids.Contains(Item->GetInstanceId()) && !Objects.Contains(Item) &&
                    Item->GetOuter() == Manager && Item->GetInventoryManager() == Manager &&
                    Manager->GetInventoryItemPlacement(Item).IsPlaced())) { return false; }
                Ids.Add(Item->GetInstanceId());
                Objects.Add(Item);
            }
        }
    }
    return true;
}

TArray<FString> CaptureInventoryState(
    const AHorizonWeightDemoInventoryActor* Source, const AHorizonWeightDemoInventoryActor* Target)
{
    TArray<FString> State;
    for (const AHorizonWeightDemoInventoryActor* Actor : {Source, Target})
    {
        for (UHorizonInventoryBaseManagerComponent* Manager : GetManagers(Actor))
        {
            const auto Reference = Manager->GetInventoryContainerReference();
            const auto Query = Manager->QueryInventoryWeight();
            const auto& Policy = Manager->GetInventoryWeightPolicy();
            State.Add(FString::Printf(TEXT("Manager:%p:%s:%p:%s:%s:%d:%d:%d:%lld:%lld:%lld:%d:%d:%d:%d:%d:%lld"),
                Manager, *Manager->GetPathName(), Manager->GetOwner(),
                *Reference.OwnerItemInstanceId.ToString(), *Reference.ContainerKey.ToString(),
                Manager->GetInventorySlotSize(), Manager->GetNumInventorySlot(), int32(Query.Status),
                Query.CurrentWeightUnits, Query.MaxWeightUnits, Query.RemainingWeightUnits,
                Query.bHasLimit, Policy.bEnabled, Policy.bHasLimit, Policy.bCountContainerShell,
                Policy.bCountContainerContents, Policy.MaxWeightUnits));
            TArray<UHorizonInventoryItemInstance*> Items;
            Manager->GetItemInstances(Items);
            for (UHorizonInventoryItemInstance* Item : Items)
            {
                const auto Placement = Manager->GetInventoryItemPlacement(Item);
                TArray<FString> Slots;
                for (int32 SlotId : Placement.OccupiedSlotIDs) { Slots.Add(FString::FromInt(SlotId)); }
                State.Add(FString::Printf(TEXT("Item:%p:%s:%p:%p:%s:%s:%d:%lld:%lld:%s"),
                    Item, *Item->GetPathName(), Item->GetOuter(), Item->GetInventoryManager(),
                    *Item->GetInstanceId().ToString(), *Item->GetGameItemDefinition().RegistryId.ToString(),
                    Item->GetGameItemAmount(), Item->CreatedTime.GetTicks(), Item->LastModifiedTime.GetTicks(),
                    *FString::Join(Slots, TEXT(","))));
                for (const FInstancedStruct& Fragment : Item->GetIntrinsicFragments())
                {
                    FString FragmentText;
                    const bool bExported = Fragment.ExportTextItem(
                        FragmentText, FInstancedStruct{}, Item, PPF_None, nullptr);
                    State.Add(FString::Printf(TEXT("Fragment:%p:%d:%s"), Item, bExported, *FragmentText));
                }
            }
        }
    }
    State.Sort();
    return State;
}

struct FInventoryEventProbe
{
    struct FBinding
    {
        TWeakObjectPtr<UHorizonInventoryBaseManagerComponent> Manager;
        FDelegateHandle Committed;
        FDelegateHandle Dirty;
        FDelegateHandle Added;
        FDelegateHandle Removed;
        FDelegateHandle Created;
        FDelegateHandle Resized;
        FDelegateHandle Dropped;
        FDelegateHandle Used;
    };
    struct FItemBinding
    {
        TWeakObjectPtr<UHorizonInventoryItemInstance> Item;
        FDelegateHandle Amount;
        FDelegateHandle Fragments;
    };
    TArray<FBinding> Bindings;
    TArray<FItemBinding> ItemBindings;
    int32 Commits = 0;
    int32 Dirty = 0;
    int32 ItemEvents = 0;

    FInventoryEventProbe(const AHorizonWeightDemoInventoryActor* Source,
        const AHorizonWeightDemoInventoryActor* Target)
    {
        for (const AHorizonWeightDemoInventoryActor* Actor : {Source, Target})
        {
            for (UHorizonInventoryBaseManagerComponent* Manager : GetManagers(Actor))
            {
                FBinding& Binding = Bindings.AddDefaulted_GetRef();
                Binding.Manager = Manager;
                Binding.Committed = Manager->OnInventoryOperationCommittedEventNative.AddLambda(
                    [this](const FHorizonInventoryOperationResult&) { ++Commits; });
                Binding.Dirty = Manager->OnInventoryContainerDirtyEventNative.AddLambda([this]() { ++Dirty; });
                Binding.Added = Manager->OnAddItemEventNative.AddLambda(
                    [this](UHorizonInventoryItemInstance*, int32) { ++ItemEvents; });
                Binding.Removed = Manager->OnRemoveItemEventNative.AddLambda(
                    [this](const UHorizonInventoryItemInstance*, int32) { ++ItemEvents; });
                Binding.Created = Manager->OnItemInstanceCreatedEventNative.AddLambda(
                    [this](UHorizonInventoryItemInstance*, bool) { ++ItemEvents; });
                Binding.Resized = Manager->OnSlotSizeChangedEventNative.AddLambda(
                    [this](int32, int32) { ++ItemEvents; });
                Binding.Dropped = Manager->OnDropItemEventNative.AddLambda(
                    [this](AHorizonGameItem*) { ++ItemEvents; });
                Binding.Used = Manager->OnUseItemEventNative.AddLambda(
                    [this](bool, int32, const FHorizonGameItemDefinition&) { ++ItemEvents; });
                TArray<UHorizonInventoryItemInstance*> Items;
                Manager->GetItemInstances(Items);
                for (UHorizonInventoryItemInstance* Item : Items)
                {
                    FItemBinding& ItemBinding = ItemBindings.AddDefaulted_GetRef();
                    ItemBinding.Item = Item;
                    ItemBinding.Amount = Item->OnGameItemAmountChangedEventNative.AddLambda(
                        [this](int32, int32) { ++ItemEvents; });
                    ItemBinding.Fragments = Item->OnIntrinsicFragmentsChangedEventNative.AddLambda(
                        [this]() { ++ItemEvents; });
                }
            }
        }
    }

    ~FInventoryEventProbe()
    {
        for (const FBinding& Binding : Bindings)
        {
            if (UHorizonInventoryBaseManagerComponent* Manager = Binding.Manager.Get())
            {
                Manager->OnInventoryOperationCommittedEventNative.Remove(Binding.Committed);
                Manager->OnInventoryContainerDirtyEventNative.Remove(Binding.Dirty);
                Manager->OnAddItemEventNative.Remove(Binding.Added);
                Manager->OnRemoveItemEventNative.Remove(Binding.Removed);
                Manager->OnItemInstanceCreatedEventNative.Remove(Binding.Created);
                Manager->OnSlotSizeChangedEventNative.Remove(Binding.Resized);
                Manager->OnDropItemEventNative.Remove(Binding.Dropped);
                Manager->OnUseItemEventNative.Remove(Binding.Used);
            }
        }
        for (const FItemBinding& Binding : ItemBindings)
        {
            if (UHorizonInventoryItemInstance* Item = Binding.Item.Get())
            {
                Item->OnGameItemAmountChangedEventNative.Remove(Binding.Amount);
                Item->OnIntrinsicFragmentsChangedEventNative.Remove(Binding.Fragments);
            }
        }
    }
};

struct FAuthoredScenarioWorld
{
    TStrongObjectPtr<UWorld> World;

    FAuthoredScenarioWorld()
    {
        if (!GEngine) { return; }
        UWorld::InitializationValues Initialization;
        Initialization.RequiresHitProxies(false).ShouldSimulatePhysics(false).EnableTraceCollision(false)
            .CreateNavigation(false).CreateAISystem(false).AllowAudioPlayback(false).CreatePhysicsScene(false);
        const FName Name = MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass(),
            TEXT("HorizonWeightDemoScenario"));
        World.Reset(UWorld::CreateWorld(EWorldType::Game, false, Name, GetTransientPackage(), false,
            ERHIFeatureLevel::Num, &Initialization));
        if (!World.IsValid()) { return; }
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World.Get());
        World->InitializeActorsForPlay(FURL{});
        World->BeginPlay();
    }

    ~FAuthoredScenarioWorld()
    {
        if (!World.IsValid()) { return; }
        World->EndPlay(EEndPlayReason::Quit);
        GEngine->DestroyWorldContext(World.Get());
        World->DestroyWorld(false);
        World.Reset();
    }

    AHorizonWeightDemoInventoryActor* Spawn(const AHorizonWeightDemoInventoryActor* Template)
    {
        if (!World.IsValid()) { return nullptr; }
        auto* Actor = World->SpawnActorDeferred<AHorizonWeightDemoInventoryActor>(
            AHorizonWeightDemoInventoryActor::StaticClass(), Template->GetActorTransform(), nullptr, nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!Actor) { return nullptr; }
        Actor->InventoryRole = Template->InventoryRole;
        Actor->InventoryTitle = Template->InventoryTitle;
        Actor->ItemRegistry = Template->ItemRegistry;
        Actor->MaxWeightUnits = Template->MaxWeightUnits;
        Actor->InitialItems = Template->InitialItems;
        Actor->FinishSpawning(Template->GetActorTransform());
        // Isolated test worlds may have no GameMode to dispatch actor BeginPlay.
        Actor->InitializeInventory();
        return Actor;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonWeightDemoAuthoredScenario,
    "_Game.HorizonRPG.WeightDemo.AuthoredScenario",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)

bool FHorizonWeightDemoAuthoredScenario::RunTest(const FString& Parameters)
{
    const bool bOwnsAuthoredWorld = !FindObject<UWorld>(nullptr, WeightMapPath);
    TStrongObjectPtr<UWorld> AuthoredWorld(LoadObject<UWorld>(nullptr, WeightMapPath));
    ON_SCOPE_EXIT
    {
        if (!bOwnsAuthoredWorld || !AuthoredWorld.IsValid() ||
            AuthoredWorld->WorldType != EWorldType::Inactive || !AuthoredWorld->IsInitialized()) { return; }
        if (GEngine)
        {
            for (const FWorldContext& Context : GEngine->GetWorldContexts())
            {
                if (Context.World() == AuthoredWorld.Get()) { return; }
            }
        }
        // Editor asset loading initializes inactive maps. Deinitialize our map before releasing it to GC.
        AuthoredWorld->CleanupWorld();
    };
    TStrongObjectPtr<UDataTable> Table(LoadObject<UDataTable>(nullptr, WeightTablePath));
    TStrongObjectPtr<UDataRegistry> Registry(LoadObject<UDataRegistry>(nullptr, WeightRegistryPath));
    if (!AuthoredWorld.IsValid() || !Table.IsValid() || !Registry.IsValid())
    {
        AddError(TEXT("The persisted Weight Demo map, item table and registry are required: "
            "/Game/_HorizonRPGWeightDemo. Author the Weight Demo assets before running this scenario."));
        return false;
    }
    if (!TestTrue(TEXT("Load the actual saved map, table and registry packages"),
        AuthoredWorld->GetPathName() == WeightMapPath && Table->GetPathName() == WeightTablePath &&
        Registry->GetPathName() == WeightRegistryPath &&
        !AuthoredWorld->HasAnyFlags(RF_Transient) && !Table->HasAnyFlags(RF_Transient) &&
        !Registry->HasAnyFlags(RF_Transient))) { return false; }
    if (!TestTrue(TEXT("Authored table and registry use the real game-item row struct"),
        Table->GetRowStruct() == FHorizonGameItemTableRow::StaticStruct() &&
        Registry->GetItemStruct() == FHorizonGameItemTableRow::StaticStruct())) { return false; }
    const auto& Sources = Registry->GetDataSources();
    const UDataRegistrySource_DataTable* TableSource = Sources.Num() == 1
        ? Cast<UDataRegistrySource_DataTable>(Sources[0]) : nullptr;
    if (!TestTrue(TEXT("The saved registry directly sources the saved item table"),
        TableSource && TableSource->SourceTable.ToSoftObjectPath() == FSoftObjectPath(Table.Get())))
    {
        return false;
    }

    for (const auto& Expected : {TPair<FName, int64>(BagRow, 250000),
        TPair<FName, int64>(CargoRow, 1000000), TPair<FName, int64>(QuarterRow, 250000)})
    {
        const FHorizonGameItemTableRow* Row = Table->FindRow<FHorizonGameItemTableRow>(
            Expected.Key, TEXT("Weight Demo authored scenario"));
        const auto* Weight = Row ? FindUniqueFragment<FHorizonInventoryWeightTableRowFragment>(*Row) : nullptr;
        if (!TestTrue(FString::Printf(TEXT("Saved row %s has the authored integral mass"),
            *Expected.Key.ToString()), Weight && Weight->UnitWeightUnits == Expected.Value)) { return false; }
    }
    const FHorizonGameItemTableRow* BagDefinition = Table->FindRow<FHorizonGameItemTableRow>(
        BagRow, TEXT("Weight Demo authored bag"));
    const auto* Capability = FindUniqueFragment<FHorizonInventoryContainerTableRowFragment>(*BagDefinition);
    if (!TestTrue(TEXT("Saved CanvasBag declares one unstackable finite eight-slot BagContents container"),
        BagDefinition->MaxStackAmount == 1 && Capability && Capability->OwnedContainers.Num() == 1 &&
        Capability->OwnedContainers[0].ContainerKey == BagContentsKey &&
        Capability->OwnedContainers[0].Layout == EHorizonInventoryOwnedContainerLayout::Slot &&
        Capability->OwnedContainers[0].Capacity == 8 &&
        Capability->OwnedContainers[0].WeightPolicy.bEnabled &&
        Capability->OwnedContainers[0].WeightPolicy.bHasLimit &&
        Capability->OwnedContainers[0].WeightPolicy.MaxWeightUnits == 5000000)) { return false; }

    AHorizonWeightDemoInventoryActor* SourceTemplate = nullptr;
    AHorizonWeightDemoInventoryActor* TargetTemplate = nullptr;
    int32 TemplateCount = 0;
    if (!TestNotNull(TEXT("Saved map has a persistent level"), AuthoredWorld->PersistentLevel.Get())) { return false; }
    for (AActor* Actor : AuthoredWorld->PersistentLevel->Actors)
    {
        auto* Template = Cast<AHorizonWeightDemoInventoryActor>(Actor);
        if (!Template) { continue; }
        ++TemplateCount;
        if (Template->InventoryRole == EHorizonWeightDemoInventoryRole::Source) { SourceTemplate = Template; }
        if (Template->InventoryRole == EHorizonWeightDemoInventoryRole::Target) { TargetTemplate = Template; }
    }
    if (!TestTrue(TEXT("Saved map contains exactly two distinct Source and Target inventory actors"),
        TemplateCount == 2 && SourceTemplate && TargetTemplate && SourceTemplate != TargetTemplate)) { return false; }
    if (!TestTrue(TEXT("Saved actor budgets, titles and registry references are authored"),
        SourceTemplate->MaxWeightUnits == 12000000 && TargetTemplate->MaxWeightUnits == 6000000 &&
        !SourceTemplate->InventoryTitle.IsEmpty() && !TargetTemplate->InventoryTitle.IsEmpty() &&
        SourceTemplate->ItemRegistry.ToSoftObjectPath() == FSoftObjectPath(Registry.Get()) &&
        TargetTemplate->ItemRegistry.ToSoftObjectPath() == FSoftObjectPath(Registry.Get()))) { return false; }
    const auto* BagSeed = FindUniqueSeed(SourceTemplate, BagRow);
    const auto* CargoSeed = FindUniqueSeed(SourceTemplate, CargoRow);
    const auto* QuarterSeed = FindUniqueSeed(SourceTemplate, QuarterRow);
    const auto* TargetSeed = FindUniqueSeed(TargetTemplate, QuarterRow);
    if (!TestTrue(TEXT("Saved Source seeds one filled bag, one loose cargo and one quarter mass"),
        SourceTemplate->InitialItems.Num() == 3 && BagSeed && BagSeed->Amount == 1 &&
        BagSeed->Contents.Num() == 1 && BagSeed->Contents[0].ContainerKey == BagContentsKey &&
        BagSeed->Contents[0].RowName == CargoRow && BagSeed->Contents[0].Amount == 5 &&
        CargoSeed && CargoSeed->Amount == 1 && CargoSeed->Contents.IsEmpty() &&
        QuarterSeed && QuarterSeed->Amount == 1 && QuarterSeed->Contents.IsEmpty())) { return false; }
    if (!TestTrue(TEXT("Saved Target seeds two quarter masses"),
        TargetTemplate->InitialItems.Num() == 1 && TargetSeed && TargetSeed->Amount == 2 &&
        TargetSeed->Contents.IsEmpty())) { return false; }

    const FString SourceConfiguration = CaptureAuthoredConfiguration(SourceTemplate);
    const FString TargetConfiguration = CaptureAuthoredConfiguration(TargetTemplate);
    FAuthoredScenarioWorld Fixture;
    AHorizonWeightDemoInventoryActor* Source = Fixture.Spawn(SourceTemplate);
    AHorizonWeightDemoInventoryActor* Target = Fixture.Spawn(TargetTemplate);
    if (!TestTrue(TEXT("Create two fresh authoritative Game-world actors from the saved configuration"),
        Source && Target && Source != Target && Source->GetWorld() != AuthoredWorld.Get() &&
        Source->HasAuthority() && Target->HasAuthority() &&
        CaptureAuthoredConfiguration(Source) == SourceConfiguration &&
        CaptureAuthoredConfiguration(Target) == TargetConfiguration)) { return false; }
    if (!Source->IsReady() || !Target->IsReady())
    {
        AddError(FString::Printf(TEXT("Authored actor initialization failed. Source: %s; Target: %s"),
            *Source->GetInitializationError(), *Target->GetInitializationError()));
        return false;
    }
    UDataRegistrySubsystem* Subsystem = UDataRegistrySubsystem::Get();
    if (!TestTrue(TEXT("Public definitions resolve through the actual authored registry asset"),
        Subsystem && Registry->IsInitialized() &&
        Subsystem->GetRegistryForType(Registry->GetRegistryType()) == Registry.Get() &&
        Source->MakeDefinition(BagRow).GetGameItemTableRow() &&
        Source->MakeDefinition(CargoRow).GetGameItemTableRow() &&
        Target->MakeDefinition(QuarterRow).GetGameItemTableRow())) { return false; }
    auto* SourceInventory = Source->GetInventory();
    auto* TargetInventory = Target->GetInventory();
    if (!TestTrue(TEXT("Each actor owns one actual weight-based root component"),
        IsValid(SourceInventory) && IsValid(TargetInventory) && SourceInventory != TargetInventory &&
        SourceInventory->IsA<UHorizonInventoryWeightBasedManagerComponent>() &&
        TargetInventory->IsA<UHorizonInventoryWeightBasedManagerComponent>() &&
        SourceInventory->GetOwner() == Source && TargetInventory->GetOwner() == Target)) { return false; }
    if (!CheckWeight(*this, TEXT("Authored Source starts at 6.5 kg of its 12 kg budget"),
        SourceInventory, 6500000, 12000000) ||
        !CheckWeight(*this, TEXT("Authored Target starts at 0.5 kg of its 6 kg budget"),
            TargetInventory, 500000, 6000000)) { return false; }
    const auto InitialState = CaptureInventoryState(Source, Target);
    if (!TestTrue(TEXT("Public actor initialization is idempotent and preserves the authored seed"),
        Source->InitializeInventory() && Target->InitializeInventory() &&
        InitialState == CaptureInventoryState(Source, Target))) { return false; }

    auto* Bag = FindUniqueItem(SourceInventory, BagRow);
    auto* LooseCargo = FindUniqueItem(SourceInventory, CargoRow);
    auto* Quarter = FindUniqueItem(SourceInventory, QuarterRow);
    if (!TestTrue(TEXT("Public initialization creates the three distinct root items"),
        Bag && LooseCargo && Quarter && Bag->GetGameItemAmount() == 1 &&
        LooseCargo->GetGameItemAmount() == 1 && Quarter->GetGameItemAmount() == 1)) { return false; }
    auto* Child = Source->FindOwnedInventory(Bag, BagContentsKey);
    if (!TestTrue(TEXT("Public bag Add creates the declared Source-owned eight-slot child"),
        Child && Child->GetOwner() == Source && Child->GetInventorySlotSize() == 8 &&
        Child->GetInventoryContainerReference().OwnerItemInstanceId == Bag->GetInstanceId())) { return false; }
    auto* Cargo = FindUniqueItem(Child, CargoRow);
    if (!TestTrue(TEXT("The authored five-cargo child seed reaches the exact 5 kg child budget"),
        Cargo && Cargo->GetGameItemAmount() == 5 &&
        CheckWeight(*this, TEXT("Filled BagContents has no remaining child weight"), Child, 5000000, 5000000)))
    {
        return false;
    }
    const FItemIdentity BagIdentity(Bag);
    const FItemIdentity CargoIdentity(Cargo);
    const FItemIdentity QuarterIdentity(Quarter);
    auto* TargetQuarter = FindUniqueItem(TargetInventory, QuarterRow);
    if (!TestTrue(TEXT("Target starts with its own two-quarter physical stack"),
        TargetQuarter && TargetQuarter->GetGameItemAmount() == 2)) { return false; }
    const FItemIdentity TargetQuarterIdentity(TargetQuarter);
    if (!CheckMembership(*this, Source, Target)) { return false; }

    const auto BagTransfer = Source->TransferItem(Bag, Target);
    if (!TestTrue(TEXT("Public actor transfer commits one complete filled bag"),
        BagTransfer.IsCommitted() && BagTransfer.AcceptedAmount == 1 && BagTransfer.RemainderAmount == 0))
    {
        return false;
    }
    Bag = FindUniqueItem(Target, BagIdentity.Id);
    Cargo = FindUniqueItem(Target, CargoIdentity.Id);
    if (!BagIdentity.Check(*this, TEXT("Migrated bag preserves GUID, quantity, definition and creation time"),
        Bag, true) ||
        !CargoIdentity.Check(*this, TEXT("Migrated cargo preserves GUID, quantity, definition and timestamps"), Cargo))
    {
        return false;
    }
    const FDateTime BagModifiedAfterTransfer = Bag->LastModifiedTime;
    Child = Target->FindOwnedInventory(Bag, BagContentsKey);
    if (!TestTrue(TEXT("Filled child migrates to the Target actor without old Source membership"),
        Child && Child->GetOwner() == Target && Cargo->GetInventoryManager() == Child &&
        Bag->GetInventoryManager() == TargetInventory && !Source->FindOwnedInventory(Bag, BagContentsKey) &&
        !FindUniqueItem(Source, BagIdentity.Id) && !FindUniqueItem(Source, CargoIdentity.Id) &&
        GetManagers(Source).Num() == 1 && GetManagers(Target).Num() == 2)) { return false; }
    if (!CheckWeight(*this, TEXT("Target counts the 0.25 kg bag shell and 5 kg contents: 5.75 kg total"),
        TargetInventory, 5750000, 6000000) ||
        !CheckWeight(*this, TEXT("Source retains only 1 kg cargo and 0.25 kg quarter mass"),
            SourceInventory, 1250000, 12000000) || !CheckMembership(*this, Source, Target)) { return false; }

    {
        const auto BeforeRejectedTransfer = CaptureInventoryState(Source, Target);
        FInventoryEventProbe Probe(Source, Target);
        const auto Rejected = Source->TransferItem(LooseCargo, Target);
        TestEqual(TEXT("One-kilogram overfill returns the typed weight-capacity rejection"),
            Rejected.Error, EHorizonInventoryOperationError::WeightCapacityExceeded);
        TestEqual(TEXT("Overfill is rejected before commit"), Rejected.Status,
            EHorizonInventoryOperationStatus::Rejected);
        TestEqual(TEXT("Overfill accepts no quantity"), Rejected.AcceptedAmount, 0);
        TestEqual(TEXT("Overfill retains the requested quantity"), Rejected.RemainderAmount, 1);
        TestTrue(TEXT("Overfill preserves all containers, identities, custody, placements, quantities and timestamps"),
            BeforeRejectedTransfer == CaptureInventoryState(Source, Target));
        TestEqual(TEXT("Rejected overfill publishes no operation event"), Probe.Commits, 0);
        TestEqual(TEXT("Rejected overfill publishes no dirty event"), Probe.Dirty, 0);
        TestEqual(TEXT("Rejected overfill publishes no item, quantity, fragment, size, drop or use event"),
            Probe.ItemEvents, 0);
    }

    const auto ExactFit = Source->TransferItem(Quarter, Target);
    if (!TestTrue(TEXT("Public quarter-mass transfer commits the exact remaining capacity"),
        ExactFit.IsCommitted() && ExactFit.AcceptedAmount == 1 && ExactFit.RemainderAmount == 0)) { return false; }
    if (!CheckWeight(*this, TEXT("Exact fit reaches 6 kg with zero remaining target capacity"),
        TargetInventory, 6000000, 6000000) ||
        !CheckWeight(*this, TEXT("Exact fit leaves the 1 kg loose cargo in Source"),
            SourceInventory, 1000000, 12000000) || !CheckMembership(*this, Source, Target)) { return false; }

    const auto BagReturn = Target->TransferItem(Bag, Source);
    if (!TestTrue(TEXT("Public filled-bag return commits"), BagReturn.IsCommitted())) { return false; }
    Bag = FindUniqueItem(Source, BagIdentity.Id);
    Cargo = FindUniqueItem(Source, CargoIdentity.Id);
    if (!BagIdentity.Check(*this, TEXT("Returned bag preserves the original identity and creation time"), Bag, true) ||
        !CargoIdentity.Check(*this, TEXT("Returned cargo preserves the original identity and timestamps"), Cargo))
    {
        return false;
    }
    TestTrue(TEXT("Committed bag return keeps the modification time monotonic"),
        Bag->LastModifiedTime >= BagModifiedAfterTransfer);
    Child = Source->FindOwnedInventory(Bag, BagContentsKey);
    if (!TestTrue(TEXT("Bag return restores Source child ownership and removes Target descendants"),
        Child && Child->GetOwner() == Source && Cargo->GetInventoryManager() == Child &&
        Bag->GetInventoryManager() == SourceInventory && !Target->FindOwnedInventory(Bag, BagContentsKey) &&
        !FindUniqueItem(Target, BagIdentity.Id) && !FindUniqueItem(Target, CargoIdentity.Id) &&
        GetManagers(Source).Num() == 2 && GetManagers(Target).Num() == 1)) { return false; }
    if (!CheckWeight(*this, TEXT("Filled-bag return leaves Source at 6.25 kg"),
        SourceInventory, 6250000, 12000000) ||
        !CheckWeight(*this, TEXT("Filled-bag return leaves Target at 0.75 kg"),
            TargetInventory, 750000, 6000000)) { return false; }
    int64 TargetQuarterAmount = 0;
    TArray<UHorizonInventoryItemInstance*> TargetItems;
    TargetInventory->GetItemInstances(TargetItems);
    for (const UHorizonInventoryItemInstance* Item : TargetItems)
    {
        if (IsValid(Item) && Item->GetGameItemDefinition().RegistryId.ItemName == QuarterRow)
        {
            TargetQuarterAmount += Item->GetGameItemAmount();
        }
    }
    TestEqual(TEXT("Target holds exactly three quarters across its physical stacks after the bag return"),
        TargetQuarterAmount, int64(3));
    Quarter = FindUniqueItem(Target, QuarterIdentity.Id);
    if (!QuarterIdentity.Check(*this, TEXT("Transferred quarter keeps its physical identity after the bag return"),
        Quarter, true) ||
        !TargetQuarterIdentity.Check(*this, TEXT("Target's original two-quarter stack remains unchanged"),
            FindUniqueItem(Target, TargetQuarterIdentity.Id))) { return false; }
    const auto QuarterReturn = Target->TransferItem(Quarter, Source, 1);
    if (!TestTrue(TEXT("Public one-quarter return commits"),
        QuarterReturn.IsCommitted() && QuarterReturn.AcceptedAmount == 1)) { return false; }
    CheckWeight(*this, TEXT("Round trip restores the authored 6.5 kg Source total"),
        SourceInventory, 6500000, 12000000);
    CheckWeight(*this, TEXT("Round trip restores the authored 0.5 kg Target total"),
        TargetInventory, 500000, 6000000);
    CheckWeight(*this, TEXT("Round trip preserves the filled 5 kg child container"), Child, 5000000, 5000000);
    QuarterIdentity.Check(*this, TEXT("Quarter return restores its original physical identity to Source"),
        FindUniqueItem(Source, QuarterIdentity.Id), true);
    TargetQuarterIdentity.Check(*this, TEXT("Round trip preserves Target's original two-quarter stack"),
        FindUniqueItem(Target, TargetQuarterIdentity.Id));
    CheckMembership(*this, Source, Target);
    TestTrue(TEXT("Scenario leaves the loaded map actor configuration unchanged"),
        CaptureAuthoredConfiguration(SourceTemplate) == SourceConfiguration &&
        CaptureAuthoredConfiguration(TargetTemplate) == TargetConfiguration);
    return !HasAnyErrors();
}

#if WITH_EDITOR

#include "GameFramework/HorizonWeightDemoHUD.h"
#include "CoreGlobals.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "HAL/FileManager.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Slate/SceneViewport.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"
#include "UObject/UnrealType.h"

namespace
{
class FWeightDemoPieScope
{
public:
    explicit FWeightDemoPieScope(FConfigBranch& InBranch)
        : Branch(InBranch), ConfigSnapshot(InBranch.InMemoryFile), SavedSnapshot(InBranch.SavedLayer),
          RuntimeSnapshot(InBranch.RuntimeChanges),
          SettingsSnapshot(DuplicateObject<ULevelEditorPlaySettings>(
              GetMutableDefault<ULevelEditorPlaySettings>(), GetTransientPackage())),
          Settings(DuplicateObject<ULevelEditorPlaySettings>(
              GetMutableDefault<ULevelEditorPlaySettings>(), GetTransientPackage()))
    {
        // EndPlayMap calls SaveConfig even when the request uses a transient settings override.
        Branch.InMemoryFile.NoSave = true;
        if (!Settings.IsValid()) { return; }
        Settings->SetPlayNetMode(EPlayNetMode::PIE_Standalone);
        Settings->SetRunUnderOneProcess(true);
        Settings->SetPlayNumberOfClients(1);
        Settings->bLaunchSeparateServer = false;
        Settings->NewWindowWidth = 1280;
        Settings->NewWindowHeight = 720;
        Settings->LastSize = FIntPoint(1280, 720);
        Settings->SetClientWindowSize(FIntPoint(1280, 720));
        Settings->CenterNewWindow = true;
        Settings->PIEAlwaysOnTop = false;
        Settings->bShouldMinimizeEditorOnNonVRPIE = false;
        Settings->AutoRecompileBlueprints = false;
    }

    ~FWeightDemoPieScope()
    {
        if (HasOwnedPieWorld()) { GEditor->EndPlayMap(); }
        CancelOwnedRequest();
        Restore();
    }

    bool IsReady() const { return Settings.IsValid() && SettingsSnapshot.IsValid(); }

    void Start()
    {
        FRequestPlaySessionParams Request;
        Request.SessionDestination = EPlaySessionDestinationType::InProcess;
        Request.WorldType = EPlaySessionWorldType::PlayInEditor;
        Request.EditorPlaySettings = Settings.Get();
        Request.GlobalMapOverride = TEXT("/Game/_HorizonRPGWeightDemo/Map/L_WeightDemo");
        Request.bAllowOnlineSubsystem = false;
        bRequested = true;
        // An unset destination viewport creates an in-process PIE window at the requested size.
        GEditor->RequestPlaySession(Request);
    }

    void RequestEnd()
    {
        CancelOwnedRequest();
        if (HasOwnedPieWorld()) { GEditor->RequestEndPlayMap(); }
    }

    bool HasOwnedPieWorld() const
    {
        if (!bRequested || !GEditor || !GEngine) { return false; }
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            if (Context.WorldType == EWorldType::PIE && Context.World() &&
                UWorld::RemovePIEPrefix(FPackageName::GetShortName(Context.World()->GetMapName())) ==
                    TEXT("L_WeightDemo")) { return true; }
        }
        return false;
    }

    void Restore()
    {
        if (bRestored) { return; }
        if (SettingsSnapshot.IsValid())
        {
            auto* Defaults = GetMutableDefault<ULevelEditorPlaySettings>();
            for (TFieldIterator<FProperty> It(Defaults->GetClass()); It; ++It)
            {
                It->CopyCompleteValue_InContainer(Defaults, SettingsSnapshot.Get());
            }
        }
        Branch.SavedLayer = SavedSnapshot;
        Branch.RuntimeChanges = RuntimeSnapshot;
        Branch.InMemoryFile = ConfigSnapshot;
        bRestored = true;
    }

private:
    void CancelOwnedRequest()
    {
        if (!bRequested || !GEditor) { return; }
        const auto Pending = GEditor->GetPlaySessionRequest();
        if (Pending.IsSet() && Pending->GlobalMapOverride == TEXT("/Game/_HorizonRPGWeightDemo/Map/L_WeightDemo"))
        {
            GEditor->CancelRequestPlaySession();
        }
    }

    FConfigBranch& Branch;
    FConfigFile ConfigSnapshot;
    FConfigCommandStream SavedSnapshot;
    FConfigCommandStream RuntimeSnapshot;
    TStrongObjectPtr<ULevelEditorPlaySettings> SettingsSnapshot;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    bool bRequested = false;
    bool bRestored = false;
};

class FWeightDemoStartPie final : public IAutomationLatentCommand
{
public:
    FWeightDemoStartPie(FAutomationTestBase& InTest, TSharedRef<FWeightDemoPieScope> InScope)
        : Test(InTest), Scope(MoveTemp(InScope)) {}
    virtual bool Update() override
    {
        if (!Test.HasAnyErrors()) { Scope->Start(); }
        return true;
    }
private:
    FAutomationTestBase& Test;
    TSharedRef<FWeightDemoPieScope> Scope;
};

class FWeightDemoEndPie final : public IAutomationLatentCommand
{
public:
    explicit FWeightDemoEndPie(TSharedRef<FWeightDemoPieScope> InScope) : Scope(MoveTemp(InScope)) {}
    virtual bool Update() override { Scope->RequestEnd(); return true; }
private:
    TSharedRef<FWeightDemoPieScope> Scope;
};

class FWeightDemoViewportSizeScope
{
public:
    explicit FWeightDemoViewportSizeScope(UGameViewportClient* InClient)
        : Client(InClient), Viewport(InClient->GetGameViewport()), SizeBefore(Viewport->GetSizeXY()),
          bFixedBefore(Viewport->HasFixedSize())
    {
        Viewport->SetFixedViewportSize(1280, 720);
    }

    ~FWeightDemoViewportSizeScope()
    {
        // Restore only this still-live scene viewport, before the next latent command ends PIE.
        if (UGameViewportClient* LiveClient = Client.Get();
            LiveClient && LiveClient->GetGameViewport() == Viewport)
        {
            if (SizeBefore.X > 0 && SizeBefore.Y > 0)
            {
                Viewport->SetFixedViewportSize(SizeBefore.X, SizeBefore.Y);
            }
            if (!bFixedBefore) { Viewport->SetFixedViewportSize(0, 0); }
        }
    }

    bool Matches(UGameViewportClient* InClient) const
    {
        return Client.Get() == InClient && InClient->GetGameViewport() == Viewport;
    }

private:
    TWeakObjectPtr<UGameViewportClient> Client;
    FSceneViewport* Viewport;
    FIntPoint SizeBefore;
    bool bFixedBefore;
};

class FWeightDemoViewportInputQa final : public IAutomationLatentCommand
{
public:
    FWeightDemoViewportInputQa(FAutomationTestBase& InTest, FString InOutput)
        : Test(InTest), Output(MoveTemp(InOutput)) {}

    ~FWeightDemoViewportInputQa()
    {
        Probe.Reset();
        ReleaseKey();
        if (UGameViewportClient* Client = ViewportClient.Get())
        {
            Client->OnDrawn().Remove(DrawHandle);
        }
        // Only cancel this command's unfinished screenshot, never a foreign request.
        if (!ScreenshotPath.IsEmpty() && (!FScreenshotRequest::IsScreenshotRequested() ||
            FScreenshotRequest::GetFilename() == ScreenshotPath))
        {
            if (FScreenshotRequest::IsScreenshotRequested()) { FScreenshotRequest::Reset(); }
            GAreScreenMessagesEnabled = ScreenMessagesBeforeRequest;
            GScreenMessagesRestoreState = ScreenRestoreBeforeRequest;
        }
        ViewportSizeScope.Reset();
    }

    virtual bool Update() override
    {
        if (!bStarted) { bStarted = true; PhaseStart = FPlatformTime::Seconds(); }
        if (Test.HasAnyErrors()) { return true; }
        if (FPlatformTime::Seconds() - PhaseStart > ((Phase == 0 || Phase == 6) ? 120.0 : 20.0))
        {
            Test.AddError(FString::Printf(TEXT("Weight Demo viewport QA timed out in phase %d; draws=%d; %s"),
                Phase, DrawFrames, *Readiness));
            return true;
        }
        ReleaseKeyAfterFrame();
        if (!FindLiveHud()) { return false; }
        auto* SourceInventory = Source->GetInventory();
        auto* TargetInventory = Target->GetInventory();

        switch (Phase)
        {
        case 0:
        {
            if (DrawFrames < 2) { return false; }
            if (!CheckWeight(Test, TEXT("PIE authored Source starts at 6.5 kg"),
                SourceInventory, 6500000, 12000000) ||
                !CheckWeight(Test, TEXT("PIE authored Target starts at 0.5 kg"),
                    TargetInventory, 500000, 6000000)) { return true; }
            auto* Bag = FindUniqueItem(SourceInventory, BagRow);
            auto* Quarter = FindUniqueItem(SourceInventory, QuarterRow);
            auto* Child = Bag ? Source->FindOwnedInventory(Bag, BagContentsKey) : nullptr;
            auto* Cargo = Child ? FindUniqueItem(Child, CargoRow) : nullptr;
            if (!Test.TestTrue(TEXT("PIE loads the authored bag, child cargo and quarter"),
                Bag && Cargo && Quarter)) { return true; }
            BagIdentity.Emplace(Bag);
            CargoIdentity.Emplace(Cargo);
            QuarterIdentity.Emplace(Quarter);
            SourceConfig = CaptureAuthoredConfiguration(Source.Get());
            TargetConfig = CaptureAuthoredConfiguration(Target.Get());
            return SendKey(EKeys::B, 1);
        }
        case 1:
        {
            if (bKeyHeld || DrawFrames < DrawAtKey + 2 ||
                Source->LastOperation.OperationId == OperationBeforeKey) { return false; }
            if (!Test.TestTrue(TEXT("B reaches the real HUD binding and commits the filled bag"),
                Source->LastOperation.IsCommitted() && Source->LastOperation.AcceptedAmount == 1) ||
                !CheckWeight(Test, TEXT("B leaves Source at 1.25 kg"), SourceInventory, 1250000, 12000000) ||
                !CheckWeight(Test, TEXT("B reaches Target 5.75 kg with 0.25 kg remaining"),
                    TargetInventory, 5750000, 6000000)) { return true; }
            auto* Bag = FindUniqueItem(Target.Get(), BagIdentity->Id);
            auto* Cargo = FindUniqueItem(Target.Get(), CargoIdentity->Id);
            auto* Child = Bag ? Target->FindOwnedInventory(Bag, BagContentsKey) : nullptr;
            if (!BagIdentity->Check(Test, TEXT("HUD B preserves bag identity and creation time"), Bag, true) ||
                !CargoIdentity->Check(Test, TEXT("HUD B preserves cargo identity and timestamps"), Cargo) ||
                !Test.TestTrue(TEXT("HUD B migrates the child to the Target actor"),
                    Child && Child->GetOwner() == Target.Get() && Cargo->GetInventoryManager() == Child &&
                    !Source->FindOwnedInventory(Bag, BagContentsKey)) ||
                !CheckMembership(Test, Source.Get(), Target.Get())) { return true; }
            BeforeOverfill = CaptureInventoryState(Source.Get(), Target.Get());
            Probe = MakeUnique<FInventoryEventProbe>(Source.Get(), Target.Get());
            return SendKey(EKeys::One, 2);
        }
        case 2:
        {
            if (bKeyHeld || DrawFrames < DrawAtKey + 2 ||
                Source->LastOperation.OperationId == OperationBeforeKey) { return false; }
            Test.TestEqual(TEXT("One reaches the registered HUD binding and reports typed overfill"),
                Source->LastOperation.Error, EHorizonInventoryOperationError::WeightCapacityExceeded);
            Test.TestEqual(TEXT("HUD overfill is rejected"),
                Source->LastOperation.Status, EHorizonInventoryOperationStatus::Rejected);
            Test.TestTrue(TEXT("HUD overfill preserves exact inventory state"),
                BeforeOverfill == CaptureInventoryState(Source.Get(), Target.Get()));
            Test.TestEqual(TEXT("HUD overfill publishes no commit"), Probe->Commits, 0);
            Test.TestEqual(TEXT("HUD overfill publishes no dirty notification"), Probe->Dirty, 0);
            Test.TestEqual(TEXT("HUD overfill publishes no item notification"), Probe->ItemEvents, 0);
            Probe.Reset();
            if (Test.HasAnyErrors()) { return true; }
            return RequestPicture(TEXT("02-overfill.png"), 3);
        }
        case 3:
            if (!PictureSaved()) { return false; }
            if (Test.HasAnyErrors()) { return true; }
            return SendKey(EKeys::Q, 4);
        case 4:
        {
            if (bKeyHeld || DrawFrames < DrawAtKey + 2 ||
                Source->LastOperation.OperationId == OperationBeforeKey) { return false; }
            if (!Test.TestTrue(TEXT("Q reaches the real HUD binding and commits exact fit"),
                Source->LastOperation.IsCommitted() && Source->LastOperation.AcceptedAmount == 1) ||
                !CheckWeight(Test, TEXT("HUD Q leaves Source at 1 kg"), SourceInventory, 1000000, 12000000) ||
                !CheckWeight(Test, TEXT("HUD Q reaches 6 kg with zero remaining"),
                    TargetInventory, 6000000, 6000000) ||
                !QuarterIdentity->Check(Test, TEXT("HUD Q preserves the transferred quarter identity"),
                    FindUniqueItem(Target.Get(), QuarterIdentity->Id), true) ||
                !CheckMembership(Test, Source.Get(), Target.Get())) { return true; }
            return RequestPicture(TEXT("03-exact-fit.png"), 5);
        }
        case 5:
            if (!PictureSaved()) { return false; }
            if (Test.HasAnyErrors()) { return true; }
            SourceBeforeReset = Source;
            return SendKey(EKeys::R, 6);
        case 6:
        {
            if (bKeyHeld || Source.Get() == SourceBeforeReset.Get() || DrawFrames < DrawAtKey + 2)
            {
                return false;
            }
            auto* Bag = FindUniqueItem(SourceInventory, BagRow);
            if (!CheckWeight(Test, TEXT("HUD R reloads Source's authored 6.5 kg seed"),
                SourceInventory, 6500000, 12000000) ||
                !CheckWeight(Test, TEXT("HUD R reloads Target's authored 0.5 kg seed"),
                    TargetInventory, 500000, 6000000) ||
                !Test.TestTrue(TEXT("HUD R creates a new bag from the saved map configuration"),
                    Bag && Bag->GetInstanceId() != BagIdentity->Id &&
                    CaptureAuthoredConfiguration(Source.Get()) == SourceConfig &&
                    CaptureAuthoredConfiguration(Target.Get()) == TargetConfig) ||
                !CheckMembership(Test, Source.Get(), Target.Get())) { return true; }
            return RequestPicture(TEXT("04-reset.png"), 7);
        }
        case 7:
            return PictureSaved();
        default:
            Test.AddError(TEXT("Invalid viewport QA phase"));
            return true;
        }
    }

private:
    bool FindLiveHud()
    {
        UWorld* World = nullptr;
        int32 PieWorlds = 0;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            if (Context.WorldType != EWorldType::PIE || !Context.World()) { continue; }
            ++PieWorlds;
            World = Context.World();
        }
        const FString Map = World
            ? UWorld::RemovePIEPrefix(FPackageName::GetShortName(World->GetMapName())) : TEXT("<none>");
        auto* Controller = World ? World->GetFirstPlayerController() : nullptr;
        auto* Player = Controller ? Controller->GetLocalPlayer() : nullptr;
        auto* Hud = Controller ? Cast<AHorizonWeightDemoHUD>(Controller->GetHUD()) : nullptr;
        UGameViewportClient* Client = Player ? Player->ViewportClient.Get() : nullptr;
        FViewport* Viewport = Client ? Client->Viewport : nullptr;
        const FInputDeviceId Device = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
        const bool bDeviceRoutesToPlayer = Client && Player &&
            GEngine->GetLocalPlayerFromInputDevice(Client, Device) == Player;
        // Observe real draw callbacks even when another readiness predicate is still false.
        if (Viewport && ViewportClient.Get() != Client)
        {
            if (UGameViewportClient* Old = ViewportClient.Get()) { Old->OnDrawn().Remove(DrawHandle); }
            ViewportClient = Client;
            DrawFrames = 0;
            DrawAtKey = 0;
            DrawHandle = Client->OnDrawn().AddLambda([this]() { ++DrawFrames; });
        }
        if (PieWorlds == 1 && World && World->GetNetMode() == NM_Standalone && Map == TEXT("L_WeightDemo") &&
            Viewport && GEditor->GetPIEViewport() == Viewport && Client->GetGameViewport() == Viewport &&
            (!ViewportSizeScope || !ViewportSizeScope->Matches(Client)))
        {
            ViewportSizeScope.Reset();
            ViewportSizeScope = MakeUnique<FWeightDemoViewportSizeScope>(Client);
            DrawFrames = 0;
            DrawAtKey = 0;
        }
        const FIntPoint Size = Viewport ? Viewport->GetSizeXY() : FIntPoint::ZeroValue;
        Source.Reset();
        Target.Reset();
        int32 Actors = 0;
        int32 Sources = 0;
        int32 Targets = 0;
        if (World)
        {
            for (TActorIterator<AHorizonWeightDemoInventoryActor> It(World); It; ++It)
            {
                ++Actors;
                if (It->InventoryRole == EHorizonWeightDemoInventoryRole::Source) { Source = *It; ++Sources; }
                else { Target = *It; ++Targets; }
            }
        }
        const bool bSourceReady = Source.IsValid() && Source->IsReady();
        const bool bTargetReady = Target.IsValid() && Target->IsReady();
        const bool bHudBegun = Hud && Hud->HasActorBegunPlay();
        const bool bActiveViewport = Viewport && GEditor->GetPIEViewport() == Viewport;
        const bool bBagHitBox = Hud && Hud->GetHitBoxWithName(TEXT("Bag"));
        const bool bCargoHitBox = Hud && Hud->GetHitBoxWithName(TEXT("Cargo"));
        const bool bQuarterHitBox = Hud && Hud->GetHitBoxWithName(TEXT("Quarter"));
        const bool bResetHitBox = Hud && Hud->GetHitBoxWithName(TEXT("Reset"));
        const FString Snapshot = FString::Printf(
            TEXT("PIE worlds=%d map=%s net=%d standalone=%d controller=%d localPlayer=%d ")
            TEXT("HUD=%s begun=%d client=%d viewport=%d active=%d size=%dx%d sizeMatch=%d deviceRoute=%d ")
            TEXT("actors=%d sourceCount=%d targetCount=%d sourceReady=%d targetReady=%d ")
            TEXT("hitboxes B/1/Q/R=%d/%d/%d/%d twoDraws=%d sourceError='%s' targetError='%s'"),
            PieWorlds, *Map, World ? int32(World->GetNetMode()) : -1, World && World->GetNetMode() == NM_Standalone,
            Controller != nullptr, Player != nullptr,
            Hud ? *Hud->GetClass()->GetName() : TEXT("<none>"), bHudBegun, Client != nullptr,
            Viewport != nullptr, bActiveViewport, Size.X, Size.Y, Size == FIntPoint(1280, 720), bDeviceRoutesToPlayer,
            Actors, Sources, Targets, bSourceReady, bTargetReady,
            bBagHitBox, bCargoHitBox, bQuarterHitBox, bResetHitBox, DrawFrames >= 2,
            Source.IsValid() ? *Source->GetInitializationError() : TEXT("<no Source>"),
            Target.IsValid() ? *Target->GetInitializationError() : TEXT("<no Target>"));
        if (Snapshot != Readiness)
        {
            Readiness = Snapshot;
            Test.AddInfo(TEXT("Weight Demo viewport readiness: ") + Readiness);
        }
        return PieWorlds == 1 && World && World->GetNetMode() == NM_Standalone && Map == TEXT("L_WeightDemo") &&
            bHudBegun && Client && Viewport && bActiveViewport && Size == FIntPoint(1280, 720) &&
            bDeviceRoutesToPlayer && Actors == 2 && Source.IsValid() && Target.IsValid() &&
            bSourceReady && bTargetReady && bBagHitBox && bCargoHitBox && bQuarterHitBox && bResetHitBox;
    }

    bool SendKey(FKey Key, int32 NextPhase)
    {
        OperationBeforeKey = Source->LastOperation.OperationId;
        HeldKey = Key;
        bKeyHeld = true;
        KeyFrame = GFrameCounter;
        DrawAtKey = DrawFrames;
        Phase = NextPhase;
        PhaseStart = FPlatformTime::Seconds();
        UGameViewportClient* Client = ViewportClient.Get();
        const auto Event = FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.0f, -1,
            IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), false, Client->Viewport);
        Client->InputKey(Event);
        return false; // Normal engine frames process PlayerInput and the registered HUD bindings.
    }

    void ReleaseKeyAfterFrame()
    {
        if (bKeyHeld && GFrameCounter > KeyFrame) { ReleaseKey(); }
    }

    void ReleaseKey()
    {
        if (!bKeyHeld) { return; }
        if (UGameViewportClient* Client = ViewportClient.Get(); Client && Client->Viewport)
        {
            Client->InputKey(FInputKeyEventArgs::CreateSimulated(HeldKey, IE_Released, 0.0f, -1,
                IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), false, Client->Viewport));
        }
        bKeyHeld = false;
    }

    bool RequestPicture(const TCHAR* Name, int32 NextPhase)
    {
        if (FScreenshotRequest::IsScreenshotRequested() || UGameViewportClient::OnScreenshotCaptured().IsBound())
        {
            Test.AddError(TEXT("A foreign screenshot request/delegate prevents exclusive viewport capture"));
            return true;
        }
        ScreenshotPath = FPaths::Combine(Output, Name);
        ScreenshotSize = ViewportClient->Viewport->GetSizeXY();
        ScreenMessagesBeforeRequest = GAreScreenMessagesEnabled;
        ScreenRestoreBeforeRequest = GScreenMessagesRestoreState;
        FScreenshotRequest::RequestScreenshot(ScreenshotPath, false, false, false, FIntRect(), true);
        Phase = NextPhase;
        PhaseStart = FPlatformTime::Seconds();
        return false;
    }

    bool PictureSaved()
    {
        if (FScreenshotRequest::IsScreenshotRequested() || !IFileManager::Get().FileExists(*ScreenshotPath))
        {
            return false;
        }
        TArray<uint8> Bytes;
        const uint8 Signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
        if (!FFileHelper::LoadFileToArray(Bytes, *ScreenshotPath) || Bytes.Num() < 24 ||
            FMemory::Memcmp(Bytes.GetData(), Signature, sizeof(Signature)) != 0)
        {
            Test.AddError(TEXT("Viewport screenshot did not produce a valid PNG"));
            return true;
        }
        const auto Read32 = [&Bytes](int32 Offset)
        {
            return (uint32(Bytes[Offset]) << 24) | (uint32(Bytes[Offset + 1]) << 16) |
                (uint32(Bytes[Offset + 2]) << 8) | uint32(Bytes[Offset + 3]);
        };
        Test.TestTrue(TEXT("Rendered screenshot IHDR matches the actual game viewport"),
            Read32(16) == uint32(ScreenshotSize.X) && Read32(20) == uint32(ScreenshotSize.Y));
        Test.AddInfo(FString::Printf(TEXT("Actual viewport PNG: %s"), *ScreenshotPath));
        GAreScreenMessagesEnabled = ScreenMessagesBeforeRequest;
        GScreenMessagesRestoreState = ScreenRestoreBeforeRequest;
        ScreenshotPath.Reset();
        return true;
    }

    FAutomationTestBase& Test;
    FString Output;
    TWeakObjectPtr<UGameViewportClient> ViewportClient;
    TWeakObjectPtr<AHorizonWeightDemoInventoryActor> Source;
    TWeakObjectPtr<AHorizonWeightDemoInventoryActor> Target;
    TWeakObjectPtr<AHorizonWeightDemoInventoryActor> SourceBeforeReset;
    TOptional<FItemIdentity> BagIdentity;
    TOptional<FItemIdentity> CargoIdentity;
    TOptional<FItemIdentity> QuarterIdentity;
    TUniquePtr<FInventoryEventProbe> Probe;
    TUniquePtr<FWeightDemoViewportSizeScope> ViewportSizeScope;
    TArray<FString> BeforeOverfill;
    FString SourceConfig;
    FString TargetConfig;
    FString Readiness;
    FDelegateHandle DrawHandle;
    FGuid OperationBeforeKey;
    FString ScreenshotPath;
    FIntPoint ScreenshotSize;
    FKey HeldKey;
    uint64 KeyFrame = 0;
    int32 DrawFrames = 0;
    int32 DrawAtKey = 0;
    int32 Phase = 0;
    double PhaseStart = 0.0;
    bool bStarted = false;
    bool bKeyHeld = false;
    bool ScreenMessagesBeforeRequest = false;
    bool ScreenRestoreBeforeRequest = false;
};

class FWeightDemoWaitForPieEnd final : public IAutomationLatentCommand
{
public:
    FWeightDemoWaitForPieEnd(FAutomationTestBase& InTest, TSharedRef<FWeightDemoPieScope> InScope)
        : Test(InTest), Scope(MoveTemp(InScope)) {}
    virtual bool Update() override
    {
        if (!bStarted) { bStarted = true; Started = FPlatformTime::Seconds(); }
        if (!Scope->HasOwnedPieWorld()) { Scope->Restore(); return true; }
        if (FPlatformTime::Seconds() - Started > 30.0)
        {
            Test.AddError(TEXT("Owned Weight Demo PIE session did not end"));
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    TSharedRef<FWeightDemoPieScope> Scope;
    double Started = 0.0;
    bool bStarted = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonWeightDemoViewportInputQa,
    "_Game.HorizonRPG.WeightDemo.ViewportInput",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHorizonWeightDemoViewportInputQa::RunTest(const FString& Parameters)
{
    if (!GIsEditor || !GEditor || !GEngine || !FApp::CanEverRender())
    {
        AddError(TEXT("Weight Demo viewport input QA requires a rendered Editor invocation"));
        return false;
    }
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType == EWorldType::PIE)
        {
            AddError(TEXT("A pre-existing PIE session prevents exclusive viewport QA admission"));
            return false;
        }
    }
    FString Output;
    if (!FParse::Value(FCommandLine::Get(), TEXT("WeightDemoInputQaOutput="), Output) ||
        FPaths::IsRelative(Output) || !IFileManager::Get().DirectoryExists(*Output))
    {
        AddError(TEXT("Pass a fresh task-owned absolute directory as -WeightDemoInputQaOutput=<path>"));
        return false;
    }
    for (const TCHAR* Name : {TEXT("02-overfill.png"), TEXT("03-exact-fit.png"), TEXT("04-reset.png")})
    {
        if (IFileManager::Get().FileExists(*FPaths::Combine(Output, Name)))
        {
            AddError(TEXT("Viewport QA refuses to overwrite a prior screenshot"));
            return false;
        }
    }
    if (FScreenshotRequest::IsScreenshotRequested() || UGameViewportClient::OnScreenshotCaptured().IsBound())
    {
        AddError(TEXT("A foreign screenshot request/delegate prevents viewport QA admission"));
        return false;
    }
    if (GEditor->GetPlaySessionRequest().IsSet())
    {
        AddError(TEXT("A pending play request prevents exclusive viewport QA admission"));
        return false;
    }
    FConfigFile* PlayConfig = GConfig ? GConfig->FindConfigFile(GEditorPerProjectIni) : nullptr;
    if (!PlayConfig || !PlayConfig->Branch)
    {
        AddError(TEXT("Loaded Editor play settings are required for scoped in-memory PIE overrides"));
        return false;
    }
    const auto Scope = MakeShared<FWeightDemoPieScope>(*PlayConfig->Branch);
    if (!TestTrue(TEXT("Create isolated transient play settings"), Scope->IsReady())) { return false; }
    AddCommand(new FEditorLoadMap(TEXT("/Game/_HorizonRPGWeightDemo/Map/L_WeightDemo")));
    AddCommand(new FWeightDemoStartPie(*this, Scope));
    AddCommand(new FWeightDemoViewportInputQa(*this, Output));
    AddCommand(new FWeightDemoEndPie(Scope));
    AddCommand(new FWeightDemoWaitForPieEnd(*this, Scope));
    return true;
}

#endif // WITH_EDITOR

#endif // WITH_DEV_AUTOMATION_TESTS
