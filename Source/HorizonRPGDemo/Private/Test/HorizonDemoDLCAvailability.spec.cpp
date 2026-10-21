// Real shipped DLC lifecycle and public gameplay consumers. This test does not drive rendered input.
#if WITH_DEV_AUTOMATION_TESTS

#include "DataRegistry.h"
#include "DataRegistrySubsystem.h"
#include "DataTable/HorizonGameItemTableRow.h"
#include "AbilitySystemComponent.h"
#include "Component/HorizonInventoryGridBasedManagerComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/HorizonRPGDemoCharacter.h"
#include "GameFeatureAction_DataRegistrySource.h"
#include "GameFeatureData.h"
#include "GameFeaturePluginOperationResult.h"
#include "GameFeaturesProjectPolicies.h"
#include "GameFeaturesSubsystem.h"
#include "GameFeatureTypes.h"
#include "HAL/PlatformTime.h"
#include "HorizonGameItem.h"
#include "HorizonGameItemInstance.h"
#include "HorizonGameItemLibrary.h"
#include "HorizonGameItemUseAction.h"
#include "HorizonAbilitySystemComponent.h"
#include "HorizonAbility.h"
#include "HorizonDemoDefinitionAvailabilitySubsystem.h"
#include "HorizonEquipItemManagerComponent.h"
#include "HorizonInventoryConsumableOperation.h"
#include "HorizonInventoryGridBasedItemInstance.h"
#include "HorizonInventoryOperation.h"
#include "HorizonRPGDemoAttributeSet.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Type/HorizonGameItemDefinition.h"
#include "Type/HorizonGameItemInventoryDefinition.h"
#include "UObject/GarbageCollection.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectArray.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"

namespace HorizonDemoDLCAvailabilityTest
{
const TCHAR* PluginName = TEXT("HorizonRPGDemoDLC01");
const TCHAR* FeaturePath = TEXT("/HorizonRPGDemoDLC01/HorizonRPGDemoDLC01.HorizonRPGDemoDLC01");
const TCHAR* TablePath = TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01");
constexpr double TransitionTimeoutSeconds = 60.0;

enum class EPhase : uint8 { Registered, FirstActive, Loaded, Reactivated, CancelForRestore, RestoreRegistered };
enum class EControlledCase : uint8 { None, FactoryConstruction, UseBeforeConsumption, EquipmentPublication };

struct FCompletion
{
    bool bComplete = false;
    bool bSuccess = false;
    bool bGameThread = false;
    int32 Calls = 0;
    FString Error;
};

struct FConsumerCompletion
{
    int32 Calls = 0;
    bool bGameThread = false;
};

struct FControlledProviderState
{
    uint64 Epoch = 1;
};

class FControlledProvider
{
public:
    bool Initialize(bool bGovernBase, UGameFeaturesSubsystem& Features, const FString& PluginURL)
    {
        Owner.Reset(NewObject<USceneComponent>(GetTransientPackage(), NAME_None, RF_Transient));
        State = MakeShared<FControlledProviderState>();
        TArray<FName> Roots{FName(TEXT("/HorizonRPGDemoDLC01/"))};
        if (bGovernBase) { Roots.Add(FName(TEXT("/Game/"))); }
        const TWeakObjectPtr<UGameFeaturesSubsystem> NativeFeatures(&Features);
        Registration = FHorizonGameItemInventoryDefinitionResolver::InstallProviderQuery(*Owner.Get(), Roots,
            FHorizonGameItemProviderQuery::CreateLambda(
                [Captured = State, NativeFeatures, PluginURL](const FSoftObjectPath& Path)
            {
                FHorizonGameItemProviderAvailability Result;
                const bool bDLC = Path.GetLongPackageName().StartsWith(TEXT("/HorizonRPGDemoDLC01/"));
                Result.bAvailable = !bDLC || (NativeFeatures.IsValid()
                    && NativeFeatures->GetPluginState(PluginURL) == EGameFeaturePluginState::Active);
                Result.ProviderEpoch = Captured->Epoch;
                return Result;
            }));
        return Registration != 0;
    }

    ~FControlledProvider()
    {
        if (Registration && Owner.IsValid())
        {
            FHorizonGameItemInventoryDefinitionResolver::RemoveProviderQuery(*Owner.Get(), Registration);
        }
    }

    TSharedPtr<FControlledProviderState> State;

private:
    TStrongObjectPtr<UObject> Owner;
    uint64 Registration = 0;
};

/** Only observes the actual item allocation during one scoped public factory call. */
class FFactoryEpochListener final : public FUObjectArray::FUObjectCreateListener
{
public:
    FFactoryEpochListener(UObject& InOuter, const TSharedPtr<FControlledProviderState>& InState)
        : ExpectedOuter(&InOuter), ExpectedClass(UHorizonInventoryGridBasedItemInstance::StaticClass()), State(InState)
    {
        GUObjectArray.AddUObjectCreateListener(this);
    }

    ~FFactoryEpochListener() override
    {
        if (bListening) { GUObjectArray.RemoveUObjectCreateListener(this); }
    }

    void NotifyUObjectCreated(const UObjectBase* Object, int32 Index) override
    {
        // Only UObjectBase metadata is available here; do not call the unfinished item constructor.
        if (Object->GetOuter() == ExpectedOuter && Object->GetClass() == ExpectedClass)
        {
            ++Calls;
            bGameThread = IsInGameThread();
            ++State->Epoch;
        }
    }

    void OnUObjectArrayShutdown() override
    {
        GUObjectArray.RemoveUObjectCreateListener(this);
        bListening = false;
    }

    int32 Calls = 0;
    bool bGameThread = false;

private:
    UObject* ExpectedOuter = nullptr;
    UClass* ExpectedClass = nullptr;
    TSharedPtr<FControlledProviderState> State;
    bool bListening = true;
};

struct FItemState
{
    explicit FItemState(UHorizonInventoryItemInstance& Item)
        : Data(Item.GetGameItemData()), Id(Item.GetInstanceId()), Outer(Item.GetOuter()), Name(Item.GetFName()),
          Manager(Item.GetInventoryManager()), Anchor(Item.GetOccupiedInventorySlotID()),
          Slots(Item.GetOccupiedInventorySlotIDs()) {}

    bool Matches(UHorizonInventoryItemInstance& Item) const
    {
        return Item.GetGameItemData() == Data && Item.GetInstanceId() == Id && Item.GetOuter() == Outer
            && Item.GetFName() == Name && Item.GetInventoryManager() == Manager
            && Item.GetOccupiedInventorySlotID() == Anchor && Item.GetOccupiedInventorySlotIDs() == Slots
            && Manager && Manager->ContainItemInstance(&Item)
            && Manager->GetInventoryItemPlacement(&Item).OccupiedSlotIDs == Slots;
    }

