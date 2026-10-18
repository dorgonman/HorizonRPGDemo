// Runtime consumer evidence also runs against cooked content in packaged Gauntlet.
#if WITH_DEV_AUTOMATION_TESTS

#include "HorizonRPGDemoHealthAdmissionAction.h"
#include "HorizonRPGDemoLibrary.h"
#include "DataTable/HorizonInventoryWeightTableRowFragment.h"

#include "AbilitySystemComponent.h"
#include "Component/HorizonInventoryGridBasedManagerComponent.h"
#include "DataTable/HorizonGameItemTableRow.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/HorizonRPGDemoCharacter.h"
#include "HorizonGameItem.h"
#include "HorizonGameItemLibrary.h"
#include "HorizonInventoryConsumableOperation.h"
#include "HorizonInventoryGridBasedItemInstance.h"
#include "HorizonRPGDemoAttributeSet.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "Type/HorizonGameItemData.h"

namespace
{
const TCHAR* PotionTablePath = TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/DataTable/DT_ConsumeItem_Potion");

class FDemoPotionFixture
{
public:
    bool Initialize(int32 Amount = 3)
    {
        Table = LoadObject<UDataTable>(nullptr, PotionTablePath);
        if (!Table || !Table->FindRow<FHorizonGameItemTableRow>(TEXT("HealingPotion01"), TEXT("DemoPotionTest")))
        {
            return false;
        }
        World = UWorld::CreateWorld(EWorldType::Game, false);
        if (!World || !GEngine) { return false; }
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        World->InitializeActorsForPlay(FURL{});
        World->BeginPlay();
        Target = World->SpawnActor<AHorizonRPGDemoCharacter>();
        if (!Target || !Target->HasAuthority()) { return false; }
        AbilitySystem = Target->GetAbilitySystemComponent();
        if (!AbilitySystem) { return false; }
        AbilitySystem->InitAbilityActorInfo(Target, Target);
        Attributes = Target->GetOrCreateRPGDemoAttributeSet();
        if (!Attributes) { return false; }
        AbilitySystem->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetMaxHealthAttribute(), 100.0f);
        AbilitySystem->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetHealthAttribute(), 40.0f);
        Attributes->SetAlive(true);
        Inventory = NewObject<UHorizonInventoryGridBasedManagerComponent>(Target);
        Target->AddInstanceComponent(Inventory);
        Inventory->RegisterComponent();
        Inventory->InitInventoryGrid(FHorizonInventoryGridBasedGridSize(4, 4), false);
        FHorizonGameItemDefinition Definition;
        Definition.RegistryId.ItemName = TEXT("HealingPotion01");
        Item = Cast<UHorizonInventoryGridBasedItemInstance>(Inventory->CreateInventoryItemInstance(
            UHorizonInventoryGridBasedItemInstance::StaticClass(), Definition, false));
        if (!Item) { return false; }
        Item->SetGameItemAmount(Amount);
        if (!Inventory->AddItemInstanceAtSlotID(0, Item)) { return false; }
        Request.OperationId = FGuid::NewGuid();
        Request.SourceItem = Item;
        Request.ItemTarget.SetObject(Target);
        Request.ItemTarget.SetInterface(Target);
        Request.Quantity = 1;
        return true;
    }

    ~FDemoPotionFixture()
    {
        if (!World) { return; }
        World->EndPlay(EEndPlayReason::Quit);
        if (GEngine) { GEngine->DestroyWorldContext(World); }
        World->DestroyWorld(false);
    }

    UWorld* World = nullptr;
    UDataTable* Table = nullptr;
    AHorizonRPGDemoCharacter* Target = nullptr;
    UAbilitySystemComponent* AbilitySystem = nullptr;
    UHorizonRPGDemoAttributeSet* Attributes = nullptr;
    UHorizonInventoryGridBasedManagerComponent* Inventory = nullptr;
    UHorizonInventoryGridBasedItemInstance* Item = nullptr;
    FHorizonInventoryConsumableOperationRequest Request;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonCanonicalPriceDemoTest,
    "Plugin.HorizonRPGDemo.DefinitionNormalization.CanonicalPrice",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)

