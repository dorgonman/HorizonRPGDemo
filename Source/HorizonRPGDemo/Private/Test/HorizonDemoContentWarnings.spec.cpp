// Focused cooked-content evidence. Simulated input is not a GUI keyboard test.
#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "Component/HorizonInventoryComposableManagerComponent.h"
#include "Components/InputComponent.h"
#include "DataAsset/HorizonInventoryGridBasedDataAsset.h"
#include "DataRegistry.h"
#include "DataRegistrySource_DataTable.h"
#include "DataRegistrySubsystem.h"
#include "DataTable/HorizonGameItemTableRow.h"
#include "DataTable/HorizonInventoryWeightTableRowFragment.h"
#include "Engine/DataTable.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HorizonRPGDemoCharacter.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/WorldSettings.h"
#include "GameplayEffect.h"
#include "HorizonAbilityLibrary.h"
#include "HorizonGameItem.h"
#include "HorizonInventoryGridBasedItemInstance.h"
#include "HorizonInventoryGridBasedLibrary.h"
#include "HorizonInventoryGridBasedTableRowFragment.h"
#include "HorizonInventoryGridLayoutContract.h"
#include "HorizonInventoryOperation.h"
#include "HorizonRPGDemoAbilityEEC.h"
#include "HorizonRPGDemoAttributeSet.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

namespace HorizonDemoContentWarningsTest
{
constexpr EAutomationTestFlags Flags = EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext
    | EAutomationTestFlags::ProductFilter;
const TCHAR* QuickStartGameModePath = TEXT(
    "/Game/_HorizonRPGQuickStart/Blueprint/BP_QuickStart_GameMode.BP_QuickStart_GameMode_C");
const TCHAR* QuickStartMapPath = TEXT("/Game/_HorizonRPGQuickStart/Map/L_QuickStart.L_QuickStart");
const TCHAR* QuickStartControllerPath = TEXT(
    "/Game/_HorizonRPGQuickStart/Blueprint/BP_QuickStart_PlayerController.BP_QuickStart_PlayerController_C");
const TCHAR* QuickStartCharacterPath = TEXT(
    "/Game/_HorizonRPGQuickStart/Blueprint/BP_QuickStartCharacter.BP_QuickStartCharacter_C");
const TCHAR* ExecutionPath = TEXT(
    "/Game/_HorizonRPGDemo/_Subsystem/Ability/Blueprint/AbilityEffect/BP_AbilityEffectEEC.BP_AbilityEffectEEC_C");
const TCHAR* LifeWaterPath = TEXT(
    "/Game/_HorizonRPGQuickStart/Blueprint/GE_LifeOfWater.GE_LifeOfWater_C");
const TCHAR* SlashPath = TEXT(
    "/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/DataAsset/"
    "DA_InventoryGridBased_Explicit4x4_Slash.DA_InventoryGridBased_Explicit4x4_Slash");

struct FWorldFixture
{
    UWorld* World = nullptr;
    TStrongObjectPtr<UGameInstance> GameInstance;

    bool Initialize(UClass* AuthGameMode = nullptr, bool bBeginPlay = true)
    {
        World = UWorld::CreateWorld(EWorldType::Game, false);
        if (!World || !GEngine) { return false; }
        FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
        Context.SetCurrentWorld(World);
        GameInstance.Reset(NewObject<UGameInstance>(GEngine));
        Context.OwningGameInstance = GameInstance.Get();
        World->SetGameInstance(GameInstance.Get());
        if (AuthGameMode)
        {
            auto* Settings = World->GetWorldSettings(false, false);
            if (!Settings) { return false; }
            Settings->DefaultGameMode = AuthGameMode;
            if (!World->SetGameMode(FURL{}) || !World->GetAuthGameMode()
                || World->GetAuthGameMode()->GetClass() != AuthGameMode) { return false; }
        }
        World->InitializeActorsForPlay(FURL{});
        if (bBeginPlay) { World->BeginPlay(); }
        return true;
    }

    ~FWorldFixture()
    {
        if (!World) { return; }
        World->EndPlay(EEndPlayReason::Quit);
        if (GEngine) { GEngine->DestroyWorldContext(World); }
        World->DestroyWorld(false);
    }

    AHorizonRPGDemoCharacter* CreateGasActor(UAbilitySystemComponent*& OutASC,
        UHorizonRPGDemoAttributeSet*& OutAttributes) const
    {
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Actor = World ? World->SpawnActor<AHorizonRPGDemoCharacter>(
            FVector::ZeroVector, FRotator::ZeroRotator, Spawn) : nullptr;
        OutASC = Actor ? Actor->GetAbilitySystemComponent() : nullptr;
        if (!Actor || !Actor->HasAuthority() || !OutASC) { return nullptr; }
        OutASC->InitAbilityActorInfo(Actor, Actor);
        OutAttributes = Actor->GetOrCreateRPGDemoAttributeSet();
        if (!OutAttributes) { return nullptr; }
        OutASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetMaxHealthAttribute(), 100.0f);
        OutASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetHealthAttribute(), 100.0f);
        OutASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetShieldAttribute(), 0.0f);
        OutASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetArmorAttribute(), 0.0f);
        OutAttributes->SetAlive(true);
        return Actor;
    }
};