    FHorizonGameItemData Data;
    FGuid Id;
    UObject* Outer = nullptr;
    FName Name;
    UHorizonInventoryBaseManagerComponent* Manager = nullptr;
    int32 Anchor = INDEX_NONE;
    TArray<int32> Slots;
};

/** Reuses the shipped native Demo pawn and public inventory/equipment/ASC entry points. */
class FGameplayFixture
{
public:
    bool Initialize()
    {
        if (!GEngine) { return false; }
        World = UWorld::CreateWorld(EWorldType::Game, false);
        if (!World) { return false; }
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        World->InitializeActorsForPlay(FURL{});
        World->BeginPlay();
        Target = World->SpawnActor<AHorizonRPGDemoCharacter>();
        AbilitySystem = Target ? Cast<UHorizonAbilitySystemComponent>(Target->GetAbilitySystemComponent()) : nullptr;
        if (!Target || !Target->HasAuthority() || !AbilitySystem) { return false; }
        AbilitySystem->InitAbilityActorInfo(Target, Target);
        Attributes = Target->GetOrCreateRPGDemoAttributeSet();
        if (!Attributes) { return false; }
        AbilitySystem->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetMaxHealthAttribute(), 100.0f);
        AbilitySystem->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetHealthAttribute(), 40.0f);
        Attributes->SetAlive(true);
        Inventory = NewObject<UHorizonInventoryGridBasedManagerComponent>(Target);
        Target->AddInstanceComponent(Inventory);
        Inventory->RegisterComponent();
        Inventory->InitInventoryGrid(FHorizonInventoryGridBasedGridSize(8, 8), false);
        Equipment = NewObject<UHorizonEquipItemManagerComponent>(Target);
        Target->AddInstanceComponent(Equipment);
        Equipment->RegisterComponent();
        return true;
    }

    bool Exercise(FAutomationTestBase& Test, const FHorizonGameItemDefinition& DLC,
        const FHorizonGameItemDefinition& Base)
    {
        const auto* Row = UHorizonGameItemLibrary::GetGameItemTableRow(DLC);
        if (!Test.TestTrue(TEXT("DLC28.Gameplay.ValidAuthorityFixture"), World && Target && Inventory
            && Equipment && AbilitySystem && Attributes && Row)) { return false; }
        Weapon = Cast<UHorizonInventoryGridBasedItemInstance>(Inventory->CreateInventoryItemInstance(
            UHorizonInventoryGridBasedItemInstance::StaticClass(), DLC, false));
        if (!Test.TestNotNull(TEXT("DLC28.Gameplay.ActivePublicFactory"), Weapon)) { return false; }
        const FGuid WeaponId = Weapon->GetInstanceId();
        Weapon->SetGameItemAmount(1);
        if (!Test.TestTrue(TEXT("DLC28.Gameplay.PublicWeaponAdd"), WeaponId.IsValid()
            && Inventory->AddItemInstanceAtSlotID(0, Weapon))) { return false; }
        Test.AddInfo(FString::Printf(TEXT("DLC28.AuthoredWeapon usage=%d tag=%s actions=%d autoActor=%d"),
            static_cast<int32>(Row->UsageType), *Row->UsageTypeTag.ToString(), Row->ActionSequence.Num(),
            Row->bAutoCreateGameItemActor));
        for (int32 Index = 0; Index < Row->ActionSequence.Num(); ++Index)
        {
            const auto& Step = Row->ActionSequence[Index];
            Test.AddInfo(FString::Printf(TEXT("DLC28.AuthoredWeaponAction index=%d class=%s parameters=%s"),
                Index, *GetPathNameSafe(Step.ActionType.Get()), *GetPathNameSafe(Step.Parameters.GetScriptStruct())));
        }

        // The real non-consumable weapon sequence can be executed and retired without inventing a row.
        if (Row->UsageType != EHorizonGameItemUsageType::Consumable && !Row->ActionSequence.IsEmpty())
        {
            FHorizonGameItemActionContext Context;
            Context.OperationId = FGuid::NewGuid();
            Context.SourceObject = Weapon;
            Context.ItemDefinition = DLC;
            Context.ItemOwner.SetObject(Target);
            Context.ItemOwner.SetInterface(Target);
            Context.ItemTarget = Context.ItemOwner;
            FHorizonGameItemActiveEffectHandle Handle;
            if (!Test.TestEqual(TEXT("DLC28.Gameplay.DLCUsePlan"),
                UHorizonGameItemLibrary::PlanItemActionSequence(Context, Handle),
                EHorizonGameItemActionOutcome::Planned)) { return false; }
            const auto Outcome = UHorizonGameItemLibrary::ExecuteItemActionSequence(Context, Handle);
            bool Passed = Test.TestEqual(TEXT("DLC28.Gameplay.DLCUseCommits"),
                Outcome, EHorizonGameItemActionOutcome::Committed);
            Passed &= Test.TestEqual(TEXT("DLC28.Gameplay.DLCUseExecutesAuthoredSequence"),
                Handle.ExecutionRecord.ActionSteps.Num(), Row->ActionSequence.Num());
            for (const auto& Step : Handle.ExecutionRecord.ActionSteps)
            {
                Passed &= Test.TestTrue(TEXT("DLC28.Gameplay.DLCUseStepExecuted"), Step.bValidated && Step.bExecuted);
            }
            const FHorizonGameItemActiveEffectHandle Outputs = Handle;
            Passed &= Test.TestTrue(TEXT("DLC28.Gameplay.DLCUsePublicRetirement"),
                UHorizonGameItemLibrary::TryRemoveActiveItemAbilityAndEffect(Handle));
            Passed &= VerifyRetired(Test, Outputs);
            if (!Passed) { return false; }
        }
        else
        {
            Test.AddInfo(TEXT("DLC28.AuthoredLimitation no non-consumable DLC action sequence; ")
                TEXT("base potion proves real Use, controlled Core tests cover the optional-provider Use fence"));
        }

        auto Equip = EquipmentRequest(EHorizonInventoryOperationType::Equip, EHorizonEquipmentOperationKind::Equip);
        const auto Equipped = Inventory->ExecuteInventoryOperation(Equip);
        if (!Test.TestTrue(TEXT("DLC28.Gameplay.ActivePublicEquip"), Equipped.IsCommitted()
            && Equipped.EquipmentResult.IsCommitted() && Equipment->HasEquipItem(Weapon))) { return false; }
        const auto* Handle = Equipment->GetEquipItemHandleByTag(Equipment->GetEquipItemUsageTypeTag(Weapon));
        if (!Test.TestNotNull(TEXT("DLC28.Gameplay.EquipmentHandle"), Handle)) { return false; }
        const FHorizonGameItemActiveEffectHandle Outputs = Handle->ActiveEffectHandle;
        AHorizonGameItem* Actor = UHorizonGameItemLibrary::FindAttachedGameItemFromActor(Target, Weapon);
        SpawnedActor = Actor;
        bool Passed = Test.TestTrue(TEXT("DLC28.Gameplay.ActorMatchesAuthoredPolicy"),
            Row->bAutoCreateGameItemActor
                ? IsValid(Actor) && Actor->IsA(Row->GameItemClass.TryLoadClass<AHorizonGameItem>()) : !Actor);
        Passed &= Test.TestTrue(TEXT("DLC28.Gameplay.EquipPreservesInventoryCustody"),
            Inventory->ContainItemInstance(Weapon) && Weapon->GetInstanceId() == WeaponId
            && Weapon->GetInventoryManager() == Inventory && Weapon->GetGameItemAmount() == 1);

        // Independent real base-content Use control: the shipped ordered potion heals and consumes once.
        auto* Potion = Cast<UHorizonInventoryGridBasedItemInstance>(Inventory->CreateInventoryItemInstance(
            UHorizonInventoryGridBasedItemInstance::StaticClass(), Base, false));
        if (!Test.TestNotNull(TEXT("DLC28.Gameplay.BasePotionFactory"), Potion)) { return false; }
        Potion->SetGameItemAmount(1);
        if (!Test.TestTrue(TEXT("DLC28.Gameplay.BasePotionAdd"), Inventory->AddItemInstance(Potion))) { return false; }
        FHorizonInventoryConsumableOperationRequest Use;
        Use.OperationId = FGuid::NewGuid();
        Use.SourceItem = Potion;
        Use.ItemTarget.SetObject(Target);
        Use.ItemTarget.SetInterface(Target);
        Use.Quantity = 1;
        const auto Used = Inventory->ExecuteConsumableItemOperation(Use);
        Passed &= Test.TestEqual(TEXT("DLC28.Gameplay.BasePotionUseCommits"),
            Used.Outcome, EHorizonGameItemActionOutcome::Committed);
        Passed &= Test.TestEqual(TEXT("DLC28.Gameplay.BasePotionHeals"), Attributes->GetHealth(), 50.0f);
        Passed &= Test.TestTrue(TEXT("DLC28.Gameplay.BasePotionConsumedOnce"),
            Used.ActiveEffectHandle.ExecutionRecord.bConsumed && !Inventory->ContainItemInstance(Potion));

        auto Unequip = EquipmentRequest(EHorizonInventoryOperationType::Unequip,
            EHorizonEquipmentOperationKind::Unequip);
        const auto Released = Inventory->ExecuteInventoryOperation(Unequip);
        Passed &= Test.TestTrue(TEXT("DLC28.Gameplay.PublicUnequip"), Released.IsCommitted()
            && Released.EquipmentResult.IsCommitted() && !Equipment->HasEquipItem(Weapon)
            && Equipment->GetNumEquipItemHandles() == 0);
        Passed &= Test.TestNull(TEXT("DLC28.Gameplay.NoAttachedActorAfterRelease"),
            UHorizonGameItemLibrary::FindAttachedGameItemFromActor(Target, Weapon));
        Passed &= VerifyRetired(Test, Outputs);
        FHorizonInventoryOperationRequest Remove;
        Remove.OperationId = FGuid::NewGuid();
        Remove.Operation = EHorizonInventoryOperationType::Remove;
        Remove.SourceItem = Weapon;
        Remove.Amount = 1;
        const auto Removed = Inventory->ExecuteInventoryOperation(Remove);
        Passed &= Test.TestTrue(TEXT("DLC28.Gameplay.PublicWeaponRemoval"), Removed.IsCommitted()
            && !Inventory->ContainItemInstance(Weapon) && Inventory->GetItemAmountByDefinition(DLC) == 0);
        return Passed;
    }

    ~FGameplayFixture()
    {
        if (!World) { return; }
        World->EndPlay(EEndPlayReason::Quit);
        if (GEngine) { GEngine->DestroyWorldContext(World); }
        World->DestroyWorld(false);
    }

    UWorld* World = nullptr;
    AHorizonRPGDemoCharacter* Target = nullptr;
    UHorizonAbilitySystemComponent* AbilitySystem = nullptr;
    UHorizonRPGDemoAttributeSet* Attributes = nullptr;
    UHorizonInventoryGridBasedManagerComponent* Inventory = nullptr;
    UHorizonEquipItemManagerComponent* Equipment = nullptr;
    UHorizonInventoryGridBasedItemInstance* Weapon = nullptr;
    TWeakObjectPtr<AHorizonGameItem> SpawnedActor;

private:
    bool VerifyRetired(FAutomationTestBase& Test, const FHorizonGameItemActiveEffectHandle& Outputs) const
    {
        bool Passed = true;
        for (const auto& Grant : Outputs.ActiveGameplayAbilityGrants)
        {
            FGameplayAbilitySpecHandle Spec;
            Passed &= Test.TestFalse(TEXT("DLC28.Gameplay.OutputGrantRetired"),
                AbilitySystem->ResolveAbilityGrantSpecHandle(Grant.LeaseHandle, Spec));
        }
        for (const auto& Effect : Outputs.ActiveGameplayEffectHandles)
        {
            Passed &= Test.TestNull(TEXT("DLC28.Gameplay.OutputEffectRetired"),
                AbilitySystem->GetActiveGameplayEffect(Effect));
        }
        return Passed;
    }

    FHorizonInventoryOperationRequest EquipmentRequest(EHorizonInventoryOperationType Operation,
        EHorizonEquipmentOperationKind Kind) const
    {
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.Operation = Operation;
        Request.SourceItem = Weapon;
        Request.Amount = 1;
        Request.EquipmentRequest.OperationId = Request.OperationId;
        Request.EquipmentRequest.Kind = Kind;
        Request.EquipmentRequest.EquipmentManager = Equipment;
        Request.EquipmentRequest.Item = Weapon;
        Request.EquipmentRequest.TargetState = EHorizonEquipItemState::Active;
        return Request;
    }
};

UHorizonInventoryGridBasedItemInstance* SeedItem(FGameplayFixture& Fixture,
    const FHorizonGameItemDefinition& Definition, int32 Amount)
{
    auto* Item = Cast<UHorizonInventoryGridBasedItemInstance>(Fixture.Inventory->CreateInventoryItemInstance(
        UHorizonInventoryGridBasedItemInstance::StaticClass(), Definition, false));
    if (!Item) { return nullptr; }
    Item->SetGameItemAmount(Amount);
    return Fixture.Inventory->AddItemInstance(Item) ? Item : nullptr;
}

bool RemoveItem(FGameplayFixture& Fixture, UHorizonInventoryItemInstance& Item)
{
    FHorizonInventoryOperationRequest Request;
    Request.OperationId = FGuid::NewGuid();
    Request.Operation = EHorizonInventoryOperationType::Remove;
    Request.SourceItem = &Item;
    Request.Amount = Item.GetGameItemAmount();
    return Fixture.Inventory->ExecuteInventoryOperation(Request).IsCommitted();
}

FHorizonEquipmentOperationRequest MakeEquipmentRequest(FGameplayFixture& Fixture,
    UHorizonInventoryItemInstance& Item, EHorizonEquipmentOperationKind Kind)
{
    FHorizonEquipmentOperationRequest Request;
    Request.OperationId = FGuid::NewGuid();
    Request.Kind = Kind;
    Request.EquipmentManager = Fixture.Equipment;
    Request.Item = &Item;
    Request.TargetState = EHorizonEquipItemState::Active;
    return Request;
}

bool ExecuteContainedEquipment(FGameplayFixture& Fixture, UHorizonInventoryItemInstance& Item,
    EHorizonEquipmentOperationKind Kind)
{
    FHorizonInventoryOperationRequest Request;
    Request.OperationId = FGuid::NewGuid();
    Request.Operation = Kind == EHorizonEquipmentOperationKind::Equip
        ? EHorizonInventoryOperationType::Equip : EHorizonInventoryOperationType::Unequip;
    Request.SourceItem = &Item;
    Request.EquipmentRequest = MakeEquipmentRequest(Fixture, Item, Kind);
    Request.EquipmentRequest.OperationId = Request.OperationId;
    const auto Result = Fixture.Inventory->ExecuteInventoryOperation(Request);
    return Result.IsCommitted() && Result.EquipmentResult.IsCommitted();
}

