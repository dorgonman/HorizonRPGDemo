// Real project entrypoint and original feature lifecycle; no rendered input is driven.
#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystemComponent.h"
#include "Component/HorizonInventoryGridBasedManagerComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFeaturePluginOperationResult.h"
#include "GameFeaturesSubsystem.h"
#include "GameFeatureTypes.h"
#include "GameFramework/HorizonRPGDemoCharacter.h"
#include "HAL/PlatformTime.h"
#include "HorizonAbilitySystemComponent.h"
#include "HorizonEquipItemManagerComponent.h"
#include "HorizonGameItemLibrary.h"
#include "HorizonGameItem.h"
#include "HorizonGameItemUseAction.h"
#include "DataRegistry.h"
#include "DataRegistrySource_DataTable.h"
#include "DataRegistrySubsystem.h"
#include "DataTable/HorizonInventoryWeightTableRowFragment.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include "HorizonDemoDLCDeactivationTestTypes.h"
#include "HorizonDemoDefinitionAvailabilitySubsystem.h"
#include "HorizonInventoryGridBasedItemInstance.h"
#include "HorizonInventoryOperation.h"
#include "HorizonInventoryConsumableOperation.h"
#include "Misc/AutomationTest.h"
#include "Type/HorizonGameItemDefinition.h"
#include "Type/HorizonGameItemDefinitionValidation.h"
#include "Type/HorizonGameItemInventoryDefinition.h"
#include "Type/HorizonGameItemLogicalSnapshot.h"

namespace HorizonDemoDLCDeactivationTest
{
enum class ECase { Occupied, Empty, Admission, Equipped, GAS, NativeCancelled, NativeSharedCache, NativeIndependent,
    Nested, SharedWorld, PreparationTimeout, ActionWork, Reservation, Recovery, NativeWorldLoss, RawBypass, ReceiptBound };

/** Native canonical test source; never changes the original action's table or source list. */
struct FOwnedDefinition
{
    TStrongObjectPtr<UDataRegistry> Registry{NewObject<UDataRegistry>(GetTransientPackage(), NAME_None, RF_Transient)};
    TStrongObjectPtr<UDataTable> Table;
    FName RowName = TEXT("Item");
    bool bRegistered = false;
    explicit FOwnedDefinition(const FHorizonGameItemTableRow& Row, bool bPrecache = true, bool bGoverned = false)
    {
        UObject* Outer = bGoverned ? CreatePackage(*FString::Printf(TEXT("/HorizonRPGDemoDLC01/Dlc29_%s"),
            *FGuid::NewGuid().ToString(EGuidFormats::Digits))) : GetTransientPackage();
        Table.Reset(NewObject<UDataTable>(Outer, NAME_None, RF_Transient));
        Table->RowStruct = FHorizonGameItemTableRow::StaticStruct(); Table->AddRow(RowName, Row);
        Initialize(bPrecache);
    }
    FOwnedDefinition(const UDataTable& ImmutableTable, FName ExistingRowName)
        : Table(const_cast<UDataTable*>(&ImmutableTable)), RowName(ExistingRowName) { Initialize(false); }
    void Initialize(bool bPrecache)
    {
        const FName Type(*FString::Printf(TEXT("Dlc29_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits)));
        FindFProperty<FNameProperty>(UDataRegistry::StaticClass(), TEXT("RegistryType"))->SetPropertyValue_InContainer(Registry.Get(), Type);
        FindFProperty<FObjectPropertyBase>(UDataRegistry::StaticClass(), TEXT("ItemStruct"))
            ->SetObjectPropertyValue_InContainer(Registry.Get(), FHorizonGameItemTableRow::StaticStruct());
        auto* Source = NewObject<UDataRegistrySource_DataTable>(Registry.Get(), NAME_None, RF_Transient);
        FDataRegistrySource_DataTableRules Rules; Rules.bPrecacheTable = bPrecache; Rules.CachedTableKeepSeconds = -1;
        Source->SetSourceTable(Table.Get(), Rules);
        FindFProperty<FArrayProperty>(UDataRegistry::StaticClass(), TEXT("DataSources"))
            ->ContainerPtrToValuePtr<TArray<TObjectPtr<UDataRegistrySource>>>(Registry.Get())->Add(Source);
        Registry->MarkRuntimeDirty();
        if (auto* Registries = UDataRegistrySubsystem::Get()) bRegistered = Registries->LoadRegistryPath(FSoftObjectPath(Registry.Get()));
    }
    ~FOwnedDefinition()
    {
        if (bRegistered) if (auto* Registries = UDataRegistrySubsystem::Get()) Registries->IgnoreRegistryPath(FSoftObjectPath(Registry.Get()));
        Registry->Deinitialize();
    }
    FHorizonGameItemDefinition Definition() const
    { FHorizonGameItemDefinition Value; Value.RegistryId = FDataRegistryId(Registry->GetRegistryType(), RowName); return Value; }
};

struct FNativeCompletion
{
    bool bDone = false;
    bool bSuccess = false;
    int32 Calls = 0;
};

class FOccupiedRun final : public IAutomationLatentCommand
{
public:
    explicit FOccupiedRun(FAutomationTestBase& InTest, ECase InCase = ECase::Occupied) : Test(InTest), Case(InCase)
    {
        Definition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("DLC01_Weapon01")));
        Base.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("CatCoin")));
    }

    ~FOccupiedRun() override
    {
        Detach();
        DestroyOwnedWorld();
    }