struct FSlashRegistryFixture
{
    TStrongObjectPtr<UDataTable> Table{
        NewObject<UDataTable>(GetTransientPackage(), NAME_None, RF_Transient)};
    TStrongObjectPtr<UDataRegistry> Registry{
        NewObject<UDataRegistry>(GetTransientPackage(), NAME_None, RF_Transient)};
    FName RegistryType;
    bool bRegistered = false;

    bool Initialize(UHorizonInventoryGridBasedDataAsset* Slash)
    {
        RegistryType = FName(*FString::Printf(TEXT("DemoSlash_%s"),
            *FGuid::NewGuid().ToString(EGuidFormats::Digits)));
        Table->RowStruct = FHorizonGameItemTableRow::StaticStruct();
        FHorizonGameItemTableRow Row;
        Row.MaxStackAmount = 10;
        Row.bAutoCreateGameItemActor = false;
        FHorizonInventoryWeightTableRowFragment Mass;
        Mass.UnitWeightUnits = 10;
        Row.InventoryDataFragments.Add(FInstancedStruct::Make(Mass));
        FHorizonInventoryGridBasedItemTableRowFragment Shape;
        Shape.GridBasedDataAsset = FSoftObjectPath(Slash);
        Row.InventoryDataFragments.Add(FInstancedStruct::Make(Shape));
        Table->AddRow(TEXT("Slash"), Row);
        Row.InventoryDataFragments.RemoveAt(1);
        Row.MaxStackAmount = 1;
        Table->AddRow(TEXT("Blocker"), Row);
        auto* Type = FindFProperty<FNameProperty>(UDataRegistry::StaticClass(), TEXT("RegistryType"));
        auto* ItemStruct = FindFProperty<FObjectPropertyBase>(UDataRegistry::StaticClass(), TEXT("ItemStruct"));
        auto* Sources = FindFProperty<FArrayProperty>(UDataRegistry::StaticClass(), TEXT("DataSources"));
        if (!Type || !ItemStruct || !Sources) { return false; }
        Type->SetPropertyValue_InContainer(Registry.Get(), RegistryType);
        ItemStruct->SetObjectPropertyValue_InContainer(Registry.Get(), FHorizonGameItemTableRow::StaticStruct());
        auto* Source = NewObject<UDataRegistrySource_DataTable>(Registry.Get(), NAME_None, RF_Transient);
        FDataRegistrySource_DataTableRules Rules;
        Rules.bPrecacheTable = true;
        Rules.CachedTableKeepSeconds = -1.0f;
        Source->SetSourceTable(Table.Get(), Rules);
        Sources->ContainerPtrToValuePtr<TArray<TObjectPtr<UDataRegistrySource>>>(Registry.Get())->Add(Source);
        if (auto* Subsystem = UDataRegistrySubsystem::Get())
        {
            bRegistered = Subsystem->LoadRegistryPath(FSoftObjectPath(Registry.Get()));
        }
        return bRegistered;
    }

    ~FSlashRegistryFixture()
    {
        if (bRegistered)
        {
            if (auto* Subsystem = UDataRegistrySubsystem::Get())
            {
                Subsystem->IgnoreRegistryPath(FSoftObjectPath(Registry.Get()));
            }
        }
    }