struct FASCState
{
    struct FAttributeValue { FGameplayAttribute Attribute; float Base; float Current; };
    struct FAbilityValue
    {
        FGameplayAbilitySpecHandle Handle;
        UGameplayAbility* Ability;
        int32 Level;
        UObject* Source;
        uint8 ActiveCount;
        TSubclassOf<UHorizonAbility> LeaseClass;
        int32 LeaseCount;
    };

    explicit FASCState(UHorizonAbilitySystemComponent& ASC)
    {
        TArray<FGameplayAttribute> Attributes;
        ASC.GetAllAttributes(Attributes);
        for (const auto& Attribute : Attributes)
        {
            Values.Add({Attribute, ASC.GetNumericAttributeBase(Attribute), ASC.GetNumericAttribute(Attribute)});
        }
        for (const auto& Spec : ASC.GetActivatableAbilities())
        {
            const auto* Ability = Cast<UHorizonAbility>(Spec.Ability.Get());
            const TSubclassOf<UHorizonAbility> LeaseClass = Ability ? Ability->GetClass() : nullptr;
            Specs.Add({Spec.Handle, Spec.Ability.Get(), Spec.Level, Spec.SourceObject.Get(), Spec.ActiveCount,
                LeaseClass, LeaseClass ? ASC.GetAbilityGrantLeaseCount(LeaseClass) : INDEX_NONE});
        }
        PendingReleases = ASC.GetPendingAbilityGrantReleaseCount();
        Effects = ASC.GetActiveEffects(FGameplayEffectQuery());
        ASC.GetOwnedGameplayTags(Tags);
    }

    bool Matches(UHorizonAbilitySystemComponent& ASC) const
    {
        TArray<FGameplayAttribute> Attributes;
        ASC.GetAllAttributes(Attributes);
        if (Attributes.Num() != Values.Num() || ASC.GetActivatableAbilities().Num() != Specs.Num()
            || ASC.GetActiveEffects(FGameplayEffectQuery()) != Effects || ASC.GetOwnedGameplayTags() != Tags
            || ASC.GetPendingAbilityGrantReleaseCount() != PendingReleases)
        { return false; }
        for (const auto& Value : Values)
        {
            if (ASC.GetNumericAttributeBase(Value.Attribute) != Value.Base
                || ASC.GetNumericAttribute(Value.Attribute) != Value.Current) { return false; }
        }
        for (const auto& Value : Specs)
        {
            const auto* Spec = ASC.FindAbilitySpecFromHandle(Value.Handle);
            if (!Spec || Spec->PendingRemove || Spec->Ability.Get() != Value.Ability || Spec->Level != Value.Level
                || Spec->SourceObject.Get() != Value.Source || Spec->ActiveCount != Value.ActiveCount
                || (Value.LeaseClass && ASC.GetAbilityGrantLeaseCount(Value.LeaseClass) != Value.LeaseCount))
            { return false; }
        }
        return true;
    }

    TArray<FAttributeValue> Values;
    TArray<FAbilityValue> Specs;
    TArray<FActiveGameplayEffectHandle> Effects;
    FGameplayTagContainer Tags;
    int32 PendingReleases = 0;
};

bool ProbeFactoryConstruction(FAutomationTestBase& Test, FGameplayFixture& Fixture,
    const FHorizonGameItemDefinition& Definition, const TSharedPtr<FControlledProviderState>& State)
{
    auto* Positive = SeedItem(Fixture, Definition, 1);
    if (!Test.TestTrue(TEXT("DLC28.ControlledFactory.PositivePublicControl"),
        Positive && RemoveItem(Fixture, *Positive)))
    { return false; }
    int32 PublishedCreations = 0;
    const auto CreatedEvent = Fixture.Inventory->OnItemInstanceCreatedEventNative.AddLambda(
        [&PublishedCreations](UHorizonInventoryItemInstance*, bool) { ++PublishedCreations; });
    int32 CallbackCalls = 0;
    bool bCallbackGameThread = false;
    UHorizonInventoryItemInstance* Result = nullptr;
    const auto Before = FHorizonGameItemInventoryDefinitionResolver::GetDefinitionView(Definition);
    {
        FFactoryEpochListener Listener(*Fixture.Inventory, State);
        Result = Fixture.Inventory->CreateInventoryItemInstance(
            UHorizonInventoryGridBasedItemInstance::StaticClass(), Definition, false);
        CallbackCalls = Listener.Calls;
        bCallbackGameThread = Listener.bGameThread;
    }
    Fixture.Inventory->OnItemInstanceCreatedEventNative.Remove(CreatedEvent);
    TArray<UHorizonInventoryItemInstance*> Published;
    Fixture.Inventory->GetItemInstances(Published);
    bool Passed = Test.TestTrue(TEXT("DLC28.ControlledFactory.RealAllocationCallbackHit"),
        CallbackCalls == 1 && bCallbackGameThread);
    Passed &= Test.TestNull(TEXT("DLC28.ControlledFactory.NoReturnedInstanceAfterEpochChange"), Result);
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledFactory.NoPublishedInstance"),
        Published.IsEmpty() && PublishedCreations == 0);
    Passed &= Test.TestFalse(TEXT("DLC28.ControlledFactory.CapturedProviderWasRevoked"),
        FHorizonGameItemInventoryDefinitionResolver::IsCurrent(Before));
    return Passed;
}

bool ProbeUseBeforeConsumption(FAutomationTestBase& Test, FGameplayFixture& Fixture,
    const FHorizonGameItemDefinition& Definition, const TSharedPtr<FControlledProviderState>& State)
{
    auto* Potion = SeedItem(Fixture, Definition, 3);
    if (!Test.TestNotNull(TEXT("DLC28.ControlledUse.RealPotionSource"), Potion)) { return false; }
    FHorizonInventoryConsumableOperationRequest Request;
    Request.OperationId = FGuid::NewGuid();
    Request.SourceItem = Potion;
    Request.ItemTarget.SetObject(Fixture.Target);
    Request.ItemTarget.SetInterface(Fixture.Target);
    Request.Quantity = 1;
    const auto Positive = Fixture.Inventory->ExecuteConsumableItemOperation(Request);
    if (!Test.TestTrue(TEXT("DLC28.ControlledUse.PositivePublicControl"),
        Positive.Outcome == EHorizonGameItemActionOutcome::Committed && Potion->GetGameItemAmount() == 2
        && Fixture.Attributes->GetHealth() == 50.0f)) { return false; }
    Fixture.AbilitySystem->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetHealthAttribute(), 40.0f);
    const auto View = FHorizonGameItemInventoryDefinitionResolver::GetDefinitionView(Definition);
    if (!Test.TestTrue(TEXT("DLC28.ControlledUse.CurrentAuthoredSequence"),
        View.Row && !View.Row->ActionSequence.IsEmpty()
        && FHorizonGameItemInventoryDefinitionResolver::IsCurrent(View))) { return false; }
    FHorizonGameItemActionContext Context;
    Context.OperationId = FGuid::NewGuid();
    Context.SourceObject = Potion;
    Context.ItemDefinition = Definition;
    Context.ItemOwner.SetObject(Fixture.Target);
    Context.ItemOwner.SetInterface(Fixture.Target);
    Context.ItemTarget = Context.ItemOwner;
    TArray<EHorizonGameItemActionPolicy> Policies;
    bool bIrreversible = false;
    // Query each real authored action's public planner before the owner prepares its quantity reservation.
    for (const auto& Step : View.Row->ActionSequence)
    {
        const auto* Action = Step.ActionType.GetDefaultObject();
        FHorizonGameItemActionPlan Plan;
        FString Reason;
        if (!Test.TestTrue(TEXT("DLC28.ControlledUse.AuthoredActionPlan"), Action
            && Action->ValidateAction(Context, Step.Parameters, Plan, Reason))) { return false; }
        Policies.Add(Plan.Policy);
        bIrreversible |= Plan.Policy == EHorizonGameItemActionPolicy::Irreversible;
    }
    const FItemState Before(*Potion);
    const auto BeforeWeight = Fixture.Inventory->QueryInventoryWeight();
    const int32 EffectCount = Fixture.AbilitySystem->GetActiveEffects(FGameplayEffectQuery()).Num();
    const int32 AbilityCount = Fixture.AbilitySystem->GetActivatableAbilities().Num();
    int32 CallbackHits = 0;
    int32 QuantityAtCallback = INDEX_NONE;
    float HealthAtCallback = -1.0f;
    int32 AmountEvents = 0;
    int32 RemoveEvents = 0;
    int32 SuccessEvents = 0;
    const auto AmountEvent = Potion->OnGameItemAmountChangedEventNative.AddLambda(
        [&AmountEvents](int32, int32) { ++AmountEvents; });
    const auto RemoveEvent = Fixture.Inventory->OnRemoveItemEventNative.AddLambda(
        [&RemoveEvents](const UHorizonInventoryItemInstance*, int32) { ++RemoveEvents; });
    const auto UseEvent = Fixture.Inventory->OnUseItemEventNative.AddLambda(
        [&SuccessEvents](bool Success, int32, const FHorizonGameItemDefinition&) { SuccessEvents += Success; });
    const auto HealthEvent = Fixture.AbilitySystem->GetGameplayAttributeValueChangeDelegate(
        UHorizonRPGDemoAttributeSet::GetHealthAttribute()).AddLambda(
        [&](const FOnAttributeChangeData& Data)
        {
            if (Data.NewValue > Data.OldValue && CallbackHits == 0)
            {
                ++CallbackHits;
                QuantityAtCallback = Potion->GetGameItemAmount();
                HealthAtCallback = Data.NewValue;
                ++State->Epoch;
            }
        });
    Request.OperationId = Context.OperationId;
    const auto Result = Fixture.Inventory->ExecuteConsumableItemOperation(Request);
    Fixture.AbilitySystem->GetGameplayAttributeValueChangeDelegate(
        UHorizonRPGDemoAttributeSet::GetHealthAttribute()).Remove(HealthEvent);
    Potion->OnGameItemAmountChangedEventNative.Remove(AmountEvent);
    Fixture.Inventory->OnRemoveItemEventNative.Remove(RemoveEvent);
    Fixture.Inventory->OnUseItemEventNative.Remove(UseEvent);
    const auto& Record = Result.ActiveEffectHandle.ExecutionRecord;
    const auto AfterWeight = Fixture.Inventory->QueryInventoryWeight();
    bool Passed = Test.TestTrue(TEXT("DLC28.ControlledUse.RealHealingCallbackHitBeforeConsumption"),
        CallbackHits == 1 && QuantityAtCallback == Before.Data.Amount && HealthAtCallback == 50.0f);
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledUse.QuantityIdentityCustodyPlacementUnchanged"),
        Before.Matches(*Potion) && Fixture.Inventory->ContainItemInstance(Potion));
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledUse.SourceMassUnchanged"),
        AfterWeight.Status == BeforeWeight.Status && AfterWeight.CurrentWeightUnits == BeforeWeight.CurrentWeightUnits
        && AfterWeight.bHasLimit == BeforeWeight.bHasLimit
        && AfterWeight.MaxWeightUnits == BeforeWeight.MaxWeightUnits);
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledUse.NoConsumptionOrSuccessPublication"),
        Record.bStarted && !Record.bConsumed && !Record.bCompleted
        && AmountEvents == 0 && RemoveEvents == 0 && SuccessEvents == 0);
    Passed &= Test.TestEqual(TEXT("DLC28.ControlledUse.ExecutedPlanCount"), Record.ActionSteps.Num(), Policies.Num());
    for (int32 Index = 0; Index < FMath::Min(Record.ActionSteps.Num(), Policies.Num()); ++Index)
    {
        Passed &= Test.TestEqual(TEXT("DLC28.ControlledUse.ExecutedPolicyMatchesPreflight"),
            Record.ActionSteps[Index].Plan.Policy, Policies[Index]);
    }
    if (bIrreversible)
    {
        Passed &= Test.TestEqual(TEXT("DLC28.ControlledUse.IrreversibleHealRequiresRecovery"),
            Result.Outcome, EHorizonGameItemActionOutcome::ExecutionFailedRecoveryRequired);
        Passed &= Test.TestTrue(TEXT("DLC28.ControlledUse.RecoveryTruthfullyPreservesActualHeal"),
            Record.bMayHaveIrreversibleOutputs && Record.bRecoveryRequired && !Record.bCompensationVerified
            && !Record.bOwnedOutputsRestored && Fixture.Attributes->GetHealth() == 50.0f);
        Test.AddInfo(TEXT("DLC28.ControlledUse recovery reservation retained; isolated world cleanup owns teardown"));
    }
    else
    {
        Passed &= Test.TestEqual(TEXT("DLC28.ControlledUse.ReversibleHealCompensated"),
            Result.Outcome, EHorizonGameItemActionOutcome::ExecutionFailedCompensated);
        Passed &= Test.TestTrue(TEXT("DLC28.ControlledUse.CompensationRestoresHealth"),
            Record.bCompensationVerified && !Record.bRecoveryRequired && Fixture.Attributes->GetHealth() == 40.0f);
        Passed &= Test.TestTrue(TEXT("DLC28.ControlledUse.PublicSourceCleanup"), RemoveItem(Fixture, *Potion));
    }
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledUse.NoResidualLiveGASOutputs"),
        Fixture.AbilitySystem->GetActiveEffects(FGameplayEffectQuery()).Num() == EffectCount
        && Fixture.AbilitySystem->GetActivatableAbilities().Num() == AbilityCount);
    Passed &= Test.TestFalse(TEXT("DLC28.ControlledUse.OriginalViewRevoked"),
        FHorizonGameItemInventoryDefinitionResolver::IsCurrent(View));
    return Passed;
}

