// Calls the shipped Blueprint purchase function. These are non-GUI consumer tests.
#if WITH_DEV_AUTOMATION_TESTS

#include "HorizonDemoPurchaseTestTypes.h"
#include "Component/HorizonInventorySlotBasedManagerComponent.h"
#include "DataRegistrySubsystem.h"
#include "DataTable/HorizonGameItemTableRow.h"
#include "DataTable/HorizonInventoryWeightTableRowFragment.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HorizonInventoryItemInstance.h"
#include "HorizonInventoryOperation.h"
#include "HorizonInventorySlotBasedLibrary.h"
#include "HorizonRPGDemoLibrary.h"
#include "Misc/AutomationTest.h"
#include "Type/HorizonGameItemInventoryDefinition.h"
#include "UObject/StructOnScope.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

namespace HorizonDemoPurchaseTest
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext
    | EAutomationTestFlags::ProductFilter;
enum class ECase { NormalSingle, FullMultiUnit, PartialCapacityAllOrNothing, FullCapacityRejection, InsufficientFunds };

struct FWorldFixture
{
    UWorld* World = nullptr;
    TStrongObjectPtr<UGameInstance> GameInstance;

    bool Initialize()
    {
        if (!GEngine) { return false; }
        World = UWorld::CreateWorld(EWorldType::Game, false);
        if (!World) { return false; }
        FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
        Context.SetCurrentWorld(World);
        GameInstance.Reset(NewObject<UGameInstance>(GEngine));
        Context.OwningGameInstance = GameInstance.Get();
        World->SetGameInstance(GameInstance.Get());
        World->InitializeActorsForPlay(FURL{});
        return true;
    }

    ~FWorldFixture()
    {
        if (!World) { return; }
        World->EndPlay(EEndPlayReason::Quit);
        if (GEngine) { GEngine->DestroyWorldContext(World); }
        World->DestroyWorld(false);
    }
};

struct FItemSnapshot
{
    UHorizonInventoryItemInstance* Object = nullptr;
    FGuid Id;
    FHorizonGameItemDefinition Definition;
    int32 Amount = 0;
    UObject* Outer = nullptr;
    UHorizonInventoryBaseManagerComponent* Manager = nullptr;
    int32 Anchor = INDEX_NONE;
    TArray<int32> Slots;

    bool operator==(const FItemSnapshot& Other) const
    {
        return Object == Other.Object && Id == Other.Id && Definition == Other.Definition
            && Amount == Other.Amount && Outer == Other.Outer && Manager == Other.Manager
            && Anchor == Other.Anchor && Slots == Other.Slots;
    }
};

struct FSnapshot
{
    TArray<FItemSnapshot> Items;
    int32 Quantity = 0;
    int32 Currency = 0;
    int32 Capacity = 0;
    FHorizonInventoryWeightQueryResult Weight;
    bool bCanonical = true;

    bool operator==(const FSnapshot& Other) const
    {
        return Items == Other.Items && Quantity == Other.Quantity && Currency == Other.Currency
            && Capacity == Other.Capacity && Weight.Status == Other.Weight.Status
            && Weight.CurrentWeightUnits == Other.Weight.CurrentWeightUnits
            && Weight.bHasLimit == Other.Weight.bHasLimit && Weight.MaxWeightUnits == Other.Weight.MaxWeightUnits
            && bCanonical == Other.bCanonical;
    }
};

