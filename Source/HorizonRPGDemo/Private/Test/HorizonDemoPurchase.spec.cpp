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

namespace HorizonDemoSaleTest
{
using namespace HorizonDemoPurchaseTest;
enum class ECase { SingleRetirement, MultiWithinStack, InsufficientQuantity, InvalidQuantity,
    ForeignSlotAlias, RetiredStaleReplacement, RepeatedValidSale };

struct FParticipant
{
    APlayerState* State = nullptr;
    UHorizonInventorySlotBasedManagerComponent* Slot = nullptr;
    UClass* OriginalFactoryClass = nullptr;
};

bool HasSellSignature(UFunction* Function, FObjectPropertyBase* Item, FIntProperty* Amount)
{
    if (!Function || !Item || !Amount || Item->PropertyClass != UHorizonInventoryItemInstance::StaticClass()) { return false; }
    int32 Count = 0;
    for (TFieldIterator<FProperty> It(Function); It; ++It)
    {
        if (!It->HasAnyPropertyFlags(CPF_Parm)) { continue; }
        if (It->HasAnyPropertyFlags(CPF_ReturnParm)) { return false; }
        // This exact saved readonly object input has Kismet's const-reference parameter flags.
        if (*It == Item)
        {
            if (!It->HasAllPropertyFlags(CPF_ConstParm | CPF_OutParm | CPF_ReferenceParm)) { return false; }
        }
        else if (*It != Amount || It->HasAnyPropertyFlags(CPF_OutParm | CPF_ReferenceParm)) { return false; }
        ++Count;
    }
    return Count == 2;
}

struct FSaleFixture
{
    FWorldFixture World;
    UClass* StateClass = nullptr;
    FIntProperty* Currency = nullptr;
    UFunction* Sell = nullptr;
    FObjectPropertyBase* ItemParameter = nullptr;
    FIntProperty* AmountParameter = nullptr;
    UFunction* AddCurrency = nullptr;
    FIntProperty* AddAmount = nullptr;
    FMulticastDelegateProperty* CurrencyDelegate = nullptr;
    FHorizonGameItemDefinition Definition;
    double UnitPrice = 0.0;
    int32 UnitCredit = 0;
    int64 UnitWeight = 0;

