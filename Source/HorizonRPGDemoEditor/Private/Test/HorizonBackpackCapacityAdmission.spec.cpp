#if WITH_DEV_AUTOMATION_TESTS

#include "HorizonRPGDemoEditorPrivate.h"

#include "GameFramework/HorizonRPGDemoCharacter.h"
#include "HorizonRPGDemoAttributeSet.h"

#include "AbilitySystemComponent.h"
#include "Component/HorizonInventoryGridBasedManagerComponent.h"
#include "Component/HorizonInventorySlotBasedManagerComponent.h"
#include "HorizonEquipItemLibrary.h"
#include "HorizonEquipItemManagerComponent.h"
#include "HorizonInventoryGridBasedItemInstance.h"
#include "HorizonInventoryItemInstance.h"
#include "HorizonInventoryOperation.h"
#include "HorizonInventorySlotBasedLibrary.h"
#include "Type/HorizonGameItemDefinition.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationCommon.h"

namespace
{
UWorld* GetDemoAutomationWorld()
{
    if (!GEngine) { return nullptr; }
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        if ((Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game) &&
            Context.World())
        {
            return Context.World();
        }
    }
    return nullptr;
}

FHorizonInventoryOperationRequest MakeBackpackRequest(
    EHorizonInventoryOperationType InventoryKind,
    EHorizonEquipmentOperationKind EquipmentKind,
    UHorizonInventoryGridBasedItemInstance* Item,
    UHorizonEquipItemManagerComponent* Equipment)
{
    FHorizonInventoryOperationRequest Request;
    Request.OperationId = FGuid::NewGuid();
    Request.Operation = InventoryKind;
    Request.SourceItem = Item;
    Request.Amount = 1;
    Request.EquipmentRequest.OperationId = Request.OperationId;
    Request.EquipmentRequest.Kind = EquipmentKind;
    Request.EquipmentRequest.EquipmentManager = Equipment;
    Request.EquipmentRequest.Item = Item;
    Request.EquipmentRequest.TargetState = EHorizonEquipItemState::Active;
    Request.EquipmentRequest.bForce = true;
    Request.EquipmentRequest.bSkipCallback = false;
    Request.EquipmentRequest.bSkipCreateItemActor = true;
    return Request;
}
}

BEGIN_DEFINE_SPEC(FHorizonBackpackCapacityAdmissionSpec,
    "Project.HorizonRPGDemo.Inventory.BackpackCapacityAdmission",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)
    const FSoftObjectPath TestMapPath {
        "/Script/Engine.World'/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Map/"
        "RPGDemo_Main.RPGDemo_Main'"
    };
    TWeakObjectPtr<AHorizonRPGDemoCharacter> Character;
    TWeakObjectPtr<UHorizonEquipItemManagerComponent> Equipment;
    TWeakObjectPtr<UHorizonInventorySlotBasedManagerComponent> CapacityInventory;
    virtual bool RunTest(const FString& Parameters) override;
END_DEFINE_SPEC(FHorizonBackpackCapacityAdmissionSpec)

bool FHorizonBackpackCapacityAdmissionSpec::RunTest(const FString& Parameters)
{
    Character.Reset();
    Equipment.Reset();
    CapacityInventory.Reset();
    if (!AutomationOpenMap(TestMapPath.GetLongPackageName(), true))
    {
        AddError(FString::Printf(TEXT("Could not open Demo map: %s"), *TestMapPath.ToString()));
        return false;
    }
    return FAutomationSpecBase::RunTest(Parameters);
}