    FHorizonInventoryOperationResult Add(UHorizonInventoryComposableManagerComponent* Manager,
        FName Row, int32 Amount) const
    {
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.Operation = EHorizonInventoryOperationType::Add;
        Request.ItemDefinition.RegistryId = FDataRegistryId(RegistryType, Row);
        Request.Amount = Amount;
        Request.bPreferExistingStacks = false;
        return Manager->ExecuteInventoryOperation(Request);
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoQuickStartLegacyJumpTest,
    "_Validation.HorizonRPGDemo.ContentWarnings.QuickStartLegacyJump", HorizonDemoContentWarningsTest::Flags)

bool FHorizonDemoQuickStartLegacyJumpTest::RunTest(const FString& Parameters)
{
    using namespace HorizonDemoContentWarningsTest;
    TArray<FInputActionKeyMapping> Mappings;
    GetDefault<UInputSettings>()->GetActionMappingByName(TEXT("Jump"), Mappings);
    int32 SpaceMappings = 0;
    for (const FInputActionKeyMapping& Mapping : Mappings)
    {
        if (Mapping.Key == EKeys::SpaceBar && !Mapping.bShift && !Mapping.bCtrl
            && !Mapping.bAlt && !Mapping.bCmd) { ++SpaceMappings; }
    }
    if (!TestEqual(TEXT("Authored legacy Jump has exactly one unmodified SpaceBar mapping"), SpaceMappings, 1))
    {
        return false;
    }

    UClass* ModeClass = LoadClass<AGameModeBase>(nullptr, QuickStartGameModePath);
    UClass* ControllerClass = LoadClass<APlayerController>(nullptr, QuickStartControllerPath);
    UClass* CharacterClass = LoadClass<ACharacter>(nullptr, QuickStartCharacterPath);
    if (!TestNotNull(TEXT("Real QuickStart GameMode loads"), ModeClass)
        || !TestNotNull(TEXT("Real QuickStart controller loads"), ControllerClass)
        || !TestNotNull(TEXT("Real QuickStart character loads"), CharacterClass)) { return false; }
    const auto* Mode = ModeClass->GetDefaultObject<AGameModeBase>();
    const auto* Defaults = CharacterClass->GetDefaultObject<ACharacter>();
    const auto* QuickStartMap = LoadObject<UWorld>(nullptr, QuickStartMapPath);
    const auto* WorldSettings = QuickStartMap ? QuickStartMap->GetWorldSettings(false, false) : nullptr;
    TestTrue(TEXT("Authored QuickStart map selects the tested GameMode"),
        WorldSettings && WorldSettings->DefaultGameMode == ModeClass);
    TestTrue(TEXT("QuickStart GameMode selects the tested controller"), Mode->PlayerControllerClass == ControllerClass);
    TestTrue(TEXT("QuickStart GameMode selects the tested pawn"), Mode->DefaultPawnClass == CharacterClass);
    TestEqual(TEXT("Authored QuickStart maximum jump count"), Defaults->JumpMaxCount, 1);
    TestEqual(TEXT("Authored QuickStart jump velocity"), Defaults->GetCharacterMovement()->JumpZVelocity, 700.0f);

    FWorldFixture Fixture;
    if (!TestTrue(TEXT("Transient world installs the real QuickStart GameMode"),
        Fixture.Initialize(ModeClass, false))) { return false; }
    auto* Controller = Fixture.World->SpawnActor<APlayerController>(ControllerClass);
    auto* Character = Fixture.World->SpawnActor<ACharacter>(CharacterClass);
    if (!TestNotNull(TEXT("Actual controller instance"), Controller)
        || !TestNotNull(TEXT("Actual character instance"), Character)) { return false; }
    TStrongObjectPtr<ULocalPlayer> LocalPlayer{NewObject<ULocalPlayer>(GEngine, NAME_None, RF_Transient)};
    Controller->SetPlayer(LocalPlayer.Get());
    if (!TestTrue(TEXT("Native SetPlayer retains both actual local-player ownership links"),
        Controller->Player == LocalPlayer.Get() && LocalPlayer->PlayerController == Controller)) { return false; }
    Fixture.World->BeginPlay();
    if (!TestTrue(TEXT("Actual GameMode starts the world and both native actors before possession"),
        Fixture.World->HasBegunPlay() && Controller->HasActorBegunPlay() && Character->HasActorBegunPlay()))
    {
        return false;
    }
    Controller->Possess(Character);
    Character->PawnClientRestart();
    if (!TestTrue(TEXT("Controller is a genuine local input owner"), Controller->IsLocalController())
        || !TestTrue(TEXT("Actual pawn and controller have mutual possession"),
            Controller->GetPawn() == Character && Character->GetController() == Controller)
        || !TestNotNull(TEXT("Native local input system exists"), Controller->PlayerInput.Get())
        || !TestNotNull(TEXT("PawnClientRestart created the actual input component"), Character->InputComponent.Get()))
    {
        return false;
    }
    int32 PressedBindings = 0;
    int32 ReleasedBindings = 0;
    for (int32 Index = 0; Index < Character->InputComponent->GetNumActionBindings(); ++Index)
    {
        const FInputActionBinding& Binding = Character->InputComponent->GetActionBinding(Index);
        if (Binding.GetActionName() == TEXT("Jump") && Binding.ActionDelegate.IsBound())
        {
            PressedBindings += Binding.KeyEvent == IE_Pressed ? 1 : 0;
            ReleasedBindings += Binding.KeyEvent == IE_Released ? 1 : 0;
        }
    }
    TestEqual(TEXT("Real Blueprint binds Jump Pressed"), PressedBindings, 1);
    TestEqual(TEXT("Real Blueprint binds Jump Released"), ReleasedBindings, 1);
    TArray<UInputComponent*> Stack{Character->InputComponent};
    constexpr float Delta = 1.0f / 60.0f;
    auto* Movement = Character->GetCharacterMovement();
    Movement->SetMovementMode(MOVE_Walking);
    Movement->Velocity = FVector::ZeroVector;
    Character->ResetJumpState();
    Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar, IE_Pressed, 1.0f));
    Controller->PlayerInput->ProcessInputStack(Stack, Delta, false);
    TestTrue(TEXT("SpaceBar dispatch through real legacy bindings requests Jump"), Character->bPressedJump);
    Character->CheckJumpInput(Delta);
    TestEqual(TEXT("Actual input starts one native jump"), Character->JumpCurrentCount, 1);
    TestTrue(TEXT("Actual jump enters falling movement"), Movement->IsFalling());
    TestEqual(TEXT("Native jump applies the authored upward velocity"), Movement->Velocity.Z, 700.0);
    const int32 ActualJumpCount = Character->JumpCurrentCount;
    Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar, IE_Released, 0.0f));
    Controller->PlayerInput->ProcessInputStack(Stack, Delta, false);
    TestFalse(TEXT("SpaceBar release through real bindings clears Jump"), Character->bPressedJump);
    Controller->PlayerInput->FlushPressedKeys();
    Character->ResetJumpState();
    AddInfo(FString::Printf(TEXT("Legacy SpaceBar mappings=%d, bound pressed/released=%d/%d, jump count=%d"),
        SpaceMappings, PressedBindings, ReleasedBindings, ActualJumpCount));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoSlashGridTest,
    "_Validation.HorizonRPGDemo.ContentWarnings.SlashGridAdmissionAndRotation", HorizonDemoContentWarningsTest::Flags)

