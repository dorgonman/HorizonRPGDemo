// Public logical persistence refusal/retry against the original optional provider.
#if WITH_DEV_AUTOMATION_TESTS
#include "Serialization/HorizonRPGLogicalSnapshot.h"
#include "Component/HorizonInventorySlotBasedManagerComponent.h"
#include "Component/HorizonInventoryGridBasedManagerComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFeaturesSubsystem.h"
#include "GameFeatureTypes.h"
#include "GameFramework/HorizonRPGDemoCharacter.h"
#include "HorizonAbilitySystemComponent.h"
#include "HorizonAbility.h"
#include "HorizonGameItemUseAction.h"
#include "HorizonDemoDefinitionAvailabilitySubsystem.h"
#include "HorizonRPGDemoLibrary.h"
#include "HorizonEquipItemManagerComponent.h"
#include "HorizonInventoryGridBasedItemInstance.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "Misc/SecureHash.h"
#include "Type/HorizonGameItemInventoryDefinition.h"
#include "DataRegistry.h"
#include "DataRegistrySource_DataTable.h"
#include "DataRegistrySubsystem.h"
#include "DataTable/HorizonInventoryWeightTableRowFragment.h"
#include "HorizonInventoryGridBasedTableRowFragment.h"
#include "DataAsset/HorizonInventoryGridBasedDataAsset.h"
#include "UObject/UnrealType.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"
#if WITH_EDITOR
#include "UObject/SavePackage.h"
#endif