    bool Update() override
    {
        if (bFinished) { return true; }
        if (Phase == 0)
        {
            if (!Start()) { return BeginCleanup(); }
            return false;
        }
        if (FPlatformTime::Seconds() > Deadline)
        {
            if (Phase >= 90)
            {
                Test.AddError(TEXT("DLC29.Fixture.CleanupDeadlineNotRestored"));
                DestroyOwnedWorld();
                return Finish();
            }
            Test.AddError(TEXT("DLC29.Fixture.TransitionDeadline"));
            return BeginCleanup();
        }
        if (Phase == 1)
        {
            if (!Native->bDone) { return false; }
            if (!Test.TestTrue(TEXT("DLC29.Fixture.ActualActivation"), Native->bSuccess
                && Native->Calls == 1 && Features->GetPluginState(URL) == EGameFeaturePluginState::Active)
                || !CreateOccupiedItem()) { return BeginCleanup(); }
            if (Case == ECase::Admission) { VerifyAdmission(); return BeginCleanup(); }
            if (Case == ECase::ReceiptBound) { VerifyReceiptBound(); return BeginCleanup(); }
            if (Case == ECase::ActionWork || Case == ECase::Reservation || Case == ECase::Recovery)
            { VerifyActionWork(); return BeginCleanup(); }
            if (Case == ECase::RawBypass)
            {
                PendingId = FGuid::NewGuid();
                BeforeView = FHorizonGameItemInventoryDefinitionResolver::GetDefinitionView(Definition);
                const auto Ready = Bridge->PrepareCooperativeDeactivation(Target, PendingId);
                if (!Test.TestTrue(TEXT("DLC29.Bypass.ActualPreparationOwnsAdmission"),
                    Ready.Outcome == EHorizonRPGContentDeactivationOutcome::Ready
                    && !FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen())) return BeginCleanup();
                Test.AddExpectedError(TEXT("DLC29.UnsupportedEngineBypass"), EAutomationExpectedErrorFlags::Contains, 1, false);
                Native = MakeShared<FNativeCompletion>(); const auto Captured = Native;
                Features->DeactivateGameFeaturePlugin(URL, FGameFeaturePluginDeactivateComplete::CreateLambda(
                    [Captured](const UE::GameFeatures::FResult& Result)
                    { Captured->bDone = true; Captured->bSuccess = Result.HasValue(); ++Captured->Calls; }));
                const auto DuringRaw = Bridge->GetCooperativeDeactivationResult(PendingId);
                Test.TestFalse(TEXT("DLC29.Bypass.ActiveExternalOwnerCannotBeForgotten"), Bridge->ReleaseCooperativeDeactivationResult(PendingId));
                Test.TestTrue(TEXT("DLC29.Bypass.AdmissionHeldWithoutCooperativeCompletion"),
                    (DuringRaw.Outcome == EHorizonRPGContentDeactivationOutcome::Ready
                        || DuringRaw.Outcome == EHorizonRPGContentDeactivationOutcome::Unsupported) && !DuringRaw.bEngineSettled
                    && !FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen());
                Phase = 5; return false;
            }
            if (Case == ECase::PreparationTimeout)
            {
                PendingId = FGuid::NewGuid();
                BeforeView = FHorizonGameItemInventoryDefinitionResolver::GetDefinitionView(Definition);
                BeforeProvider = FHorizonGameItemInventoryDefinitionResolver::GetProviderAvailability(
                    FSoftObjectPath(TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01")));
                const auto Prepared = Bridge->PrepareCooperativeDeactivation(Target, PendingId);
                PreparationStarted = FPlatformTime::Seconds();
                Test.TestTrue(TEXT("DLC29.Timeout.ActualPreparationOwnsGate"), Prepared.Outcome == EHorizonRPGContentDeactivationOutcome::Ready
                    && !FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen());
                Phase = 4; return false;
            }
            if (IsNativeCase())
            {
                if (!StartAcquires()) return BeginCleanup();
                Phase = 3;
                return false;
            }
            const auto RequestId = FGuid::NewGuid();
            Observed = MakeShared<FObserved>();
            const auto Captured = Observed;
            Bridge->RequestCooperativeDeactivation(Target, RequestId,
                [Captured](const FHorizonRPGContentDeactivationResult& Result)
            {
                ++Captured->Calls;
                Captured->bGameThread = IsInGameThread();
                Captured->Result = Result;
            });
            PendingId = RequestId;
            Phase = 2;
            return false;
        }
        if (Phase == 2)
        {
            if (Observed->Calls == 0) { return false; }
            if (Case == ECase::Empty || IsNativeCase()) VerifyEmpty(); else VerifyRefusal();
            if (Case == ECase::SharedWorld) VerifySharedWorld();
            return BeginCleanup();
        }
        if (Phase == 3)
        {
            if (!AcquiresSettled()) return false;
            Test.TestTrue(TEXT("DLC29.Native.ActualNativeTerminal"), Acquired->NativeCalls == 1
                && Acquired->NativeStatus == EDataRegistryAcquireStatus::AcquireFinished && Acquired->LegacyCalls == 1);
            if (Case != ECase::NativeIndependent)
            {
                Test.TestTrue(TEXT("DLC29.Native.ConsumerReentryStillSeesNativeOwnership"), Acquired->bTicketInsideLegacy
                    && Acquired->ReentrantOutcome == EHorizonRPGContentDeactivationOutcome::Busy
                    && Acquired->LegacyStatus == EDataRegistryAcquireStatus::AcquireFinished);
                if (Case == ECase::NativeCancelled)
                    Test.TestTrue(TEXT("DLC29.Native.LocalCancellationCompletedExactlyOnce"), Acquired->TypedCalls == 1
                        && Acquired->TypedAvailability == EHorizonGameItemDefinitionAvailability::Cancelled);
                if (Case == ECase::NativeWorldLoss)
                    Test.TestEqual(TEXT("DLC29.Native.WorldCleanupDoesNotNotifyExpiredConsumer"), Acquired->TypedCalls, 0);
                RequestEmptyAfterAcquire();
            }
            else Test.TestTrue(TEXT("DLC29.Native.IndependentDeactivationCompletedWhileAcquirePending"),
                Acquired->bIndependentCompletedWhilePending);
            Test.AddInfo(FString::Printf(TEXT("DLC29.NativeSettled native=%d legacy=%d typed=%d reentrant=%d"),
                static_cast<int32>(Acquired->NativeStatus), static_cast<int32>(Acquired->LegacyStatus),
                Acquired->TypedCalls, static_cast<int32>(Acquired->ReentrantOutcome)));
            Phase = 2;
            return false;
        }
        if (Phase == 4)
        {
            const auto Result = Bridge->GetCooperativeDeactivationResult(PendingId);
            if (Result.Outcome == EHorizonRPGContentDeactivationOutcome::Ready) return false;
            const auto Provider = FHorizonGameItemInventoryDefinitionResolver::GetProviderAvailability(
                FSoftObjectPath(TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01")));
            Test.TestTrue(TEXT("DLC29.Timeout.RealDeadlineReleasesOnlyPreparation"), Result.Outcome == EHorizonRPGContentDeactivationOutcome::TimedOut
                && FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen() && !Result.bEngineSettled
                && Features->GetPluginState(URL) == EGameFeaturePluginState::Active
                && Provider.bAvailable && Provider.ProviderEpoch == BeforeProvider.ProviderEpoch
                && FHorizonGameItemInventoryDefinitionResolver::IsCurrent(BeforeView));
            Test.TestTrue(TEXT("DLC29.Timeout.SameIdReplaysTimeout"),
                Bridge->PrepareCooperativeDeactivation(Target, PendingId).Outcome == EHorizonRPGContentDeactivationOutcome::TimedOut);
            Test.TestTrue(TEXT("DLC29.Timeout.SettledLocalTimeoutCanBeForgotten"), Bridge->ReleaseCooperativeDeactivationResult(PendingId));
            const auto FreshId = FGuid::NewGuid();
            Test.TestTrue(TEXT("DLC29.Timeout.NewPreparationCanBeCancelled"),
                Bridge->PrepareCooperativeDeactivation(Target, FreshId).Outcome == EHorizonRPGContentDeactivationOutcome::Ready
                && Bridge->CancelCooperativeDeactivation(FreshId).Outcome == EHorizonRPGContentDeactivationOutcome::Cancelled);
            Test.AddInfo(FString::Printf(TEXT("DLC29.PreparationExpired elapsedSeconds=%.3f outcome=%d engineSettled=%d"),
                FPlatformTime::Seconds() - PreparationStarted, static_cast<int32>(Result.Outcome), Result.bEngineSettled));
            return BeginCleanup();
        }
        if (Phase == 5)
        {
            if (!Native->bDone) return false;
            if (!Test.TestTrue(TEXT("DLC29.Bypass.ActualRawEngineRequestCompletes"), Native->bSuccess && Native->Calls == 1
                && Features->GetPluginState(URL) == EGameFeaturePluginState::Loaded)) return BeginCleanup();
            const auto Settled = Bridge->CancelCooperativeDeactivation(PendingId);
            Test.TestTrue(TEXT("DLC29.Bypass.StableObservationReleasesOnlyOwnedAdmission"),
                Settled.Outcome == EHorizonRPGContentDeactivationOutcome::Unsupported && !Settled.bEngineSettled
                && Settled.NativeOutcome != EHorizonRPGContentDeactivationOutcome::Completed
                && FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen()
                && !FHorizonGameItemInventoryDefinitionResolver::IsCurrent(BeforeView));
            Test.AddInfo(FString::Printf(TEXT("DLC29.RawBypass nativeCallbacks=%d cooperativeOutcome=%d cooperativeEngineSettled=%d admissionOpen=%d"),
                Native->Calls, static_cast<int32>(Settled.Outcome), Settled.bEngineSettled,
                FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen()));
            TeardownAndRegister(); return false;
        }
        if (Phase == 90)
        {
            // Never replace/cancel an outstanding Engine request to make cleanup look complete.
            if ((Native && !Native->bDone) || (Observed && Observed->Calls == 0)
                || (Acquired && !AcquiresSettled())) { return false; }
            RequestActivation();
            Phase = 91;
            return false;
        }
        if (Phase == 91)
        {
            if (!Native->bDone) { return false; }
            const bool bActive = Test.TestTrue(TEXT("DLC29.Fixture.CleanupProviderActive"), Native->bSuccess
                && Features->GetPluginState(URL) == EGameFeaturePluginState::Active);
            TArray<FString> CleanupDiagnostics;
            const auto* CleanupRow = FHorizonGameItemDefinitionValidation::Resolve(Definition, &CleanupDiagnostics);
            const auto CleanupProvider = FHorizonGameItemInventoryDefinitionResolver::GetProviderAvailability(
                FSoftObjectPath(TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01")));
            Test.AddInfo(FString::Printf(TEXT("DLC29.CleanupDefinition valid=%d provider=%d epoch=%llu diagnostics=%s"),
                CleanupRow != nullptr, CleanupProvider.bAvailable, static_cast<unsigned long long>(CleanupProvider.ProviderEpoch),
                *FString::Join(CleanupDiagnostics, TEXT(";"))));
            Test.TestTrue(TEXT("DLC29.Fixture.ActiveReplayPreservesDefinitionAvailability"), CleanupRow && CleanupProvider.bAvailable);
            if (Case == ECase::Recovery)
            {
                // Recovery remains owned and unresolved. Normal world teardown disposes the fixture;
                // the guard does not claim a repair or delete the source to permit deactivation.
                TeardownAndRegister(); return false;
            }
            if (bActive && (!GASOutputs.ActiveGameplayAbilityGrants.IsEmpty() || !GASOutputs.ActiveGameplayEffectHandles.IsEmpty()))
            {
                Test.TestTrue(TEXT("DLC29.Fixture.PublicReturnedGASRetirement"), UHorizonGameItemLibrary::TryRemoveActiveItemAbilityAndEffect(GASOutputs));
            }
            if (bActive && Case == ECase::Equipped && Item)
            {
                auto Unequip = EquipmentRequest(EHorizonInventoryOperationType::Unequip, EHorizonEquipmentOperationKind::Unequip);
                const auto Unequipped = Inventory->ExecuteInventoryOperation(Unequip);
                Test.AddInfo(FString::Printf(TEXT("DLC29.CleanupUnequip status=%d error=%d equipmentStatus=%d equipmentError=%d"),
                    static_cast<int32>(Unequipped.Status), static_cast<int32>(Unequipped.Error),
                    static_cast<int32>(Unequipped.EquipmentResult.Status), static_cast<int32>(Unequipped.EquipmentResult.Error)));
                Test.TestTrue(TEXT("DLC29.Fixture.PublicUnequip"), Unequipped.IsCommitted());
            }
            if (bActive && Inventory && Item && Inventory->ContainItemInstance(Item))
            {
                FHorizonInventoryOperationRequest Remove;
                Remove.OperationId = FGuid::NewGuid();
                Remove.Operation = EHorizonInventoryOperationType::Remove;
                Remove.SourceItem = Item;
                Remove.Amount = Item->GetGameItemAmount();
                const auto Removed = Inventory->ExecuteInventoryOperation(Remove);
                Test.AddInfo(FString::Printf(TEXT("DLC29.CleanupRemoval status=%d error=%d qty=%d contained=%d gateOpen=%d"),
                    static_cast<int32>(Removed.Status), static_cast<int32>(Removed.Error), Item->GetGameItemAmount(),
                    Inventory->ContainItemInstance(Item), FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen()));
                Test.TestTrue(TEXT("DLC29.Fixture.NormalPublicRemoval"), Removed.IsCommitted() && !Inventory->ContainItemInstance(Item));
            }
            if (bActive && Item && Item->GetGameItemAmount() == 0 && !Inventory->ContainItemInstance(Item))
            {
                RequestEmptyAfterAcquire(); Phase = 93;
                return false;
            }
            TeardownAndRegister();
            return false;
        }
        if (Phase == 93)
        {
            if (Observed->Calls == 0) return false;
            Test.TestTrue(TEXT("DLC29.Retry.PublicReleaseAllowsActualDeactivation"), Observed->Calls == 1
                && Observed->Result.Outcome == EHorizonRPGContentDeactivationOutcome::Completed
                && Observed->Result.bEngineSettled && Features->GetPluginState(URL) == EGameFeaturePluginState::Loaded);
            if (ForeignSpec.IsValid())
                Test.TestNotNull(TEXT("DLC29.Retry.ForeignSpecSurvivesActualDeactivation"),
                    Target->GetAbilitySystemComponent()->FindAbilitySpecFromHandle(ForeignSpec));
            TeardownAndRegister();
            return false;
        }
        if (!Native->bDone) { return false; }
        Test.TestTrue(TEXT("DLC29.Fixture.RestoredRegistered"), Native->bSuccess
            && Features->GetPluginState(URL) == EGameFeaturePluginState::Registered);
        Test.AddInfo(TEXT("DLC29.CleanupObserved registered-state callback completed after owned-world teardown"));
        return Finish();
    }

private:
    void TeardownAndRegister()
    {
        // Gameplay teardown disposes only this fixture's owners; native IO already settled.
        DestroyOwnedWorld(); OwnedDefinition.Reset();
        Native = MakeShared<FNativeCompletion>(); const auto Captured = Native;
        Features->ChangeGameFeatureTargetState(URL, EGameFeatureTargetState::Registered,
            FGameFeaturePluginChangeStateComplete::CreateLambda([Captured](const UE::GameFeatures::FResult& Result)
        { Captured->bDone = true; Captured->bSuccess = Result.HasValue(); ++Captured->Calls; }));
        Phase = 92;
    }
    struct FObserved
    {
        int32 Calls = 0;
        bool bGameThread = false;
        FHorizonRPGContentDeactivationResult Result;
    };
    struct FAcquireObserved
    {
        int32 NativeCalls = 0, LegacyCalls = 0, TypedCalls = 0;
        EDataRegistryAcquireStatus NativeStatus = EDataRegistryAcquireStatus::NotStarted;
        EDataRegistryAcquireStatus LegacyStatus = EDataRegistryAcquireStatus::NotStarted;
        EHorizonGameItemDefinitionAvailability TypedAvailability = EHorizonGameItemDefinitionAvailability::Pending;
        EHorizonRPGContentDeactivationOutcome ReentrantOutcome = EHorizonRPGContentDeactivationOutcome::Invalid;
        bool bTicketInsideLegacy = false;
        bool bIndependentCompletedWhilePending = false;
    };
    bool IsNativeCase() const
    { return Case == ECase::NativeCancelled || Case == ECase::NativeSharedCache || Case == ECase::NativeIndependent
        || Case == ECase::NativeWorldLoss; }
    bool AcquiresSettled() const
    {
        if (!Acquired || (bRawScheduled && Acquired->NativeCalls == 0) || (bLegacyScheduled && Acquired->LegacyCalls == 0)) return false;
        return !FHorizonGameItemInventoryDefinitionResolver::GetContentWorkSnapshot().ContainsByPredicate([this](const auto& Work)
            { return Work.bNativeAcquire && Work.DefinitionId.RegistryType == AcquireDefinition.RegistryId.RegistryType; });
    }
    void RequestEmptyAfterAcquire()
    {
        PendingId = FGuid::NewGuid(); Observed = MakeShared<FObserved>();
        const auto Captured = Observed;
        const auto NativeAcquire = Acquired;
        const auto AcquireType = AcquireDefinition.RegistryId.RegistryType;
        Bridge->RequestCooperativeDeactivation(Target, PendingId, [Captured, NativeAcquire, AcquireType](const auto& Result)
        {
            ++Captured->Calls; Captured->bGameThread = IsInGameThread(); Captured->Result = Result;
            if (NativeAcquire && Result.Outcome == EHorizonRPGContentDeactivationOutcome::Completed)
                NativeAcquire->bIndependentCompletedWhilePending = NativeAcquire->NativeCalls == 0 && NativeAcquire->LegacyCalls == 0
                    && FHorizonGameItemInventoryDefinitionResolver::GetContentWorkSnapshot().ContainsByPredicate([&](const auto& Work)
                        { return Work.bNativeAcquire && Work.DefinitionId.RegistryType == AcquireType && !Work.bNativeTerminalObserved; });
        });
    }
    bool StartAcquires()
    {
        using FResolver = FHorizonGameItemInventoryDefinitionResolver;
        AcquireDefinition = Base;
        if (Case != ECase::NativeSharedCache)
        {
            const auto BaseView = FResolver::GetDefinitionView(Base);
            if (!Test.TestTrue(TEXT("DLC29.Native.BaseTemplateCurrent"), BaseView.Row && FResolver::IsCurrent(BaseView))) return false;
            if (Case == ECase::NativeCancelled || Case == ECase::NativeWorldLoss)
                OwnedDefinition = MakeUnique<FOwnedDefinition>(*BaseView.Row, false, true);
            else
            {
                const auto* Leaf = FindObject<UDataTable>(nullptr, *BaseView.Provenance.TablePath);
                if (!Test.TestNotNull(TEXT("DLC29.Native.LoadedImmutableBaseLeaf"), Leaf)) return false;
                OwnedDefinition = MakeUnique<FOwnedDefinition>(*Leaf, BaseView.Provenance.RowName);
            }
            if (!Test.TestTrue(TEXT("DLC29.Native.OwnedRegistryRegistered"), OwnedDefinition->bRegistered)) return false;
            AcquireDefinition = OwnedDefinition->Definition();
        }
        Acquired = MakeShared<FAcquireObserved>();
        const auto Captured = Acquired;
        if (Case == ECase::NativeWorldLoss)
        {
            OtherWorld = UWorld::CreateWorld(EWorldType::Game, false);
            if (!Test.TestNotNull(TEXT("DLC29.Native.SurvivingAuthorityWorld"), OtherWorld)) return false;
            GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(OtherWorld);
            OtherWorld->InitializeActorsForPlay(FURL{}); OtherWorld->BeginPlay();
            OtherTarget = OtherWorld->SpawnActor<AHorizonRPGDemoCharacter>();
            if (!Test.TestNotNull(TEXT("DLC29.Native.SurvivingAuthority"), OtherTarget)) return false;
            OtherTarget->GetAbilitySystemComponent()->InitAbilityActorInfo(OtherTarget, OtherTarget);
        }
        if (Case == ECase::NativeCancelled || Case == ECase::NativeWorldLoss)
        {
            AcquireLease = FResolver::RequestDefinition(AcquireDefinition, *Target, World,
                FHorizonGameItemDefinitionComplete::CreateLambda([Captured](const auto& Value)
                { ++Captured->TypedCalls; Captured->TypedAvailability = Value.Availability; }));
            if (!Test.TestTrue(TEXT("DLC29.Native.TypedReallyPending"), Acquired->TypedCalls == 0
                && AcquireLease->GetResult().Availability == EHorizonGameItemDefinitionAvailability::Pending)) return false;
            if (Case == ECase::NativeCancelled) { AcquireLease->Cancel(); AcquireLease.Reset(); }
        }
        const TWeakObjectPtr<UHorizonDemoDefinitionAvailabilitySubsystem> WeakBridge(Bridge);
        const TWeakObjectPtr<AActor> WeakTarget(Case == ECase::NativeWorldLoss ? OtherTarget : Target);
        const bool bIndependent = Case == ECase::NativeIndependent;
        const auto AcquireId = AcquireDefinition.RegistryId;
        bLegacyScheduled = UHorizonGameItemLibrary::AcquireGameItemTableRow(AcquireDefinition,
            FDataRegistryItemAcquiredCallback::CreateLambda([Captured, WeakBridge, WeakTarget, bIndependent, AcquireId](const auto& Value)
        {
            ++Captured->LegacyCalls; Captured->LegacyStatus = Value.Status;
            Captured->bTicketInsideLegacy = FResolver::GetContentWorkSnapshot().ContainsByPredicate([&](const auto& Work)
                { return Work.bNativeAcquire && Work.bNativeTerminalObserved && Work.DefinitionId == AcquireId; });
            if (!bIndependent && WeakBridge.IsValid() && WeakTarget.IsValid())
                Captured->ReentrantOutcome = WeakBridge->RequestCooperativeDeactivation(WeakTarget.Get(), FGuid::NewGuid(), {}).Outcome;
        }));
        auto* Registry = UDataRegistrySubsystem::Get()->GetRegistryForType(AcquireDefinition.RegistryId.RegistryType);
        bRawScheduled = Registry && Registry->AcquireItem(AcquireDefinition.RegistryId,
            FDataRegistryItemAcquiredCallback::CreateLambda([Captured](const auto& Value)
            { ++Captured->NativeCalls; Captured->NativeStatus = Value.Status; }));
        if (!Test.TestTrue(TEXT("DLC29.Native.ActualPendingBeforeShutdown"), bLegacyScheduled && bRawScheduled
            && Acquired->NativeCalls == 0 && Acquired->LegacyCalls == 0)) return false;
        int32 Tickets = 0;
        bool bSourceScope = true;
        for (const auto& Work : FResolver::GetContentWorkSnapshot())
            if (Work.bNativeAcquire && Work.DefinitionId.RegistryType == AcquireDefinition.RegistryId.RegistryType)
            {
                ++Tickets; TArray<FString> Sources;
                if (Case == ECase::NativeIndependent)
                    bSourceScope &= Work.RegistrySourceTables.Num() == 1 && OwnedDefinition
                        && Work.RegistrySourceTables[0] == FSoftObjectPath(OwnedDefinition->Table.Get())
                        && !Work.RegistrySourceTables[0].GetLongPackageName().StartsWith(TEXT("/HorizonRPGDemoDLC01/"));
                else if (Case == ECase::NativeCancelled || Case == ECase::NativeWorldLoss)
                    bSourceScope &= Work.RegistrySourceTables.Num() == 1
                        && Work.RegistrySourceTables[0].GetLongPackageName().StartsWith(TEXT("/HorizonRPGDemoDLC01/"));
                else bSourceScope &= Work.RegistrySourceTables.ContainsByPredicate([](const auto& Path)
                    { return Path.GetLongPackageName().StartsWith(TEXT("/HorizonRPGDemoDLC01/")); });
                for (const auto& Path : Work.RegistrySourceTables) Sources.Add(Path.ToString());
                Test.AddInfo(FString::Printf(TEXT("DLC29.NativePending ticket=%llu registry=%s definition=%s terminal=%d sources=%s"),
                    static_cast<unsigned long long>(Work.Token), *GetPathNameSafe(Work.Owner.Get()),
                    *Work.DefinitionId.ToString(), Work.bNativeTerminalObserved, *FString::Join(Sources, TEXT(";"))));
            }
        if (!Test.TestTrue(TEXT("DLC29.Native.IdentifiedManagedTickets"),
            Tickets == ((Case == ECase::NativeCancelled || Case == ECase::NativeWorldLoss) ? 2 : 1))) return false;
        if (!Test.TestTrue(TEXT("DLC29.Native.ActualSourceScopeMatchesCase"), bSourceScope)) return false;
        if (Case == ECase::NativeWorldLoss)
        {
            World->EndPlay(EEndPlayReason::Quit); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
            World = OtherWorld; Target = OtherTarget; OtherWorld = nullptr; OtherTarget = nullptr;
            Inventory = NewObject<UHorizonInventoryGridBasedManagerComponent>(Target);
            Target->AddInstanceComponent(Inventory); Inventory->RegisterComponent();
            Inventory->InitInventoryGrid(FHorizonInventoryGridBasedGridSize(8, 8), false);
            Test.TestTrue(TEXT("DLC29.Native.WorldLossCancelsOnlyConsumerBeforeNativeCompletion"),
                AcquireLease->GetResult().Availability == EHorizonGameItemDefinitionAvailability::Cancelled
                && Acquired->TypedCalls == 0 && Acquired->NativeCalls == 0 && Acquired->LegacyCalls == 0);
            AcquireLease.Reset();
        }
        if (Case == ECase::NativeIndependent) RequestEmptyAfterAcquire();
        else
        {
            const auto Before = FResolver::GetProviderAvailability(FSoftObjectPath(TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01")));
            const auto Refused = Bridge->RequestCooperativeDeactivation(Target, FGuid::NewGuid(), {});
            const auto After = FResolver::GetProviderAvailability(FSoftObjectPath(TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01")));
            if (!Test.TestTrue(TEXT("DLC29.Native.PendingRefusesBeforeEngine"), Refused.Outcome == EHorizonRPGContentDeactivationOutcome::Busy
                && Features->GetPluginState(URL) == EGameFeaturePluginState::Active
                && Before.bAvailable && After.bAvailable && Before.ProviderEpoch == After.ProviderEpoch
                && Refused.Blockers.ContainsByPredicate([](const auto& Blocker)
                    { return Blocker.Kind == EHorizonRPGContentDependencyKind::NativeAcquire && Blocker.NativeTicket != 0; }))) return false;
        }
        return true;
    }

    bool Start()
    {
        Features = GEngine ? GEngine->GetEngineSubsystem<UGameFeaturesSubsystem>() : nullptr;
        Bridge = GEngine ? GEngine->GetEngineSubsystem<UHorizonDemoDefinitionAvailabilitySubsystem>() : nullptr;
        if (!Test.TestTrue(TEXT("DLC29.Fixture.ExistingSubsystems"), Features && Bridge)
            || !Test.TestTrue(TEXT("DLC29.Fixture.OriginalPluginURL"),
                Features->GetPluginURLByName(FStringView(TEXT("HorizonRPGDemoDLC01")), URL))
            || !Test.TestTrue(TEXT("DLC29.Fixture.FreshRegisteredEntry"),
                Features->GetPluginState(URL) == EGameFeaturePluginState::Registered)) { return false; }
        bOwnFeatureTransition = true;
        RequestActivation();
        Deadline = FPlatformTime::Seconds() + 60.0;
        Phase = 1;
        return true;
    }

    void RequestActivation()
    {
        Native = MakeShared<FNativeCompletion>();
        const auto Captured = Native;
        Features->LoadAndActivateGameFeaturePlugin(URL,
            FGameFeaturePluginLoadComplete::CreateLambda([Captured](const UE::GameFeatures::FResult& Result)
        {
            Captured->bDone = true; Captured->bSuccess = Result.HasValue(); ++Captured->Calls;
        }));
    }

    bool CreateOccupiedItem()
    {
        World = UWorld::CreateWorld(EWorldType::Game, false);
        if (!Test.TestNotNull(TEXT("DLC29.Fixture.World"), World)) { return false; }
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        World->InitializeActorsForPlay(FURL{});
        World->BeginPlay();
        Target = World->SpawnActor<AHorizonRPGDemoCharacter>();
        auto* ASC = Target ? Cast<UHorizonAbilitySystemComponent>(Target->GetAbilitySystemComponent()) : nullptr;
        if (!Test.TestTrue(TEXT("DLC29.Fixture.RealAuthorityPawnAndASC"),
            Target && Target->HasAuthority() && ASC)) { return false; }
        ASC->InitAbilityActorInfo(Target, Target);
        if (!Test.TestNotNull(TEXT("DLC29.Fixture.RealTargetAttributes"), Target->GetOrCreateRPGDemoAttributeSet())) return false;
        Inventory = NewObject<UHorizonInventoryGridBasedManagerComponent>(Target);
        Target->AddInstanceComponent(Inventory);
        Inventory->RegisterComponent();
        Inventory->InitInventoryGrid(FHorizonInventoryGridBasedGridSize(8, 8), false);
        Equipment = NewObject<UHorizonEquipItemManagerComponent>(Target);
        Target->AddInstanceComponent(Equipment);
        Equipment->RegisterComponent();
        if (Case == ECase::Empty || Case == ECase::Admission || Case == ECase::PreparationTimeout
            || Case == ECase::RawBypass || IsNativeCase()) return true;
        if (Case == ECase::SharedWorld)
        {
            OtherWorld = UWorld::CreateWorld(EWorldType::Game, false);
            if (!Test.TestNotNull(TEXT("DLC29.Fixture.OtherWorld"), OtherWorld)) return false;
            GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(OtherWorld);
            OtherWorld->InitializeActorsForPlay(FURL{}); OtherWorld->BeginPlay();
            OtherTarget = OtherWorld->SpawnActor<AHorizonRPGDemoCharacter>();
            if (!Test.TestNotNull(TEXT("DLC29.Fixture.OtherAuthority"), OtherTarget)) return false;
            OtherTarget->GetAbilitySystemComponent()->InitAbilityActorInfo(OtherTarget, OtherTarget);
            Inventory = NewObject<UHorizonInventoryGridBasedManagerComponent>(OtherTarget);
            OtherTarget->AddInstanceComponent(Inventory); Inventory->RegisterComponent();
            Inventory->InitInventoryGrid(FHorizonInventoryGridBasedGridSize(8, 8), false);
        }
        if (Case == ECase::Nested)
        {
            const auto BaseView = FHorizonGameItemInventoryDefinitionResolver::GetDefinitionView(Base);
            if (!Test.TestNotNull(TEXT("DLC29.Fixture.BagTemplate"), BaseView.Row)) return false;
            auto Row = *BaseView.Row; Row.MaxStackAmount = 1;
            Row.GameItemClass = FSoftClassPath(AHorizonGameItem::StaticClass()); Row.bAutoCreateGameItemActor = false;
            FHorizonInventoryContainerTableRowFragment Container;
            auto& Child = Container.OwnedContainers.Emplace_GetRef();
            Child.ContainerKey = TEXT("Contents"); Child.Layout = EHorizonInventoryOwnedContainerLayout::Grid;
            Child.GridWidth = 8; Child.GridHeight = 8; Child.Capacity = 64;
            Row.InventoryDataFragments.Add(FInstancedStruct::Make(Container));
            OwnedDefinition = MakeUnique<FOwnedDefinition>(Row);
            if (!Test.TestTrue(TEXT("DLC29.Fixture.OwnedBagDefinition"), OwnedDefinition->bRegistered)) return false;
            Bag = Cast<UHorizonInventoryGridBasedItemInstance>(Inventory->CreateInventoryItemInstance(
                UHorizonInventoryGridBasedItemInstance::StaticClass(), OwnedDefinition->Definition(), false));
            if (!Test.TestNotNull(TEXT("DLC29.Fixture.PublicBagFactory"), Bag)) return false;
            Bag->SetGameItemAmount(1);
            if (!Test.TestTrue(TEXT("DLC29.Fixture.PublicBagAdd"), Inventory->AddItemInstanceAtSlotID(0, Bag))) return false;
            RootInventory = Inventory;
            TArray<UHorizonInventoryGridBasedManagerComponent*> Managers; Target->GetComponents(Managers);
            Inventory = nullptr;
            for (auto* Manager : Managers)
                if (Manager->GetInventoryContainerReference().OwnerItemInstanceId == Bag->GetInstanceId()
                    && Manager->GetInventoryContainerReference().ContainerKey == TEXT("Contents")) Inventory = Manager;
            if (!Test.TestNotNull(TEXT("DLC29.Fixture.ActualOwnedChildManager"), Inventory)) return false;
        }
        if (Case == ECase::ActionWork || Case == ECase::Reservation || Case == ECase::Recovery)
        {
            const auto View = FHorizonGameItemInventoryDefinitionResolver::GetDefinitionView(Definition);
            if (!Test.TestNotNull(TEXT("DLC29.Fixture.ActionRowTemplate"), View.Row)) return false;
            auto Row = *View.Row;
            Row.GameItemClass = FSoftClassPath(AHorizonGameItem::StaticClass()); Row.bAutoCreateGameItemActor = false;
            Row.UsageType = Case == ECase::Reservation ? EHorizonGameItemUsageType::Consumable : EHorizonGameItemUsageType::Misc;
            Row.UsageTypeTag = FGameplayTag(); Row.MaxStackAmount = 2; Row.ActionSequence.Reset();
            ActionWitness = NewObject<UHorizonDemoDLCActionWitness>(Target);
            ActionWitness->bRejectCompensation = Case == ECase::Recovery;
            auto& Step = Row.ActionSequence.Emplace_GetRef(); Step.ActionType = UHorizonDemoDLCObservedAction::StaticClass();
            Step.Parameters.InitializeAs<FHorizonDemoDLCActionParameters>().Witness = ActionWitness;
            if (Case == ECase::Recovery)
            {
                auto& Reject = Row.ActionSequence.Emplace_GetRef(); Reject.ActionType = UHorizonDemoDLCObservedAction::StaticClass();
                auto& Parameters = Reject.Parameters.InitializeAs<FHorizonDemoDLCActionParameters>();
                Parameters.Witness = ActionWitness; Parameters.bRejectExecution = true;
            }
            OwnedDefinition = MakeUnique<FOwnedDefinition>(Row, true, true);
            if (!Test.TestTrue(TEXT("DLC29.Fixture.OwnedCanonicalActionRow"), OwnedDefinition->bRegistered)) return false;
            Definition = OwnedDefinition->Definition();
        }
        if (Case == ECase::GAS)
        {
            auto View = FHorizonGameItemInventoryDefinitionResolver::GetDefinitionView(Definition);
            if (!Test.TestNotNull(TEXT("DLC29.Fixture.GASRowTemplate"), View.Row)) return false;
            auto Row = *View.Row;
            Row.GameItemClass = FSoftClassPath(AHorizonGameItem::StaticClass()); Row.bAutoCreateGameItemActor = false;
            Row.UsageType = EHorizonGameItemUsageType::Misc; Row.UsageTypeTag = FGameplayTag();
            Row.ActionSequence.Reset();
            auto& EffectStep = Row.ActionSequence.Emplace_GetRef(); EffectStep.ActionType = UHorizonGameItemUseAction_ApplyGAS::StaticClass();
            EffectStep.Parameters.InitializeAs<FHorizonGameItemGASActionParameters>().AbilityEffectList.Add(
                FSoftClassPath(UHorizonDemoDLCDeactivationEffect::StaticClass()));
            // A custom native grant is terminal under the existing ordered compensation policy.
            auto& GrantStep = Row.ActionSequence.Emplace_GetRef(); GrantStep.ActionType = UHorizonGameItemUseAction_ApplyGAS::StaticClass();
            GrantStep.Parameters.InitializeAs<FHorizonGameItemGASActionParameters>().AbilityList.Add(
                FSoftClassPath(UHorizonDemoDLCDeactivationAbility::StaticClass()));
            OwnedDefinition = MakeUnique<FOwnedDefinition>(Row);
            if (!Test.TestTrue(TEXT("DLC29.Fixture.OwnedCanonicalGASRowRegistered"), OwnedDefinition->bRegistered)) return false;
            Definition = OwnedDefinition->Definition();
        }
        Item = Cast<UHorizonInventoryGridBasedItemInstance>(Inventory->CreateInventoryItemInstance(
            UHorizonInventoryGridBasedItemInstance::StaticClass(), Definition, false));
        if (!Test.TestNotNull(TEXT("DLC29.Fixture.PublicFactory"), Item)) { return false; }
        const int32 InitialAmount = Case == ECase::Reservation ? 2 : 1;
        Item->SetGameItemAmount(InitialAmount);
        if (!Test.TestTrue(TEXT("DLC29.Fixture.PublicAddAndNonemptyIdentity"),
            Inventory->AddItemInstanceAtSlotID(0, Item) && Item->GetInstanceId().IsValid()
            && Item->GetGameItemAmount() == InitialAmount && Item->GetInventoryManager() == Inventory)) { return false; }
        if (Case == ECase::Equipped)
        {
            Equipment = Target->FindComponentByClass<UHorizonEquipItemManagerComponent>();
            if (!Test.TestNotNull(TEXT("DLC29.Fixture.OriginalEquipmentOwner"), Equipment)) return false;
            const auto Result = Inventory->ExecuteInventoryOperation(EquipmentRequest(EHorizonInventoryOperationType::Equip, EHorizonEquipmentOperationKind::Equip));
            if (!Test.TestTrue(TEXT("DLC29.Fixture.PublicEquip"), Result.IsCommitted() && Equipment->HasEquipItem(Item))) return false;
        }
        if (Case == ECase::GAS)
        {
            TScriptInterface<IHorizonGameItemContextInterface> UseTarget; UseTarget.SetObject(Target); UseTarget.SetInterface(Target);
            FHorizonGameItemActionContext Use;
            Use.OperationId = FGuid::NewGuid(); Use.SourceObject = Item; Use.ItemDefinition = Definition;
            Use.ItemOwner = UseTarget; Use.ItemTarget = UseTarget;
            const auto Planned = UHorizonGameItemLibrary::PlanItemActionSequence(Use, GASOutputs);
            const auto Used = Planned == EHorizonGameItemActionOutcome::Planned
                ? UHorizonGameItemLibrary::ExecuteItemActionSequence(Use, GASOutputs) : Planned;
            Test.AddInfo(FString::Printf(TEXT("DLC29.GASUse outcome=%d reason=%s grants=%d effects=%d qty=%d contained=%d"),
                static_cast<int32>(Used), *GASOutputs.ExecutionRecord.FailureReason, GASOutputs.ActiveGameplayAbilityGrants.Num(),
                GASOutputs.ActiveGameplayEffectHandles.Num(), Item->GetGameItemAmount(), Inventory->ContainItemInstance(Item)));
            if (!Test.TestTrue(TEXT("DLC29.Fixture.RealNonemptyGASUse"),
                Used == EHorizonGameItemActionOutcome::Committed
                && GASOutputs.ActiveGameplayAbilityGrants.Num() == 1 && GASOutputs.ActiveGameplayEffectHandles.Num() == 1)) return false;
            ForeignSpec = ASC->GiveAbility(FGameplayAbilitySpec(UHorizonDemoDLCDeactivationForeignAbility::StaticClass(), 1));
            if (!Test.TestTrue(TEXT("DLC29.Fixture.ForeignSpecWitness"), ForeignSpec.IsValid() && ASC->FindAbilitySpecFromHandle(ForeignSpec))) return false;
            FHorizonInventoryOperationRequest RetireSource;
            RetireSource.OperationId = FGuid::NewGuid(); RetireSource.Operation = EHorizonInventoryOperationType::Remove;
            RetireSource.SourceItem = Item; RetireSource.Amount = 1;
            if (!Test.TestTrue(TEXT("DLC29.Fixture.PublicSourceRemoval"), Inventory->ExecuteInventoryOperation(RetireSource).IsCommitted())) return false;
            if (!Test.TestTrue(TEXT("DLC29.Fixture.PublicRemovalLeavesActualGAS"), Item->GetGameItemAmount() == 0
                && !Inventory->ContainItemInstance(Item) && ASC->GetActiveEffects(FGameplayEffectQuery()).Num() > 0)) return false;
        }
        BeforeView = FHorizonGameItemInventoryDefinitionResolver::GetDefinitionView(Definition);
        BeforeProvider = FHorizonGameItemInventoryDefinitionResolver::GetProviderAvailability(
            FSoftObjectPath(TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01")), &BeforeRegistration);
        if (!Test.TestTrue(TEXT("DLC29.Fixture.CurrentOwnedDefinition"),
            FHorizonGameItemInventoryDefinitionResolver::IsCurrent(BeforeView) && BeforeProvider.bAvailable)) { return false; }
        BeforeData = Item->GetGameItemData();
        BeforeId = Item->GetInstanceId();
        BeforeOuter = Item->GetOuter();
        BeforeName = Item->GetFName();
        BeforeSlots = Item->GetOccupiedInventorySlotIDs();
        BeforeAnchor = Item->GetOccupiedInventorySlotID();
        bBeforeContained = Inventory->ContainItemInstance(Item); BeforeManager = Item->GetInventoryManager();
        BeforeWeight = Inventory->QueryInventoryWeight();
        if (RootInventory) BeforeRootWeight = RootInventory->QueryInventoryWeight();
        AbilityCount = ASC->GetActivatableAbilities().Num();
        EffectCount = ASC->GetActiveEffects(FGameplayEffectQuery()).Num();
        OperationEvent = Inventory->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult&) { ++GameplayEvents; });
        AmountEvent = Item->OnGameItemAmountChangedEventNative.AddLambda(
            [this](int32, int32) { ++GameplayEvents; });
        Test.AddInfo(FString::Printf(TEXT("DLC29.SetupComplete item=%s qty=%d anchor=%d slots=%d world=%s"),
            *BeforeId.ToString(), BeforeData.Amount, BeforeAnchor, BeforeSlots.Num(), *World->GetPathName()));
        return true;
    }

    void VerifyRefusal()
    {
        const auto Result = Bridge->GetCooperativeDeactivationResult(PendingId);
        Test.TestTrue(TEXT("DLC29.Occupied.ResultMatchesActualCompletion"), Observed->Calls == 1
            && Observed->bGameThread && Result.RequestId == PendingId
            && Result.Outcome == Observed->Result.Outcome);
        Test.TestTrue(TEXT("DLC29.Occupied.RefusedBeforeEngineTransition"),
            Result.Outcome == EHorizonRPGContentDeactivationOutcome::Blocked
            && Features->GetPluginState(URL) == EGameFeaturePluginState::Active);
        Test.TestTrue(TEXT("DLC29.Occupied.ConcreteBlocker"), Case == ECase::GAS ?
            Result.Blockers.ContainsByPredicate([](const auto& B) { return B.Kind == EHorizonRPGContentDependencyKind::Ability; })
                && Result.Blockers.ContainsByPredicate([](const auto& B) { return B.Kind == EHorizonRPGContentDependencyKind::Effect; })
            : Result.Blockers.ContainsByPredicate([this](const FHorizonRPGContentDependency& Blocker)
        {
            return Blocker.ItemInstanceId == BeforeId && !Blocker.Reason.IsEmpty()
                && Blocker.Kind == EHorizonRPGContentDependencyKind::InventoryItem;
        }));
        uint64 Registration = 0;
        const auto Provider = FHorizonGameItemInventoryDefinitionResolver::GetProviderAvailability(
            FSoftObjectPath(TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01")), &Registration);
        Test.TestTrue(TEXT("DLC29.Occupied.ProviderIdentityAndReadinessUnchanged"),
            Provider.bAvailable == BeforeProvider.bAvailable
            && Provider.ProviderEpoch == BeforeProvider.ProviderEpoch && Registration == BeforeRegistration);
        Test.TestTrue(TEXT("DLC29.Occupied.ExistingViewStillCurrent"),
            FHorizonGameItemInventoryDefinitionResolver::IsCurrent(BeforeView));
        Test.TestTrue(TEXT("DLC29.Occupied.IdentityQuantityCustodyPlacementUnchanged"),
            Item->GetInstanceId() == BeforeId && Item->GetGameItemData() == BeforeData
            && Item->GetOuter() == BeforeOuter && Item->GetFName() == BeforeName
            && Item->GetInventoryManager() == BeforeManager && Inventory->ContainItemInstance(Item) == bBeforeContained
            && Item->GetOccupiedInventorySlotID() == BeforeAnchor
            && Item->GetOccupiedInventorySlotIDs() == BeforeSlots
            && Inventory->GetInventoryItemPlacement(Item).OccupiedSlotIDs == BeforeSlots);
        const auto Weight = Inventory->QueryInventoryWeight();
        Test.TestTrue(TEXT("DLC29.Occupied.WeightQueryUnchanged"),
            Weight.Status == BeforeWeight.Status && Weight.CurrentWeightUnits == BeforeWeight.CurrentWeightUnits
            && Weight.MaxWeightUnits == BeforeWeight.MaxWeightUnits && Weight.bHasLimit == BeforeWeight.bHasLimit);
        if (RootInventory) Test.TestTrue(TEXT("DLC29.Nested.ShellCustodyChildGraphAndAggregateUnchanged"), Bag
            && RootInventory->ContainItemInstance(Bag) && Bag->GetGameItemAmount() == 1
            && Inventory->GetInventoryContainerReference().OwnerItemInstanceId == Bag->GetInstanceId()
            && RootInventory->QueryInventoryWeight().Status == BeforeRootWeight.Status
            && RootInventory->QueryInventoryWeight().CurrentWeightUnits == BeforeRootWeight.CurrentWeightUnits);
        auto* ASC = Cast<UHorizonAbilitySystemComponent>(Target->GetAbilitySystemComponent());
        Test.TestTrue(TEXT("DLC29.Occupied.GASAndGameplayEventsUnchanged"), GameplayEvents == 0 && ASC
            && ASC->GetActivatableAbilities().Num() == AbilityCount
            && ASC->GetActiveEffects(FGameplayEffectQuery()).Num() == EffectCount);
        if (Case == ECase::GAS) Test.TestNotNull(TEXT("DLC29.GAS.ForeignSpecPreserved"), ASC->FindAbilitySpecFromHandle(ForeignSpec));
        if (Case == ECase::Equipped) Test.TestTrue(TEXT("DLC29.Equipment.HandleStatePreserved"), Equipment->HasEquipItem(Item));
        Test.AddInfo(FString::Printf(TEXT("DLC29.OperatorResult outcome=%d feature=%s callbacks=%d blockers=%d "
            "qty=%d events=%d providerAvailable=%d epoch=%llu"),
            static_cast<int32>(Result.Outcome), *UE::GameFeatures::ToString(Features->GetPluginState(URL)),
            Observed->Calls, Result.Blockers.Num(), Item->GetGameItemAmount(), GameplayEvents,
            Provider.bAvailable, static_cast<unsigned long long>(Provider.ProviderEpoch)));
    }

    void VerifySharedWorld()
    {
        Test.TestTrue(TEXT("DLC29.SharedWorld.BlockerNamesOtherWorld"), Observed->Result.Blockers.ContainsByPredicate([this](const auto& Blocker)
            { return Blocker.ItemInstanceId == BeforeId && Blocker.WorldPath == OtherWorld->GetPathName(); }));
        World->EndPlay(EEndPlayReason::Quit); GEngine->DestroyWorldContext(World); World->DestroyWorld(false); World = nullptr;
        Target = OtherTarget;
        const auto Again = Bridge->RequestCooperativeDeactivation(Target, FGuid::NewGuid(), {});
        Test.TestTrue(TEXT("DLC29.SharedWorld.FirstWorldTeardownDoesNotUnregisterGlobalSource"),
            Again.Outcome == EHorizonRPGContentDeactivationOutcome::Blocked && Item->GetGameItemData() == BeforeData
            && Inventory->ContainItemInstance(Item) && FHorizonGameItemInventoryDefinitionResolver::IsCurrent(BeforeView)
            && Features->GetPluginState(URL) == EGameFeaturePluginState::Active);
    }

    FHorizonInventoryOperationRequest EquipmentRequest(EHorizonInventoryOperationType Operation, EHorizonEquipmentOperationKind Kind)
    {
        FHorizonInventoryOperationRequest Value; Value.OperationId = FGuid::NewGuid(); Value.Operation = Operation;
        Value.SourceItem = Item; Value.Amount = 1; Value.EquipmentRequest.OperationId = Value.OperationId;
        Value.EquipmentRequest.Kind = Kind; Value.EquipmentRequest.EquipmentManager = Equipment;
        Value.EquipmentRequest.Item = Item; Value.EquipmentRequest.TargetState = EHorizonEquipItemState::Active;
        return Value;
    }

    void VerifyEmpty()
    {
        const auto Result = Bridge->GetCooperativeDeactivationResult(PendingId);
        Test.TestTrue(TEXT("DLC29.Empty.ActualCorrelatedDeactivation"), Observed->Calls == 1
            && Result.Outcome == EHorizonRPGContentDeactivationOutcome::Completed && Result.bEngineSettled
            && Result.NativeOutcome == EHorizonRPGContentDeactivationOutcome::Completed
            && Features->GetPluginState(URL) == EGameFeaturePluginState::Loaded);
        Test.TestNull(TEXT("DLC29.Empty.InactiveDLCFactoryRejected"), Inventory->CreateInventoryItemInstance(
            UHorizonInventoryGridBasedItemInstance::StaticClass(), Definition, false));
        Test.TestNotNull(TEXT("DLC29.Empty.BaseFactoryStillAvailable"), Inventory->CreateInventoryItemInstance(
            UHorizonInventoryGridBasedItemInstance::StaticClass(), Base, false));
        Test.TestTrue(TEXT("DLC29.Empty.GateRetiredAfterNativeTerminal"), FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen());
        Test.TestTrue(TEXT("DLC29.Empty.CompletedReceiptCanBeForgotten"), Bridge->ReleaseCooperativeDeactivationResult(PendingId));
    }

    void VerifyReceiptBound()
    {
        if (!Test.TestTrue(TEXT("DLC29.Receipts.StablyActiveWithoutAdmissionOwner"),
            Features->GetPluginState(URL) == EGameFeaturePluginState::Active
            && FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen())) return;
        TArray<FGuid> Receipts;
        bool bReachedBound = false;
        for (int32 Index = 0; Index <= 64; ++Index)
        {
            const auto Id = FGuid::NewGuid();
            const auto Refused = Bridge->PrepareCooperativeDeactivation(Target, Id);
            if (Refused.Outcome == EHorizonRPGContentDeactivationOutcome::Busy)
            {
                bReachedBound = Refused.Blockers.IsEmpty() && Features->GetPluginState(URL) == EGameFeaturePluginState::Active
                    && FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen();
                break;
            }
            if (!Test.TestTrue(TEXT("DLC29.Receipts.OrdinaryBlockedPreparation"),
                Refused.Outcome == EHorizonRPGContentDeactivationOutcome::Blocked && !Refused.Blockers.IsEmpty())) break;
            Receipts.Add(Id);
        }
        if (!Test.TestTrue(TEXT("DLC29.Receipts.BoundedOwnerFull"), bReachedBound && !Receipts.IsEmpty() && Receipts.Num() <= 64)) return;
        const auto ReleasedId = Receipts.Pop();
        Test.TestTrue(TEXT("DLC29.Receipts.ReplayRetainedBeforeExplicitRelease"),
            Bridge->PrepareCooperativeDeactivation(Target, ReleasedId).Outcome == EHorizonRPGContentDeactivationOutcome::Blocked);
        Test.TestTrue(TEXT("DLC29.Receipts.BlockedProbesDoNotMutateGameplay"), Item->GetGameItemData() == BeforeData
            && Inventory->GetInventoryItemPlacement(Item).OccupiedSlotIDs == BeforeSlots
            && Inventory->ContainItemInstance(Item) && Item->GetInstanceId() == BeforeId && Item->GetInventoryManager() == BeforeManager
            && Inventory->QueryInventoryWeight().CurrentWeightUnits == BeforeWeight.CurrentWeightUnits && GameplayEvents == 0
            && FHorizonGameItemInventoryDefinitionResolver::IsCurrent(BeforeView));
        Test.TestTrue(TEXT("DLC29.Receipts.ReleaseReturnsOnlyTerminalCapacity"),
            Bridge->ReleaseCooperativeDeactivationResult(ReleasedId) && !Bridge->ReleaseCooperativeDeactivationResult(ReleasedId)
            && Bridge->GetCooperativeDeactivationResult(ReleasedId).Outcome == EHorizonRPGContentDeactivationOutcome::Invalid
            && FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen());
        FHorizonInventoryOperationRequest Remove;
        Remove.OperationId = FGuid::NewGuid(); Remove.Operation = EHorizonInventoryOperationType::Remove;
        Remove.SourceItem = Item; Remove.Amount = Item->GetGameItemAmount();
        Test.TestTrue(TEXT("DLC29.Receipts.NormalPublicItemRetirement"), Inventory->ExecuteInventoryOperation(Remove).IsCommitted());
        const auto FreshId = FGuid::NewGuid();
        Test.TestTrue(TEXT("DLC29.Receipts.NewPreparationAfterFullOwnerAndPublicRetirement"),
            Bridge->PrepareCooperativeDeactivation(Target, FreshId).Outcome == EHorizonRPGContentDeactivationOutcome::Ready
            && !Bridge->ReleaseCooperativeDeactivationResult(FreshId)
            && !FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen()
            && Bridge->PrepareCooperativeDeactivation(Target, FreshId).Outcome == EHorizonRPGContentDeactivationOutcome::Ready);
        Test.TestTrue(TEXT("DLC29.Receipts.CancelThenReleaseWithoutEngineTransition"),
            Bridge->CancelCooperativeDeactivation(FreshId).Outcome == EHorizonRPGContentDeactivationOutcome::Cancelled
            && Bridge->ReleaseCooperativeDeactivationResult(FreshId)
            && FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen()
            && Features->GetPluginState(URL) == EGameFeaturePluginState::Active);
        for (const auto& Id : Receipts)
            Test.TestTrue(TEXT("DLC29.Receipts.ReleaseOnlyTestOwnedTerminalReceipts"), Bridge->ReleaseCooperativeDeactivationResult(Id));
        Test.AddInfo(FString::Printf(TEXT("DLC29.ReceiptBound blockedReceipts=%d capacity=64 reclaimed=1 publicRetirement=1 newPreparation=1"), Receipts.Num() + 1));
    }

    void VerifyActionWork()
    {
        TScriptInterface<IHorizonGameItemContextInterface> UseTarget; UseTarget.SetObject(Target); UseTarget.SetInterface(Target);
        FHorizonGameItemActionContext Context;
        Context.OperationId = FGuid::NewGuid(); Context.SourceObject = Item; Context.ItemDefinition = Definition;
        Context.ItemOwner = UseTarget; Context.ItemTarget = UseTarget;
        auto* ASC = Target->GetAbilitySystemComponent();
        int32 Plans = 0, Executions = 0;
        ActionWitness->Observe = [&](const FHorizonGameItemActionContext& Stage, bool bExecuting)
        {
            bExecuting ? ++Executions : ++Plans;
            const auto Data = Item->GetGameItemData(); const auto Placement = Inventory->GetInventoryItemPlacement(Item);
            const auto Weight = Inventory->QueryInventoryWeight(); const auto Reservation = Item->GetContentReservationOperationId();
            const int32 Events = GameplayEvents, Value = ActionWitness->Value;
            const int32 Abilities = ASC->GetActivatableAbilities().Num();
            const int32 Effects = ASC->GetActiveEffects(FGameplayEffectQuery()).Num();
            if (Case == ECase::Reservation)
                Test.TestEqual(TEXT("DLC29.Reservation.PublicConsumableOwnsActualQuantity"), Reservation, Context.OperationId);
            const auto Refused = Bridge->RequestCooperativeDeactivation(Target, FGuid::NewGuid(), {});
            Test.TestTrue(TEXT("DLC29.Action.ActualWorkRefusesBeforeEngineWithIdentity"),
                Refused.Outcome == EHorizonRPGContentDeactivationOutcome::Busy
                && Refused.Blockers.ContainsByPredicate([&](const auto& Blocker)
                    { return Blocker.Kind == EHorizonRPGContentDependencyKind::Operation
                        && Blocker.OperationId == Stage.OperationId && Blocker.ItemInstanceId == Item->GetInstanceId()
                        && Blocker.ObjectPath == Item->GetPathName() && !Blocker.Reason.IsEmpty(); }));
            const auto AfterWeight = Inventory->QueryInventoryWeight();
            Test.TestTrue(TEXT("DLC29.Action.RefusalDoesNotMutateTheInFlightDomain"), Item->GetGameItemData() == Data
                && Item->GetOuter() == Inventory && Item->GetInventoryManager() == Inventory && Inventory->ContainItemInstance(Item)
                && Inventory->GetInventoryItemPlacement(Item).OccupiedSlotIDs == Placement.OccupiedSlotIDs
                && AfterWeight.Status == Weight.Status && AfterWeight.CurrentWeightUnits == Weight.CurrentWeightUnits
                && AfterWeight.MaxWeightUnits == Weight.MaxWeightUnits && Item->GetContentReservationOperationId() == Reservation
                && ActionWitness->Value == Value && GameplayEvents == Events
                && ASC->GetActivatableAbilities().Num() == Abilities && ASC->GetActiveEffects(FGameplayEffectQuery()).Num() == Effects
                && FHorizonGameItemInventoryDefinitionResolver::IsCurrent(BeforeView)
                && FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen()
                && Features->GetPluginState(URL) == EGameFeaturePluginState::Active);
        };
        FHorizonGameItemActiveEffectHandle Output;
        EHorizonGameItemActionOutcome Outcome;
        if (Case == ECase::Reservation)
        {
            FHorizonInventoryConsumableOperationRequest Request;
            Request.OperationId = Context.OperationId; Request.SourceItem = Item; Request.ItemTarget = UseTarget; Request.Quantity = 1;
            const auto Result = Inventory->ExecuteConsumableItemOperation(Request);
            Outcome = Result.Outcome; Output = Result.ActiveEffectHandle;
            Test.TestTrue(TEXT("DLC29.Reservation.OuterOperationCommitsOnceAndReleasesItsReservation"),
                Outcome == EHorizonGameItemActionOutcome::Committed && Item->GetGameItemAmount() == 1
                && !Item->GetContentReservationOperationId().IsValid() && ActionWitness->Value == 1
                && Inventory->ExecuteConsumableItemOperation(Request).Outcome == Outcome && Item->GetGameItemAmount() == 1);
        }
        else
        {
            Test.TestEqual(TEXT("DLC29.Action.ExplicitPublicPlan"), UHorizonGameItemLibrary::PlanItemActionSequence(Context, Output),
                EHorizonGameItemActionOutcome::Planned);
            Outcome = UHorizonGameItemLibrary::ExecuteItemActionSequence(Context, Output);
            if (Case == ECase::Recovery)
            {
                Test.TestTrue(TEXT("DLC29.Recovery.RealFailedCompensationRetainsOwnedOutput"),
                    Outcome == EHorizonGameItemActionOutcome::ExecutionFailedRecoveryRequired
                    && Output.ExecutionRecord.bRecoveryRequired && ActionWitness->Value == 1 && Item->GetGameItemAmount() == 1);
                for (int32 Attempt = 0; Attempt < 2; ++Attempt)
                {
                    const auto Refused = Bridge->RequestCooperativeDeactivation(Target, FGuid::NewGuid(), {});
                    Test.TestTrue(TEXT("DLC29.Recovery.IdentifiedRetainedRecoveryRefusesWithoutRepairOrMutation"),
                        Refused.Outcome == EHorizonRPGContentDeactivationOutcome::Blocked
                        && Refused.Blockers.ContainsByPredicate([&](const auto& Blocker)
                            { return Blocker.Kind == EHorizonRPGContentDependencyKind::Recovery
                                && Blocker.OperationId == Context.OperationId && Blocker.ItemInstanceId == Item->GetInstanceId(); })
                        && ActionWitness->Value == 1 && Item->GetGameItemData() == BeforeData
                        && GameplayEvents == 0 && Inventory->ContainItemInstance(Item)
                        && FHorizonGameItemInventoryDefinitionResolver::IsCurrent(BeforeView)
                        && Features->GetPluginState(URL) == EGameFeaturePluginState::Active);
                }
            }
            else Test.TestTrue(TEXT("DLC29.Action.OuterExecutionContinuesNormally"),
                Outcome == EHorizonGameItemActionOutcome::Committed && ActionWitness->Value == 1
                && Item->GetGameItemData() == BeforeData && GameplayEvents == 0);
        }
        ActionWitness->Observe = {};
        Test.TestTrue(TEXT("DLC29.Action.RealValidationAndExecutionHooksRan"), Plans >= 2 && Executions == 1);
        Test.AddInfo(FString::Printf(TEXT("DLC29.ActionWork case=%d operation=%s plans=%d executions=%d outcome=%d recovery=%d value=%d quantity=%d"),
            static_cast<int32>(Case), *Context.OperationId.ToString(), Plans, Executions, static_cast<int32>(Outcome),
            Output.ExecutionRecord.bRecoveryRequired, ActionWitness->Value, Item->GetGameItemAmount()));
    }

    void VerifyAdmission()
    {
        auto* Shell = Inventory->CreateInventoryItemInstance(UHorizonInventoryGridBasedItemInstance::StaticClass(), Definition, false);
        if (!Test.TestNotNull(TEXT("DLC29.Fixture.UnpublishedZeroQuantityShell"), Shell)) return;
        auto* FragmentShell = Inventory->CreateInventoryItemInstance(UHorizonInventoryGridBasedItemInstance::StaticClass(), Base, false);
        FInstancedStruct DLCFragment;
        DLCFragment.InitializeAs<FHorizonDemoDLCDeactivationFragment>().OptionalContent =
            FSoftObjectPath(TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01"));
        if (!Test.TestTrue(TEXT("DLC29.Fixture.BaseShellHasDLCIntrinsicPayload"),
            FragmentShell && FragmentShell->GetGameItemAmount() == 0 && FragmentShell->SetIntrinsicFragment(DLCFragment))) return;
        TStrongObjectPtr<UHorizonGameItemInstance> Worldless(NewObject<UHorizonGameItemInstance>(GetTransientPackage()));
        TStrongObjectPtr<UHorizonGameItemInstance> WorldlessBase(NewObject<UHorizonGameItemInstance>(GetTransientPackage()));
        FHorizonGameItemData Data; Data.ItemDefinition = Base; Data.Amount = 1;
        Worldless->SetGameItemData(Data); WorldlessBase->SetGameItemData(Data);
        if (!Test.TestTrue(TEXT("DLC29.Fixture.WorldlessPayloadThroughPublicSetters"),
            !Worldless->GetWorld() && Worldless->GetInstanceId().IsValid() && Worldless->SetIntrinsicFragment(DLCFragment))) return;
        auto* Presentation = World->SpawnActor<AHorizonGameItem>();
        if (!Test.TestNotNull(TEXT("DLC29.Fixture.RealWorldPresentation"), Presentation)) return;
        const auto View = FHorizonGameItemInventoryDefinitionResolver::GetDefinitionView(Definition);
        const auto Id = FGuid::NewGuid();
        const auto Prepared = Bridge->PrepareCooperativeDeactivation(Target, Id);
        Test.TestTrue(TEXT("DLC29.Admission.EmptyPreparationReady"), Prepared.Outcome == EHorizonRPGContentDeactivationOutcome::Ready
            && !FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen());
        Test.TestTrue(TEXT("DLC29.Admission.RepeatedIdRetainsSamePreparation"),
            Bridge->PrepareCooperativeDeactivation(Target, Id).Outcome == EHorizonRPGContentDeactivationOutcome::Ready);
        Test.TestTrue(TEXT("DLC29.Admission.OtherIdCannotReplaceOwnedPreparation"),
            Bridge->PrepareCooperativeDeactivation(Target, FGuid::NewGuid()).Outcome == EHorizonRPGContentDeactivationOutcome::Busy);
        Presentation->SetGameItemInstance(WorldlessBase.Get());
        Test.TestTrue(TEXT("DLC29.Admission.UnrelatedPresentationAllowed"), Presentation->GetGameItemInstance() == WorldlessBase.Get());
        Presentation->SetGameItemInstance(Worldless.Get());
        Test.TestTrue(TEXT("DLC29.Admission.WorldlessDependencyCannotPublishThroughPresentation"),
            Presentation->GetGameItemInstance() == WorldlessBase.Get());
        Test.AddInfo(FString::Printf(TEXT("DLC29.PresentationAdmission exposedDependent=%d inspection=%d"),
            Presentation->GetGameItemInstance() == Worldless.Get(), static_cast<int32>(
                FHorizonRPGContentDeactivation::Inspect(FName(TEXT("/HorizonRPGDemoDLC01/"))).Outcome)));
        Presentation->SetGameItemInstance(nullptr);
        Test.TestNull(TEXT("DLC29.Admission.PresentationDetachRemainsAllowed"), Presentation->GetGameItemInstance());
        Test.TestNull(TEXT("DLC29.Admission.DependentFactoryRejected"), Inventory->CreateInventoryItemInstance(
            UHorizonInventoryGridBasedItemInstance::StaticClass(), Definition, false));
        auto* BaseItem = Inventory->CreateInventoryItemInstance(UHorizonInventoryGridBasedItemInstance::StaticClass(), Base, false);
        const auto BaseProof = FHorizonRPGContentDeactivation::InspectNewWork(FName(TEXT("/HorizonRPGDemoDLC01/")),
            *Inventory, &Base, UHorizonInventoryGridBasedItemInstance::StaticClass());
        for (const auto& Blocker : BaseProof.Blockers)
            Test.AddInfo(FString::Printf(TEXT("DLC29.BaseAdmissionDiagnostic path=%s reason=%s"), *Blocker.DependencyPath, *Blocker.Reason));
        Test.TestEqual(TEXT("DLC29.Admission.BaseDependencyClosureIsActuallyProven"),
            BaseProof.Outcome, EHorizonRPGContentDeactivationOutcome::Ready);
        Test.TestNotNull(TEXT("DLC29.Admission.UnrelatedBaseFactoryAllowed"), BaseItem);
        if (BaseItem)
        {
            BaseItem->SetGameItemAmount(1);
            Test.TestTrue(TEXT("DLC29.Admission.UnrelatedBaseAddAllowed"), Inventory->AddItemInstanceAtSlotID(0, BaseItem));
            FHorizonInventoryOperationRequest Remove; Remove.OperationId = FGuid::NewGuid();
            Remove.Operation = EHorizonInventoryOperationType::Remove; Remove.SourceItem = BaseItem; Remove.Amount = 1;
            Test.TestTrue(TEXT("DLC29.Admission.PublicRetirementAllowed"), Inventory->ExecuteInventoryOperation(Remove).IsCommitted());
        }
        Shell->SetGameItemAmount(1);
        Test.TestTrue(TEXT("DLC29.Admission.PrecreatedShellCannotBecomeLiveDependency"), Shell->GetGameItemAmount() == 0
            && !Inventory->AddItemInstanceAtSlotID(0, Shell));
        FragmentShell->SetGameItemAmount(1);
        Test.TestTrue(TEXT("DLC29.Admission.IntrinsicPayloadCannotResurrectThroughBaseDefinition"),
            FragmentShell->GetGameItemAmount() == 0 && !Inventory->AddItemInstanceAtSlotID(0, FragmentShell));
        if (BaseItem) Test.TestFalse(TEXT("DLC29.Admission.NewDependentFragmentRejected"), BaseItem->SetIntrinsicFragment(DLCFragment));
        Test.TestTrue(TEXT("DLC29.Admission.ExistingViewAndProviderUnchanged"), FHorizonGameItemInventoryDefinitionResolver::IsCurrent(View)
            && Features->GetPluginState(URL) == EGameFeaturePluginState::Active);
        FHorizonGameItemLogicalSnapshot Snapshot;
        Snapshot.InstanceId = FGuid::NewGuid(); Snapshot.DefinitionId = Definition.RegistryId; Snapshot.Amount = 1;
        auto* RestoreTarget = NewObject<UHorizonGameItemInstance>(Target);
        const auto FreshData = RestoreTarget->GetGameItemData();
        Test.TestFalse(TEXT("DLC29.Admission.DirectLogicalRestoreRejectedBeforeMutation"),
            RestoreTarget->RestoreLogicalSnapshot(Definition, *View.Row, Snapshot));
        Test.TestTrue(TEXT("DLC29.Admission.RejectedRestoreLeavesFreshTargetUnchanged"),
            !RestoreTarget->GetInstanceId().IsValid() && RestoreTarget->GetGameItemData() == FreshData
            && RestoreTarget->GetIntrinsicFragments().IsEmpty());
        Test.TestNull(TEXT("DLC29.Admission.StaticLogicalReconstructionRejected"),
            UHorizonGameItemInstance::ReconstructFromLogicalSnapshot(Target, UHorizonGameItemInstance::StaticClass(),
                Definition, *View.Row, Snapshot));
        Test.TestTrue(TEXT("DLC29.Admission.CancellationIsLocalAndReleasesOwnedGate"),
            Bridge->CancelCooperativeDeactivation(Id).Outcome == EHorizonRPGContentDeactivationOutcome::Cancelled
            && FHorizonGameItemInventoryDefinitionResolver::IsContentAdmissionOpen()
            && Bridge->PrepareCooperativeDeactivation(Target, Id).Outcome == EHorizonRPGContentDeactivationOutcome::Cancelled);
        Presentation->SetGameItemInstance(Worldless.Get());
        Test.TestTrue(TEXT("DLC29.Admission.SamePresentationAssignmentAllowedAfterCancellation"), Presentation->GetGameItemInstance() == Worldless.Get());
        const auto PresentationRefused = Bridge->RequestCooperativeDeactivation(Target, FGuid::NewGuid(), {});
        Test.TestTrue(TEXT("DLC29.Presentation.ActualPublicReferenceBlocksBeforeEngine"),
            PresentationRefused.Outcome == EHorizonRPGContentDeactivationOutcome::Blocked
            && PresentationRefused.Blockers.ContainsByPredicate([&](const auto& Blocker) { return Blocker.ItemInstanceId == Worldless->GetInstanceId(); })
            && Presentation->GetGameItemInstance() == Worldless.Get() && Features->GetPluginState(URL) == EGameFeaturePluginState::Active);
        Presentation->SetGameItemInstance(nullptr); Presentation->Destroy();
        Test.TestTrue(TEXT("DLC29.Admission.SameSupportedRestoreSucceedsAfterCancellation"),
            RestoreTarget->RestoreLogicalSnapshot(Definition, *View.Row, Snapshot)
            && RestoreTarget->GetGameItemAmount() == 1 && RestoreTarget->GetInstanceId() == Snapshot.InstanceId);
        RestoreTarget->SetGameItemAmount(0);
        auto Unsupported = Snapshot; Unsupported.InstanceId = FGuid::NewGuid();
        auto& FragmentSnapshot = Unsupported.IntrinsicFragments.Emplace_GetRef();
        FragmentSnapshot.FragmentTypePath = FHorizonDemoDLCDeactivationFragment::StaticStruct()->GetPathName();
        Test.TestFalse(TEXT("DLC29.Admission.V1LogicalSchemaStillRejectsSoftPathFragment"),
            NewObject<UHorizonGameItemInstance>(Target)->RestoreLogicalSnapshot(Definition, *View.Row, Unsupported));
    }

    void Detach()
    {
        if (Inventory && OperationEvent.IsValid())
        { Inventory->OnInventoryOperationCommittedEventNative.Remove(OperationEvent); OperationEvent.Reset(); }
        if (Item && AmountEvent.IsValid())
        { Item->OnGameItemAmountChangedEventNative.Remove(AmountEvent); AmountEvent.Reset(); }
    }

    bool BeginCleanup()
    {
        Detach();
        TArray<FString> Diagnostics;
        const auto* Row = FHorizonGameItemDefinitionValidation::Resolve(Definition, &Diagnostics);
        Test.AddInfo(FString::Printf(TEXT("DLC29.BeforeCleanupDefinition valid=%d diagnostics=%s"), Row != nullptr,
            *FString::Join(Diagnostics, TEXT(";"))));
        if (!bOwnFeatureTransition || !Features || URL.IsEmpty()) { return Finish(); }
        Phase = 90;
        Deadline = FPlatformTime::Seconds() + 30.0;
        return false;
    }

    void DestroyOwnedWorld()
    {
        for (auto* OwnedWorld : {World, OtherWorld}) if (OwnedWorld)
        {
            OwnedWorld->EndPlay(EEndPlayReason::Quit);
            if (GEngine) GEngine->DestroyWorldContext(OwnedWorld);
            OwnedWorld->DestroyWorld(false);
        }
        World = nullptr; OtherWorld = nullptr; OtherTarget = nullptr;
        Target = nullptr;
        Inventory = nullptr;
        Item = nullptr;
        BeforeOuter = nullptr;
        BeforeView = {};
    }

    bool Finish() { bFinished = true; return true; }
    FAutomationTestBase& Test;
    ECase Case;
    FHorizonGameItemDefinition Base;
    TUniquePtr<FOwnedDefinition> OwnedDefinition;
    FHorizonGameItemDefinition AcquireDefinition;
    TSharedPtr<FAcquireObserved> Acquired;
    TSharedPtr<FHorizonGameItemDefinitionRequest> AcquireLease;
    bool bRawScheduled = false, bLegacyScheduled = false;
    FHorizonGameItemActiveEffectHandle GASOutputs;
    UHorizonDemoDLCActionWitness* ActionWitness = nullptr;
    FGameplayAbilitySpecHandle ForeignSpec;
    UHorizonEquipItemManagerComponent* Equipment = nullptr;
    UHorizonInventoryBaseManagerComponent* BeforeManager = nullptr;
    bool bBeforeContained = true;
    UGameFeaturesSubsystem* Features = nullptr;
    UHorizonDemoDefinitionAvailabilitySubsystem* Bridge = nullptr;
    FString URL;
    FHorizonGameItemDefinition Definition;
    FHorizonGameItemInventoryDefinitionView BeforeView;
    FHorizonGameItemProviderAvailability BeforeProvider;
    uint64 BeforeRegistration = 0;
    UWorld* World = nullptr;
    UWorld* OtherWorld = nullptr;
    AHorizonRPGDemoCharacter* OtherTarget = nullptr;
    AHorizonRPGDemoCharacter* Target = nullptr;
    UHorizonInventoryGridBasedManagerComponent* Inventory = nullptr;
    UHorizonInventoryGridBasedItemInstance* Item = nullptr;
    UHorizonInventoryGridBasedItemInstance* Bag = nullptr;
    UHorizonInventoryGridBasedManagerComponent* RootInventory = nullptr;
    FHorizonGameItemData BeforeData;
    FGuid BeforeId;
    UObject* BeforeOuter = nullptr;
    FName BeforeName;
    TArray<int32> BeforeSlots;
    int32 BeforeAnchor = INDEX_NONE;
    FHorizonInventoryWeightQueryResult BeforeWeight;
    FHorizonInventoryWeightQueryResult BeforeRootWeight;
    int32 AbilityCount = 0;
    int32 EffectCount = 0;
    int32 GameplayEvents = 0;
    FDelegateHandle OperationEvent;
    FDelegateHandle AmountEvent;
    FGuid PendingId;
    TSharedPtr<FObserved> Observed;
    TSharedPtr<FNativeCompletion> Native;
    double Deadline = 0.0;
    double PreparationStarted = 0.0;
    int32 Phase = 0;
    bool bFinished = false;
    bool bOwnFeatureTransition = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCDeactivationOccupiedTest,
    "Plugin.HorizonRPGDemo.DLCDeactivation.RejectsOccupiedOriginalProvider",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHorizonDemoDLCDeactivationOccupiedTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HorizonDemoDLCDeactivationTest::FOccupiedRun(*this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCDeactivationEmptyTest,
    "Plugin.HorizonRPGDemo.DLCDeactivation.EmptyProviderLifecycle",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHorizonDemoDLCDeactivationEmptyTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HorizonDemoDLCDeactivationTest::FOccupiedRun(*this, HorizonDemoDLCDeactivationTest::ECase::Empty));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCDeactivationAdmissionTest,
    "Plugin.HorizonRPGDemo.DLCDeactivation.ScopedAdmissionAndCancellation",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHorizonDemoDLCDeactivationAdmissionTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HorizonDemoDLCDeactivationTest::FOccupiedRun(*this, HorizonDemoDLCDeactivationTest::ECase::Admission));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCDeactivationEquippedTest,
    "Plugin.HorizonRPGDemo.DLCDeactivation.RejectsEquippedOriginalProvider",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHorizonDemoDLCDeactivationEquippedTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HorizonDemoDLCDeactivationTest::FOccupiedRun(*this, HorizonDemoDLCDeactivationTest::ECase::Equipped));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCDeactivationGASTest,
    "Plugin.HorizonRPGDemo.DLCDeactivation.RejectsLiveGASAfterItemRetirement",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHorizonDemoDLCDeactivationGASTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HorizonDemoDLCDeactivationTest::FOccupiedRun(*this, HorizonDemoDLCDeactivationTest::ECase::GAS));
    return true;
}

#define HORIZON_DLC29_NATIVE_TEST(ClassName, Name, CaseName) \
IMPLEMENT_SIMPLE_AUTOMATION_TEST(ClassName, "Plugin.HorizonRPGDemo.DLCDeactivation." Name, \
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter) \
bool ClassName::RunTest(const FString&) \
{ ADD_LATENT_AUTOMATION_COMMAND(HorizonDemoDLCDeactivationTest::FOccupiedRun(*this, HorizonDemoDLCDeactivationTest::ECase::CaseName)); return true; }
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29CancelledNativeTest, "CancelledLocalLeaseRetainsNativeDependency", NativeCancelled)
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29SharedNativeTest, "BaseAcquireSharingDLCRegistryBlocksWithdrawal", NativeSharedCache)
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29IndependentNativeTest, "IndependentBaseRegistryDoesNotBlockWithdrawal", NativeIndependent)
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29NestedTest, "RejectsActualFilledOwnedContainer", Nested)
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29ActionTest, "RejectsActualPlanningAndExecution", ActionWork)
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29ReservationTest, "RejectsActualConsumableReservation", Reservation)
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29RecoveryTest, "RejectsRetainedActionRecoveryWithoutMutatingIt", Recovery)
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29WorldLossTest, "WorldLossRetainsPendingNativeDependency", NativeWorldLoss)
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29BypassTest, "RawEngineBypassIsUnsupportedUntilStableObservation", RawBypass)
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29SharedWorldTest, "OtherWorldReferenceSurvivesRequesterWorldTeardown", SharedWorld)
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29TimeoutTest, "PreparationDeadlineReleasesOwnedAdmission", PreparationTimeout)
HORIZON_DLC29_NATIVE_TEST(FHorizonDemoDLC29ReceiptBoundTest, "TerminalReceiptReleaseRestoresBoundedCapacity", ReceiptBound)
#undef HORIZON_DLC29_NATIVE_TEST
#endif