    bool Initialize(FAutomationTestBase& Test)
    {
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.World"), World.Initialize())) { return false; }
        auto* Registries = UDataRegistrySubsystem::Get();
        if (!Test.TestNotNull(TEXT("SaleFixtureAdmission.RegistrySubsystem"), Registries)) { return false; }
        Registries->LoadRegistryPath(FSoftObjectPath(TEXT(
            "/Game/_HorizonRPGDemo/_Subsystem/GameItem/DataTable/DR_GameItem.DR_GameItem")));
        StateClass = LoadClass<APlayerState>(nullptr, TEXT(
            "/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Blueprint/GameMode/BP_Demo_PlayerState.BP_Demo_PlayerState_C"));
        if (!Test.TestNotNull(TEXT("SaleFixtureAdmission.ActualPlayerStateClass"), StateClass)) { return false; }
        Currency = FindFProperty<FIntProperty>(StateClass, TEXT("CatCoinAmount"));
        Sell = StateClass->FindFunctionByName(TEXT("SellItem"));
        ItemParameter = Sell ? FindFProperty<FObjectPropertyBase>(Sell, TEXT("InGameItemInstance")) : nullptr;
        AmountParameter = Sell ? FindFProperty<FIntProperty>(Sell, TEXT("InAmount")) : nullptr;
        AddCurrency = StateClass->FindFunctionByName(TEXT("AddCatCoin"));
        AddAmount = AddCurrency ? FindFProperty<FIntProperty>(AddCurrency, TEXT("InAmount")) : nullptr;
        CurrencyDelegate = FindFProperty<FMulticastDelegateProperty>(StateClass, TEXT("OnCatCoinAmountReplicatedEvent"));
        UFunction* Signature = CurrencyDelegate ? CurrencyDelegate->SignatureFunction.Get() : nullptr;
        auto* NotificationAmount = Signature ? FindFProperty<FIntProperty>(Signature, TEXT("InAmount")) : nullptr;
        auto* Observer = GetDefault<UHorizonDemoPurchaseCurrencyObserver>();
        UFunction* Handler = Observer->FindFunction(GET_FUNCTION_NAME_CHECKED(UHorizonDemoPurchaseCurrencyObserver, OnCurrencyChanged));
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.SavedPublicSignatures"), Currency && Sell && Sell->Script.Num() > 0
            && HasSellSignature(Sell, ItemParameter, AmountParameter) && AddCurrency && AddCurrency->Script.Num() > 0
            && AddAmount && HasOnlyInputParameters(AddCurrency, 1) && NotificationAmount
            && HasOnlyInputParameters(Signature, 1) && Handler && Signature->IsSignatureCompatibleWith(Handler))) { return false; }
        Definition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("HealingPotion01")));
        const FHorizonGameItemTableRow* Row = Definition.GetGameItemTableRow();
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.RealStackableDefinition"), Row && Row->MaxStackAmount >= 3)) { return false; }
        UnitPrice = UHorizonRPGDemoLibrary::GetItemPrice(Row->CustomDataFragments);
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.PositiveFiniteAuthoredPrice"), FMath::IsFinite(UnitPrice)
            && UnitPrice >= 2.0 && UnitPrice * 3.0 <= static_cast<double>(MAX_int32 - 100))) { return false; }
        // Preserve the authored SellItem rounding order, rather than purchase total-price rounding.
        UnitCredit = FMath::TruncToInt(UnitPrice / 2.0);
        const auto Weight = FHorizonGameItemInventoryDefinitionResolver::Resolve<FHorizonInventoryWeightTableRowFragment>(Definition);
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.RealWeightDefinition"), Weight.bValid && Weight.Fragment
            && Weight.Fragment->UnitWeightUnits >= 0 && Weight.Fragment->UnitWeightUnits <= MAX_int64 / Row->MaxStackAmount)) { return false; }
        UnitWeight = Weight.Fragment->UnitWeightUnits;
        return true;
    }

    FSnapshot Read(const FParticipant& Owner) const { return Snapshot(Owner.State, Currency, Owner.Slot, Definition); }

    bool CreateParticipant(FAutomationTestBase& Test, FParticipant& Out, int32 SeedAmount)
    {
        auto* Controller = World.World->SpawnActor<APlayerController>();
        FActorSpawnParameters Spawn;
        Spawn.Owner = Controller;
        Out.State = World.World->SpawnActor<APlayerState>(StateClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.RealOwnedPlayerState"), Controller && Out.State
            && Out.State->GetClass() == StateClass && Out.State->HasAuthority()
            && Out.State->GetOwningController() == Controller)) { return false; }
        Controller->SetPlayerState(Out.State);
        Out.Slot = UHorizonInventorySlotBasedLibrary::GetInventoryManager(Out.State);
        auto* Property = FindFProperty<FObjectPropertyBase>(StateClass, TEXT("HorizonInventorySlotBasedManager"));
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.OriginalAuthoredSlot"), Out.Slot && Property
            && Property->GetObjectPropertyValue_InContainer(Out.State) == Out.Slot
            && Out.State->FindComponentByClass<UHorizonInventorySlotBasedManagerComponent>() == Out.Slot
            && Out.Slot->GetOwner() == Out.State && Out.Slot->IsRegistered() && Controller->PlayerState == Out.State
            && (Out.Slot->GetItemInstanceClass() || Out.Slot->ItemInstanceClass.IsNull()))) { return false; }
        Out.OriginalFactoryClass = Out.Slot->GetItemInstanceClass();
        Out.Slot->InitInventorySlot(1, false);
        TArray<UHorizonInventoryItemInstance*> Empty;
        Out.Slot->GetItemInstances(Empty);
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.PublicEmptySlotSetup"), Empty.IsEmpty()
            && Out.Slot->GetInventorySlotSize() == 1)) { return false; }
        auto Policy = Out.Slot->GetInventoryWeightPolicy();
        Policy.bEnabled = true;
        Policy.bHasLimit = false;
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.PublicUnlimitedWeightSetup"),
            Out.Slot->SetInventoryWeightPolicyWithResult(Policy).IsCommitted())) { return false; }
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.PublicFactorySeedAdd"), Out.Slot->AddItem(Definition, SeedAmount, true, false))) { return false; }
        constexpr int32 InitialFunds = 100;
        const int64 Delta = static_cast<int64>(InitialFunds) - Currency->GetPropertyValue_InContainer(Out.State);
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.CurrencySetupRange"), Delta >= MIN_int32 && Delta <= MAX_int32)) { return false; }
        FStructOnScope Parameters(AddCurrency);
        AddAmount->SetPropertyValue_InContainer(Parameters.GetStructMemory(), static_cast<int32>(Delta));
        Out.State->ProcessEvent(AddCurrency, Parameters.GetStructMemory());
        const FSnapshot Before = Read(Out);
        DescribeSnapshot(Test, TEXT("SaleSetup"), Before);
        return Test.TestTrue(TEXT("SaleFixtureAdmission.SettledPublicSetup"), Before.bCanonical && Before.Quantity == SeedAmount
            && Before.Items.Num() == 1 && Before.Items[0].Amount == SeedAmount && Before.Currency == InitialFunds
            && Before.Weight.IsValid() && Before.Weight.CurrentWeightUnits == UnitWeight * SeedAmount
            && Out.Slot->GetItemInstanceClass() == Out.OriginalFactoryClass);
    }
};