bool ProbeEquipmentPublication(FAutomationTestBase& Test, FGameplayFixture& Fixture,
    const FHorizonGameItemDefinition& Definition, const TSharedPtr<FControlledProviderState>& State)
{
    const auto Canonical = FHorizonGameItemInventoryDefinitionResolver::GetDefinitionView(Definition);
    if (!Test.TestTrue(TEXT("DLC28.ControlledEquip.ShippedBaseWeaponProvider"),
        Definition.RegistryId.ItemName == FName(TEXT("Blade_BlackKnight"))
        && Canonical.Availability == EHorizonGameItemDefinitionAvailability::Available && Canonical.Row
        && FHorizonGameItemInventoryDefinitionResolver::IsCurrent(Canonical)
        && Canonical.Provenance.TablePath == TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/DataTable/")
            TEXT("DT_EquipItem_Weapon_Melee.DT_EquipItem_Weapon_Melee"))) { return false; }
    Test.AddInfo(FString::Printf(TEXT("DLC28.ControlledEquip.BaseProvider registry=%s source=%s table=%s row=%s ")
        TEXT("tag=%s actions=%d; original DLC weapon has no authored GAS sequence"),
        *Definition.RegistryId.ToString(), *Canonical.Provenance.RegistrySourceTablePath,
        *Canonical.Provenance.TablePath, *Canonical.Provenance.RowName.ToString(),
        *Canonical.Row->UsageTypeTag.ToString(), Canonical.Row->ActionSequence.Num()));
    const FASCState InitialASC(*Fixture.AbilitySystem);
    auto* OldItem = SeedItem(Fixture, Definition, 1);
    auto* Incoming = SeedItem(Fixture, Definition, 1);
    if (!Test.TestTrue(TEXT("DLC28.ControlledEquip.RealReplacementSources"), OldItem && Incoming)) { return false; }
    FHorizonGameItemActionContext OldContext;
    OldContext.OperationId = FGuid::NewGuid();
    OldContext.SourceObject = OldItem;
    OldContext.ItemDefinition = Definition;
    OldContext.ItemOwner.SetObject(Fixture.Target);
    OldContext.ItemOwner.SetInterface(Fixture.Target);
    OldContext.ItemTarget = OldContext.ItemOwner;
    FHorizonGameItemActiveEffectHandle OldPlan;
    if (!Test.TestTrue(TEXT("DLC28.ControlledEquip.RealNonemptyBasePlan"),
        UHorizonGameItemLibrary::PlanItemActionSequence(OldContext, OldPlan)
            == EHorizonGameItemActionOutcome::Planned && !OldPlan.ExecutionRecord.ActionSteps.IsEmpty()
        && OldPlan.ExecutionRecord.ActionSteps.Num() == Canonical.Row->ActionSequence.Num())) { return false; }
    for (int32 Index = 0; Index < OldPlan.ExecutionRecord.ActionSteps.Num(); ++Index)
    {
        const auto& Planned = OldPlan.ExecutionRecord.ActionSteps[Index];
        const auto& Authored = Canonical.Row->ActionSequence[Index];
        Test.AddInfo(FString::Printf(TEXT("DLC28.ControlledEquip.BasePlan index=%d class=%s parameters=%s policy=%d"),
            Index, *GetPathNameSafe(Authored.ActionType.Get()), *GetPathNameSafe(Authored.Parameters.GetScriptStruct()),
            static_cast<int32>(Planned.Plan.Policy)));
        if (!Test.TestEqual(TEXT("DLC28.ControlledEquip.BasePlanIsReversible"),
            Planned.Plan.Policy, EHorizonGameItemActionPolicy::Reversible)) { return false; }
    }
    if (!Test.TestTrue(TEXT("DLC28.ControlledEquip.PositiveBaseEquip"),
        ExecuteContainedEquipment(Fixture, *OldItem, EHorizonEquipmentOperationKind::Equip))) { return false; }
    const FGameplayTag Usage = Fixture.Equipment->GetEquipItemUsageTypeTag(OldItem);
    const auto* OldHandle = Fixture.Equipment->GetEquipItemHandleByTag(Usage);
    if (!Test.TestNotNull(TEXT("DLC28.ControlledEquip.PositiveOldLoadout"), OldHandle)) { return false; }
    const int32 OriginalReplicationID = OldHandle->ReplicationID;
    const int32 OriginalReplicationKey = OldHandle->ReplicationKey;
    const int32 OriginalArrayReplicationKey = OldHandle->MostRecentArrayReplicationKey;
    FHorizonEquipItemHandle OldHandleValue = *OldHandle;
    // FastArray item copies reset replication fields; preserve the exact live baseline for full comparisons.
    OldHandleValue.ReplicationID = OriginalReplicationID;
    OldHandleValue.ReplicationKey = OriginalReplicationKey;
    OldHandleValue.MostRecentArrayReplicationKey = OriginalArrayReplicationKey;
    if (!Test.TestTrue(TEXT("DLC28.ControlledEquip.OldHandleSnapshotMatchesLiveBaseline"),
        FHorizonEquipItemHandle::StaticStruct()->CompareScriptStruct(&OldHandleValue, OldHandle, 0))) { return false; }
    if (!Test.TestTrue(TEXT("DLC28.ControlledEquip.OldLoadoutHasRealOwnedOutputs"),
        !OldHandleValue.ActiveEffectHandle.ActiveGameplayAbilityGrants.IsEmpty()
        || !OldHandleValue.ActiveEffectHandle.ActiveGameplayEffectHandles.IsEmpty())) { return false; }
    const FItemState BeforeOld(*OldItem);
    const FItemState BeforeIncoming(*Incoming);
    const FASCState BeforeASC(*Fixture.AbilitySystem);
    AHorizonGameItem* OldActor = UHorizonGameItemLibrary::FindAttachedGameItemFromActor(Fixture.Target, OldItem);
    if (!Test.TestTrue(TEXT("DLC28.ControlledEquip.OldActorBoundToOldSource"),
        IsValid(OldActor) && OldActor->GetGameItemInstance() == OldItem)) { return false; }
    TArray<FGameplayAbilitySpecHandle> OriginalLeaseSpecs;
    for (const auto& Grant : OldHandleValue.ActiveEffectHandle.ActiveGameplayAbilityGrants)
    {
        FGameplayAbilitySpecHandle Spec;
        if (!Test.TestTrue(TEXT("DLC28.ControlledEquip.InitialOldGrantLeaseResolves"),
            Fixture.AbilitySystem->ResolveAbilityGrantSpecHandle(Grant.LeaseHandle, Spec))) { return false; }
        OriginalLeaseSpecs.Add(Spec);
    }
    const auto OldLeasesCurrent = [&]()
    {
        for (int32 Index = 0; Index < OriginalLeaseSpecs.Num(); ++Index)
        {
            FGameplayAbilitySpecHandle Spec;
            const auto& Grant = OldHandleValue.ActiveEffectHandle.ActiveGameplayAbilityGrants[Index];
            if (!Fixture.AbilitySystem->ResolveAbilityGrantSpecHandle(Grant.LeaseHandle, Spec)
                || Spec != OriginalLeaseSpecs[Index]) { return false; }
            const auto* Live = Fixture.AbilitySystem->FindAbilitySpecFromHandle(Spec);
            if (!Live || Live->PendingRemove) { return false; }
        }
        return true;
    };
    int32 EquipmentCommits = 0;
    int32 EquipSuccesses = 0;
    const auto CommitEvent = Fixture.Equipment->OnEquipmentOperationCommittedEventNative.AddLambda(
        [&EquipmentCommits](const FHorizonEquipmentOperationResult&) { ++EquipmentCommits; });
    const auto EquipEvent = Fixture.Equipment->OnEquipItemSuccessEventNative.AddLambda(
        [&EquipSuccesses](FGameplayTag, UHorizonGameItemInstance*, AHorizonGameItem*) { ++EquipSuccesses; });
    ON_SCOPE_EXIT
    {
        Fixture.Equipment->OnEquipmentOperationCommittedEventNative.Remove(CommitEvent);
        Fixture.Equipment->OnEquipItemSuccessEventNative.Remove(EquipEvent);
    };
    const auto LogOldLoadout = [&](const TCHAR* Phase, const FHorizonEquipItemHandle* Current)
    {
        const auto* Actor = UHorizonGameItemLibrary::FindAttachedGameItemFromActor(Fixture.Target, OldItem);
        Test.AddInfo(FString::Printf(TEXT("DLC28.ControlledEquip.Preservation phase=%s retained=%d fullHandle=%d ")
            TEXT("replication=(%d,%d,%d) original=(%d,%d,%d) handles=%d actor=%s originalActor=%s bound=%d ")
            TEXT("oldSource=%d incomingSource=%d asc=%d leases=%d commits=%d successes=%d incomingEquipped=%d"),
            Phase, Current != nullptr,
            Current && FHorizonEquipItemHandle::StaticStruct()->CompareScriptStruct(&OldHandleValue, Current, 0),
            Current ? Current->ReplicationID : INDEX_NONE, Current ? Current->ReplicationKey : INDEX_NONE,
            Current ? Current->MostRecentArrayReplicationKey : INDEX_NONE,
            OriginalReplicationID, OriginalReplicationKey, OriginalArrayReplicationKey,
            Fixture.Equipment->GetNumEquipItemHandles(), *GetPathNameSafe(Actor), *GetPathNameSafe(OldActor),
            IsValid(Actor) && Actor->GetGameItemInstance() == OldItem,
            BeforeOld.Matches(*OldItem), BeforeIncoming.Matches(*Incoming), BeforeASC.Matches(*Fixture.AbilitySystem),
            OldLeasesCurrent(), EquipmentCommits, EquipSuccesses, Fixture.Equipment->HasEquipItem(Incoming)));
    };

    // A known withdrawal at the pre-action owner callback must leave the whole old loadout untouched.
    int32 EarlyCallbacks = 0;
    int32 EarlyFlips = 0;
    bool bEarlyCommitCalled = false;
    auto Request = MakeEquipmentRequest(Fixture, *Incoming, EHorizonEquipmentOperationKind::Equip);
    const auto Early = Fixture.Equipment->ExecuteEquipmentOperationFromOwner(Request,
        [&](bool bAfterActions)
        {
            ++EarlyCallbacks;
            if (!bAfterActions && EarlyFlips == 0) { ++EarlyFlips; ++State->Epoch; }
            return BeforeOld.Matches(*OldItem) && BeforeIncoming.Matches(*Incoming);
        },
        [&]() { bEarlyCommitCalled = true; return true; });
    bool Passed = Test.TestTrue(TEXT("DLC28.ControlledEquip.RealPreActionOwnerCallbackHit"),
        EarlyCallbacks >= 1 && EarlyFlips == 1 && !bEarlyCommitCalled);
    Passed &= Test.TestEqual(TEXT("DLC28.ControlledEquip.KnownWithdrawalRejectedBeforeActions"),
        Early.Status, EHorizonEquipmentOperationStatus::Rejected);
    Passed &= Test.TestFalse(TEXT("DLC28.ControlledEquip.NoStartedActionOnEarlyWithdrawal"),
        Early.ExecutionRecord.bStarted);
    const auto* Retained = Fixture.Equipment->GetEquipItemHandleByTag(Usage);
    LogOldLoadout(TEXT("AfterEarly"), Retained);
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.OldHandleActorAndSourcePreserved"), Retained
        && FHorizonEquipItemHandle::StaticStruct()->CompareScriptStruct(&OldHandleValue, Retained, 0)
        && Retained->ReplicationID == OriginalReplicationID && Retained->ReplicationKey == OriginalReplicationKey
        && Retained->MostRecentArrayReplicationKey == OriginalArrayReplicationKey
        && Fixture.Equipment->GetNumEquipItemHandles() == 1
        && UHorizonGameItemLibrary::FindAttachedGameItemFromActor(Fixture.Target, OldItem) == OldActor
        && BeforeOld.Matches(*OldItem) && BeforeIncoming.Matches(*Incoming));
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.OldCapabilitiesAndAttributesPreserved"),
        BeforeASC.Matches(*Fixture.AbilitySystem));
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.OldGrantLeasesRetainExactLiveSpecs"), OldLeasesCurrent());
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.NoEarlyPublication"),
        EquipmentCommits == 0 && EquipSuccesses == 0 && !Fixture.Equipment->HasEquipItem(Incoming));

    // A real incoming GAS callback revokes the view after effects start but before old outputs may retire.
    int32 AppliedCallbacks = 0;
    int32 EffectEpochFlips = 0;
    int32 QuantityAtEffect = INDEX_NONE;
    bool bStagedOwnerCommitCalled = false;
    const auto AppliedEvent = Fixture.AbilitySystem->OnGameplayEffectAppliedDelegateToSelf.AddLambda(
        [&](UAbilitySystemComponent*, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle)
        {
            if (Spec.GetContext().GetSourceObject() == Incoming)
            {
                ++AppliedCallbacks;
                if (EffectEpochFlips == 0)
                {
                    ++EffectEpochFlips;
                    QuantityAtEffect = Incoming->GetGameItemAmount();
                    ++State->Epoch;
                }
            }
        });
    Request = MakeEquipmentRequest(Fixture, *Incoming, EHorizonEquipmentOperationKind::Equip);
    const auto DuringEffects = Fixture.Equipment->ExecuteEquipmentOperationFromOwner(Request,
        [&](bool) { return BeforeOld.Matches(*OldItem) && BeforeIncoming.Matches(*Incoming); },
        [&]() { bStagedOwnerCommitCalled = true; return true; });
    Fixture.AbilitySystem->OnGameplayEffectAppliedDelegateToSelf.Remove(AppliedEvent);
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.RealIncomingEffectCallbackHit"),
        AppliedCallbacks >= 1 && EffectEpochFlips == 1 && QuantityAtEffect == 1
        && DuringEffects.ExecutionRecord.bStarted && !bStagedOwnerCommitCalled);
    Passed &= Test.TestEqual(TEXT("DLC28.ControlledEquip.StagedWithdrawalCompensatedBeforeOldRetirement"),
        DuringEffects.Status, EHorizonEquipmentOperationStatus::ExecutionFailedCompensated);
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.StagedCompensationVerified"),
        DuringEffects.ExecutionRecord.bCompensationVerified && DuringEffects.ExecutionRecord.bOwnedOutputsRestored
        && !DuringEffects.ExecutionRecord.bRecoveryRequired && !DuringEffects.ExecutionRecord.bCompleted);
    Retained = Fixture.Equipment->GetEquipItemHandleByTag(Usage);
    LogOldLoadout(TEXT("AfterStaged"), Retained);
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.KnownWithdrawalPreservesOldLoadoutAndOutputs"), Retained
        && FHorizonEquipItemHandle::StaticStruct()->CompareScriptStruct(&OldHandleValue, Retained, 0)
        && Retained->ReplicationID == OriginalReplicationID && Retained->ReplicationKey == OriginalReplicationKey
        && Retained->MostRecentArrayReplicationKey == OriginalArrayReplicationKey
        && Fixture.Equipment->GetNumEquipItemHandles() == 1 && BeforeASC.Matches(*Fixture.AbilitySystem)
        && UHorizonGameItemLibrary::FindAttachedGameItemFromActor(Fixture.Target, OldItem) == OldActor
        && BeforeOld.Matches(*OldItem) && BeforeIncoming.Matches(*Incoming) && OldLeasesCurrent()
        && EquipmentCommits == 0 && EquipSuccesses == 0 && !Fixture.Equipment->HasEquipItem(Incoming));

    // Cleanup uses the fresh available query epoch, not the revoked pre-action view.
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.OldLoadoutPublicRelease"),
        ExecuteContainedEquipment(Fixture, *OldItem, EHorizonEquipmentOperationKind::Unequip)
        && RemoveItem(Fixture, *OldItem) && RemoveItem(Fixture, *Incoming));
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.EmptyBaselineRestoredBeforeLateProbe"),
        Fixture.Equipment->GetNumEquipItemHandles() == 0 && InitialASC.Matches(*Fixture.AbilitySystem));
    if (!Passed) { return false; }

    // With no old loadout, a genuinely late withdrawal must retire newly staged reversible outputs.
    auto* LateItem = SeedItem(Fixture, Definition, 1);
    if (!Test.TestNotNull(TEXT("DLC28.ControlledEquip.LateSource"), LateItem)) { return false; }
    const FItemState BeforeLate(*LateItem);
    const FASCState EmptyASC(*Fixture.AbilitySystem);
    Request = MakeEquipmentRequest(Fixture, *LateItem, EHorizonEquipmentOperationKind::Equip);
    const auto Preview = Fixture.Equipment->PreviewEquipmentOperation(Request);
    if (!Test.TestEqual(TEXT("DLC28.ControlledEquip.SupportedLatePlan"),
        Preview.Status, EHorizonEquipmentOperationStatus::Planned)) { return false; }
    FHorizonGameItemActionContext ActionContext;
    ActionContext.OperationId = Request.OperationId;
    ActionContext.SourceObject = LateItem;
    ActionContext.ItemDefinition = Definition;
    ActionContext.ItemOwner.SetObject(Fixture.Target);
    ActionContext.ItemOwner.SetInterface(Fixture.Target);
    ActionContext.ItemTarget = ActionContext.ItemOwner;
    FHorizonGameItemActiveEffectHandle ActionPlan;
    if (!Test.TestTrue(TEXT("DLC28.ControlledEquip.NonemptyActualActionPlan"),
        UHorizonGameItemLibrary::PlanItemActionSequence(ActionContext, ActionPlan)
            == EHorizonGameItemActionOutcome::Planned && !ActionPlan.ExecutionRecord.ActionSteps.IsEmpty()))
    { return false; }
    for (const auto& Step : ActionPlan.ExecutionRecord.ActionSteps)
    {
        if (!Test.TestEqual(TEXT("DLC28.ControlledEquip.LatePolicyIsReversible"),
            Step.Plan.Policy, EHorizonGameItemActionPolicy::Reversible)) { return false; }
    }
    EquipmentCommits = 0;
    EquipSuccesses = 0;
    int32 LateCommitCalls = 0;
    int32 AfterActionValidations = 0;
    const auto Late = Fixture.Equipment->ExecuteEquipmentOperationFromOwner(Request,
        [&](bool bAfterActions)
        {
            AfterActionValidations += bAfterActions;
            return BeforeLate.Matches(*LateItem);
        },
        [&]()
        {
            ++LateCommitCalls;
            ++State->Epoch;
            return BeforeLate.Matches(*LateItem);
        });
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.RealLateCommitCallbackHit"),
        LateCommitCalls == 1 && AfterActionValidations >= 1 && Late.ExecutionRecord.bStarted);
    Passed &= Test.TestEqual(TEXT("DLC28.ControlledEquip.LateExecutedActionCount"),
        Late.ExecutionRecord.ActionSteps.Num(), ActionPlan.ExecutionRecord.ActionSteps.Num());
    for (const auto& Step : Late.ExecutionRecord.ActionSteps)
    {
        Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.LateActuallyExecutedReversibleActions"),
            Step.bExecuted && Step.Plan.Policy == EHorizonGameItemActionPolicy::Reversible);
    }
    Passed &= Test.TestEqual(TEXT("DLC28.ControlledEquip.ReversibleLateWorkCompensated"),
        Late.Status, EHorizonEquipmentOperationStatus::ExecutionFailedCompensated);
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.CompensationRecordVerified"),
        Late.ExecutionRecord.bCompensationVerified && Late.ExecutionRecord.bOwnedOutputsRestored
        && !Late.ExecutionRecord.bRecoveryRequired && !Late.ExecutionRecord.bCompleted);
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.NoLatePublicationOrResidualOutputs"),
        EquipmentCommits == 0 && EquipSuccesses == 0 && Fixture.Equipment->GetNumEquipItemHandles() == 0
        && !Fixture.Equipment->HasEquipItem(LateItem) && BeforeLate.Matches(*LateItem)
        && EmptyASC.Matches(*Fixture.AbilitySystem));
    Passed &= Test.TestNull(TEXT("DLC28.ControlledEquip.NoPublishedLateActor"),
        UHorizonGameItemLibrary::FindAttachedGameItemFromActor(Fixture.Target, LateItem));
    Passed &= Test.TestTrue(TEXT("DLC28.ControlledEquip.LateSourcePublicRelease"), RemoveItem(Fixture, *LateItem));
    return Passed;
}