bool FHorizonCanonicalPriceDemoTest::RunTest(const FString& Parameters)
{
    TArray<FInstancedStruct> Fragments;
    TestEqual(TEXT("Missing optional price returns zero"), UHorizonRPGDemoLibrary::GetItemPrice(Fragments), 0.0f);
    FHorizonRPGDemoGameItemTableRowFragment Price;
    Price.ItemPrice = 73.0f;
    Fragments.Add(FInstancedStruct::Make(Price));
    TestEqual(TEXT("Unique canonical price is retained"), UHorizonRPGDemoLibrary::GetItemPrice(Fragments), 73.0f);
    FHorizonRPGDemoGameItemTableRowFragment Cast;
    TestTrue(TEXT("Single-entry casting utility remains available"), UHorizonRPGDemoLibrary::GetItemFragment(Fragments[0], Cast));
    TestEqual(TEXT("Casting retains the same authored value"), Cast.ItemPrice, 73.0f);
    Price.ItemPrice = 41.0f;
    Fragments.Add(FInstancedStruct::Make(Price));
    TestEqual(TEXT("Duplicate singleton prices do not select precedence"), UHorizonRPGDemoLibrary::GetItemPrice(Fragments), 0.0f);
    TestEqual(TEXT("First conflicting value is unchanged"), Fragments[0].Get<FHorizonRPGDemoGameItemTableRowFragment>().ItemPrice, 73.0f);
    TestEqual(TEXT("Second conflicting value is unchanged"), Fragments[1].Get<FHorizonRPGDemoGameItemTableRowFragment>().ItemPrice, 41.0f);
    Fragments.SetNum(1);
    Fragments.AddDefaulted();
    TestEqual(TEXT("Malformed empty entry rejects the collection"), UHorizonRPGDemoLibrary::GetItemPrice(Fragments), 0.0f);
    Fragments.SetNum(1);
    Fragments.Add(FInstancedStruct::Make<FHorizonInventoryWeightTableRowFragment>());
    TestEqual(TEXT("Inventory data cannot enter the custom-fragment family"), UHorizonRPGDemoLibrary::GetItemPrice(Fragments), 0.0f);
    TestEqual(TEXT("Invalid family rejection leaves both entries intact"), Fragments.Num(), 2);
    return true;
}

BEGIN_DEFINE_SPEC(FHorizonOrderedItemActionsDemoSpec,
    "Project.HorizonRPGDemo.ItemAction.OrderedCompositePotion",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)
END_DEFINE_SPEC(FHorizonOrderedItemActionsDemoSpec)