namespace HorizonDemoDLCSnapshotTest
{
struct FCompletion { bool bDone = false; bool bSuccess = false; };
/** Separate compatible definitions for stacking, rotated geometry and filled containers. */
struct FContentFixture
{
    TStrongObjectPtr<UDataRegistry> Registry{NewObject<UDataRegistry>()};
    TStrongObjectPtr<UDataTable> Table;
    TStrongObjectPtr<UHorizonInventoryGridBasedDataAsset> Shape;
    bool bRegistered = false, bExported = false;
    explicit FContentFixture(bool bDeferred = false)
    {
        FString Mode; FParse::Value(FCommandLine::Get(), TEXT("Dlc30Mode="), Mode);
        const bool bExport = Mode == TEXT("Export");
        const bool bCold = !Mode.IsEmpty() && !bExport;
        if (!bDeferred && bCold)
        {
            Table.Reset(LoadObject<UDataTable>(nullptr, TEXT("/Game/Dlc30Fixture/Definitions.Items")));
            Shape.Reset(LoadObject<UHorizonInventoryGridBasedDataAsset>(nullptr, TEXT("/Game/Dlc30Fixture/Grid.Shape")));
            if (!Table || !Shape) return;
        }
        else if (!bDeferred)
        {
        const EObjectFlags Flags = bExport ? RF_Public | RF_Standalone : RF_Transient;
        Table.Reset(NewObject<UDataTable>(CreatePackage(TEXT("/Game/Dlc30Fixture/Definitions")), TEXT("Items"), Flags));
        Shape.Reset(NewObject<UHorizonInventoryGridBasedDataAsset>(CreatePackage(TEXT("/Game/Dlc30Fixture/Grid")), TEXT("Shape"), Flags));
        Table->RowStruct = FHorizonGameItemTableRow::StaticStruct();
        Shape->ItemGrid = FHorizonInventoryGridBasedItemGrid(1, 2);
        FHorizonGameItemTableRow Cargo; Cargo.MaxStackAmount = 99; Cargo.bAutoCreateGameItemActor = false;
        FHorizonInventoryWeightTableRowFragment Weight; Weight.UnitWeightUnits = 250;
        Cargo.InventoryDataFragments.Add(FInstancedStruct::Make(Weight)); Table->AddRow(TEXT("Cargo"), Cargo);
        FHorizonGameItemTableRow Rotated = Cargo; Rotated.MaxStackAmount = 1;
        FHorizonInventoryGridBasedItemTableRowFragment Grid; Grid.GridBasedDataAsset = FSoftObjectPath(Shape.Get());
        Rotated.InventoryDataFragments.Add(FInstancedStruct::Make(Grid)); Table->AddRow(TEXT("Rotated"), Rotated);
        FHorizonGameItemTableRow Equipped = Cargo; Equipped.MaxStackAmount = 1;
        Equipped.UsageType = EHorizonGameItemUsageType::Equippable;
        Equipped.UsageTypeTag = FGameplayTag::RequestGameplayTag(FName(TEXT("GameItem.UsageType.Equippable.Hand")));
        auto& Step = Equipped.ActionSequence.Emplace_GetRef(); Step.ActionType = UHorizonGameItemUseAction_ApplyGAS::StaticClass();
        Step.Parameters.InitializeAs<FHorizonGameItemGASActionParameters>().AbilityList.Add(FSoftClassPath(UHorizonAbility::StaticClass()));
        Table->AddRow(TEXT("Equipped"), Equipped);
        FHorizonGameItemTableRow Bag = Cargo; Bag.MaxStackAmount = 1;
        FHorizonInventoryContainerTableRowFragment Ownership;
        auto& Child = Ownership.OwnedContainers.AddDefaulted_GetRef(); Child.ContainerKey = TEXT("Contents"); Child.Capacity = 3;
        Bag.InventoryDataFragments.Add(FInstancedStruct::Make(Ownership)); Table->AddRow(TEXT("Bag"), Bag);
        }
#if WITH_EDITOR
        if (bExport)
        {
            const FString Root = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Dlc30Fixture"));
            IFileManager::Get().MakeDirectory(*Root, true);
            FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone; Args.SaveFlags = SAVE_NoError;
            const FString TableFile = Root / TEXT("Definitions.uasset"), ShapeFile = Root / TEXT("Grid.uasset");
            bExported = !IFileManager::Get().FileExists(*TableFile) && !IFileManager::Get().FileExists(*ShapeFile)
                && UPackage::SavePackage(Shape->GetPackage(), Shape.Get(), *ShapeFile, Args)
                && UPackage::SavePackage(Table->GetPackage(), Table.Get(), *TableFile, Args);
        }
#endif
        FindFProperty<FNameProperty>(UDataRegistry::StaticClass(), TEXT("RegistryType"))->SetPropertyValue_InContainer(Registry.Get(), TEXT("Dlc30Fixture"));
        FindFProperty<FObjectPropertyBase>(UDataRegistry::StaticClass(), TEXT("ItemStruct"))
            ->SetObjectPropertyValue_InContainer(Registry.Get(), FHorizonGameItemTableRow::StaticStruct());
        auto* Source = NewObject<UDataRegistrySource_DataTable>(Registry.Get(), NAME_None, RF_Transient);
        FDataRegistrySource_DataTableRules Rules; Rules.bPrecacheTable = !bDeferred; Rules.CachedTableKeepSeconds = -1;
        Source->SetSourceTable(bDeferred ? TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/Dlc30Fixture/Definitions.Items")))
            : TSoftObjectPtr<UDataTable>(Table.Get()), Rules);
        FindFProperty<FArrayProperty>(UDataRegistry::StaticClass(), TEXT("DataSources"))
            ->ContainerPtrToValuePtr<TArray<TObjectPtr<UDataRegistrySource>>>(Registry.Get())->Add(Source);
        Registry->MarkRuntimeDirty();
        if (auto* Subsystem = UDataRegistrySubsystem::Get()) bRegistered = Subsystem->LoadRegistryPath(FSoftObjectPath(Registry.Get()));
    }
    ~FContentFixture()
    {
        if (bRegistered) if (auto* Subsystem = UDataRegistrySubsystem::Get()) Subsystem->IgnoreRegistryPath(FSoftObjectPath(Registry.Get()));
        Registry->Deinitialize();
    }
    FHorizonGameItemDefinition Definition(FName Row) const
    { FHorizonGameItemDefinition Value; Value.RegistryId = FDataRegistryId(FName(TEXT("Dlc30Fixture")), Row); return Value; }
};
struct FGraph
{
    UWorld* World = nullptr;
    AHorizonRPGDemoCharacter* Owner = nullptr;
    UHorizonInventorySlotBasedManagerComponent* Slot = nullptr;
    UHorizonInventoryGridBasedManagerComponent* Grid = nullptr;
    UHorizonEquipItemManagerComponent* Equipment = nullptr;
    FGraph()
    {
        World = UWorld::CreateWorld(EWorldType::Game, false);
        if (!World) return;
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        World->InitializeActorsForPlay(FURL{}); World->BeginPlay();
        Owner = World->SpawnActor<AHorizonRPGDemoCharacter>();
        if (!Owner) return;
        Owner->GetAbilitySystemComponent()->InitAbilityActorInfo(Owner, Owner);
        Owner->GetOrCreateRPGDemoAttributeSet();
        Slot = NewObject<UHorizonInventorySlotBasedManagerComponent>(Owner);
        Grid = NewObject<UHorizonInventoryGridBasedManagerComponent>(Owner);
        Equipment = NewObject<UHorizonEquipItemManagerComponent>(Owner);
        Owner->AddInstanceComponent(Slot); Owner->AddInstanceComponent(Grid); Owner->AddInstanceComponent(Equipment);
        Slot->RegisterComponent(); Grid->RegisterComponent(); Equipment->RegisterComponent();
        Slot->InitInventorySlot(7, false);
        Grid->InitInventoryGrid(FHorizonInventoryGridBasedGridSize(8, 8), false);
    }
    ~FGraph()
    {
        if (!World) return;
        if (Owner) if (auto* ASC = Cast<UHorizonAbilitySystemComponent>(Owner->GetAbilitySystemComponent())) ASC->ResetManagedAbilityGrants();
        World->EndPlay(EEndPlayReason::Quit);
        World->DestroyWorld(false); GEngine->DestroyWorldContext(World);
        World->MarkObjectsPendingKill();
    }
    bool Capture(FHorizonRPGLogicalSnapshot& Out) const
    { return FHorizonRPGLogicalSnapshotService::Capture(Slot, Grid, Equipment, Out); }
    EHorizonRPGLogicalSnapshotResult Restore(const FHorizonRPGLogicalSnapshot& Value) const
    { return FHorizonRPGLogicalSnapshotService::Restore(Slot, Grid, Equipment, Value); }
};

class FRun final : public IAutomationLatentCommand
{
public:
    explicit FRun(FAutomationTestBase& InTest) : Test(InTest)
    { FParse::Value(FCommandLine::Get(), TEXT("Dlc30Mode="), Mode); FParse::Value(FCommandLine::Get(), TEXT("Dlc30Payload="), ColdPath); }
    ~FRun()
    { if (Registration && QueryOwner) FHorizonGameItemInventoryDefinitionResolver::RemoveProviderQuery(*QueryOwner.Get(), Registration); }
    bool Update() override
    {
        if (Phase == 0)
        {
            if (Mode == TEXT("Export"))
            { Fixture = MakeUnique<FContentFixture>(); Test.TestTrue(TEXT("DLC30.Export.TaskOwnedCookableAssets"), Fixture->bExported); return true; }
            Features = GEngine->GetEngineSubsystem<UGameFeaturesSubsystem>();
            Bridge = GEngine->GetEngineSubsystem<UHorizonDemoDefinitionAvailabilitySubsystem>();
            if (!Test.TestTrue(TEXT("DLC30.Fixture.OriginalRegisteredProvider"), Features && Bridge
                && Features->GetPluginURLByName(FStringView(TEXT("HorizonRPGDemoDLC01")), URL)
                && Features->GetPluginState(URL) == EGameFeaturePluginState::Registered)) return true;
            Deadline = FPlatformTime::Seconds() + 90;
            Activate(); Phase = 1; return false;
        }
        if (FPlatformTime::Seconds() > Deadline)
        { Test.AddError(TEXT("DLC30.Fixture.TransitionDeadline")); return true; }
        if (Phase == 1)
        {
            if (!Completion->bDone) return false;
            if (!Test.TestTrue(TEXT("DLC30.Fixture.Activated"), Completion->bSuccess)) return true;
            if (Mode == TEXT("AbsentPackage") || Mode == TEXT("AbsentType")) return RejectCold();
            if (Mode == TEXT("Retry"))
            {
                Fixture = MakeUnique<FContentFixture>(); Target = MakeUnique<FGraph>();
                if (!Test.TestTrue(TEXT("DLC30.ColdRetry.OriginalRead"), FFileHelper::LoadFileToArray(Bytes, *ColdPath))) return true;
                const auto* Save = Cast<UHorizonRPGLogicalSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
                if (!Test.TestNotNull(TEXT("DLC30.ColdRetry.NativeHolder"), Save)) return true;
                Test.AddInfo(FString::Printf(TEXT("DLC30.ColdRetry.ManifestVersion=%d Records=%d"), Save->ContentManifest.Version, Save->ContentManifest.Items.Num()));
                Expected = Save->Snapshot; Path = ColdPath; SavedHash = Hash(Bytes);
                for (const auto& Entry : Expected.Equipment.Entries) EquippedId = Entry.ItemInstanceId;
                SlotName = TEXT("Dlc30_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
                Retry = FHorizonRPGLogicalSnapshotService::PrepareRestoreFromBytesForLayouts(Target->Slot, Target->Grid, Target->Equipment, Bytes);
                Phase = 31; return false;
            }
            if (!SaveSource()) return true;
            if (Mode == TEXT("Produce"))
            { Test.AddInfo(FString::Printf(TEXT("DLC30.ColdProducer original=%s bytes=%d SHA1=%s"), *Path, Bytes.Num(), *SavedHash)); return true; }
            if (Mode == TEXT("Pending"))
            {
                Source.Reset(); Fixture.Reset(); CollectGarbage(RF_NoFlags);
                Fixture = MakeUnique<FContentFixture>(true);
                Test.TestNull(TEXT("DLC30.Pending.TableIsNotAlreadyLoaded"), FSoftObjectPath(TEXT("/Game/Dlc30Fixture/Definitions.Items")).ResolveObject());
                QueryOwner.Reset(NewObject<USceneComponent>());
                Provider = MakeShared<FHorizonGameItemProviderAvailability>(); Provider->bAvailable = true; Provider->ProviderEpoch = 1;
                Registration = FHorizonGameItemInventoryDefinitionResolver::InstallProviderQuery(*QueryOwner.Get(),
                    {FName(TEXT("/Game/")), FName(TEXT("/HorizonRPGDemoDLC01/"))},
                    FHorizonGameItemProviderQuery::CreateLambda([State = Provider](const FSoftObjectPath&) { return *State; }));
                Test.TestTrue(TEXT("DLC30.Pending.OwnedProviderQueryInstalled"), Registration != 0);
                Target = MakeUnique<FGraph>(); CancelTarget = MakeUnique<FGraph>(); TeardownTarget = MakeUnique<FGraph>();
                Target->Capture(PendingBefore);
                BeforeComponents = Target->Owner->GetInstanceComponents().Num();
                Retry = FHorizonRPGLogicalSnapshotService::PrepareRestoreFromBytesForLayouts(Target->Slot, Target->Grid, Target->Equipment, Bytes);
                TSet<uint64> ExistingTokens;
                for (const auto& Work : FHorizonGameItemInventoryDefinitionResolver::GetContentWorkSnapshot()) ExistingTokens.Add(Work.Token);
                Rejection = FHorizonRPGLogicalSnapshotService::PrepareRestoreFromBytesForLayouts(CancelTarget->Slot, CancelTarget->Grid, CancelTarget->Equipment, Bytes);
                TSet<uint64> CancelTokens;
                for (const auto& Work : FHorizonGameItemInventoryDefinitionResolver::GetContentWorkSnapshot())
                    if (Work.bNativeAcquire && !ExistingTokens.Contains(Work.Token)) CancelTokens.Add(Work.Token);
                Teardown = FHorizonRPGLogicalSnapshotService::PrepareRestoreFromBytesForLayouts(TeardownTarget->Slot, TeardownTarget->Grid, TeardownTarget->Equipment, Bytes);
                for (auto* Preparation : {Retry.Get(), Rejection.Get(), Teardown.Get()})
                {
                    const auto& State = Preparation->GetReport();
                    Test.AddInfo(FString::Printf(TEXT("DLC30.Pending.InitialResult=%d"), int32(State.Result)));
                    for (const auto& Need : State.Requirements) Test.AddInfo(FString::Printf(TEXT("DLC30.Pending.Requirement state=%d path=%s detail=%s"),
                        int32(Need.State), *Need.Path, *Need.Detail));
                }
                Test.TestTrue(TEXT("DLC30.Pending.RealNativeAcquire"), Retry->GetReport().Result == EHorizonRPGLogicalSnapshotResult::Pending
                    && Rejection->GetReport().Result == EHorizonRPGLogicalSnapshotResult::Pending && Teardown->GetReport().Result == EHorizonRPGLogicalSnapshotResult::Pending);
                Rejection->Cancel();
                const auto NativeWork = FHorizonGameItemInventoryDefinitionResolver::GetContentWorkSnapshot();
                bool bCancelledNativeRetained = !CancelTokens.IsEmpty();
                for (const uint64 Token : CancelTokens) bCancelledNativeRetained &= NativeWork.ContainsByPredicate(
                    [Token](const auto& Work) { return Work.Token == Token && Work.bNativeAcquire; });
                Test.TestTrue(TEXT("DLC30.Pending.LocalCancellationRetainsItsNativeIO"), bCancelledNativeRetained);
                FHorizonRPGLogicalSnapshot BeforeTeardown;
                Test.TestTrue(TEXT("DLC30.Pending.NoMutationBeforeWorldTeardown"), TeardownTarget->Capture(BeforeTeardown)
                    && FHorizonRPGLogicalSnapshot::StaticStruct()->CompareScriptStruct(&PendingBefore, &BeforeTeardown, 0));
                TeardownTarget.Reset();
                Provider->bAvailable = false; ++Provider->ProviderEpoch;
                Phase = 51; return false;
            }
            Source.Reset(); CollectGarbage(RF_NoFlags);
            Target = MakeUnique<FGraph>();
            PendingId = FGuid::NewGuid();
            const auto Captured = MakeShared<FCompletion>(); Completion = Captured;
            Bridge->RequestCooperativeDeactivation(Target->Owner, PendingId, [Captured](const auto& Result)
            { Captured->bDone = true; Captured->bSuccess = Result.Outcome == EHorizonRPGContentDeactivationOutcome::Completed; });
            Phase = 2; return false;
        }
        if (Phase == 2)
        {
            if (!Completion->bDone) return false;
            if (!Test.TestTrue(TEXT("DLC30.Fixture.InstalledInactive"), Completion->bSuccess
                && Features->GetPluginState(URL) != EGameFeaturePluginState::Active)) return true;
            FHorizonRPGLogicalSnapshot Before, After;
            if (!Test.TestTrue(TEXT("DLC30.Before.FullDestinationCapture"), Target->Capture(Before))) return true;
            BeforeComponents = Target->Owner->GetInstanceComponents().Num();
            Rejection = FHorizonRPGLogicalSnapshotService::PrepareRestoreFromBytesForLayouts(Target->Slot, Target->Grid, Target->Equipment, Bytes);
            const auto Result = Rejection->GetReport().Result;
            Test.AddInfo(FString::Printf(TEXT("DLC30.BaselineInactiveRestore result=%d bytes=%d hash=%s"),
                int32(Result), Bytes.Num(), *Hash(Bytes)));
            Test.TestTrue(TEXT("DLC30.Inactive.WholeRestoreRefused"), Result != EHorizonRPGLogicalSnapshotResult::Committed);
            Test.TestTrue(TEXT("DLC30.RED.InactiveIsNotAMissingDefinitionInPresentContent"),
                Result != EHorizonRPGLogicalSnapshotResult::MissingDefinition);
            Test.TestTrue(TEXT("DLC30.Inactive.TypedActionableRequirement"), Result == EHorizonRPGLogicalSnapshotResult::ContentUnavailable
                && Rejection->GetReport().Requirements.ContainsByPredicate([](const auto& Requirement)
                    { return Requirement.State == EHorizonRPGSnapshotRequirementState::ProviderUnavailable
                        && Requirement.Path.StartsWith(TEXT("/HorizonRPGDemoDLC01/")); }));
            Test.TestTrue(TEXT("DLC30.Inactive.CommitStillRefused"), Rejection->Commit() == Result);
            Test.TestTrue(TEXT("DLC30.Inactive.OpaqueBytesRetained"), Rejection->GetOriginalBytes() == Bytes);
            Test.TestFalse(TEXT("DLC30.Inactive.ActualDemoCallerRefusesWriteback"), UHorizonRPGDemoLibrary::SaveLogicalSnapshotAfterRestore(
                *Rejection, Target->Slot, Target->Grid, Target->Equipment, SlotName));
            Test.TestTrue(TEXT("DLC30.Inactive.FullDestinationUnchanged"), Target->Capture(After)
                && FHorizonRPGLogicalSnapshot::StaticStruct()->CompareScriptStruct(&Before, &After, 0));
            Test.TestEqual(TEXT("DLC30.Inactive.NoOwnedComponentsAdded"), Target->Owner->GetInstanceComponents().Num(), BeforeComponents);
            TArray<uint8> Disk;
            Test.TestTrue(TEXT("DLC30.Inactive.PreviousSuccessfulFileUnchanged"), FFileHelper::LoadFileToArray(Disk, *Path)
                && Disk == Bytes && Hash(Disk) == SavedHash);
            Test.TestTrue(TEXT("DLC30.Inactive.PreviousSuccessfulSlotUnchanged"), UGameplayStatics::LoadDataFromSlot(Disk, SlotName, 0)
                && Disk == Bytes && Hash(Disk) == SavedHash);
            Test.TestEqual(TEXT("DLC30.Inactive.NoGASGranted"), Target->Owner->GetAbilitySystemComponent()->GetActivatableAbilities().Num(), 0);
            Bridge->ReleaseCooperativeDeactivationResult(PendingId);
            Activate(); Phase = 3; return false;
        }
        if (Phase == 51)
        {
            if (NativeAcquirePending()) return false;
            const auto Result = Retry->GetReport().Result;
            Test.TestTrue(TEXT("DLC30.Pending.WithdrawalCannotAuthorizeLateCallback"), Result == EHorizonRPGLogicalSnapshotResult::ContentUnavailable
                || Result == EHorizonRPGLogicalSnapshotResult::StaleContent);
            Test.TestTrue(TEXT("DLC30.Pending.WithdrawnCommitRefused"), Retry->Commit() == Result);
            Test.TestTrue(TEXT("DLC30.Pending.CancelledCommitRefusedAfterNativeCompletion"), Rejection->Commit() == EHorizonRPGLogicalSnapshotResult::Cancelled);
            Test.TestTrue(TEXT("DLC30.Pending.WorldTeardownRefusesLateCompletion"), Teardown->Commit() == EHorizonRPGLogicalSnapshotResult::Cancelled);
            for (auto* Graph : {Target.Get(), CancelTarget.Get()})
            {
                FHorizonRPGLogicalSnapshot After;
                Test.TestTrue(TEXT("DLC30.Pending.FullDestinationUnchangedThroughCallback"), Graph->Capture(After)
                    && FHorizonRPGLogicalSnapshot::StaticStruct()->CompareScriptStruct(&PendingBefore, &After, 0));
                Test.TestEqual(TEXT("DLC30.Pending.NoGASApplied"), Graph->Owner->GetAbilitySystemComponent()->GetActivatableAbilities().Num(), 0);
                Test.TestEqual(TEXT("DLC30.Pending.NoOwnedComponentMutation"), Graph->Owner->GetInstanceComponents().Num(), BeforeComponents);
            }
            TArray<uint8> Original;
            Test.TestTrue(TEXT("DLC30.Pending.SavedBytesAndRetryInputUnchanged"), FFileHelper::LoadFileToArray(Original, *Path)
                && Original == Bytes && Rejection->GetOriginalBytes() == Bytes && Teardown->GetOriginalBytes() == Bytes && Retry->GetOriginalBytes() == Bytes);
            FHorizonGameItemInventoryDefinitionResolver::RemoveProviderQuery(*QueryOwner.Get(), Registration); Registration = 0;
            return true;
        }
        if (Phase == 3)
        {
            if (!Completion->bDone) return false;
            if (!Test.TestTrue(TEXT("DLC30.Retry.SameProviderReactivated"), Completion->bSuccess)) return true;
            TArray<uint8> Original;
            if (!Test.TestTrue(TEXT("DLC30.Retry.ReadOriginalFile"), FFileHelper::LoadFileToArray(Original, *Path)
                && Original == Bytes && Hash(Original) == SavedHash)) return true;
            Retry = FHorizonRPGLogicalSnapshotService::PrepareRestoreFromBytesForLayouts(Target->Slot, Target->Grid, Target->Equipment, Original);
            Phase = 31; return false;
        }
        if (Phase == 31)
        {
            if (Retry->GetReport().Result == EHorizonRPGLogicalSnapshotResult::Pending) return false;
            Fixture->Shape.Reset(); GCAfterFrame = GFrameCounter + 2; Phase = 32; return false;
        }
        if (Phase == 32)
        {
            if (GFrameCounter < GCAfterFrame) return false;
            CollectGarbage(RF_NoFlags);
            if (Expected.Items.ContainsByPredicate([](const auto& Value) { return Value.DefinitionId.RegistryType == FName(TEXT("Dlc30Fixture"))
                && Value.DefinitionId.ItemName == TEXT("Rotated"); }))
                Test.TestNotNull(TEXT("DLC30.Retry.PreparedRequiredAssetSurvivesGCBeforeCommit"),
                    FSoftObjectPath(TEXT("/Game/Dlc30Fixture/Grid.Shape")).ResolveObject());
            const auto CommitResult = Retry->Commit();
            Test.AddInfo(FString::Printf(TEXT("DLC30.Retry.CommitResult=%d"), int32(CommitResult)));
            Test.TestTrue(TEXT("DLC30.Retry.OriginalPayloadCommitted"), CommitResult == EHorizonRPGLogicalSnapshotResult::Committed);
            FHorizonRPGLogicalSnapshot Actual;
            Test.TestTrue(TEXT("DLC30.Retry.ExactIdsQuantityPlacementCustodyAndEquip"), Target->Capture(Actual)
                && FHorizonRPGLogicalSnapshot::StaticStruct()->CompareScriptStruct(&Expected, &Actual, 0));
            TArray<uint8> Original;
            Test.TestTrue(TEXT("DLC30.Retry.OriginalFileStillUnchanged"), FFileHelper::LoadFileToArray(Original, *Path) && Original == Bytes);
            Test.TestTrue(TEXT("DLC30.Retry.SecondRestoreDoesNotDuplicate"), Target->Restore(Expected)
                == EHorizonRPGLogicalSnapshotResult::TargetNotEmpty);
            Test.TestTrue(TEXT("DLC30.Retry.ActualDemoCallerAllowsCommittedSave"), UHorizonRPGDemoLibrary::SaveLogicalSnapshotAfterRestore(
                *Retry, Target->Slot, Target->Grid, Target->Equipment, SlotName));
            auto* ASC = Cast<UHorizonAbilitySystemComponent>(Target->Owner->GetAbilitySystemComponent());
            TArray<FHorizonSharedAbilityGrant> Grants;
            const bool bBusy = ASC->GetContentTransitionSnapshot(Grants);
            Test.TestTrue(TEXT("DLC30.Retry.SourceOwnedGASMatchesEquipIntent"), !bBusy
                && (Expected.Equipment.Entries.IsEmpty() ? Grants.IsEmpty() : !Grants.IsEmpty()));
            for (const auto& Grant : Grants) for (const auto& Lease : Grant.Leases)
            {
                const auto* SourceItem = Cast<UHorizonGameItemInstance>(Lease.SourceObject.Get());
                Test.TestTrue(TEXT("DLC30.Retry.GASOwnedOnlyByRestoredEquipItem"), SourceItem && SourceItem->GetInstanceId() == EquippedId
                    && SourceItem->GetGameItemDefinition().RegistryId == Fixture->Definition(TEXT("Equipped")).RegistryId
                    && SourceItem->GetWorld() == Target->World && SourceItem != OldEquipped.Get());
            }
            Test.AddInfo(FString::Printf(TEXT("DLC30.Checkpoint original=%s bytes=%d SHA1=%s"), *Path, Bytes.Num(), *SavedHash));
            Target.Reset(); CollectGarbage(RF_NoFlags);
            const auto Captured = MakeShared<FCompletion>(); Completion = Captured;
            Features->ChangeGameFeatureTargetState(URL, EGameFeatureTargetState::Registered,
                FGameFeaturePluginChangeStateComplete::CreateLambda([Captured](const auto& Result)
                { Captured->bDone = true; Captured->bSuccess = Result.HasValue(); }));
            Phase = 4; return false;
        }
        if (!Completion->bDone) return false;
        Test.TestTrue(TEXT("DLC30.Cleanup.OriginalRegisteredState"), Completion->bSuccess
            && Features->GetPluginState(URL) == EGameFeaturePluginState::Registered);
        return true;
    }
private:
    bool NativeAcquirePending() const
    {
        return FHorizonGameItemInventoryDefinitionResolver::GetContentWorkSnapshot().ContainsByPredicate([](const auto& Work)
            { return Work.bNativeAcquire && Work.DefinitionId.RegistryType == FName(TEXT("Dlc30Fixture")); });
    }
    bool RejectCold()
    {
        Target = MakeUnique<FGraph>();
        if (!Test.TestTrue(TEXT("DLC30.Cold.OriginalRead"), FFileHelper::LoadFileToArray(Bytes, *ColdPath))) return true;
        FHorizonRPGLogicalSnapshot Before, After; Target->Capture(Before);
        const int32 Components = Target->Owner->GetInstanceComponents().Num();
        const bool bPackageAbsent = Mode == TEXT("AbsentPackage");
        const FString Package = TEXT("/Game/Dlc30Fixture/Definitions");
        const FString DlcPackage = TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01");
        const FString Type = TEXT("/Script/HorizonDlcSnapshotFixture.DlcSnapshotIntrinsic");
        Test.AddInfo(FString::Printf(TEXT("DLC30.ColdEvidence mode=%s packageExists=%d nativeType=%d moduleLoaded=%d bytes=%d SHA1=%s"),
            *Mode, FPackageName::DoesPackageExist(Package), FindObject<UScriptStruct>(nullptr, *Type) != nullptr,
            FModuleManager::Get().IsModuleLoaded(TEXT("HorizonDlcSnapshotFixture")), Bytes.Num(), *Hash(Bytes)));
        if (bPackageAbsent)
        {
            Test.TestFalse(TEXT("DLC30.Cold.RequiredPackageActuallyAbsent"), FPackageName::DoesPackageExist(Package));
            Test.TestNull(TEXT("DLC30.Cold.RequiredPackageLoadCannotResolve"), FSoftObjectPath(Package + TEXT(".Items")).TryLoad());
            Test.TestFalse(TEXT("DLC30.Cold.OriginalDLCPackageActuallyAbsent"), FPackageName::DoesPackageExist(DlcPackage));
            Test.TestNull(TEXT("DLC30.Cold.OriginalDLCPackageCannotResolve"), FSoftObjectPath(DlcPackage + TEXT(".DT_Item_DLC01")).TryLoad());
        }
        else
        {
            Test.TestTrue(TEXT("DLC30.Cold.RequiredPackagePresent"), FPackageName::DoesPackageExist(Package));
            Test.TestNull(TEXT("DLC30.Cold.NativeTypeActuallyAbsent"), FindObject<UScriptStruct>(nullptr, *Type));
            Test.TestFalse(TEXT("DLC30.Cold.NativeModuleAbsent"), FModuleManager::Get().IsModuleLoaded(TEXT("HorizonDlcSnapshotFixture")));
        }
        const auto Prepared = FHorizonRPGLogicalSnapshotService::PrepareRestoreFromBytesForLayouts(Target->Slot, Target->Grid, Target->Equipment, Bytes);
        const auto& Report = Prepared->GetReport();
        Test.TestTrue(TEXT("DLC30.Cold.WholeRestoreRefusedBeforeDecode"), Report.Result == EHorizonRPGLogicalSnapshotResult::ContentUnavailable);
        Test.TestTrue(TEXT("DLC30.Cold.RequiredContentExplained"), Report.Requirements.ContainsByPredicate([&](const auto& Value)
        { return bPackageAbsent ? Value.State == EHorizonRPGSnapshotRequirementState::PackageAbsent
                && (Value.Path.StartsWith(Package) || Value.Path.StartsWith(DlcPackage))
            : Value.State == EHorizonRPGSnapshotRequirementState::TypeAbsent && Value.Path == Type; }));
        Test.TestTrue(TEXT("DLC30.Cold.CommitRefused"), Prepared->Commit() == Report.Result);
        Test.TestTrue(TEXT("DLC30.Cold.OpaqueBytesRetained"), Prepared->GetOriginalBytes() == Bytes);
        SlotName = TEXT("Dlc30_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        Test.TestTrue(TEXT("DLC30.Cold.SuccessfulSlotSeed"), UGameplayStatics::SaveDataToSlot(Bytes, SlotName, 0));
        Test.TestFalse(TEXT("DLC30.Cold.PublicCallerRefusesOverwrite"), UHorizonRPGDemoLibrary::SaveLogicalSnapshotAfterRestore(
            *Prepared, Target->Slot, Target->Grid, Target->Equipment, SlotName));
        TArray<uint8> Unchanged;
        Test.TestTrue(TEXT("DLC30.Cold.SavedBytesUnchanged"), UGameplayStatics::LoadDataFromSlot(Unchanged, SlotName, 0) && Unchanged == Bytes
            && FFileHelper::LoadFileToArray(Unchanged, *ColdPath) && Unchanged == Bytes);
        Test.TestTrue(TEXT("DLC30.Cold.FullLiveGraphUnchanged"), Target->Capture(After)
            && FHorizonRPGLogicalSnapshot::StaticStruct()->CompareScriptStruct(&Before, &After, 0));
        Test.TestEqual(TEXT("DLC30.Cold.NoOwnedComponentMutation"), Target->Owner->GetInstanceComponents().Num(), Components);
        Test.TestEqual(TEXT("DLC30.Cold.NoGASMutation"), Target->Owner->GetAbilitySystemComponent()->GetActivatableAbilities().Num(), 0);
        return true;
    }
    static FString Hash(const TArray<uint8>& Value)
    { FSHAHash Digest; FSHA1::HashBuffer(Value.GetData(), Value.Num(), Digest.Hash); return Digest.ToString(); }
    void Activate()
    {
        const auto Captured = MakeShared<FCompletion>(); Completion = Captured;
        Features->LoadAndActivateGameFeaturePlugin(URL, FGameFeaturePluginLoadComplete::CreateLambda([Captured](const auto& Result)
        { Captured->bDone = true; Captured->bSuccess = Result.HasValue(); }));
    }
    bool SaveSource()
    {
        Fixture = MakeUnique<FContentFixture>();
        if (!Test.TestTrue(TEXT("DLC30.Fixture.PublicNativeRegistry"), Fixture->bRegistered)) return false;
        Source = MakeUnique<FGraph>();
        FHorizonGameItemDefinition DLC, Base;
        DLC.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("DLC01_Weapon01")));
        Base.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("CatCoin")));
        auto* Item = Source->Grid->CreateInventoryItemInstance(Source->Grid->GetItemInstanceClass(), DLC, false);
        auto* Stack = Source->Slot->CreateInventoryItemInstance(Source->Slot->GetItemInstanceClass(), Base, false);
        if (!Test.TestTrue(TEXT("DLC30.Source.PublicFactory"), Item && Stack)) return false;
        Item->SetGameItemAmount(1); Stack->SetGameItemAmount(7);
        if (!Test.TestTrue(TEXT("DLC30.Source.PublicPlacement"), Source->Grid->AddItemInstanceAtSlotID(9, Item)
            && Source->Slot->AddItemInstanceAtSlotID(3, Stack))) return false;
        auto* Equipped = Source->Slot->CreateInventoryItemInstance(Source->Slot->GetItemInstanceClass(), Fixture->Definition(TEXT("Equipped")), false);
        if (!Test.TestNotNull(TEXT("DLC30.Source.SeparateEquipAndGASItem"), Equipped)) return false;
        Equipped->SetGameItemAmount(1);
        if (!Test.TestTrue(TEXT("DLC30.Source.PublicEquipItemPlacement"), Source->Slot->AddItemInstanceAtSlotID(4, Equipped))) return false;
        EquippedId = Equipped->GetInstanceId(); OldEquipped = Equipped;
        auto* Rotated = Cast<UHorizonInventoryGridBasedItemInstance>(Source->Grid->CreateInventoryItemInstance(
            Source->Grid->GetItemInstanceClass(), Fixture->Definition(TEXT("Rotated")), false));
        if (!Test.TestNotNull(TEXT("DLC30.Source.SeparateNonSquareItem"), Rotated)) return false;
        Rotated->SetGameItemAmount(1);
        if (auto* Type = FindObject<UScriptStruct>(nullptr, TEXT("/Script/HorizonDlcSnapshotFixture.DlcSnapshotIntrinsic")))
        {
            FInstancedStruct Typed; Typed.InitializeAs(Type);
            if (!Test.TestTrue(TEXT("DLC30.Source.PublicOptionalTypedPayload"), Rotated->SetIntrinsicFragment(Typed))) return false;
        }
        else if (Mode == TEXT("Produce")) { Test.AddError(TEXT("DLC30.Source.OptionalNativeTypeRequired")); return false; }
        if (!Test.TestTrue(TEXT("DLC30.Source.NonSquarePlacement"), Source->Grid->AddItemInstanceAtSlotID(36, Rotated))) return false;
        const auto ShapeBefore = Rotated->GetNormalizedLiveItemGrid(); TArray<int32> Cells;
        if (!Test.TestTrue(TEXT("DLC30.Source.PublicNonSquareRotation"), ShapeBefore.Size.Column != ShapeBefore.Size.Row
            && Source->Grid->TryRotate(Rotated, EHorizonInventoryRotationDirection::Right, Cells))) return false;
        UHorizonInventoryBaseManagerComponent* Destination = Source->Slot;
        for (int32 Depth = 0; Depth < 2; ++Depth)
        {
            auto* Bag = Destination->CreateInventoryItemInstance(Destination->GetItemInstanceClass(), Fixture->Definition(TEXT("Bag")), false);
            if (!Bag) return false;
            Bag->SetGameItemAmount(1);
            if (!Test.TestTrue(TEXT("DLC30.Source.PublicNestedBagPlacement"), Destination->AddItemInstanceAtSlotID(0, Bag))) return false;
            TArray<UHorizonInventoryBaseManagerComponent*> Managers; Source->Owner->GetComponents(Managers);
            Destination = nullptr;
            for (auto* Manager : Managers) if (Manager->GetInventoryContainerReference().OwnerItemInstanceId == Bag->GetInstanceId()
                && Manager->GetInventoryContainerReference().ContainerKey == TEXT("Contents")) Destination = Manager;
            if (!Test.TestNotNull(TEXT("DLC30.Source.ActualOwnedChild"), Destination)) return false;
        }
        auto* Cargo = Destination->CreateInventoryItemInstance(Destination->GetItemInstanceClass(), Fixture->Definition(TEXT("Cargo")), false);
        if (!Cargo) return false; Cargo->SetGameItemAmount(4);
        if (!Test.TestTrue(TEXT("DLC30.Source.FilledNestedContents"), Destination->AddItemInstanceAtSlotID(1, Cargo))) return false;
        if (!Test.TestTrue(TEXT("DLC30.Source.PublicEquipIntentAndGAS"), Source->Equipment->EquipItem(
            Equipped, EHorizonEquipItemState::Active, true, false))) return false;
        TArray<FHorizonSharedAbilityGrant> SourceGrants;
        const auto* SourceASC = Cast<UHorizonAbilitySystemComponent>(Source->Owner->GetAbilitySystemComponent());
        if (!Test.TestTrue(TEXT("DLC30.Source.RealManagedGASGranted"), SourceASC
            && !SourceASC->GetContentTransitionSnapshot(SourceGrants) && !SourceGrants.IsEmpty())) return false;
        if (!Test.TestTrue(TEXT("DLC30.Source.CapturePublicGraph"), Source->Capture(Expected))) return false;
        auto* Save = Cast<UHorizonRPGLogicalSaveGame>(UGameplayStatics::CreateSaveGameObject(UHorizonRPGLogicalSaveGame::StaticClass()));
        if (!Save) return false;
        if (!Test.TestTrue(TEXT("DLC30.Source.PublicManifestCapture"), FHorizonRPGLogicalSnapshotService::CaptureSaveGameForLayouts(
            Source->Slot, Source->Grid, Source->Equipment, *Save))) return false;
        Expected = Save->Snapshot;
        if (Mode == TEXT("Produce")) Test.TestTrue(TEXT("DLC30.Source.ActualOptionalTypeAndFieldsCaptured"), Expected.Items.ContainsByPredicate([](const auto& Value)
            { return Value.IntrinsicFragments.ContainsByPredicate([](const auto& Fragment)
                { return Fragment.FragmentTypePath == TEXT("/Script/HorizonDlcSnapshotFixture.DlcSnapshotIntrinsic") && Fragment.Fields.Num() == 2; }); }));
        if (!Test.TestTrue(TEXT("DLC30.Source.PublicSaveToMemory"), UGameplayStatics::SaveGameToMemory(Save, Bytes))) return false;
        Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Validation/Dlc30Checkpoint"),
            FGuid::NewGuid().ToString(EGuidFormats::Digits), TEXT("Original.sav"));
        if (Mode == TEXT("Produce"))
        { if (!Test.TestTrue(TEXT("DLC30.Source.NewOriginalPayloadPath"), !ColdPath.IsEmpty() && !IFileManager::Get().FileExists(*ColdPath))) return false; Path = ColdPath; }
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
        SavedHash = Hash(Bytes);
        SlotName = TEXT("Dlc30_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
        if (!Test.TestTrue(TEXT("DLC30.Source.SuccessfulPublicSlotSave"), UGameplayStatics::SaveDataToSlot(Bytes, SlotName, 0))) return false;
        BeforeComponents = Source->Owner->GetInstanceComponents().Num();
        return Test.TestTrue(TEXT("DLC30.Source.SuccessfulPayloadSaved"), FFileHelper::SaveArrayToFile(Bytes, *Path));
    }
    FAutomationTestBase& Test;
    UGameFeaturesSubsystem* Features = nullptr;
    UHorizonDemoDefinitionAvailabilitySubsystem* Bridge = nullptr;
    TUniquePtr<FGraph> Source, Target, CancelTarget, TeardownTarget;
    TUniquePtr<FContentFixture> Fixture;
    TSharedPtr<FHorizonRPGSnapshotRestorePreparation> Rejection, Retry, Teardown;
    TStrongObjectPtr<UObject> QueryOwner;
    TSharedPtr<FHorizonGameItemProviderAvailability> Provider;
    uint64 Registration = 0;
    TSharedPtr<FCompletion> Completion;
    FHorizonRPGLogicalSnapshot Expected, PendingBefore;
    TArray<uint8> Bytes;
    FString URL, Path, SavedHash, SlotName, Mode, ColdPath;
    FGuid PendingId, EquippedId;
    TWeakObjectPtr<UHorizonGameItemInstance> OldEquipped;
    double Deadline = 0;
    uint64 GCAfterFrame = 0;
    int32 Phase = 0, BeforeComponents = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCSnapshotCheckpoint,
    "Plugin.HorizonRPGDemo.DLCSnapshot.PublicSavedPayloadInactiveRetry",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)
bool FHorizonDemoDLCSnapshotCheckpoint::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HorizonDemoDLCSnapshotTest::FRun(*this));
    return true;
}
#endif