class FRun final : public IAutomationLatentCommand
{
public:
    explicit FRun(FAutomationTestBase& InTest, EControlledCase InCase = EControlledCase::None)
        : Test(InTest), ControlledCase(InCase)
    {
        Base.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("HealingPotion01")));
        DLC.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("DLC01_Weapon01")));
    }

    bool Update() override
    {
        if (bFinished) { return true; }
        if (!bStarted) { bStarted = true; return !Start(); }
        if (bWaitingForConsumers) { return UpdateConsumers(); }
        if (!Completion->bComplete)
        {
            if (FPlatformTime::Seconds() <= Deadline) { return false; }
            Test.AddError(FString::Printf(TEXT("DLC28.Lifecycle.Timeout phase=%s state=%s"),
                *PhaseName(), *UE::GameFeatures::ToString(Features->GetPluginState(PluginURL))));
            if (Phase == EPhase::CancelForRestore || Phase == EPhase::RestoreRegistered)
            {
                DisableControlledQueryAfterFailure(TEXT("Native restoration timed out"));
                return Finish();
            }
            Request(EPhase::CancelForRestore);
            return false;
        }

        const bool bCallbackValid = Test.TestTrue(TEXT("DLC28.Lifecycle.CallbackOnGameThread"),
            Completion->bGameThread && Completion->Calls == 1);
        Test.AddInfo(FString::Printf(TEXT("DLC28.Callback phase=%s success=%d calls=%d error=%s state=%s"),
            *PhaseName(), Completion->bSuccess, Completion->Calls, *Completion->Error,
            *UE::GameFeatures::ToString(Features->GetPluginState(PluginURL))));
        if (Phase == EPhase::CancelForRestore) { Request(EPhase::RestoreRegistered); return false; }
        if (!bCallbackValid || !Test.TestTrue(TEXT("DLC28.Lifecycle.NativeCallbackSucceeded"), Completion->bSuccess))
        {
            if (Phase == EPhase::RestoreRegistered)
            {
                DisableControlledQueryAfterFailure(TEXT("Native restoration callback failed"));
                return Finish();
            }
            Request(EPhase::RestoreRegistered);
            return false;
        }

        const EGameFeaturePluginState Expected = Phase == EPhase::Registered || Phase == EPhase::RestoreRegistered
            ? EGameFeaturePluginState::Registered : Phase == EPhase::Loaded
            ? EGameFeaturePluginState::Loaded : EGameFeaturePluginState::Active;
        const bool bStateValid = Test.TestTrue(TEXT("DLC28.Lifecycle.ExactActualState"),
            Features->GetPluginState(PluginURL) == Expected);
        const bool bObserved = Observe(Expected);
        if (Phase == EPhase::RestoreRegistered)
        {
            Test.AddInfo(ControlledCase == EControlledCase::None
                ? TEXT("DLC28.Scope original GameFeatures lifecycle and two-world public consumers; ")
                  TEXT("controlled stale-async, rendered input and DPI acceptance=false")
                : TEXT("DLC28.Scope isolated controlled provider epoch at a real public admission callout; ")
                  TEXT("original GFD/source ownership preserved, no rendered input or DPI acceptance"));
            if (!bStateValid || !bObserved)
            { DisableControlledQueryAfterFailure(TEXT("Registered state or base observation unverified")); }
            else { ControlledProvider.Reset(); }
            return Finish();
        }
        if (!bStateValid || !bObserved) { Request(EPhase::RestoreRegistered); return false; }
        switch (Phase)
        {
        case EPhase::Registered: Request(EPhase::FirstActive); break;
        case EPhase::FirstActive:
            if (ControlledCase == EControlledCase::None) { BeginConsumers(); }
            else { RunControlledAdmission(); }
            break;
        case EPhase::Loaded: Request(EPhase::Reactivated); break;
        case EPhase::Reactivated: BeginConsumers(); break;
        default: break;
        }
        return false;
    }