void FHorizonOrderedItemActionsDemoSpec::Define()
{
    It("loads the authored external admission then GAS sequence and preserves serialization order", [this]()
    {
        UDataTable* Table = LoadObject<UDataTable>(nullptr, PotionTablePath);
        const FHorizonGameItemTableRow* Row = Table ? Table->FindRow<FHorizonGameItemTableRow>(
            TEXT("HealingPotion01"), TEXT("OrderedPotionSerialization")) : nullptr;
        if (!TestNotNull(TEXT("Shipped HealingPotion01 row loads"), Row)) { return; }
        if (!TestEqual(TEXT("Shipped potion has two real authored steps"), Row->ActionSequence.Num(), 2)) { return; }
        TestTrue(TEXT("First step is the external project health contract"),
            Row->ActionSequence[0].ActionType == UHorizonRPGDemoHealthAdmissionAction::StaticClass());
        TestTrue(TEXT("First step has exact project parameters"),
            Row->ActionSequence[0].Parameters.GetScriptStruct() == FHorizonRPGDemoHealthAdmissionParameters::StaticStruct());
        TestTrue(TEXT("Final step is core GAS"),
            Row->ActionSequence[1].ActionType == UHorizonGameItemUseAction_ApplyGAS::StaticClass());
        const auto* Gas = Row->ActionSequence[1].Parameters.GetPtr<FHorizonGameItemGASActionParameters>();
        TestTrue(TEXT("Final GAS preserves the shipped healing effect"), Gas && Gas->AbilityEffectDatas.Num() == 1
            && Gas->AbilityEffectDatas[0].EffectClassPath.ToString().Contains(TEXT("GE_ConsumeItem_Potion_Heal")));
        FHorizonGameItemTableRow Saved = *Row;
        TArray<uint8> Bytes;
        FMemoryWriter Writer(Bytes);
        FObjectAndNameAsStringProxyArchive SaveArchive(Writer, false);
        FHorizonGameItemTableRow::StaticStruct()->SerializeItem(SaveArchive, &Saved, nullptr);
        FHorizonGameItemTableRow Restored;
        FMemoryReader Reader(Bytes);
        FObjectAndNameAsStringProxyArchive LoadArchive(Reader, true);
        FHorizonGameItemTableRow::StaticStruct()->SerializeItem(LoadArchive, &Restored, nullptr);
        TestEqual(TEXT("Restored step count"), Restored.ActionSequence.Num(), 2);
        if (Restored.ActionSequence.Num() == 2)
        {
            for (int32 Index = 0; Index < 2; ++Index)
            {
                TestTrue(TEXT("Author-defined position and typed payload survive serialization"),
                    Restored.ActionSequence[Index].ActionType == Row->ActionSequence[Index].ActionType
                    && Restored.ActionSequence[Index].Parameters == Row->ActionSequence[Index].Parameters);
            }
        }
    });

    It("uses the public inventory entry and heals once while reserving quantity through reentry", [this]()
    {
        FDemoPotionFixture Fixture;
        if (!TestTrue(TEXT("Authoritative Demo potion fixture initializes"), Fixture.Initialize())) { return; }
        int32 SuccessEvents = 0;
        int32 AmountEvents = 0;
        int32 HealthEvents = 0;
        int32 PublishedSourceAmount = INDEX_NONE;
        float PublishedHealth = -1.0f;
        EHorizonGameItemActionOutcome ReentryOutcome = EHorizonGameItemActionOutcome::Committed;
        Fixture.Inventory->OnUseItemEventNative.AddLambda(
            [&Fixture, &SuccessEvents, &PublishedSourceAmount, &PublishedHealth](
                bool Success, int32 Slot, const FHorizonGameItemDefinition& Definition)
            {
                if (Success)
                {
                    ++SuccessEvents;
                    PublishedSourceAmount = Fixture.Item->GetGameItemAmount();
                    PublishedHealth = Fixture.Attributes->GetHealth();
                }
            });
        Fixture.Item->OnGameItemAmountChangedEventNative.AddLambda(
            [&AmountEvents](int32 Before, int32 After) { ++AmountEvents; });
        const FDelegateHandle HealthDelegate = Fixture.AbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UHorizonRPGDemoAttributeSet::GetHealthAttribute()).AddLambda(
                [&Fixture, &HealthEvents, &ReentryOutcome](const FOnAttributeChangeData& Data)
                {
                    ++HealthEvents;
                    ReentryOutcome = Fixture.Inventory->ExecuteConsumableItemOperation(Fixture.Request).Outcome;
                    // Source setters are protected while the same operation owns its reservation.
                    Fixture.Item->SetGameItemAmount(99);
                });
        const auto Result = Fixture.Inventory->ExecuteConsumableItemOperation(Fixture.Request);
        Fixture.AbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UHorizonRPGDemoAttributeSet::GetHealthAttribute()).Remove(HealthDelegate);
        TestEqual(TEXT("Public composite operation commits"), Result.Outcome, EHorizonGameItemActionOutcome::Committed);
        TestEqual(TEXT("Real shipped potion heals ten health"), Fixture.Attributes->GetHealth(), 50.0f);
        TestEqual(TEXT("Quantity finalizes once after both steps"), Fixture.Item->GetGameItemAmount(), 2);
        TestEqual(TEXT("One source amount event"), AmountEvents, 1);
        TestEqual(TEXT("One health callback"), HealthEvents, 1);
        TestEqual(TEXT("One formal successful use event"), SuccessEvents, 1);
        TestEqual(TEXT("Formal success observes finalized quantity"), PublishedSourceAmount, 2);
        TestEqual(TEXT("Formal success observes completed healing"), PublishedHealth, 50.0f);
        TestEqual(TEXT("In-flight callback cannot report success"), ReentryOutcome, EHorizonGameItemActionOutcome::Rejected);
        TestTrue(TEXT("Execution record confirms final consumption"), Result.ActiveEffectHandle.ExecutionRecord.bConsumed);
        TestEqual(TEXT("Both authored steps are represented"), Result.ActiveEffectHandle.ExecutionRecord.ActionSteps.Num(), 2);
        for (const auto& Step : Result.ActiveEffectHandle.ExecutionRecord.ActionSteps)
        {
            TestTrue(TEXT("Each authored step validated and executed"), Step.bValidated && Step.bExecuted);
        }
        const auto Duplicate = Fixture.Inventory->ExecuteConsumableItemOperation(Fixture.Request);
        TestEqual(TEXT("Terminal duplicate returns the committed receipt"), Duplicate.Outcome, EHorizonGameItemActionOutcome::Committed);
        TestEqual(TEXT("Duplicate does not heal again"), Fixture.Attributes->GetHealth(), 50.0f);
        TestEqual(TEXT("Duplicate does not consume again"), Fixture.Item->GetGameItemAmount(), 2);
        TestEqual(TEXT("Duplicate publishes no new event"), SuccessEvents, 1);
        FHorizonInventoryConsumableOperationResult Retained;
        TestTrue(TEXT("Public receipt readback exists"),
            Fixture.Inventory->GetConsumableItemOperationResult(Fixture.Request.OperationId, Retained));
        TestEqual(TEXT("Retained receipt is committed"), Retained.Outcome, EHorizonGameItemActionOutcome::Committed);
    });

    It("rejects a full-health target before GAS quantity or successful use publication", [this]()
    {
        FDemoPotionFixture Fixture;
        if (!TestTrue(TEXT("Demo potion fixture initializes"), Fixture.Initialize())) { return; }
        Fixture.AbilitySystem->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetHealthAttribute(), 100.0f);
        int32 UseEvents = 0;
        int32 AmountEvents = 0;
        int32 HealthEvents = 0;
        Fixture.Inventory->OnUseItemEventNative.AddLambda(
            [&UseEvents](bool Success, int32 Slot, const FHorizonGameItemDefinition& Definition) { ++UseEvents; });
        Fixture.Item->OnGameItemAmountChangedEventNative.AddLambda(
            [&AmountEvents](int32 Before, int32 After) { ++AmountEvents; });
        const FDelegateHandle HealthDelegate = Fixture.AbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UHorizonRPGDemoAttributeSet::GetHealthAttribute()).AddLambda(
                [&HealthEvents](const FOnAttributeChangeData& Data) { ++HealthEvents; });
        const auto Result = Fixture.Inventory->ExecuteConsumableItemOperation(Fixture.Request);
        Fixture.AbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UHorizonRPGDemoAttributeSet::GetHealthAttribute()).Remove(HealthDelegate);
        TestEqual(TEXT("Meaningful project validation rejects"), Result.Outcome, EHorizonGameItemActionOutcome::Rejected);
        TestTrue(TEXT("Failure explains full target health"), Result.Reason.Contains(TEXT("full health")));
        TestEqual(TEXT("No healing effect applied"), Fixture.Attributes->GetHealth(), 100.0f);
        TestEqual(TEXT("No source quantity deduction"), Fixture.Item->GetGameItemAmount(), 3);
        TestEqual(TEXT("No formal use event"), UseEvents, 0);
        TestEqual(TEXT("No source amount event"), AmountEvents, 0);
        TestEqual(TEXT("No health callback"), HealthEvents, 0);
        TestFalse(TEXT("Rejected operation never starts mutation"), Result.ActiveEffectHandle.ExecutionRecord.bStarted);
        TestFalse(TEXT("Rejected operation never marks consumption"), Result.ActiveEffectHandle.ExecutionRecord.bConsumed);
    });

    It("prepares full-stack removal before final irreversible healing", [this]()
    {
        FDemoPotionFixture Fixture;
        if (!TestTrue(TEXT("Single-item Demo potion fixture initializes"), Fixture.Initialize(1))) { return; }
        const auto Result = Fixture.Inventory->ExecuteConsumableItemOperation(Fixture.Request);
        TestEqual(TEXT("Full-stack operation commits"), Result.Outcome, EHorizonGameItemActionOutcome::Committed);
        TestEqual(TEXT("Final healing occurred"), Fixture.Attributes->GetHealth(), 50.0f);
        TestEqual(TEXT("Source quantity finalizes to zero"), Fixture.Item->GetGameItemAmount(), 0);
        TestFalse(TEXT("Prepared full-stack removal retires inventory custody"), Fixture.Inventory->ContainItemInstance(Fixture.Item));
        const auto Duplicate = Fixture.Inventory->ExecuteConsumableItemOperation(Fixture.Request);
        TestEqual(TEXT("Removed source retains duplicate receipt"), Duplicate.Outcome, EHorizonGameItemActionOutcome::Committed);
        TestEqual(TEXT("Removed source is not healed twice"), Fixture.Attributes->GetHealth(), 50.0f);
    });

    It("rejects direct consumable use from a real committed public inventory drop", [this]()
    {
        FDemoPotionFixture Fixture;
        if (!TestTrue(TEXT("Two-item Demo potion fixture initializes"), Fixture.Initialize(2))) { return; }
        // The shipped potion has no actor class. Use the existing class-resolution
        // test seam, while the public drop still performs preparation and custody commit.
        Fixture.Inventory->SetFullItemDropActorClassForAutomationTest(AHorizonGameItem::StaticClass());
        AHorizonGameItem* Dropped = nullptr;
        int32 DropEvents = 0;
        const FDelegateHandle DropDelegate = Fixture.Inventory->OnDropItemEventNative.AddLambda(
            [&Dropped, &DropEvents](AHorizonGameItem* Actor) { Dropped = Actor; ++DropEvents; });
        const bool bDropped = Fixture.Inventory->DropItemInstance(Fixture.Item);
        Fixture.Inventory->OnDropItemEventNative.Remove(DropDelegate);
        if (!TestTrue(TEXT("Public inventory drop commits"), bDropped)
            || !TestNotNull(TEXT("Committed drop publishes the real actor"), Dropped)) { return; }
        TestEqual(TEXT("One committed drop event"), DropEvents, 1);
        TestTrue(TEXT("Dropped actor is authoritative"), Dropped->HasAuthority());
        TestFalse(TEXT("Dropped actor completed preparation"), Dropped->IsPreparingDrop());
        TestTrue(TEXT("Dropped actor owns the canonical potion source"),
            Dropped->GetGameItemInstance() == Fixture.Item && Fixture.Item->GetOuter() == Dropped);
        TestFalse(TEXT("Committed drop removes inventory custody"), Fixture.Inventory->ContainItemInstance(Fixture.Item));
        TestEqual(TEXT("Drop preserves both potions"), Fixture.Item->GetGameItemAmount(), 2);

        int32 UseEvents = 0;
        int32 AmountEvents = 0;
        int32 HealthEvents = 0;
        const FDelegateHandle UseDelegate = Fixture.Inventory->OnUseItemEventNative.AddLambda(
            [&UseEvents](bool Success, int32 Slot, const FHorizonGameItemDefinition& Definition) { ++UseEvents; });
        const FDelegateHandle AmountDelegate = Fixture.Item->OnGameItemAmountChangedEventNative.AddLambda(
            [&AmountEvents](int32 Before, int32 After) { ++AmountEvents; });
        const FDelegateHandle HealthDelegate = Fixture.AbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UHorizonRPGDemoAttributeSet::GetHealthAttribute()).AddLambda(
                [&HealthEvents](const FOnAttributeChangeData& Data) { ++HealthEvents; });
        TScriptInterface<IHorizonGameItemContextInterface> ActorOwner;
        ActorOwner.SetObject(Dropped);
        ActorOwner.SetInterface(Dropped);
        const FHorizonGameItemDefinition Definition = Fixture.Item->GetGameItemDefinition();
        TestFalse(TEXT("Committed consumable actor cannot advertise unreserved use"),
            Dropped->CanUseItem(Fixture.Request.ItemTarget));
        TestEqual(TEXT("Actor use rejects before any consumable action"),
            Dropped->UseItem(Fixture.Request.ItemTarget), EHorizonGameItemActionOutcome::Rejected);
        FHorizonGameItemActiveEffectHandle BlueprintResult;
        TestFalse(TEXT("Blueprint library use cannot bypass dropped-source consumption"),
            UHorizonGameItemLibrary::UseItem(ActorOwner, Definition, Fixture.Request.ItemTarget, BlueprintResult));
        FHorizonGameItemActiveEffectHandle SourceResult;
        TestFalse(TEXT("Explicit dropped source cannot bypass its resource owner"),
            UHorizonGameItemLibrary::UseItemWithSource(
                ActorOwner, Definition, Fixture.Request.ItemTarget, Fixture.Item, SourceResult));
        for (const auto* Result : {&BlueprintResult, &SourceResult})
        {
            TestEqual(TEXT("Direct dropped-source receipt is rejected"),
                Result->ExecutionRecord.Outcome, EHorizonGameItemActionOutcome::Rejected);
            TestTrue(TEXT("Rejection diagnoses the prepared quantity reservation"),
                Result->ExecutionRecord.FailureReason.Contains(TEXT("prepared quantity reservation")));
            TestFalse(TEXT("Direct dropped-source rejection never starts mutation"), Result->ExecutionRecord.bStarted);
            TestFalse(TEXT("Direct dropped-source rejection never marks consumption"), Result->ExecutionRecord.bConsumed);
        }
        TestEqual(TEXT("Direct drop use applies no free healing"), Fixture.Attributes->GetHealth(), 40.0f);
        TestEqual(TEXT("Rejected direct use preserves both dropped potions"), Fixture.Item->GetGameItemAmount(), 2);
        TestEqual(TEXT("No direct-drop health callback"), HealthEvents, 0);
        TestEqual(TEXT("No direct-drop quantity event"), AmountEvents, 0);
        TestEqual(TEXT("No direct-drop use publication"), UseEvents, 0);
        Fixture.AbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UHorizonRPGDemoAttributeSet::GetHealthAttribute()).Remove(HealthDelegate);
        Fixture.Item->OnGameItemAmountChangedEventNative.Remove(AmountDelegate);
        Fixture.Inventory->OnUseItemEventNative.Remove(UseDelegate);
    });

    It("rejects direct library consumption while the public inventory operation still commits once", [this]()
    {
        FDemoPotionFixture Fixture;
        if (!TestTrue(TEXT("Two-item inventory potion fixture initializes"), Fixture.Initialize(2))) { return; }
        int32 UseEvents = 0;
        int32 AmountEvents = 0;
        int32 HealthEvents = 0;
        const FDelegateHandle UseDelegate = Fixture.Inventory->OnUseItemEventNative.AddLambda(
            [&UseEvents](bool Success, int32 Slot, const FHorizonGameItemDefinition& Definition) { ++UseEvents; });
        const FDelegateHandle AmountDelegate = Fixture.Item->OnGameItemAmountChangedEventNative.AddLambda(
            [&AmountEvents](int32 Before, int32 After) { ++AmountEvents; });
        const FDelegateHandle HealthDelegate = Fixture.AbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UHorizonRPGDemoAttributeSet::GetHealthAttribute()).AddLambda(
                [&HealthEvents](const FOnAttributeChangeData& Data) { ++HealthEvents; });
        const FHorizonGameItemDefinition Definition = Fixture.Item->GetGameItemDefinition();
        TestFalse(TEXT("Library admission requires the inventory reservation owner"),
            UHorizonGameItemLibrary::CanUseItem(Fixture.Request.ItemTarget, Definition, Fixture.Request.ItemTarget));
        FHorizonGameItemActiveEffectHandle BlueprintResult;
        TestFalse(TEXT("Blueprint library use rejects unreserved consumable execution"),
            UHorizonGameItemLibrary::UseItem(
                Fixture.Request.ItemTarget, Definition, Fixture.Request.ItemTarget, BlueprintResult));
        FHorizonGameItemActiveEffectHandle SourceResult;
        TestFalse(TEXT("Actual inventory source does not grant a consumption capability"),
            UHorizonGameItemLibrary::UseItemWithSource(Fixture.Request.ItemTarget,
                Definition, Fixture.Request.ItemTarget, Fixture.Item, SourceResult));
        for (const auto* Result : {&BlueprintResult, &SourceResult})
        {
            TestEqual(TEXT("Direct inventory-source receipt is rejected"),
                Result->ExecutionRecord.Outcome, EHorizonGameItemActionOutcome::Rejected);
            TestTrue(TEXT("Rejection diagnoses the prepared quantity reservation"),
                Result->ExecutionRecord.FailureReason.Contains(TEXT("prepared quantity reservation")));
            TestFalse(TEXT("Direct inventory-source rejection never starts mutation"), Result->ExecutionRecord.bStarted);
            TestFalse(TEXT("Direct inventory-source rejection never marks consumption"), Result->ExecutionRecord.bConsumed);
        }
        TestEqual(TEXT("Rejected library calls apply no free healing"), Fixture.Attributes->GetHealth(), 40.0f);
        TestEqual(TEXT("Rejected library calls preserve source quantity"), Fixture.Item->GetGameItemAmount(), 2);
        TestTrue(TEXT("Rejected library calls preserve inventory custody"), Fixture.Inventory->ContainItemInstance(Fixture.Item));
        TestEqual(TEXT("No rejected-call health callback"), HealthEvents, 0);
        TestEqual(TEXT("No rejected-call quantity event"), AmountEvents, 0);
        TestEqual(TEXT("No rejected-call use publication"), UseEvents, 0);

        const auto Result = Fixture.Inventory->ExecuteConsumableItemOperation(Fixture.Request);
        TestEqual(TEXT("Reserved public inventory operation still commits"),
            Result.Outcome, EHorizonGameItemActionOutcome::Committed);
        TestTrue(TEXT("Public inventory receipt confirms consumption"), Result.ActiveEffectHandle.ExecutionRecord.bConsumed);
        TestEqual(TEXT("Public inventory use heals exactly once"), Fixture.Attributes->GetHealth(), 50.0f);
        TestEqual(TEXT("Public inventory use consumes exactly one potion"), Fixture.Item->GetGameItemAmount(), 1);
        TestEqual(TEXT("One public inventory health callback"), HealthEvents, 1);
        TestEqual(TEXT("One public inventory quantity event"), AmountEvents, 1);
        TestEqual(TEXT("One public inventory use publication"), UseEvents, 1);
        const auto Duplicate = Fixture.Inventory->ExecuteConsumableItemOperation(Fixture.Request);
        TestEqual(TEXT("Public inventory duplicate retains committed receipt"),
            Duplicate.Outcome, EHorizonGameItemActionOutcome::Committed);
        TestEqual(TEXT("Duplicate retains once-only healing"), Fixture.Attributes->GetHealth(), 50.0f);
        TestEqual(TEXT("Duplicate retains once-only quantity deduction"), Fixture.Item->GetGameItemAmount(), 1);
        TestEqual(TEXT("Duplicate adds no health callback"), HealthEvents, 1);
        TestEqual(TEXT("Duplicate adds no quantity event"), AmountEvents, 1);
        TestEqual(TEXT("Duplicate adds no use publication"), UseEvents, 1);
        Fixture.AbilitySystem->GetGameplayAttributeValueChangeDelegate(
            UHorizonRPGDemoAttributeSet::GetHealthAttribute()).Remove(HealthDelegate);
        Fixture.Item->OnGameItemAmountChangedEventNative.Remove(AmountDelegate);
        Fixture.Inventory->OnUseItemEventNative.Remove(UseDelegate);
    });
}

#endif