FSnapshot Snapshot(APlayerState* State, FIntProperty* Currency, UHorizonInventorySlotBasedManagerComponent* Slot,
    const FHorizonGameItemDefinition& Definition)
{
    FSnapshot Result;
    Result.Currency = Currency->GetPropertyValue_InContainer(State);
    Result.Capacity = Slot->GetInventorySlotSize();
    Result.Quantity = Slot->GetItemAmountByDefinition(Definition);
    Result.Weight = Slot->QueryInventoryWeight();
    TArray<UHorizonInventoryItemInstance*> Items;
    Slot->GetItemInstances(Items);
    TSet<FGuid> Ids;
    UClass* ConfiguredFactoryClass = Slot->GetItemInstanceClass();
    UClass* EffectiveFactoryClass = ConfiguredFactoryClass ? ConfiguredFactoryClass : UHorizonInventoryItemInstance::StaticClass();
    for (auto* Item : Items)
    {
        if (!IsValid(Item)) { Result.bCanonical = false; continue; }
        FItemSnapshot& Entry = Result.Items.AddDefaulted_GetRef();
        Entry.Object = Item;
        Entry.Id = Item->GetInstanceId();
        Entry.Definition = Item->GetGameItemDefinition();
        Entry.Amount = Item->GetGameItemAmount();
        Entry.Outer = Item->GetOuter();
        Entry.Manager = Item->GetInventoryManager();
        Entry.Anchor = Item->GetOccupiedInventorySlotID();
        Entry.Slots = Item->GetOccupiedInventorySlotIDs();
        const FHorizonInventoryItemPlacement Placement = Slot->GetInventoryItemPlacement(Item);
        Result.bCanonical &= Entry.Id.IsValid() && !Ids.Contains(Entry.Id) && Entry.Amount > 0
            && Entry.Definition == Definition && Entry.Outer == Slot && Entry.Manager == Slot
            && Slot->ContainItemInstance(Item) && Entry.Anchor == 0 && Entry.Slots == TArray<int32>{0}
            && Placement.IsPlaced() && Placement.ItemInstance == Item && Placement.OccupiedSlotIDs == Entry.Slots
            && Slot->GetItemInstanceBySlotID(0) == Item && Item->IsA(EffectiveFactoryClass);
        Ids.Add(Entry.Id);
    }
    return Result;
}

void DescribeSnapshot(FAutomationTestBase& Test, const TCHAR* Label, const FSnapshot& Value)
{
    Test.AddInfo(FString::Printf(TEXT("PurchaseSnapshot %s quantity=%d currency=%d capacity=%d items=%d canonical=%d weightStatus=%d weight=%lld"),
        Label, Value.Quantity, Value.Currency, Value.Capacity, Value.Items.Num(), Value.bCanonical,
        static_cast<int32>(Value.Weight.Status), static_cast<long long>(Value.Weight.CurrentWeightUnits)));
    for (const auto& Item : Value.Items)
    {
        Test.AddInfo(FString::Printf(TEXT("PurchaseItem %s id=%s amount=%d anchor=%d cells=%d custody=%s outer=%s class=%s"),
            Label, *Item.Id.ToString(), Item.Amount, Item.Anchor, Item.Slots.Num(),
            *GetNameSafe(Item.Manager), *GetNameSafe(Item.Outer), *GetNameSafe(Item.Object->GetClass())));
    }
}

bool HasOnlyInputParameters(UFunction* Function, int32 ExpectedCount, FStructProperty* ConstDefinitionInput = nullptr)
{
    if (!Function) { return false; }
    int32 Count = 0;
    for (TFieldIterator<FProperty> It(Function); It; ++It)
    {
        if (!It->HasAnyPropertyFlags(CPF_Parm)) { continue; }
        if (It->HasAnyPropertyFlags(CPF_ReturnParm)) { return false; }
        if (*It == ConstDefinitionInput)
        {
            // Kismet marks this exact readonly struct input as OutParm | ReferenceParm.
            if (ConstDefinitionInput->Struct != FHorizonGameItemDefinition::StaticStruct()
                || !It->HasAllPropertyFlags(CPF_ConstParm | CPF_OutParm | CPF_ReferenceParm)) { return false; }
        }
        else if (It->HasAnyPropertyFlags(CPF_OutParm | CPF_ReferenceParm)) { return false; }
        ++Count;
    }
    return Count == ExpectedCount;
}