void FHorizonBackpackCapacityAdmissionSpec::Define()
{
    Describe(TestMapPath.GetLongPackageName(), [this]()
    {
        LatentBeforeEach(FTimespan::FromSeconds(120.0), [this](const FDoneDelegate& Done)
        {
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
                [this, Done](float)
                {
                    UWorld* World = GetDemoAutomationWorld();
                    APlayerController* Controller = World
                        ? UGameplayStatics::GetPlayerControllerFromID(World, 0) : nullptr;
                    AHorizonRPGDemoCharacter* DemoCharacter = Controller
                        ? Cast<AHorizonRPGDemoCharacter>(Controller->GetPawn()) : nullptr;
                    UHorizonEquipItemManagerComponent* DemoEquipment = DemoCharacter
                        ? UHorizonEquipItemLibrary::GetEquipItemManager(DemoCharacter) : nullptr;
                    UHorizonInventorySlotBasedManagerComponent* SlotInventory =
                        DemoCharacter && DemoCharacter->GetPlayerState()
                        ? UHorizonInventorySlotBasedLibrary::GetInventoryManager(
                            DemoCharacter->GetPlayerState()) : nullptr;
                    if (!DemoCharacter || !DemoCharacter->GetRPGDemoAttributeSet() ||
                        !DemoEquipment || !SlotInventory)
                    {
                        return true;
                    }
                    Character = DemoCharacter;
                    Equipment = DemoEquipment;
                    CapacityInventory = SlotInventory;
                    Done.Execute();
                    return false;
                }));
        });

        It(TEXT("rejects public Grid Backpack unequip before Demo GAS and Slot overflow effects"),
            [this]()
        {
            AHorizonRPGDemoCharacter* Pawn = Character.Get();
            UHorizonEquipItemManagerComponent* EquipManager = Equipment.Get();
            UHorizonInventorySlotBasedManagerComponent* Slot = CapacityInventory.Get();
            UHorizonRPGDemoAttributeSet* Attributes = Pawn
                ? Pawn->GetRPGDemoAttributeSet() : nullptr;
            UAbilitySystemComponent* AbilitySystem = EquipManager
                ? EquipManager->GetEquipmentTargetAbilitySystem() : nullptr;
            if (!Pawn || !EquipManager || !Slot || !Attributes || !AbilitySystem)
            {
                AddError(TEXT("Demo pawn, ASC, equipment and PlayerState Slot inventory are required"));
                return;
            }

            FHorizonGameItemDefinition BackpackDefinition;
            BackpackDefinition.RegistryId.ItemName = TEXT("Backpack_Small");
            FHorizonGameItemDefinition OverflowDefinition;
            OverflowDefinition.RegistryId.ItemName = TEXT("Arrow_Wooden_Fire");
            if (!BackpackDefinition.GetGameItemTableRow() ||
                !OverflowDefinition.GetGameItemTableRow())
            {
                AddError(TEXT("Shipped Backpack and overflow definitions must resolve"));
                return;
            }

            UHorizonInventoryGridBasedManagerComponent* Grid = nullptr;
            UHorizonInventoryGridBasedItemInstance* Backpack = nullptr;
            TArray<UHorizonInventoryItemInstance*> AddedSlotItems;
            const bool bOriginalDropOverflow = Slot->bDropItemWhenSlotSizeShrink;
            UHorizonEquipItemManagerComponent* StartupEquipment =
                UHorizonEquipItemLibrary::GetEquipItemManager(Pawn->GetPlayerState());
            UHorizonGameItemInstance* StartupBackpack = nullptr;
            EHorizonEquipItemState StartupState = EHorizonEquipItemState::Init;
            bool bRestoreStartup = false;
            bool bBackpackEquipped = false;
            ON_SCOPE_EXIT
            {
                Slot->SetFailFullItemDropSpawnForAutomationTest(false);
                for (UHorizonInventoryItemInstance* Item : AddedSlotItems)
                {
                    if (IsValid(Item) && Slot->ContainItemInstance(Item))
                    {
                        Slot->RemoveItemInstance(Item);
                    }
                }
                if (bBackpackEquipped && IsValid(Grid) && IsValid(Backpack))
                {
                    Grid->ExecuteInventoryOperation(MakeBackpackRequest(
                        EHorizonInventoryOperationType::Unequip,
                        EHorizonEquipmentOperationKind::Unequip, Backpack, EquipManager));
                }
                if (IsValid(Grid)) { Grid->DestroyComponent(); }
                if (bRestoreStartup && StartupEquipment && IsValid(StartupBackpack))
                {
                    StartupEquipment->EquipItem(StartupBackpack, StartupState, true, false);
                }
                Slot->bDropItemWhenSlotSizeShrink = bOriginalDropOverflow;
            };

            const FGameplayTag BackpackTag =
                EquipManager->GetEquipItemUsageTypeTagByDefinition(BackpackDefinition);
            const FHorizonEquipItemHandle* StartupHandle = StartupEquipment
                ? StartupEquipment->GetEquipItemHandleByTag(BackpackTag) : nullptr;
            if (StartupHandle)
            {
                StartupBackpack = StartupHandle->GameItemInstance.Get();
                StartupState = StartupHandle->State;
                if (StartupBackpack)
                {
                    bRestoreStartup = StartupEquipment->UnequipItem(
                        StartupBackpack, true, true);
                    if (!TestTrue(TEXT("Isolate startup Backpack"), bRestoreStartup))
                    {
                        return;
                    }
                }
            }
            const int32 BaseCapacity = Slot->GetInventorySlotSize();
            if (!TestTrue(TEXT("Demo Slot capacity is finite and testable"),
                BaseCapacity > 0 && BaseCapacity < 64))
            {
                return;
            }

            Grid = NewObject<UHorizonInventoryGridBasedManagerComponent>(Pawn);
            Pawn->AddInstanceComponent(Grid);
            Grid->RegisterComponent();
            Grid->InitInventoryGrid(FHorizonInventoryGridBasedGridSize(8, 8), false);
            Backpack = Cast<UHorizonInventoryGridBasedItemInstance>(
                Grid->CreateInventoryItemInstance(
                    UHorizonInventoryGridBasedItemInstance::StaticClass(),
                    BackpackDefinition, false));
            if (!TestNotNull(TEXT("Create Grid-owned shipped Backpack"), Backpack))
            {
                return;
            }
            Backpack->SetGameItemAmount(1);
            if (!TestTrue(TEXT("Place Grid-owned Backpack"),
                Grid->AddItemInstanceAtSlotID(0, Backpack)))
            {
                return;
            }
            const FHorizonInventoryOperationResult EquipResult =
                Grid->ExecuteInventoryOperation(MakeBackpackRequest(
                    EHorizonInventoryOperationType::Equip,
                    EHorizonEquipmentOperationKind::Equip, Backpack, EquipManager));
            bBackpackEquipped = EquipResult.IsCommitted();
            if (!TestTrue(TEXT("Public Backpack equip applies shipped GAS effect"),
                bBackpackEquipped))
            {
                return;
            }
            const int32 EquippedCapacity = Slot->GetInventorySlotSize();
            if (!TestTrue(TEXT("Demo callback reaches PlayerState Slot inventory"),
                EquippedCapacity > BaseCapacity &&
                FMath::IsNearlyEqual(Attributes->GetInventorySlotSize(), EquippedCapacity)))
            {
                return;
            }

            // The shrink must require an actual staged overflow drop, not only a resize.
            TArray<UHorizonInventoryItemInstance*> SlotItems;
            Slot->GetItemInstances(SlotItems);
            for (int32 SlotId = 0;
                SlotItems.Num() <= BaseCapacity && SlotId < EquippedCapacity; ++SlotId)
            {
                if (Slot->GetItemInstanceBySlotID(SlotId)) { continue; }
                UHorizonInventoryItemInstance* Added = Slot->CreateInventoryItemInstance(
                    UHorizonInventoryGridBasedItemInstance::StaticClass(),
                    OverflowDefinition, false);
                if (!TestNotNull(TEXT("Create shipped overflow item"), Added))
                {
                    return;
                }
                Added->SetGameItemAmount(1);
                if (!TestTrue(TEXT("Place overflow item in actual PlayerState Slot inventory"),
                    Slot->AddItemInstanceAtSlotID(SlotId, Added)))
                {
                    return;
                }
                AddedSlotItems.Add(Added);
                Slot->GetItemInstances(SlotItems);
            }
            if (!TestTrue(TEXT("Unequip would overflow the lower capacity"),
                SlotItems.Num() > BaseCapacity))
            {
                return;
            }
            Slot->bDropItemWhenSlotSizeShrink = true;
            const FHorizonEquipItemHandle* EquippedHandle =
                EquipManager->GetEquipItemHandleByTag(BackpackTag);
            if (!TestTrue(TEXT("Backpack tracks one real GAS effect"),
                EquippedHandle && EquippedHandle->GameItemInstance == Backpack &&
                EquippedHandle->ActiveEffectHandle.ActiveGameplayEffectHandles.Num() == 1))
            {
                return;
            }
            const FActiveGameplayEffectHandle TrackedEffect =
                EquippedHandle->ActiveEffectHandle.ActiveGameplayEffectHandles[0];
            TestNotNull(TEXT("Shipped Backpack effect is active on the Demo ASC"),
                AbilitySystem->GetActiveGameplayEffect(TrackedEffect));
            const int32 ActiveEffectsBefore =
                AbilitySystem->GetActiveEffects(FGameplayEffectQuery()).Num();
            const float AttributeBefore = Attributes->GetInventorySlotSize();
            const FGuid BackpackId = Backpack->GetInstanceId();
            const UObject* BackpackOuter = Backpack->GetOuter();
            const FHorizonInventoryItemPlacement BackpackPlacement =
                Grid->GetInventoryItemPlacement(Backpack);
            const TArray<UHorizonInventoryItemInstance*> ItemsBefore = SlotItems;

            int32 AttributeChanges = 0;
            int32 SlotChanges = 0;
            int32 Drops = 0;
            int32 Removes = 0;
            int32 InventoryCommits = 0;
            int32 EquipmentCommits = 0;
            int32 UnequipSuccesses = 0;
            auto& AttributeDelegate = AbilitySystem->GetGameplayAttributeValueChangeDelegate(
                UHorizonRPGDemoAttributeSet::GetInventorySlotSizeAttribute());
            const FDelegateHandle AttributeHandle = AttributeDelegate.AddLambda(
                [&](const FOnAttributeChangeData&) { ++AttributeChanges; });
            const FDelegateHandle SlotHandle = Slot->OnSlotSizeChangedEventNative.AddLambda(
                [&](int32, int32) { ++SlotChanges; });
            const FDelegateHandle DropHandle = Slot->OnDropItemEventNative.AddLambda(
                [&](AHorizonGameItem*) { ++Drops; });
            const FDelegateHandle RemoveHandle = Slot->OnRemoveItemEventNative.AddLambda(
                [&](const UHorizonInventoryItemInstance*, int32) { ++Removes; });
            const FDelegateHandle SlotCommitHandle =
                Slot->OnInventoryOperationCommittedEventNative.AddLambda(
                    [&](const FHorizonInventoryOperationResult&) { ++InventoryCommits; });
            const FDelegateHandle GridCommitHandle =
                Grid->OnInventoryOperationCommittedEventNative.AddLambda(
                    [&](const FHorizonInventoryOperationResult&) { ++InventoryCommits; });
            const FDelegateHandle EquipmentCommitHandle =
                EquipManager->OnEquipmentOperationCommittedEventNative.AddLambda(
                    [&](const FHorizonEquipmentOperationResult&) { ++EquipmentCommits; });
            const FDelegateHandle UnequipHandle =
                EquipManager->OnUnequipItemSuccessEventNative.AddLambda(
                    [&](FGameplayTag, UHorizonGameItemInstance*, AHorizonGameItem*)
                    { ++UnequipSuccesses; });
            ON_SCOPE_EXIT
            {
                AttributeDelegate.Remove(AttributeHandle);
                Slot->OnSlotSizeChangedEventNative.Remove(SlotHandle);
                Slot->OnDropItemEventNative.Remove(DropHandle);
                Slot->OnRemoveItemEventNative.Remove(RemoveHandle);
                Slot->OnInventoryOperationCommittedEventNative.Remove(SlotCommitHandle);
                Grid->OnInventoryOperationCommittedEventNative.Remove(GridCommitHandle);
                EquipManager->OnEquipmentOperationCommittedEventNative.Remove(EquipmentCommitHandle);
                EquipManager->OnUnequipItemSuccessEventNative.Remove(UnequipHandle);
            };

            Slot->SetFailFullItemDropSpawnForAutomationTest(true);
            const FHorizonInventoryOperationResult FailedUnequip =
                Grid->ExecuteInventoryOperation(MakeBackpackRequest(
                    EHorizonInventoryOperationType::Unequip,
                    EHorizonEquipmentOperationKind::Unequip, Backpack, EquipManager));
            Slot->SetFailFullItemDropSpawnForAutomationTest(false);
            TestEqual(TEXT("Overflow preparation rejects public unequip"),
                FailedUnequip.Status, EHorizonInventoryOperationStatus::Rejected);
            TestEqual(TEXT("Overflow preparation exposes exact error"),
                FailedUnequip.Error, EHorizonInventoryOperationError::PreparationFailed);
            TestEqual(TEXT("No current request changes Demo GAS attribute"),
                Attributes->GetInventorySlotSize(), AttributeBefore);
            TestEqual(TEXT("No current request adds or retires GAS effects"),
                AbilitySystem->GetActiveEffects(FGameplayEffectQuery()).Num(), ActiveEffectsBefore);
            TestNotNull(TEXT("Rejected request leaves the tracked GAS effect active"),
                AbilitySystem->GetActiveGameplayEffect(TrackedEffect));
            EquippedHandle = EquipManager->GetEquipItemHandleByTag(BackpackTag);
            TestTrue(TEXT("Tracked effect and equipment identity survive rejection"),
                EquippedHandle && EquippedHandle->GameItemInstance == Backpack &&
                EquippedHandle->ActiveEffectHandle.ActiveGameplayEffectHandles.Num() == 1 &&
                EquippedHandle->ActiveEffectHandle.ActiveGameplayEffectHandles[0] == TrackedEffect);
            TestTrue(TEXT("Grid item retains its original ID, Outer and placement"),
                Backpack->GetInstanceId() == BackpackId &&
                Backpack->GetOuter() == BackpackOuter &&
                Grid->ContainItemInstance(Backpack) &&
                Grid->GetInventoryItemPlacement(Backpack).OccupiedSlotIDs ==
                    BackpackPlacement.OccupiedSlotIDs);
            Slot->GetItemInstances(SlotItems);
            TestTrue(TEXT("PlayerState Slot inventory retains every item"),
                SlotItems == ItemsBefore);
            TestEqual(TEXT("PlayerState Slot capacity remains unchanged"),
                Slot->GetInventorySlotSize(), EquippedCapacity);
            TestEqual(TEXT("No attribute, resize, drop, remove or terminal-success event"),
                AttributeChanges + SlotChanges + Drops + Removes +
                InventoryCommits + EquipmentCommits + UnequipSuccesses, 0);

            // A changed request is admitted again; removing the excess items makes
            // the same public unequip independently safe without a staged drop.
            for (UHorizonInventoryItemInstance* Item : AddedSlotItems)
            {
                if (Slot->ContainItemInstance(Item)) { Slot->RemoveItemInstance(Item); }
            }
            AddedSlotItems.Reset();
            Slot->bDropItemWhenSlotSizeShrink = bOriginalDropOverflow;
            const FHorizonInventoryOperationResult Retry =
                Grid->ExecuteInventoryOperation(MakeBackpackRequest(
                    EHorizonInventoryOperationType::Unequip,
                    EHorizonEquipmentOperationKind::Unequip, Backpack, EquipManager));
            bBackpackEquipped = !Retry.IsCommitted();
            TestTrue(TEXT("Fresh public request commits after capacity input changes"),
                Retry.IsCommitted());
            TestFalse(TEXT("Successful retry retires only the equipped Backpack"),
                EquipManager->HasEquipItem(Backpack));
            TestEqual(TEXT("Successful retry restores Demo Slot capacity"),
                Slot->GetInventorySlotSize(), BaseCapacity);
        });
    });
}

#endif