private:
    bool Start()
    {
        if (!Test.TestTrue(TEXT("DLC28.FixtureAdmission.GameThread"), IsInGameThread())
            || !Test.TestNotNull(TEXT("DLC28.FixtureAdmission.Engine"), GEngine)) { return false; }
        Features = GEngine->GetEngineSubsystem<UGameFeaturesSubsystem>();
        Registries = UDataRegistrySubsystem::Get();
        if (!Test.TestNotNull(TEXT("DLC28.FixtureAdmission.RealAvailabilityBridge"),
            GEngine->GetEngineSubsystem<UHorizonDemoDefinitionAvailabilitySubsystem>())) { return false; }
        if (!Test.TestTrue(TEXT("DLC28.FixtureAdmission.RealSubsystems"), Features && Registries)
            || !Test.TestTrue(TEXT("DLC28.FixtureAdmission.OriginalPluginURL"),
                Features->GetPluginURLByName(FStringView(PluginName), PluginURL)
                && !PluginURL.IsEmpty())) { return false; }
        Test.AddInfo(FString::Printf(TEXT("DLC28.Plugin name=%s url=%s initialState=%s"), PluginName,
            *PluginURL, *UE::GameFeatures::ToString(Features->GetPluginState(PluginURL))));
        // A dedicated fresh process must start from the shipped Registered state, without a level auto-activator.
        if (!Test.TestTrue(TEXT("DLC28.FixtureAdmission.InitialRegisteredInactive"),
            Features->GetPluginState(PluginURL) == EGameFeaturePluginState::Registered)) { return false; }
        const FHorizonGameItemTableRow* BaseRow = UHorizonGameItemLibrary::GetGameItemTableRow(Base);
        Registry = Registries->GetRegistryForType(Base.RegistryId.RegistryType);
        if (!Test.TestTrue(TEXT("DLC28.FixtureAdmission.BaseHealingPotionControl"), Registry && BaseRow)
            || !NoLiveDLCItems()) { return false; }
        BaseSnapshot = *BaseRow;
        if (!InspectAuthoredSource()) { return false; }
        Request(EPhase::Registered);
        return true;
    }

    bool InspectAuthoredSource()
    {
        const UGameFeatureData* Data = Features->GetGameFeatureDataForRegisteredPluginByURL(PluginURL);
        if (!Test.TestTrue(TEXT("DLC28.FixtureAdmission.OriginalGameFeatureData"),
            Data && Data->GetPathName() == FeaturePath)) { return false; }
        bool bLoadClient = false;
        bool bLoadServer = false;
        Features->GetPolicy<UGameFeaturesProjectPolicies>().GetGameFeatureLoadingMode(bLoadClient, bLoadServer);
        int32 Matches = 0;
        for (UGameFeatureAction* Action : Data->GetActions())
        {
            Test.AddInfo(FString::Printf(TEXT("DLC28.AuthoredAction path=%s class=%s"),
                *GetPathNameSafe(Action), *GetPathNameSafe(Action ? Action->GetClass() : nullptr)));
            auto* Source = Cast<UGameFeatureAction_DataRegistrySource>(Action);
            if (!Source) { continue; }
            const FArrayProperty* Entries = FindFProperty<FArrayProperty>(Source->GetClass(), TEXT("SourcesToAdd"));
            const FStructProperty* EntryType = Entries ? CastField<FStructProperty>(Entries->Inner) : nullptr;
            const FBoolProperty* Preload = FindFProperty<FBoolProperty>(Source->GetClass(), TEXT("bPreloadInEditor"));
            if (!Test.TestTrue(TEXT("DLC28.FixtureAdmission.ReflectedSourceSchema"), Entries && EntryType
                && EntryType->Struct->GetPathName() == TEXT("/Script/GameFeatures.DataRegistrySourceToAdd")
                && EntryType->Struct->GetStructureSize() == sizeof(FDataRegistrySourceToAdd)
                && Preload)) { return false; }
            FScriptArrayHelper Array(Entries, Entries->ContainerPtrToValuePtr<void>(Source));
            Test.AddInfo(FString::Printf(TEXT("DLC28.AuthoredSource action=%s count=%d preload=%d ")
                TEXT("effectivePreload=%d loadClient=%d loadServer=%d"),
                *Source->GetPathName(), Array.Num(), Preload->GetPropertyValue_InContainer(Source),
                Source->ShouldPreloadAtRegistration(), bLoadClient, bLoadServer));
            for (int32 Index = 0; Index < Array.Num(); ++Index)
            {
                const auto* Entry = reinterpret_cast<const FDataRegistrySourceToAdd*>(Array.GetRawPtr(Index));
                Test.AddInfo(FString::Printf(TEXT("DLC28.AuthoredEntry index=%d registry=%s table=%s curve=%s ")
                    TEXT("priority=%d client=%d server=%d"),
                    Index, *Entry->RegistryToAddTo.ToString(), *Entry->DataTableToAdd.ToSoftObjectPath().ToString(),
                    *Entry->CurveTableToAdd.ToSoftObjectPath().ToString(), Entry->AssetPriority,
                    Entry->bClientSource, Entry->bServerSource));
                if (Entry->RegistryToAddTo == Base.RegistryId.RegistryType.GetName()
                    && Entry->DataTableToAdd.ToSoftObjectPath().ToString() == TablePath)
                {
                    ++Matches;
                    bPreloaded = Source->ShouldPreloadAtRegistration();
                    bActiveSource = bPreloaded || (bLoadClient && Entry->bClientSource)
                        || (bLoadServer && Entry->bServerSource);
                }
            }
        }
        return Test.TestEqual(TEXT("DLC28.FixtureAdmission.OneOriginalDLCSource"), Matches, 1)
            && Test.TestTrue(TEXT("DLC28.FixtureAdmission.RuntimeActivationNotEditorPreload"), !bPreloaded)
            && Test.TestTrue(TEXT("DLC28.FixtureAdmission.SourceAppliesToThisProcess"), bActiveSource);
    }

    bool Observe(EGameFeaturePluginState ActualState)
    {
        const FHorizonGameItemTableRow* BaseRow = UHorizonGameItemLibrary::GetGameItemTableRow(Base);
        const FHorizonGameItemTableRow* DLCRow = UHorizonGameItemLibrary::GetGameItemTableRow(DLC);
        const bool bExpectedDLC = bPreloaded || ActualState == EGameFeaturePluginState::Active;
        const uint8* NativeRow = nullptr;
        const UScriptStruct* NativeStruct = nullptr;
        const FDataRegistryCacheGetResult NativeCache = Registry->GetCachedItemRaw(
            NativeRow, NativeStruct, DLC.RegistryId);
        Test.AddInfo(FString::Printf(TEXT("DLC28.Phase phase=%s state=%s baseResolved=%d dlcResolved=%d ")
            TEXT("expectedDLC=%d nativeFound=%d nativeVersion=%d nativePersistent=%d"),
            *PhaseName(), *UE::GameFeatures::ToString(ActualState), BaseRow != nullptr, DLCRow != nullptr,
            bExpectedDLC, NativeCache.WasFound(), NativeCache.GetCacheVersion(), NativeCache.IsPersistent()));
        bool bPassed = Test.TestTrue(TEXT("DLC28.Control.SameRegistry"),
            Registries->GetRegistryForType(Base.RegistryId.RegistryType) == Registry);
        bPassed &= Test.TestTrue(TEXT("DLC28.Control.HealingPotionUnchanged"), BaseRow
            && FHorizonGameItemTableRow::StaticStruct()->CompareScriptStruct(BaseRow, &BaseSnapshot, 0));
        bPassed &= Test.TestEqual(TEXT("DLC28.Resolution.MatchesAuthoredLifecycle"), DLCRow != nullptr, bExpectedDLC);
        using FResolver = FHorizonGameItemInventoryDefinitionResolver;
        const auto View = FResolver::GetDefinitionView(DLC);
        const auto Provider = FResolver::GetProviderAvailability(FSoftObjectPath(TablePath));
        bPassed &= Test.TestEqual(TEXT("DLC28.Availability.MatchesRuntimeActivation"),
            View.Availability == EHorizonGameItemDefinitionAvailability::Available, bExpectedDLC);
        bPassed &= Test.TestEqual(TEXT("DLC28.Availability.ProviderMatchesActualState"),
            Provider.bAvailable, bExpectedDLC);
        if (bExpectedDLC)
        {
            bPassed &= Test.TestTrue(TEXT("DLC28.Availability.ActiveOwnedCurrentView"), View.Owner.IsValid()
                && View.Row && View.Provenance.bSourceVerified && View.Provenance.ProviderRegistrationId != 0
                && FResolver::IsCurrent(View));
            if (Phase == EPhase::FirstActive) { FirstActivation = View; }
            if (Phase == EPhase::Reactivated)
            {
                bPassed &= Test.TestFalse(TEXT("DLC28.Availability.ReactivationDoesNotReviveOldView"),
                    FResolver::IsCurrent(FirstActivation));
            }
        }
        else if (FirstActivation.Row)
        {
            bPassed &= Test.TestFalse(TEXT("DLC28.Availability.InactiveRejectsOldView"),
                FResolver::IsCurrent(FirstActivation));
        }
        if (Phase == EPhase::Loaded || Phase == EPhase::Reactivated)
        {
            bPassed &= Test.TestTrue(TEXT("DLC28.Availability.ProviderEpochAdvanced"),
                Provider.ProviderEpoch > LastProviderEpoch);
        }
        LastProviderEpoch = Provider.ProviderEpoch;
        Test.AddInfo(FString::Printf(TEXT("DLC28.Provider phase=%s available=%d epoch=%llu registration=%llu"),
            *PhaseName(), Provider.bAvailable, static_cast<unsigned long long>(Provider.ProviderEpoch),
            static_cast<unsigned long long>(View.Provenance.ProviderRegistrationId)));
        bPassed &= NoLiveDLCItems();
        return bPassed;
    }

    void BeginConsumers()
    {
        FirstConsumer = MakeUnique<FGameplayFixture>();
        SecondConsumer = MakeUnique<FGameplayFixture>();
        if (!Test.TestTrue(TEXT("DLC28.Consumers.TwoIndependentWorldsInitialize"),
            FirstConsumer->Initialize() && SecondConsumer->Initialize()
            && FirstConsumer->World != SecondConsumer->World && FirstConsumer->Target != SecondConsumer->Target))
        {
            ReleaseConsumers();
            Request(EPhase::RestoreRegistered);
            return;
        }
        FirstConsumerCompletion = MakeShared<FConsumerCompletion>();
        SecondConsumerCompletion = MakeShared<FConsumerCompletion>();
        const auto Begin = [this](FGameplayFixture& Consumer, const TSharedPtr<FConsumerCompletion>& State)
        {
            return FHorizonGameItemInventoryDefinitionResolver::RequestDefinition(DLC, *Consumer.Target, Consumer.World,
                FHorizonGameItemDefinitionComplete::CreateLambda(
                    [State](const FHorizonGameItemInventoryDefinitionView&)
                    {
                        ++State->Calls;
                        State->bGameThread = IsInGameThread();
                    }));
        };
        FirstLease = Begin(*FirstConsumer, FirstConsumerCompletion);
        SecondLease = Begin(*SecondConsumer, SecondConsumerCompletion);
        bWaitingForConsumers = true;
        Deadline = FPlatformTime::Seconds() + TransitionTimeoutSeconds;
    }

    void RunControlledAdmission()
    {
        using FResolver = FHorizonGameItemInventoryDefinitionResolver;
        const auto CanonicalBefore = FResolver::GetDefinitionView(DLC);
        ControlledProvider = MakeUnique<FControlledProvider>();
        if (!Test.TestTrue(TEXT("DLC28.Controlled.FreshProcessQueryOverride"),
            ControlledProvider->Initialize(ControlledCase == EControlledCase::UseBeforeConsumption
                || ControlledCase == EControlledCase::EquipmentPublication,
                *Features, PluginURL)))
        {
            ControlledProvider.Reset();
            Request(EPhase::RestoreRegistered);
            return;
        }
        FirstConsumer = MakeUnique<FGameplayFixture>();
        if (Test.TestTrue(TEXT("DLC28.Controlled.RealDemoWorldFixture"), FirstConsumer->Initialize()))
        {
            if (ControlledCase == EControlledCase::FactoryConstruction)
            { ProbeFactoryConstruction(Test, *FirstConsumer, DLC, ControlledProvider->State); }
            else if (ControlledCase == EControlledCase::UseBeforeConsumption)
            { ProbeUseBeforeConsumption(Test, *FirstConsumer, Base, ControlledProvider->State); }
            else
            {
                FHorizonGameItemDefinition EquipmentDefinition;
                EquipmentDefinition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")),
                    FName(TEXT("Blade_BlackKnight")));
                ProbeEquipmentPublication(Test, *FirstConsumer, EquipmentDefinition, ControlledProvider->State);
            }
        }
        const auto CanonicalAfter = FResolver::GetDefinitionView(DLC);
        Test.TestTrue(TEXT("DLC28.Controlled.OnlyQueryEpochChangedOriginalFeatureSourceStillActive"),
            Features->GetPluginState(PluginURL) == EGameFeaturePluginState::Active
            && CanonicalAfter.Availability == EHorizonGameItemDefinitionAvailability::Available
            && FResolver::IsCurrent(CanonicalAfter)
            && CanonicalAfter.Provenance.Source == CanonicalBefore.Provenance.Source
            && CanonicalAfter.Provenance.RegistrySourceTablePath == TablePath);
        const bool Released = ReleaseConsumers() && NoLiveDLCItems();
        if (!Released)
        {
            Test.AddError(TEXT("DLC28.Controlled.FixtureCleanupRequiredBeforeQueryRemovalOrDeactivation"));
            bCanWithdraw = false;
            DisableControlledQueryAfterFailure(TEXT("Fixture dependencies remain live; feature deactivation blocked"));
            Finish();
            return;
        }
        // Keep the fresh query alive through normal native deactivation and the final base-row control.
        // It is removed only after the final Registered observation; there is no bridge auto-reinstall.
        Request(EPhase::RestoreRegistered);
    }

    bool UpdateConsumers()
    {
        using FResolver = FHorizonGameItemInventoryDefinitionResolver;
        using EAvailability = EHorizonGameItemDefinitionAvailability;
        if (FirstLease->GetResult().Availability == EAvailability::Pending
            || SecondLease->GetResult().Availability == EAvailability::Pending)
        {
            if (FPlatformTime::Seconds() <= Deadline) { return false; }
            Test.AddError(TEXT("DLC28.Consumers.RequestTimeout"));
            bWaitingForConsumers = false;
            ReleaseConsumers();
            Request(EPhase::RestoreRegistered);
            return false;
        }
        bool Passed = Test.TestTrue(TEXT("DLC28.Consumers.BothCurrentAvailable"),
            FirstLease->GetResult().Availability == EAvailability::Available
            && SecondLease->GetResult().Availability == EAvailability::Available
            && FResolver::IsCurrent(FirstLease->GetResult()) && FResolver::IsCurrent(SecondLease->GetResult()));
        Passed &= Test.TestTrue(TEXT("DLC28.Consumers.ExactlyOneGameThreadCompletionEach"),
            FirstConsumerCompletion->Calls == 1 && FirstConsumerCompletion->bGameThread
            && SecondConsumerCompletion->Calls == 1 && SecondConsumerCompletion->bGameThread);
        const auto SharedSource = SecondLease->GetResult().Provenance.Source;
        Passed &= Test.TestTrue(TEXT("DLC28.Consumers.ShareOriginalCanonicalSource"), SharedSource.IsValid()
            && FirstLease->GetResult().Provenance.Source == SharedSource
            && SecondLease->GetResult().Provenance.RegistrySourceTablePath == TablePath);
        const int32 SourceCount = Registry->GetRuntimeSources().Num();
        if (Passed) { Passed &= FirstConsumer->Exercise(Test, DLC, Base); }
        const TWeakObjectPtr<UWorld> EndedWorld(FirstConsumer->World);
        const TWeakObjectPtr<AHorizonRPGDemoCharacter> EndedPawn(FirstConsumer->Target);
        const TWeakObjectPtr<UHorizonAbilitySystemComponent> EndedASC(FirstConsumer->AbilitySystem);
        const TWeakObjectPtr<UHorizonInventoryGridBasedItemInstance> ReleasedItem(FirstConsumer->Weapon);
        const TWeakObjectPtr<AHorizonGameItem> ReleasedActor = FirstConsumer->SpawnedActor;
        // Preserve the delivered lease value, rather than an unbound synchronous canonical view.
        const FHorizonGameItemInventoryDefinitionView EndedConsumerView = FirstLease->GetResult();
        FirstLease->Cancel();
        FirstLease.Reset();
        FirstConsumer.Reset();
        CollectGarbage(RF_NoFlags);
        const bool FirstReleased = Test.TestTrue(TEXT("DLC28.Consumers.FirstWorldASCAndItemsReleased"),
            !EndedWorld.IsValid() && !EndedPawn.IsValid() && !EndedASC.IsValid()
            && !ReleasedItem.IsValid() && !ReleasedActor.IsValid());
        bCanWithdraw &= FirstReleased;
        Passed &= FirstReleased;
        Passed &= Test.TestEqual(TEXT("DLC28.Consumers.NoLateCompletionAfterFirstEnd"),
            FirstConsumerCompletion->Calls, 1);
        Passed &= Test.TestFalse(TEXT("DLC28.Consumers.EndedLeaseViewRevoked"),
            FResolver::IsCurrent(EndedConsumerView));
        const auto CanonicalAfterFirstEnd = FResolver::GetDefinitionView(DLC);
        Passed &= Test.TestTrue(TEXT("DLC28.Consumers.FirstEndDoesNotWithdrawSharedSource"),
            Features->GetPluginState(PluginURL) == EGameFeaturePluginState::Active
            && Registry->GetRuntimeSources().Num() == SourceCount
            && SecondLease->GetResult().Availability == EAvailability::Available
            && FResolver::IsCurrent(SecondLease->GetResult())
            && CanonicalAfterFirstEnd.Availability == EAvailability::Available
            && FResolver::IsCurrent(CanonicalAfterFirstEnd)
            && CanonicalAfterFirstEnd.Provenance.Source == SharedSource);
        if (Passed) { Passed &= SecondConsumer->Exercise(Test, DLC, Base); }
        Passed &= ReleaseConsumers();
        Passed &= NoLiveDLCItems();
        bWaitingForConsumers = false;
        Request(Passed && Phase == EPhase::FirstActive ? EPhase::Loaded : EPhase::RestoreRegistered);
        return false;
    }

    bool ReleaseConsumers()
    {
        const TWeakObjectPtr<UWorld> FirstWorld(FirstConsumer ? FirstConsumer->World : nullptr);
        const TWeakObjectPtr<UWorld> SecondWorld(SecondConsumer ? SecondConsumer->World : nullptr);
        const TWeakObjectPtr<AHorizonRPGDemoCharacter> FirstPawn(FirstConsumer ? FirstConsumer->Target : nullptr);
        const TWeakObjectPtr<AHorizonRPGDemoCharacter> SecondPawn(SecondConsumer ? SecondConsumer->Target : nullptr);
        const TWeakObjectPtr<UHorizonAbilitySystemComponent> FirstASC(
            FirstConsumer ? FirstConsumer->AbilitySystem : nullptr);
        const TWeakObjectPtr<UHorizonAbilitySystemComponent> SecondASC(
            SecondConsumer ? SecondConsumer->AbilitySystem : nullptr);
        if (FirstLease) { FirstLease->Cancel(); }
        if (SecondLease) { SecondLease->Cancel(); }
        FirstLease.Reset();
        SecondLease.Reset();
        FirstConsumer.Reset();
        SecondConsumer.Reset();
        CollectGarbage(RF_NoFlags);
        const bool Released = Test.TestTrue(TEXT("DLC28.Consumers.AllFixtureWorldsAndASCsReleased"),
            !FirstWorld.IsValid() && !SecondWorld.IsValid() && !FirstPawn.IsValid() && !SecondPawn.IsValid()
            && !FirstASC.IsValid() && !SecondASC.IsValid());
        bCanWithdraw &= Released;
        return Released;
    }

    bool NoLiveDLCItems()
    {
        int32 Instances = 0;
        int32 Actors = 0;
        for (TObjectIterator<UHorizonGameItemInstance> It; It; ++It)
        {
            if (IsValid(*It) && !It->IsTemplate() && It->GetGameItemData().ItemDefinition.RegistryId == DLC.RegistryId)
            { ++Instances; }
        }
        for (TObjectIterator<AHorizonGameItem> It; It; ++It)
        {
            if (IsValid(*It) && !It->IsTemplate() && It->GameItemData.ItemDefinition.RegistryId == DLC.RegistryId)
            { ++Actors; }
        }
        Test.AddInfo(FString::Printf(TEXT("DLC28.NoGrant phase=%s liveInstances=%d liveActors=%d"),
            *PhaseName(), Instances, Actors));
        return Test.TestTrue(TEXT("DLC28.Control.NoLiveDLCItems"), Instances == 0 && Actors == 0);
    }

    void Request(EPhase Next)
    {
        if ((Next == EPhase::Loaded || Next == EPhase::RestoreRegistered)
            && (!bCanWithdraw || !NoLiveDLCItems()))
        {
            Test.AddError(TEXT("DLC28.Cleanup.LiveDLCReferencesOrFixtureASCPreventDeactivation"));
            bFinished = true;
            return;
        }
        Phase = Next;
        Completion = MakeShared<FCompletion>();
        Deadline = FPlatformTime::Seconds() + TransitionTimeoutSeconds;
        // The callback owns only its completion record, so late completion cannot access the command or test.
        const auto Callback = FGameFeaturePluginChangeStateComplete::CreateLambda(
            [State = Completion](const UE::GameFeatures::FResult& Result)
            {
                State->bGameThread = IsInGameThread();
                State->bSuccess = Result.HasValue();
                State->Error = Result.HasError() ? Result.GetError() : FString();
                ++State->Calls;
                State->bComplete = true;
            });
        if (Next == EPhase::FirstActive || Next == EPhase::Reactivated)
        { Features->LoadAndActivateGameFeaturePlugin(PluginURL, Callback); }
        else if (Next == EPhase::Loaded) { Features->DeactivateGameFeaturePlugin(PluginURL, Callback); }
        else if (Next == EPhase::CancelForRestore) { Features->CancelGameFeatureStateChange(PluginURL, Callback); }
        else { Features->ChangeGameFeatureTargetState(PluginURL, EGameFeatureTargetState::Registered, Callback); }
    }

    FString PhaseName() const
    {
        switch (Phase)
        {
        case EPhase::Registered: return TEXT("Registered");
        case EPhase::FirstActive: return TEXT("FirstActive");
        case EPhase::Loaded: return TEXT("LoadedInactive");
        case EPhase::Reactivated: return TEXT("Reactivated");
        case EPhase::CancelForRestore: return TEXT("CancelForRestore");
        case EPhase::RestoreRegistered: return TEXT("RestoreRegistered");
        }
        return TEXT("Unknown");
    }

    void DisableControlledQueryAfterFailure(const TCHAR* Reason)
    {
        if (!ControlledProvider) { return; }
        Test.AddError(FString::Printf(
            TEXT("DLC28.Controlled.RestorationUnverifiedQueryDisabledFailClosed: %s"), Reason));
        // Remove only this test's query, retaining Core's governed-root block. No source is withdrawn here.
        ControlledProvider.Reset();
        Test.AddInfo(TEXT("DLC28.Controlled failed isolated run must end; no verified restoration is claimed"));
    }

    bool Finish() { bFinished = true; return true; }

    FAutomationTestBase& Test;
    EControlledCase ControlledCase = EControlledCase::None;
    UGameFeaturesSubsystem* Features = nullptr;
    UDataRegistrySubsystem* Registries = nullptr;
    UDataRegistry* Registry = nullptr;
    FHorizonGameItemDefinition Base;
    FHorizonGameItemDefinition DLC;
    FHorizonGameItemTableRow BaseSnapshot;
    FString PluginURL;
    TSharedPtr<FCompletion> Completion;
    FHorizonGameItemInventoryDefinitionView FirstActivation;
    TUniquePtr<FGameplayFixture> FirstConsumer;
    TUniquePtr<FGameplayFixture> SecondConsumer;
    TSharedPtr<FHorizonGameItemDefinitionRequest> FirstLease;
    TSharedPtr<FHorizonGameItemDefinitionRequest> SecondLease;
    TSharedPtr<FConsumerCompletion> FirstConsumerCompletion;
    TSharedPtr<FConsumerCompletion> SecondConsumerCompletion;
    TUniquePtr<FControlledProvider> ControlledProvider;
    EPhase Phase = EPhase::Registered;
    double Deadline = 0.0;
    bool bStarted = false;
    bool bFinished = false;
    bool bPreloaded = false;
    bool bActiveSource = false;
    bool bWaitingForConsumers = false;
    bool bCanWithdraw = true;
    uint64 LastProviderEpoch = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLC01NativeLifecycleTest,
    "Plugin.HorizonRPGDemo.DLCAvailability.OriginalDLC01NativeLifecycle",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHorizonDemoDLC01NativeLifecycleTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(HorizonDemoDLCAvailabilityTest::FRun(*this));
    return true;
}

// Run each controlled selector in its own fresh process; overriding the bridge deliberately revokes its hook.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCFactoryConstructionTest,
    "Plugin.HorizonRPGDemo.DLCAvailability.ControlledProvider.FactoryConstruction",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHorizonDemoDLCFactoryConstructionTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(HorizonDemoDLCAvailabilityTest::FRun(
        *this, HorizonDemoDLCAvailabilityTest::EControlledCase::FactoryConstruction));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCUseBeforeConsumptionTest,
    "Plugin.HorizonRPGDemo.DLCAvailability.ControlledProvider.UseBeforeConsumption",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHorizonDemoDLCUseBeforeConsumptionTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(HorizonDemoDLCAvailabilityTest::FRun(
        *this, HorizonDemoDLCAvailabilityTest::EControlledCase::UseBeforeConsumption));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCEquipmentPublicationTest,
    "Plugin.HorizonRPGDemo.DLCAvailability.ControlledProvider.EquipmentPublication",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHorizonDemoDLCEquipmentPublicationTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(HorizonDemoDLCAvailabilityTest::FRun(
        *this, HorizonDemoDLCAvailabilityTest::EControlledCase::EquipmentPublication));
    return true;
}

#endif