bool FHorizonDemoSlashGridTest::RunTest(const FString& Parameters)
{
    using namespace HorizonDemoContentWarningsTest;
    auto* Slash = LoadObject<UHorizonInventoryGridBasedDataAsset>(nullptr, SlashPath);
    if (!TestNotNull(TEXT("Real Slash asset loads"), Slash)) { return false; }
    const TArray<int32> SlashIDs{3, 6, 9, 12};
    const TArray<int32> BackslashIDs{0, 5, 10, 15};
    const bool bAuthoredShape = Slash->ItemGrid.SizeMode == EHorizonInventoryGridBasedSizeMode::ExplicitSlotID
        && Slash->ItemGrid.Size.Column == 4 && Slash->ItemGrid.Size.Row == 4
        && Slash->ItemGrid.ExplicitSlotIDs == SlashIDs;
    AddInfo(FString::Printf(TEXT("Loaded Slash mode=%d, dimensions=%dx%d, explicit cells=%d"),
        static_cast<int32>(Slash->ItemGrid.SizeMode), Slash->ItemGrid.Size.Column,
        Slash->ItemGrid.Size.Row, Slash->ItemGrid.ExplicitSlotIDs.Num()));
    if (!TestTrue(TEXT("Loaded asset retains authored explicit 4x4 {3,6,9,12} before normalization"),
        bAuthoredShape)) { return false; }
    FHorizonInventoryGridBasedItemGrid Normalized;
    if (!TestTrue(TEXT("Real Slash normalizes"),
        UHorizonInventoryGridBasedLibrary::NormalizeItemGrid(Slash->ItemGrid, Normalized))) { return false; }
    TestTrue(TEXT("Normalization retains the exact authored shape"), Normalized.Size.Column == 4
        && Normalized.Size.Row == 4 && Normalized.ExplicitSlotIDs == SlashIDs);
    for (const auto Direction : {EHorizonInventoryRotationDirection::Left, EHorizonInventoryRotationDirection::Right})
    {
        FHorizonInventoryGridBasedItemGrid Rotated;
        TestTrue(TEXT("Either quarter turn rotates the actual normalized Slash"),
            UHorizonInventoryGridBasedLibrary::RotateNormalizedItemGrid(Normalized, Direction, Rotated));
        TestTrue(TEXT("Either quarter turn has exact backslash cells"), Rotated.ExplicitSlotIDs == BackslashIDs);
    }
    FWorldFixture Fixture;
    FSlashRegistryFixture Registry;
    if (!TestTrue(TEXT("Transient Grid world initializes"), Fixture.Initialize())
        || !TestTrue(TEXT("Canonical real base registry registers the actual Slash asset"), Registry.Initialize(Slash)))
    {
        return false;
    }
    auto* Owner = Fixture.World->SpawnActor<AHorizonGameItem>();
    if (!TestNotNull(TEXT("Authority inventory owner"), Owner)) { return false; }
    auto* Manager = NewObject<UHorizonInventoryComposableManagerComponent>(Owner);
    auto* Grid = NewObject<UHorizonInventoryGridLayoutContract>(Manager);
    if (!TestTrue(TEXT("Generic owner selects public Grid contract"),
        Manager->InitializeInventoryLayoutContract(Grid))) { return false; }
    Owner->AddInstanceComponent(Manager);
    Manager->RegisterComponent();
    if (!TestTrue(TEXT("Public Grid geometry initializes"), Manager->InitInventoryLayoutGeometry({8, 8}, false)))
    {
        return false;
    }
    FHorizonInventoryWeightPolicyConfig Mass;
    Mass.bEnabled = true;
    Mass.MaxWeightUnits = 100;
    if (!TestTrue(TEXT("Public mass policy commits"), Manager->SetInventoryWeightPolicyWithResult(Mass).IsCommitted())
        || !TestTrue(TEXT("Public Add admits real Slash through the normal factory"),
            Registry.Add(Manager, TEXT("Slash"), 3).IsCommitted())) { return false; }
    TArray<UHorizonInventoryItemInstance*> Items;
    Manager->GetItemInstances(Items);
    auto* Item = Items.Num() == 1 ? Cast<UHorizonInventoryGridBasedItemInstance>(Items[0]) : nullptr;
    if (!TestNotNull(TEXT("Public factory creates concrete Grid item"), Item)) { return false; }
    const FGuid Id = Item->GetInstanceId();
    const TArray<int32> OriginalSlots{3, 10, 17, 24};
    const TArray<int32> RotatedSlots{0, 9, 18, 27};
    auto HasCustody = [Item, Manager, Id]()
    {
        return Item->GetInstanceId() == Id && Item->GetGameItemAmount() == 3
            && Item->GetInventoryManager() == Manager && Item->GetOuter() == Manager;
    };
    TestTrue(TEXT("Admission uses exact sparse cells and the empty bounding origin"),
        Manager->GetInventoryItemPlacement(Item).OccupiedSlotIDs == OriginalSlots
        && Grid->GetCanonicalPlacementState().Placements.Num() == 1
        && Grid->GetCanonicalPlacementState().Placements[0].AnchorSlotID == 0);
    TestEqual(TEXT("Admitted real Slash mass"), Manager->QueryInventoryWeight().CurrentWeightUnits, int64(30));
    if (!TestTrue(TEXT("Public Add places a real 1x1 blocker at the still-empty origin"),
        Registry.Add(Manager, TEXT("Blocker"), 1).IsCommitted())) { return false; }
    UHorizonInventoryItemInstance* Blocker = Manager->GetItemInstanceBySlotID(0);
    if (!TestNotNull(TEXT("Blocker occupies rotation destination cell zero"), Blocker)) { return false; }
    const FGuid BlockerId = Blocker->GetInstanceId();
    const auto Before = Grid->GetCanonicalPlacementState();
    const auto BeforeFootprint = Item->GetNormalizedLiveItemGrid();
    int32 DirtyEvents = 0;
    const FDelegateHandle DirtyHandle = Manager->OnInventoryContainerDirtyEventNative.AddLambda(
        [&DirtyEvents]() { ++DirtyEvents; });
    TArray<int32> OutSlots;
    TestFalse(TEXT("Public rotation rejects actual blocker collision"),
        Grid->TryRotate(Item, EHorizonInventoryRotationDirection::Right, OutSlots));
    Manager->OnInventoryContainerDirtyEventNative.Remove(DirtyHandle);
    TestTrue(TEXT("Rejected rotation returns no cells and preserves canonical state"), OutSlots.IsEmpty()
        && HorizonInventoryGridLayout::CanonicalStateEqual(Before, Grid->GetCanonicalPlacementState()));
    TestTrue(TEXT("Rejected rotation preserves exact live footprint, placement, identity and custody"), HasCustody()
        && Item->GetNormalizedLiveItemGrid().SizeMode == BeforeFootprint.SizeMode
        && Item->GetNormalizedLiveItemGrid().Size.Column == BeforeFootprint.Size.Column
        && Item->GetNormalizedLiveItemGrid().Size.Row == BeforeFootprint.Size.Row
        && Item->GetNormalizedLiveItemGrid().ExplicitSlotIDs == BeforeFootprint.ExplicitSlotIDs
        && Manager->GetInventoryItemPlacement(Item).OccupiedSlotIDs == OriginalSlots
        && Blocker->GetInstanceId() == BlockerId && Blocker->GetGameItemAmount() == 1
        && Blocker->GetOuter() == Manager && Blocker->GetInventoryManager() == Manager);
    TestEqual(TEXT("Rejected rotation publishes no dirty event"), DirtyEvents, 0);
    TestEqual(TEXT("Rejected rotation preserves both masses"),
        Manager->QueryInventoryWeight().CurrentWeightUnits, int64(40));
    FHorizonInventoryOperationRequest Remove;
    Remove.OperationId = FGuid::NewGuid();
    Remove.Operation = EHorizonInventoryOperationType::Remove;
    Remove.SourceItem = Blocker;
    Remove.Amount = 1;
    if (!TestTrue(TEXT("Public Remove clears only the blocker"),
        Manager->ExecuteInventoryOperation(Remove).IsCommitted()))
    {
        return false;
    }
    int32 Turn = 0;
    for (const auto Direction : {EHorizonInventoryRotationDirection::Right, EHorizonInventoryRotationDirection::Left,
        EHorizonInventoryRotationDirection::Left, EHorizonInventoryRotationDirection::Right})
    {
        if (!TestTrue(TEXT("Public real Slash rotation commits"), Grid->TryRotate(Item, Direction, OutSlots)))
        {
            return false;
        }
        const bool bBackslash = (++Turn % 2) == 1;
        TestTrue(TEXT("Committed rotation has exact live and projected cells"),
            Item->GetNormalizedLiveItemGrid().Size.Column == 4 && Item->GetNormalizedLiveItemGrid().Size.Row == 4
            && Item->GetNormalizedLiveItemGrid().ExplicitSlotIDs == (bBackslash ? BackslashIDs : SlashIDs)
            && OutSlots == (bBackslash ? RotatedSlots : OriginalSlots)
            && Manager->GetInventoryItemPlacement(Item).OccupiedSlotIDs == OutSlots
            && Grid->GetCanonicalPlacementState().Placements.Num() == 1
            && Grid->GetCanonicalPlacementState().Placements[0].AnchorSlotID == 0);
        TestTrue(TEXT("Each public rotation preserves identity, quantity and custody"), HasCustody());
        TestEqual(TEXT("Each public rotation preserves measured mass"),
            Manager->QueryInventoryWeight().CurrentWeightUnits, int64(30));
    }
    TestTrue(TEXT("Four public turns restore original exact Slash"),
        Item->GetNormalizedLiveItemGrid().ExplicitSlotIDs == SlashIDs
        && Manager->GetInventoryItemPlacement(Item).OccupiedSlotIDs == OriginalSlots);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoExecutionCaptureTest,
    "_Validation.HorizonRPGDemo.ContentWarnings.ExecutionCapture", HorizonDemoContentWarningsTest::Flags)