bool RunAction(FAutomationTestBase& Test, FSaleFixture& Fixture, const FParticipant& Seller,
    UHorizonInventoryItemInstance* SuppliedItem, int32 Requested, bool bShouldSucceed, const TCHAR* Label,
    const FParticipant* ForeignOwner = nullptr)
{
    // Bind only after setup; every formal call has its own snapshots, receipt copy and subscriptions.
    const FSnapshot Before = Fixture.Read(Seller);
    const FSnapshot ForeignBefore = ForeignOwner ? Fixture.Read(*ForeignOwner) : FSnapshot{};
    const FHorizonInventoryOperationResult Previous = Seller.Slot->GetLastPublicRemoveResult();
    FObservation Observed;
    Observed.State = Seller.State;
    Observed.Slot = Seller.Slot;
    Observed.CurrencyDelegate = Fixture.CurrencyDelegate;
    Observed.CurrencyBinding.BindUFunction(Observed.Observer.Get(), GET_FUNCTION_NAME_CHECKED(UHorizonDemoPurchaseCurrencyObserver, OnCurrencyChanged));
    Fixture.CurrencyDelegate->AddDelegate(Observed.CurrencyBinding, Seller.State);
    Observed.InventoryBinding = Seller.Slot->OnInventoryOperationCommittedEventNative.AddLambda(
        [&](const FHorizonInventoryOperationResult& Result)
        {
            Observed.Receipts.Add(Result);
            Observed.AtCommit.Add(Fixture.Read(Seller));
            Observed.Observer->EventOrder.Add(TEXT("InventoryCommitted"));
        });
    // A second observer also detects unexpected mutations/credits to the actual foreign owner.
    FObservation ForeignObserved;
    if (ForeignOwner)
    {
        ForeignObserved.State = ForeignOwner->State;
        ForeignObserved.Slot = ForeignOwner->Slot;
        ForeignObserved.CurrencyDelegate = Fixture.CurrencyDelegate;
        ForeignObserved.CurrencyBinding.BindUFunction(ForeignObserved.Observer.Get(), GET_FUNCTION_NAME_CHECKED(UHorizonDemoPurchaseCurrencyObserver, OnCurrencyChanged));
        Fixture.CurrencyDelegate->AddDelegate(ForeignObserved.CurrencyBinding, ForeignOwner->State);
        ForeignObserved.InventoryBinding = ForeignOwner->Slot->OnInventoryOperationCommittedEventNative.AddLambda(
            [&](const FHorizonInventoryOperationResult& Result) { ForeignObserved.Receipts.Add(Result); });
    }
    FStructOnScope Parameters(Fixture.Sell);
    Fixture.ItemParameter->SetObjectPropertyValue_InContainer(Parameters.GetStructMemory(), SuppliedItem);
    Fixture.AmountParameter->SetPropertyValue_InContainer(Parameters.GetStructMemory(), Requested);
    Seller.State->ProcessEvent(Fixture.Sell, Parameters.GetStructMemory()); // The actual saved public consumer.
    const FHorizonInventoryOperationResult Result = Seller.Slot->GetLastPublicRemoveResult();
    const FSnapshot After = Fixture.Read(Seller);
    const bool bFreshResult = Result.OperationId.IsValid() && Result.OperationId != Previous.OperationId;
    DescribeSnapshot(Test, *FString::Printf(TEXT("Sale.%s.Before"), Label), Before);
    DescribeSnapshot(Test, *FString::Printf(TEXT("Sale.%s.After"), Label), After);
    Test.AddInfo(FString::Printf(TEXT("SaleObserved case=%s suppliedId=%s requested=%d unitPrice=%.9g unitCredit=%d freshRemove=%d previousOperationId=%s operationId=%s operation=%d status=%d error=%d resultRequested=%d accepted=%d remainder=%d deltas=%d commits=%d currencyNotifications=%d dispatch=%s"),
        Label, *SuppliedItem->GetInstanceId().ToString(), Requested, Fixture.UnitPrice, Fixture.UnitCredit,
        bFreshResult, *Previous.OperationId.ToString(), *Result.OperationId.ToString(), static_cast<int32>(Result.Operation), static_cast<int32>(Result.Status),
        static_cast<int32>(Result.Error), Result.RequestedAmount, Result.AcceptedAmount, Result.RemainderAmount, Result.ItemDeltas.Num(),
        Observed.Receipts.Num(), Observed.Observer->ObservedBalances.Num(), bFreshResult ? TEXT("TypedResult") : TEXT("None/NotDispatched; no rejection inferred")));
    for (const auto& Delta : Result.ItemDeltas)
    {
        Test.AddInfo(FString::Printf(TEXT("SaleRemoveDelta case=%s item=%s id=%s beforeManager=%s afterManager=%s beforeAmount=%d afterAmount=%d beforeCells=%d afterCells=%d"),
            Label, *GetNameSafe(Delta.Item.Get()), *Delta.ItemInstanceId.ToString(), *GetNameSafe(Delta.BeforeInventory.Get()),
            *GetNameSafe(Delta.AfterInventory.Get()), Delta.BeforeAmount, Delta.AfterAmount, Delta.BeforeSlotIDs.Num(), Delta.AfterSlotIDs.Num()));
    }
    bool bPassed = Test.TestTrue(TEXT("SalePolicy.CanonicalFactoryAndWeight"), After.bCanonical && After.Weight.IsValid()
        && After.Weight.CurrentWeightUnits == Fixture.UnitWeight * After.Quantity
        && Seller.Slot->GetItemInstanceClass() == Seller.OriginalFactoryClass && After.Capacity == Before.Capacity);
    bPassed &= Test.TestTrue(TEXT("SalePolicy.FreshPublicRemoveResult"), bFreshResult);
    if (bFreshResult)
    {
        bPassed &= Test.TestTrue(TEXT("SalePolicy.ActualRemoveRequest"), Result.Operation == EHorizonInventoryOperationType::Remove
            && (Requested <= 0 || Result.RequestedAmount == Requested));
    }
    if (bShouldSucceed)
    {
        const int32 ExpectedQuantity = Before.Quantity - Requested;
        const int32 ExpectedFunds = Before.Currency + Requested * Fixture.UnitCredit;
        bPassed &= Test.TestEqual(TEXT("SalePolicy.Success.CompleteQuantity"), After.Quantity, ExpectedQuantity);
        bPassed &= Test.TestEqual(TEXT("SalePolicy.Success.PreservedSaleCredit"), After.Currency, ExpectedFunds);
        bPassed &= Test.TestEqual(TEXT("SalePolicy.Success.OneInventoryCommit"), Observed.Receipts.Num(), 1);
        bPassed &= Test.TestEqual(TEXT("SalePolicy.Success.OneCurrencyNotification"), Observed.Observer->ObservedBalances.Num(), 1);
        bPassed &= Test.TestTrue(TEXT("SalePolicy.Success.CommitThenCurrency"),
            Observed.Observer->EventOrder == TArray<FName>{TEXT("InventoryCommitted"), TEXT("CurrencyChanged")});
        bPassed &= Test.TestTrue(TEXT("SalePolicy.Success.FullTypedRemove"), bFreshResult
            && Result.Status == EHorizonInventoryOperationStatus::Committed && Result.Error == EHorizonInventoryOperationError::None
            && Result.AcceptedAmount == Requested && Result.RemainderAmount == 0 && Result.ItemDeltas.Num() == 1);
        if (Observed.Observer->ObservedBalances.Num() == 1)
        {
            bPassed &= Test.TestEqual(TEXT("SalePolicy.Success.NotificationIsResultingBalance"), Observed.Observer->ObservedBalances[0], ExpectedFunds);
        }
        if (Observed.Receipts.Num() == 1 && Observed.AtCommit.Num() == 1)
        {
            const auto& Commit = Observed.AtCommit[0];
            bPassed &= Test.TestTrue(TEXT("SalePolicy.Success.InventorySettledBeforeCredit"), Commit.bCanonical
                && Commit.Quantity == ExpectedQuantity && Commit.Currency == Before.Currency && Commit.Items == After.Items
                && Commit.Weight.IsValid() && Commit.Weight.CurrentWeightUnits == After.Weight.CurrentWeightUnits
                && Observed.Receipts[0].OperationId == Result.OperationId
                && Observed.Receipts[0].Status == Result.Status && Observed.Receipts[0].AcceptedAmount == Requested);
        }
        if (Before.Items.Num() == 1 && Result.ItemDeltas.Num() == 1)
        {
            const auto& Prior = Before.Items[0];
            const auto& Delta = Result.ItemDeltas[0];
            bPassed &= Test.TestTrue(TEXT("SalePolicy.Success.ReceiptMatchesSuppliedIdentityAndPlacement"), SuppliedItem == Prior.Object
                && Delta.Item == SuppliedItem && Delta.ItemInstanceId == Prior.Id && Delta.BeforeInventory == Seller.Slot
                && Delta.BeforeSlotIDs == Prior.Slots && Delta.BeforeAmount == Prior.Amount && Delta.AfterAmount == ExpectedQuantity);
            if (ExpectedQuantity > 0)
            {
                bPassed &= Test.TestTrue(TEXT("SalePolicy.Success.SurvivingStackIdentityCustodyPlacement"), After.Items.Num() == 1
                    && After.Items[0].Object == Prior.Object && After.Items[0].Id == Prior.Id && After.Items[0].Slots == Prior.Slots
                    && After.Items[0].Anchor == Prior.Anchor && After.Items[0].Amount == ExpectedQuantity
                    && Delta.AfterInventory == Seller.Slot && Delta.AfterSlotIDs == Prior.Slots);
            }
            else
            {
                bPassed &= Test.TestTrue(TEXT("SalePolicy.Success.FullRetirement"), After.Items.IsEmpty()
                    && !Seller.Slot->ContainItemInstance(SuppliedItem) && !Seller.Slot->GetInventoryItemPlacement(SuppliedItem).IsPlaced()
                    && SuppliedItem->GetGameItemAmount() == 0 && SuppliedItem->GetInventoryManager() == nullptr
                    && SuppliedItem->GetOccupiedInventorySlotID() == INDEX_NONE && SuppliedItem->GetOccupiedInventorySlotIDs().IsEmpty()
                    && Delta.AfterInventory == nullptr && Delta.AfterSlotIDs.IsEmpty());
            }
        }
    }
    else
    {
        bPassed &= Test.TestTrue(TEXT("SalePolicy.Rejection.InventoryCurrencyIdentityCustodyPlacementWeightUnchanged"), After == Before);
        bPassed &= Test.TestEqual(TEXT("SalePolicy.Rejection.NoInventoryCommit"), Observed.Receipts.Num(), 0);
        bPassed &= Test.TestEqual(TEXT("SalePolicy.Rejection.NoCurrencyNotification"), Observed.Observer->ObservedBalances.Num(), 0);
        bPassed &= Test.TestTrue(TEXT("SalePolicy.Rejection.NoBusinessEvents"), Observed.Observer->EventOrder.IsEmpty());
        // Inspect the actual copied result; missing notifications alone never establish rejection.
        bPassed &= Test.TestTrue(TEXT("SalePolicy.Rejection.TruthfulTypedRejection"), bFreshResult
            && Result.Status == EHorizonInventoryOperationStatus::Rejected && !Result.IsCommitted()
            && Result.Error != EHorizonInventoryOperationError::None && Result.AcceptedAmount == 0 && Result.ItemDeltas.IsEmpty());
    }
    if (ForeignOwner)
    {
        const FSnapshot ForeignAfter = Fixture.Read(*ForeignOwner);
        DescribeSnapshot(Test, TEXT("SaleForeign.Before"), ForeignBefore);
        DescribeSnapshot(Test, TEXT("SaleForeign.After"), ForeignAfter);
        bPassed &= Test.TestTrue(TEXT("SalePolicy.ForeignOwner.Unchanged"), ForeignAfter == ForeignBefore
            && ForeignAfter.bCanonical && ForeignOwner->Slot->GetItemInstanceClass() == ForeignOwner->OriginalFactoryClass);
        bPassed &= Test.TestEqual(TEXT("SalePolicy.ForeignOwner.NoInventoryCommit"), ForeignObserved.Receipts.Num(), 0);
        bPassed &= Test.TestEqual(TEXT("SalePolicy.ForeignOwner.NoCurrencyNotification"), ForeignObserved.Observer->ObservedBalances.Num(), 0);
    }
    return bPassed;
}