struct FObservation
{
    APlayerState* State = nullptr;
    UHorizonInventorySlotBasedManagerComponent* Slot = nullptr;
    FMulticastDelegateProperty* CurrencyDelegate = nullptr;
    FScriptDelegate CurrencyBinding;
    FDelegateHandle InventoryBinding;
    TStrongObjectPtr<UHorizonDemoPurchaseCurrencyObserver> Observer{
        NewObject<UHorizonDemoPurchaseCurrencyObserver>()};
    TArray<FHorizonInventoryOperationResult> Receipts;
    TArray<FSnapshot> AtCommit;

    ~FObservation()
    {
        if (Slot && InventoryBinding.IsValid()) { Slot->OnInventoryOperationCommittedEventNative.Remove(InventoryBinding); }
        if (State && CurrencyDelegate && CurrencyBinding.IsBound())
        {
            CurrencyDelegate->RemoveDelegate(CurrencyBinding, State);
        }
    }
};

bool RunCase(FAutomationTestBase& Test, ECase Case)
{
    // Every case owns a fresh world. All setup completes before either observer is attached.
    FWorldFixture Fixture;
    if (!Test.TestTrue(TEXT("FixtureAdmission.World"), Fixture.Initialize())) { return false; }
    auto* Registries = UDataRegistrySubsystem::Get();
    if (!Test.TestNotNull(TEXT("FixtureAdmission.RegistrySubsystem"), Registries)) { return false; }
    Registries->LoadRegistryPath(FSoftObjectPath(TEXT(
        "/Game/_HorizonRPGDemo/_Subsystem/GameItem/DataTable/DR_GameItem.DR_GameItem")));
    UClass* StateClass = LoadClass<APlayerState>(nullptr, TEXT(
        "/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Blueprint/GameMode/BP_Demo_PlayerState.BP_Demo_PlayerState_C"));
    if (!Test.TestNotNull(TEXT("FixtureAdmission.ActualPlayerStateClass"), StateClass)) { return false; }
    auto* Controller = Fixture.World->SpawnActor<APlayerController>();
    FActorSpawnParameters Spawn;
    Spawn.Owner = Controller;
    auto* State = Fixture.World->SpawnActor<APlayerState>(StateClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    if (!Test.TestTrue(TEXT("FixtureAdmission.RealOwnedPlayerState"), Controller && State
        && State->GetClass() == StateClass && State->HasAuthority() && State->GetOwningController() == Controller)) { return false; }
    Controller->SetPlayerState(State);
    auto* Slot = UHorizonInventorySlotBasedLibrary::GetInventoryManager(State);
    auto* SlotProperty = FindFProperty<FObjectPropertyBase>(StateClass, TEXT("HorizonInventorySlotBasedManager"));
    UObject* AuthoredSlot = SlotProperty ? SlotProperty->GetObjectPropertyValue_InContainer(State) : nullptr;
    auto* NativeSlot = State->FindComponentByClass<UHorizonInventorySlotBasedManagerComponent>();
    Test.AddInfo(FString::Printf(TEXT("PurchaseOwnerSetup librarySlot=%s authoredSlot=%s nativeSlot=%s propertyClass=%s slotOwner=%s registered=%d controllerState=%s factory=%s configuredFactoryNull=%d"),
        *GetNameSafe(Slot), *GetNameSafe(AuthoredSlot), *GetNameSafe(NativeSlot),
        SlotProperty ? *SlotProperty->GetClass()->GetName() : TEXT("None"),
        Slot ? *GetNameSafe(Slot->GetOwner()) : TEXT("None"), Slot && Slot->IsRegistered(),
        *GetNameSafe(Controller->PlayerState), Slot ? *GetNameSafe(Slot->GetItemInstanceClass()) : TEXT("None"),
        Slot && Slot->ItemInstanceClass.IsNull()));
    bool bAuthoredSlot = Test.TestNotNull(TEXT("FixtureAdmission.PublicSlotLookup"), Slot);
    bAuthoredSlot &= Test.TestNotNull(TEXT("FixtureAdmission.AuthoredSlotProperty"), SlotProperty);
    bAuthoredSlot &= Test.TestTrue(TEXT("FixtureAdmission.OriginalAuthoredSlotIdentity"), Slot && AuthoredSlot == Slot && NativeSlot == Slot);
    bAuthoredSlot &= Test.TestTrue(TEXT("FixtureAdmission.OriginalSlotOwnerAndRegistration"),
        Slot && Slot->GetOwner() == State && Slot->IsRegistered() && Controller->PlayerState == State);
    // The authored None class is valid: the public Add operation uses the native item class fallback.
    bAuthoredSlot &= Test.TestTrue(TEXT("FixtureAdmission.OriginalFactoryConfiguration"),
        Slot && (Slot->GetItemInstanceClass() || Slot->ItemInstanceClass.IsNull()));
    if (!bAuthoredSlot) { return false; }
    UClass* const OriginalFactoryClass = Slot->GetItemInstanceClass();
    auto* Currency = FindFProperty<FIntProperty>(StateClass, TEXT("CatCoinAmount"));
    UFunction* Buy = State->FindFunction(TEXT("BuyItem"));
    auto* DefinitionParameter = Buy ? FindFProperty<FStructProperty>(Buy, TEXT("InItemDefinitnion")) : nullptr;
    auto* AmountParameter = Buy ? FindFProperty<FIntProperty>(Buy, TEXT("InAmount")) : nullptr;
    UFunction* AddCurrency = State->FindFunction(TEXT("AddCatCoin"));
    auto* AddAmount = AddCurrency ? FindFProperty<FIntProperty>(AddCurrency, TEXT("InAmount")) : nullptr;
    auto* CurrencyDelegate = FindFProperty<FMulticastDelegateProperty>(StateClass, TEXT("OnCatCoinAmountReplicatedEvent"));
    UFunction* Signature = CurrencyDelegate ? CurrencyDelegate->SignatureFunction.Get() : nullptr;
    auto* NotificationAmount = Signature ? FindFProperty<FIntProperty>(Signature, TEXT("InAmount")) : nullptr;
    if (!Test.TestTrue(TEXT("FixtureAdmission.SavedPublicSignatures"), Currency && Buy && Buy->Script.Num() > 0
        && DefinitionParameter && HasOnlyInputParameters(Buy, 2, DefinitionParameter)
        && DefinitionParameter->Struct == FHorizonGameItemDefinition::StaticStruct() && AmountParameter
        && AddCurrency && AddCurrency->Script.Num() > 0 && AddAmount && HasOnlyInputParameters(AddCurrency, 1)
        && CurrencyDelegate && NotificationAmount && HasOnlyInputParameters(Signature, 1))) { return false; }
    FHorizonGameItemDefinition Definition;
    Definition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("HealingPotion01")));
    const FHorizonGameItemTableRow* Row = Definition.GetGameItemTableRow();
    if (!Test.TestTrue(TEXT("FixtureAdmission.RealStackableDefinition"), Row && Row->MaxStackAmount >= 3)) { return false; }
    const double Price = UHorizonRPGDemoLibrary::GetItemPrice(Row->CustomDataFragments);
    const int32 Requested = Case == ECase::FullMultiUnit || Case == ECase::PartialCapacityAllOrNothing ? 3 : 1;
    const double Total = Price * Requested;
    if (!Test.TestTrue(TEXT("FixtureAdmission.PositiveFiniteAffordablePrice"), FMath::IsFinite(Price) && Price >= 1.0
        && FMath::IsFinite(Total) && Total <= static_cast<double>(MAX_int32 - 100)
        && Price * 4.0 <= static_cast<double>(MAX_int32 - 100))) { return false; }
    const int32 ExpectedDebit = FMath::TruncToInt(Total);
    const int32 SingleDebit = FMath::TruncToInt(Price);
    const auto WeightDefinition = FHorizonGameItemInventoryDefinitionResolver::Resolve<FHorizonInventoryWeightTableRowFragment>(Definition);
    if (!Test.TestTrue(TEXT("FixtureAdmission.RealWeightDefinition"), WeightDefinition.bValid && WeightDefinition.Fragment
        && WeightDefinition.Fragment->UnitWeightUnits >= 0
        && WeightDefinition.Fragment->UnitWeightUnits <= MAX_int64 / Row->MaxStackAmount)) { return false; }
    const int64 UnitWeight = WeightDefinition.Fragment->UnitWeightUnits;
    Slot->InitInventorySlot(1, false);
    TArray<UHorizonInventoryItemInstance*> EmptyItems;
    Slot->GetItemInstances(EmptyItems);
    if (!Test.TestTrue(TEXT("FixtureAdmission.PublicEmptySlotSetup"), Slot->GetInventorySlotSize() == 1 && EmptyItems.IsEmpty())) { return false; }
    auto WeightPolicy = Slot->GetInventoryWeightPolicy();
    WeightPolicy.bEnabled = true;
    WeightPolicy.bHasLimit = false;
    const auto WeightSetup = Slot->SetInventoryWeightPolicyWithResult(WeightPolicy);
    if (!Test.TestTrue(TEXT("FixtureAdmission.PublicUnlimitedWeightSetup"), WeightSetup.IsCommitted()
        && Slot->QueryInventoryWeight().IsValid())) { return false; }
    const int32 SeedAmount = Case == ECase::PartialCapacityAllOrNothing ? Row->MaxStackAmount - 1
        : Case == ECase::FullCapacityRejection ? Row->MaxStackAmount : 0;
    if (SeedAmount > 0 && !Test.TestTrue(TEXT("FixtureAdmission.PublicSeedAdd"), Slot->AddItem(Definition, SeedAmount, true, false))) { return false; }
    const int32 DesiredFunds = Case == ECase::InsufficientFunds ? SingleDebit - 1 : FMath::TruncToInt(Price * 4.0) + 7;
    const int64 CurrencyDelta = static_cast<int64>(DesiredFunds) - Currency->GetPropertyValue_InContainer(State);
    if (!Test.TestTrue(TEXT("FixtureAdmission.CurrencySetupRange"), CurrencyDelta >= MIN_int32 && CurrencyDelta <= MAX_int32)) { return false; }
    FStructOnScope CurrencyParameters(AddCurrency);
    AddAmount->SetPropertyValue_InContainer(CurrencyParameters.GetStructMemory(), static_cast<int32>(CurrencyDelta));
    State->ProcessEvent(AddCurrency, CurrencyParameters.GetStructMemory());
    const FSnapshot Before = Snapshot(State, Currency, Slot, Definition);
    DescribeSnapshot(Test, TEXT("Before"), Before);
    if (!Test.TestTrue(TEXT("FixtureAdmission.SettledSetup"), Before.bCanonical && Before.Quantity == SeedAmount
        && Before.Currency == DesiredFunds && Before.Weight.IsValid()
        && Before.Weight.CurrentWeightUnits == UnitWeight * SeedAmount
        && Slot->GetItemInstanceClass() == OriginalFactoryClass)) { return false; }
    Test.AddInfo(FString::Printf(TEXT("PurchaseSetupComplete requested=%d price=%.9g expectedTotalDebit=%d seed=%d factory=%s"),
        Requested, Price, ExpectedDebit, SeedAmount, *GetNameSafe(OriginalFactoryClass)));

    FObservation Observed;
    Observed.State = State;
    Observed.Slot = Slot;
    Observed.CurrencyDelegate = CurrencyDelegate;
    UFunction* Handler = Observed.Observer->FindFunction(GET_FUNCTION_NAME_CHECKED(UHorizonDemoPurchaseCurrencyObserver, OnCurrencyChanged));
    if (!Test.TestTrue(TEXT("FixtureAdmission.CurrencyObserverSignature"), Handler && Signature->IsSignatureCompatibleWith(Handler))) { return false; }
    Observed.CurrencyBinding.BindUFunction(Observed.Observer.Get(), GET_FUNCTION_NAME_CHECKED(UHorizonDemoPurchaseCurrencyObserver, OnCurrencyChanged));
    CurrencyDelegate->AddDelegate(Observed.CurrencyBinding, State);
    Observed.InventoryBinding = Slot->OnInventoryOperationCommittedEventNative.AddLambda(
        [&](const FHorizonInventoryOperationResult& Result)
        {
            Observed.Receipts.Add(Result);
            Observed.AtCommit.Add(Snapshot(State, Currency, Slot, Definition));
            Observed.Observer->EventOrder.Add(TEXT("InventoryCommitted"));
        });
    FStructOnScope BuyParameters(Buy);
    DefinitionParameter->CopyCompleteValue(DefinitionParameter->ContainerPtrToValuePtr<void>(BuyParameters.GetStructMemory()), &Definition);
    AmountParameter->SetPropertyValue_InContainer(BuyParameters.GetStructMemory(), Requested);
    State->ProcessEvent(Buy, BuyParameters.GetStructMemory()); // The only formal purchase action in this case.
    const FSnapshot After = Snapshot(State, Currency, Slot, Definition);
    DescribeSnapshot(Test, TEXT("After"), After);
    Test.AddInfo(FString::Printf(TEXT("PurchaseObserved receipts=%d currencyNotifications=%d dispatch=%s"),
        Observed.Receipts.Num(), Observed.Observer->ObservedBalances.Num(),
        Observed.Receipts.IsEmpty() ? TEXT("None/NotObserved; no typed rejection inferred") : TEXT("ObservedCommittedDomainResult")));
    for (const auto& Receipt : Observed.Receipts)
    {
        Test.AddInfo(FString::Printf(TEXT("PurchaseReceipt operationId=%s operation=%d status=%d error=%d requested=%d accepted=%d remainder=%d deltas=%d"),
            *Receipt.OperationId.ToString(), static_cast<int32>(Receipt.Operation), static_cast<int32>(Receipt.Status),
            static_cast<int32>(Receipt.Error), Receipt.RequestedAmount, Receipt.AcceptedAmount, Receipt.RemainderAmount, Receipt.ItemDeltas.Num()));
    }
    bool bPassed = Test.TestTrue(TEXT("PurchasePolicy.CanonicalFactoryAndWeight"), After.bCanonical && After.Weight.IsValid()
        && After.Weight.CurrentWeightUnits == UnitWeight * After.Quantity && Slot->GetItemInstanceClass() == OriginalFactoryClass);
    const bool bShouldSucceed = Case == ECase::NormalSingle || Case == ECase::FullMultiUnit;
    if (bShouldSucceed)
    {
        bPassed &= Test.TestEqual(TEXT("PurchasePolicy.Success.CompleteQuantity"), After.Quantity, Requested);
        bPassed &= Test.TestEqual(TEXT("PurchasePolicy.Success.TotalDebit"), After.Currency, Before.Currency - ExpectedDebit);
        bPassed &= Test.TestEqual(TEXT("PurchasePolicy.Success.OneInventoryCommit"), Observed.Receipts.Num(), 1);
        bPassed &= Test.TestEqual(TEXT("PurchasePolicy.Success.OneCurrencyNotification"), Observed.Observer->ObservedBalances.Num(), 1);
        bPassed &= Test.TestTrue(TEXT("PurchasePolicy.Success.CommitThenCurrency"),
            Observed.Observer->EventOrder == TArray<FName>{TEXT("InventoryCommitted"), TEXT("CurrencyChanged")});
        if (Observed.Observer->ObservedBalances.Num() == 1)
        {
            bPassed &= Test.TestEqual(TEXT("PurchasePolicy.Success.NotificationIsResultingBalance"),
                Observed.Observer->ObservedBalances[0], Before.Currency - ExpectedDebit);
        }
        if (Observed.Receipts.Num() == 1 && Observed.AtCommit.Num() == 1)
        {
            const auto& Receipt = Observed.Receipts[0];
            const auto& Commit = Observed.AtCommit[0];
            bPassed &= Test.TestTrue(TEXT("PurchasePolicy.Success.TruthfulFullAddReceipt"), Receipt.OperationId.IsValid()
                && Receipt.Operation == EHorizonInventoryOperationType::Add && Receipt.Status == EHorizonInventoryOperationStatus::Committed
                && Receipt.Error == EHorizonInventoryOperationError::None && Receipt.RequestedAmount == Requested
                && Receipt.AcceptedAmount == Requested && Receipt.RemainderAmount == 0);
            bPassed &= Test.TestTrue(TEXT("PurchasePolicy.Success.CompleteInventoryBeforeDebit"), Commit.bCanonical
                && Commit.Quantity == Requested && Commit.Currency == Before.Currency && Commit.Items == After.Items
                && Commit.Weight.IsValid() && Commit.Weight.CurrentWeightUnits == After.Weight.CurrentWeightUnits);
            if (After.Items.Num() == 1 && Receipt.ItemDeltas.Num() == 1)
            {
                const auto& Delta = Receipt.ItemDeltas[0];
                bPassed &= Test.TestTrue(TEXT("PurchasePolicy.Success.ReceiptMatchesIdentityCustodyPlacement"),
                    Delta.Item == After.Items[0].Object && Delta.ItemInstanceId == After.Items[0].Id
                    && Delta.AfterInventory == Slot && Delta.AfterSlotIDs == After.Items[0].Slots
                    && Delta.AfterAmount == Requested);
            }
            else { bPassed &= Test.TestTrue(TEXT("PurchasePolicy.Success.OnePhysicalStackAndDelta"), false); }
        }
    }
    else
    {
        bPassed &= Test.TestTrue(TEXT("PurchasePolicy.Rejection.InventoryCurrencyIdentityCustodyPlacementWeightUnchanged"), After == Before);
        bPassed &= Test.TestEqual(TEXT("PurchasePolicy.Rejection.NoInventoryCommit"), Observed.Receipts.Num(), 0);
        bPassed &= Test.TestEqual(TEXT("PurchasePolicy.Rejection.NoCurrencyNotification"), Observed.Observer->ObservedBalances.Num(), 0);
        bPassed &= Test.TestTrue(TEXT("PurchasePolicy.Rejection.NoBusinessEvents"), Observed.Observer->EventOrder.IsEmpty());
    }
    return bPassed;
}
}

#define HRR_PURCHASE_TEST(Type, Name, CaseName) \
    IMPLEMENT_SIMPLE_AUTOMATION_TEST(Type, "Plugin.HorizonRPGDemo.Purchase." Name, HorizonDemoPurchaseTest::Flags) \
    bool Type::RunTest(const FString& Parameters) \
    { return HorizonDemoPurchaseTest::RunCase(*this, HorizonDemoPurchaseTest::ECase::CaseName); }

HRR_PURCHASE_TEST(FHorizonDemoPurchaseNormalSingleTest, "NormalSingle", NormalSingle)
HRR_PURCHASE_TEST(FHorizonDemoPurchaseFullMultiUnitTest, "FullMultiUnit", FullMultiUnit)
HRR_PURCHASE_TEST(FHorizonDemoPurchasePartialCapacityTest, "PartialCapacityAllOrNothing", PartialCapacityAllOrNothing)
HRR_PURCHASE_TEST(FHorizonDemoPurchaseFullCapacityTest, "FullCapacityRejection", FullCapacityRejection)
HRR_PURCHASE_TEST(FHorizonDemoPurchaseFundsTest, "InsufficientFunds", InsufficientFunds)

#undef HRR_PURCHASE_TEST
#endif