bool FHorizonDemoExecutionCaptureTest::RunTest(const FString& Parameters)
{
    using namespace HorizonDemoContentWarningsTest;
    UClass* ExecutionClass = LoadClass<UHorizonRPGDemoAbilityEEC>(nullptr, ExecutionPath);
    if (!TestNotNull(TEXT("Real Blueprint execution calculation loads"), ExecutionClass)) { return false; }
    const auto* Calculation = ExecutionClass->GetDefaultObject<UHorizonRPGDemoAbilityEEC>();
    const auto& Captures = Calculation->GetAttributeCaptureDefinitions();
    if (!TestEqual(TEXT("Real Blueprint retains its two authored captures"), Captures.Num(), 2)) { return false; }
    for (const auto& Capture : Captures)
    {
        TestTrue(TEXT("Every real Blueprint capture resolves a native attribute"),
            Capture.AttributeToCapture.IsValid());
        AddInfo(FString::Printf(TEXT("Real EEC capture %s, source=%d, snapshot=%d"),
            *Capture.AttributeToCapture.GetName(), static_cast<int32>(Capture.AttributeSource), Capture.bSnapshot));
    }
    const auto& Attack = Captures[0];
    const auto& Defense = Captures[1];
    if (!TestTrue(TEXT("First authored capture is AttackDamage Source snapshot"),
        Attack.AttributeToCapture == UHorizonRPGDemoAttributeSet::GetAttackDamageAttribute()
        && Attack.AttributeSource == EGameplayEffectAttributeCaptureSource::Source && Attack.bSnapshot)
        || !TestTrue(TEXT("Second authored capture remains Defense Target snapshot"),
            Defense.AttributeToCapture == UHorizonRPGDemoAttributeSet::GetDefenseAttribute()
            && Defense.AttributeSource == EGameplayEffectAttributeCaptureSource::Target && Defense.bSnapshot))
    {
        return false;
    }

    FWorldFixture Fixture;
    if (!TestTrue(TEXT("Authoritative GAS world initializes with a native damage-admitting GameMode"),
        Fixture.Initialize(AGameModeBase::StaticClass(), false))) { return false; }
    UAbilitySystemComponent* SourceASC = nullptr;
    UAbilitySystemComponent* TargetASC = nullptr;
    UHorizonRPGDemoAttributeSet* SourceAttributes = nullptr;
    UHorizonRPGDemoAttributeSet* TargetAttributes = nullptr;
    auto* SourceActor = Fixture.CreateGasActor(SourceASC, SourceAttributes);
    auto* TargetActor = Fixture.CreateGasActor(TargetASC, TargetAttributes);
    if (!TestNotNull(TEXT("Native source ASC and attributes initialize"), SourceActor)
        || !TestNotNull(TEXT("Native target ASC and attributes initialize"), TargetActor)) { return false; }
    if (!TestTrue(TEXT("Pawn damage fixture has an authoritative GameMode and actors"),
        Fixture.World->GetAuthGameMode() && SourceActor->HasAuthority() && TargetActor->HasAuthority())
        || !TestTrue(TEXT("Native damage target permits damage"), TargetActor->CanBeDamaged())) { return false; }
    const FDamageEvent DamageEvent{UDamageType::StaticClass()};
    if (!TestTrue(TEXT("Public pawn damage admission accepts the native sample"),
        TargetActor->ShouldTakeDamage(20.0f, DamageEvent, nullptr, SourceActor))) { return false; }
    SourceASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetAttackDamageAttribute(), 42.0f);
    SourceASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetIncomingPhysicalDamageAttribute(), 20.0f);
    TargetASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetDefenseAttribute(), 5.0f);
    TStrongObjectPtr<UGameplayEffect> Effect{
        NewObject<UGameplayEffect>(GetTransientPackage(), NAME_None, RF_Transient)};
    Effect->DurationPolicy = EGameplayEffectDurationType::Instant;
    Effect->Executions.AddDefaulted_GetRef().CalculationClass = ExecutionClass;
    FGameplayEffectSpec Spec(Effect.Get(), SourceASC->MakeEffectContext(), 1.0f);
    Spec.CaptureAttributeDataFromTarget(TargetASC);
    SourceASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetAttackDamageAttribute(), 75.0f);
    SourceASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetIncomingPhysicalDamageAttribute(), 60.0f);
    TargetASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetDefenseAttribute(), 11.0f);
    float CapturedAttack = 0.0f;
    float CapturedDefense = 0.0f;
    TestTrue(TEXT("Actual Blueprint source attack capture evaluates"),
        UHorizonAbilityLibrary::GetCapturedAttributeMagnitude(Spec, Attack, CapturedAttack));
    TestTrue(TEXT("Actual Blueprint target defense capture evaluates"),
        UHorizonAbilityLibrary::GetCapturedAttributeMagnitude(Spec, Defense, CapturedDefense));
    TestEqual(TEXT("Authored source snapshot retains spec-creation AttackDamage"), CapturedAttack, 42.0f);
    TestEqual(TEXT("Authored target snapshot retains first captured Defense"), CapturedDefense, 5.0f);
    const FGameplayEffectAttributeCaptureDefinition Incoming(
        UHorizonRPGDemoAttributeSet::GetIncomingPhysicalDamageAttribute(),
        EGameplayEffectAttributeCaptureSource::Source, true);
    float CapturedIncoming = 0.0f;
    TestFalse(TEXT("Bare Blueprint does not silently gain an IncomingPhysicalDamage capture"),
        UHorizonAbilityLibrary::GetCapturedAttributeMagnitude(Spec, Incoming, CapturedIncoming));
    SourceASC->ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
    TestEqual(TEXT("Bare Blueprint parent execution has no incoming damage output"),
        TargetAttributes->GetHealth(), 100.0f);

    // The native parent explicitly supports damage supplied by a GE execution CalculationModifier.
    // This public GE input leaves the real Blueprint's two authored captures unchanged.
    SourceASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetIncomingPhysicalDamageAttribute(), 20.0f);
    TStrongObjectPtr<UGameplayEffect> DamageEffect{
        NewObject<UGameplayEffect>(GetTransientPackage(), NAME_None, RF_Transient)};
    DamageEffect->DurationPolicy = EGameplayEffectDurationType::Instant;
    auto& Execution = DamageEffect->Executions.AddDefaulted_GetRef();
    Execution.CalculationClass = ExecutionClass;
    FAttributeBasedFloat DamageMagnitude;
    DamageMagnitude.BackingAttribute = Incoming;
    FGameplayEffectExecutionScopedModifierInfo DamageModifier(Incoming);
    DamageModifier.ModifierOp = EGameplayModOp::Override;
    DamageModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(DamageMagnitude);
    Execution.CalculationModifiers.Add(DamageModifier);
    FGameplayEffectSpec DamageSpec(DamageEffect.Get(), SourceASC->MakeEffectContext(), 1.0f);
    SourceASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetIncomingPhysicalDamageAttribute(), 60.0f);
    TestTrue(TEXT("Public damage GE captures its own native incoming source input"),
        UHorizonAbilityLibrary::GetCapturedAttributeMagnitude(DamageSpec, Incoming, CapturedIncoming));
    TestEqual(TEXT("Damage GE retains its spec-creation incoming snapshot"), CapturedIncoming, 20.0f);
    DamageSpec.CaptureAttributeDataFromTarget(TargetASC);
    const FGameplayEffectCustomExecutionParameters ExecutionParameters(DamageSpec,
        Execution.CalculationModifiers, TargetASC, Execution.PassedInTags, FPredictionKey());
    FGameplayEffectCustomExecutionOutput BlueprintOutput;
    FGameplayEffectCustomExecutionOutput InheritedNativeOutput;
    FGameplayEffectCustomExecutionOutput NativeCDOOutput;
    Calculation->Execute(ExecutionParameters, BlueprintOutput);
    Calculation->Execute_Implementation(ExecutionParameters, InheritedNativeOutput);
    GetDefault<UHorizonRPGDemoAbilityEEC>()->Execute(ExecutionParameters, NativeCDOOutput);
    const auto ReadPhysicalDamage = [](const FGameplayEffectCustomExecutionOutput& Output)
    {
        float Damage = 0.0f;
        for (const auto& Modifier : Output.GetOutputModifiers())
        {
            if (Modifier.Attribute == UHorizonRPGDemoAttributeSet::GetIncomingPhysicalDamageAttribute()
                && Modifier.ModifierOp == EGameplayModOp::Additive) { Damage += Modifier.Magnitude; }
        }
        return Damage;
    };
    const float BlueprintDamage = ReadPhysicalDamage(BlueprintOutput);
    const float InheritedNativeDamage = ReadPhysicalDamage(InheritedNativeOutput);
    const float NativeCDODamage = ReadPhysicalDamage(NativeCDOOutput);
    AddInfo(FString::Printf(TEXT("Same-parameter scoped execution outputs: Blueprint=%.1f inherited-native=%.1f "
        "native-CDO=%.1f; target Health=%.1f Shield=%.1f Armor=%.1f"), BlueprintDamage, InheritedNativeDamage,
        NativeCDODamage, TargetAttributes->GetHealth(), TargetAttributes->GetShield(), TargetAttributes->GetArmor()));
    TestEqual(TEXT("Actual Blueprint wrapper forwards native scoped physical damage output"), BlueprintDamage, 20.0f);
    TestEqual(TEXT("Actual inherited native implementation emits scoped physical damage"),
        InheritedNativeDamage, 20.0f);
    TestEqual(TEXT("Public native CDO execution emits the same scoped physical damage"), NativeCDODamage, 20.0f);
    SourceASC->ApplyGameplayEffectSpecToTarget(DamageSpec, TargetASC);
    TestEqual(TEXT("Actual Blueprint parent emits the public GE input as native physical damage"),
        TargetAttributes->GetHealth(), 80.0f);
    TestEqual(TEXT("Native damage meta attribute is consumed exactly once"),
        TargetAttributes->GetIncomingPhysicalDamage(), 0.0f);
    TestEqual(TEXT("Execution does not consume or rewrite the source attribute"),
        SourceAttributes->GetIncomingPhysicalDamage(), 60.0f);
    TestEqual(TEXT("Execution preserves the two real Blueprint CDO captures"),
        Calculation->GetAttributeCaptureDefinitions().Num(), 2);
    AddInfo(FString::Printf(TEXT("Actual EEC snapshots attack=%.1f incoming=%.1f defense=%.1f; target Health=%.1f"),
        CapturedAttack, CapturedIncoming, CapturedDefense, TargetAttributes->GetHealth()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoLifeWaterApplicationTest,
    "_Validation.HorizonRPGDemo.ContentWarnings.LifeOfWaterApplication", HorizonDemoContentWarningsTest::Flags)

bool FHorizonDemoLifeWaterApplicationTest::RunTest(const FString& Parameters)
{
    using namespace HorizonDemoContentWarningsTest;
    UClass* EffectClass = LoadClass<UGameplayEffect>(nullptr, LifeWaterPath);
    if (!TestNotNull(TEXT("Real QuickStart LifeOfWater effect loads"), EffectClass)) { return false; }
    const auto* Effect = EffectClass->GetDefaultObject<UGameplayEffect>();
    if (!TestEqual(TEXT("LifeOfWater has one authored modifier"), Effect->Modifiers.Num(), 1)) { return false; }
    const FGameplayModifierInfo& Modifier = Effect->Modifiers[0];
    TestTrue(TEXT("LifeOfWater modifier resolves actual native MaxHealth"),
        Modifier.Attribute == UHorizonRPGDemoAttributeSet::GetMaxHealthAttribute());
    TestTrue(TEXT("LifeOfWater retains additive authored operation"), Modifier.ModifierOp == EGameplayModOp::Additive);
    TestTrue(TEXT("LifeOfWater retains its authored ScalableFloat magnitude"),
        Modifier.ModifierMagnitude.GetMagnitudeCalculationType() == EGameplayEffectMagnitudeCalculation::ScalableFloat);
    TestTrue(TEXT("LifeOfWater retains its authored Instant duration"),
        Effect->DurationPolicy == EGameplayEffectDurationType::Instant);
    TestEqual(TEXT("LifeOfWater retains its authored zero period"), Effect->Period.GetValueAtLevel(1.0f), 0.0f);
    float Magnitude = 0.0f;
    const bool bStaticMagnitude = Modifier.ModifierMagnitude.GetStaticMagnitudeIfPossible(1.0f, Magnitude);
    TestTrue(TEXT("LifeOfWater retains its authored static magnitude one"), bStaticMagnitude && Magnitude == 1.0f);
    if (!Modifier.Attribute.IsValid() || !bStaticMagnitude) { return false; }
    FWorldFixture Fixture;
    if (!TestTrue(TEXT("LifeOfWater authority world initializes"), Fixture.Initialize())) { return false; }
    UAbilitySystemComponent* ASC = nullptr;
    UHorizonRPGDemoAttributeSet* Attributes = nullptr;
    if (!TestNotNull(TEXT("Native LifeOfWater target initializes"), Fixture.CreateGasActor(ASC, Attributes)))
    {
        return false;
    }
    // Explicitly exercise the existing uninitialized-attribute reset-to-new-max policy.
    TestFalse(TEXT("Target uses the native pre-initialization Health policy"), Attributes->IsInitialized());
    ASC->SetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetHealthAttribute(), 40.0f);
    const auto Spec = ASC->MakeOutgoingSpec(EffectClass, 1.0f, ASC->MakeEffectContext());
    if (!TestTrue(TEXT("Public MakeOutgoingSpec creates the real authored effect spec"), Spec.IsValid()))
    {
        return false;
    }
    Spec.Data->CalculateModifierMagnitudes();
    TestEqual(TEXT("Public spec evaluates the authored modifier magnitude"),
        Spec.Data->GetModifierMagnitude(0), Magnitude);
    const int32 ActiveBefore = ASC->GetActiveEffects(FGameplayEffectQuery()).Num();
    ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    constexpr float ExpectedMax = 101.0f;
    TestEqual(TEXT("Public LifeOfWater application changes actual MaxHealth"),
        Attributes->GetMaxHealth(), ExpectedMax);
    TestEqual(TEXT("Actual MaxHealth change follows existing Health reset policy"),
        Attributes->GetHealth(), ExpectedMax);
    TestEqual(TEXT("Instant LifeOfWater permanently adds one to base MaxHealth"),
        ASC->GetNumericAttributeBase(UHorizonRPGDemoAttributeSet::GetMaxHealthAttribute()), ExpectedMax);
    TestEqual(TEXT("Instant LifeOfWater creates no duration effect to expire or remove"),
        ASC->GetActiveEffects(FGameplayEffectQuery()).Num(), ActiveBefore);
    AddInfo(FString::Printf(TEXT("Actual LifeOfWater operation=%d magnitude=%.3f durationPolicy=%d period=%.3f"),
        static_cast<int32>(Modifier.ModifierOp.GetValue()), Magnitude,
        static_cast<int32>(Effect->DurationPolicy), Effect->Period.GetValueAtLevel(1.0f)));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