bool RunCase(FAutomationTestBase& Test, ECase Case)
{
    FSaleFixture Fixture;
    if (!Fixture.Initialize(Test)) { return false; }
    FParticipant Seller;
    const int32 Seed = Case == ECase::SingleRetirement || Case == ECase::RetiredStaleReplacement ? 1
        : Case == ECase::InsufficientQuantity ? 2 : 3;
    if (!Fixture.CreateParticipant(Test, Seller, Seed)) { return false; }
    TStrongObjectPtr<UHorizonInventoryItemInstance> Item(Seller.Slot->GetItemInstanceBySlotID(0));
    if (!Test.TestNotNull(TEXT("SaleFixtureAdmission.FactoryItem"), Item.Get())) { return false; }
    if (Case == ECase::ForeignSlotAlias)
    {
        FParticipant Foreign;
        if (!Fixture.CreateParticipant(Test, Foreign, 3)) { return false; }
        auto* ForeignItem = Foreign.Slot->GetItemInstanceBySlotID(0);
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.RealForeignSlotAlias"), Foreign.State != Seller.State
            && Foreign.Slot != Seller.Slot && ForeignItem && ForeignItem != Item.Get()
            && ForeignItem->GetInstanceId() != Item->GetInstanceId()
            && ForeignItem->GetInventoryManager() == Foreign.Slot && Item->GetInventoryManager() == Seller.Slot
            && ForeignItem->GetOccupiedInventorySlotID() == Item->GetOccupiedInventorySlotID())) { return false; }
        return RunAction(Test, Fixture, Seller, ForeignItem, 1, false, TEXT("ForeignSlotAlias"), &Foreign);
    }
    if (Case == ECase::RetiredStaleReplacement)
    {
        // Setup uses public Remove/Add; the retained old object is not an invented replacement fixture.
        FHorizonInventoryRemoveItemParam Parameters;
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.PublicRetirementSetup"), Seller.Slot->RemoveItemWithParam(Item.Get(), 1, Parameters))) { return false; }
        const FHorizonInventoryOperationResult SetupRemoval = Seller.Slot->GetLastPublicRemoveResult();
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.PublicReplacementSetup"), SetupRemoval.IsCommitted()
            && Seller.Slot->AddItem(Fixture.Definition, 1, true, false))) { return false; }
        auto* Replacement = Seller.Slot->GetItemInstanceBySlotID(0);
        const FSnapshot Settled = Fixture.Read(Seller);
        if (!Test.TestTrue(TEXT("SaleFixtureAdmission.RealRetiredItemAndReplacement"), IsValid(Item.Get())
            && !Seller.Slot->ContainItemInstance(Item.Get()) && !Seller.Slot->GetInventoryItemPlacement(Item.Get()).IsPlaced()
            && Replacement && Replacement != Item.Get() && Replacement->GetInstanceId() != Item->GetInstanceId()
            && Settled.bCanonical && Settled.Quantity == 1 && Settled.Weight.IsValid()
            && Settled.Weight.CurrentWeightUnits == Fixture.UnitWeight)) { return false; }
        return RunAction(Test, Fixture, Seller, Item.Get(), 1, false, TEXT("RetiredStaleReplacement"));
    }
    if (Case == ECase::InvalidQuantity)
    {
        const bool bZero = RunAction(Test, Fixture, Seller, Item.Get(), 0, false, TEXT("InvalidQuantity.Zero"));
        const bool bNegative = RunAction(Test, Fixture, Seller, Item.Get(), -1, false, TEXT("InvalidQuantity.Negative"));
        return bZero && bNegative;
    }
    if (Case == ECase::RepeatedValidSale)
    {
        const bool bFirst = RunAction(Test, Fixture, Seller, Item.Get(), 1, true, TEXT("RepeatedValidSale.First"));
        const bool bSecond = RunAction(Test, Fixture, Seller, Item.Get(), 1, true, TEXT("RepeatedValidSale.Second"));
        const bool bOver = RunAction(Test, Fixture, Seller, Item.Get(), 2, false, TEXT("RepeatedValidSale.OverRequest"));
        return bFirst && bSecond && bOver;
    }
    const int32 Requested = Case == ECase::MultiWithinStack ? 2 : Case == ECase::InsufficientQuantity ? 3 : 1;
    return RunAction(Test, Fixture, Seller, Item.Get(), Requested, Case != ECase::InsufficientQuantity,
        Case == ECase::MultiWithinStack ? TEXT("MultiWithinStack") : Case == ECase::InsufficientQuantity ? TEXT("InsufficientQuantity") : TEXT("SingleRetirement"));
}
}

#define HRR_SALE_TEST(Type, Name, CaseName) \
    IMPLEMENT_SIMPLE_AUTOMATION_TEST(Type, "Plugin.HorizonRPGDemo.Sale." Name, HorizonDemoPurchaseTest::Flags) \
    bool Type::RunTest(const FString& Parameters) \
    { return HorizonDemoSaleTest::RunCase(*this, HorizonDemoSaleTest::ECase::CaseName); }

HRR_SALE_TEST(FHorizonDemoSaleSingleTest, "SingleRetirement", SingleRetirement)
HRR_SALE_TEST(FHorizonDemoSaleMultiTest, "MultiWithinStack", MultiWithinStack)
HRR_SALE_TEST(FHorizonDemoSaleInsufficientTest, "InsufficientQuantity", InsufficientQuantity)
HRR_SALE_TEST(FHorizonDemoSaleInvalidTest, "InvalidQuantity", InvalidQuantity)
HRR_SALE_TEST(FHorizonDemoSaleForeignTest, "ForeignSlotAlias", ForeignSlotAlias)
HRR_SALE_TEST(FHorizonDemoSaleStaleTest, "RetiredStaleReplacement", RetiredStaleReplacement)
HRR_SALE_TEST(FHorizonDemoSaleRepeatedTest, "RepeatedValidSale", RepeatedValidSale)

#undef HRR_SALE_TEST
#endif
