// Opt-in caller proof in the original scene. The guard performs no retirement.
#if WITH_DEV_AUTOMATION_TESTS
#include "AbilitySystemComponent.h"
#include "Blueprint/UserWidget.h"
#include "Component/HorizonInventoryBaseManagerComponent.h"
#include "Component/HorizonInventorySlotBasedManagerComponent.h"
#include "Components/Button.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "GameFeaturesSubsystem.h"
#include "GameFeatureTypes.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/HorizonRPGDemoCharacter.h"
#include "GameplayEffect.h"
#include "HorizonDemoDLCSessionLibrary.h"
#include "HorizonEquipItemManagerComponent.h"
#include "HorizonInventoryItemInstance.h"
#include "HorizonInventoryOperation.h"
#include "Misc/CommandLine.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Type/HorizonGameItemInventoryDefinition.h"
#include "Type/HorizonGameItemLogicalSnapshot.h"
#include "Type/HorizonInventoryLogicalSnapshot.h"
#include "UObject/UObjectIterator.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonDemoDLCUnknownNativeDefault,
    "Plugin.HorizonRPGDemo.DLCDeactivation.OpaqueNativeDefaultControl",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHorizonDemoDLCUnknownNativeDefault::RunTest(const FString&)
{
    if (!TestNotNull(TEXT("Actual native character defaults are loaded by this caller fixture"), GetDefault<AHorizonRPGDemoCharacter>())) return false;
    TStrongObjectPtr<UHorizonInventoryItemInstance> Owner(NewObject<UHorizonInventoryItemInstance>());
    const auto Result = FHorizonRPGContentDeactivation::InspectNewWork(TEXT("/HorizonRPGDemoDLC01/"),
        *Owner, nullptr, AHorizonRPGDemoCharacter::StaticClass());
    TestTrue(TEXT("An explicit actor-default dependency retains genuinely opaque root-motion refusal"),
        Result.Outcome == EHorizonRPGContentDeactivationOutcome::Blocked && !Result.bCoverageComplete
        && Result.Blockers.ContainsByPredicate([](const auto& Blocker)
            { return Blocker.DependencyPath == TEXT("/Script/Engine.RootMotionSourceGroup")
                && Blocker.Reason.Contains(TEXT("opaque referenced-object")); }));
    return true;
}

namespace HorizonDemoDLCShutdown
{
class FRun
{
public:
    FString Output, Mode, URL;
    int32 Phase = 0;
    uint64 ReleasedFrame = 0;
    uint64 InactiveFrame = 0;
    double Deadline = FPlatformTime::Seconds() + 180.0;
    TWeakObjectPtr<UWorld> Scene;
    TWeakObjectPtr<UHorizonInventorySlotBasedManagerComponent> Inventory;
    TWeakObjectPtr<UHorizonEquipItemManagerComponent> Equipment;
    TWeakObjectPtr<UHorizonInventoryItemInstance> Item;
    TWeakObjectPtr<UHorizonInventoryItemInstance> BaseItem;
    FGuid BaseId;
    TArray<int32> BasePlacement;
    FGuid Pending;
    bool bOutputFailed = false;

    void Record(const FString& Row)
    {
        UE_LOG(LogTemp, Display, TEXT("DLC32|%s"), *Row);
        if (!FFileHelper::SaveStringToFile(Row + TEXT("\n"), *Output,
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append))
            bOutputFailed = true;
    }
    bool Finish(bool bPass, const TCHAR* Reason)
    {
        bPass &= !bOutputFailed;
        Record(FString::Printf(TEXT("RESULT|Pass=%d|Reason=%s|OriginalScene=1|OperatorInput=0"), int32(bPass), Reason));
        FPlatformMisc::RequestExitWithStatus(false, bPass && !bOutputFailed ? 0 : 1);
        return false;
    }
    void Diagnostics(const TCHAR* Stage, const FHorizonRPGContentDeactivationResult& Result)
    {
        Record(FString::Printf(TEXT("SCAN|Stage=%s|Outcome=%d|Nodes=%d|NativeNodes=%lld|MemoReuse=%d|PrimitiveLeaves=%d|Depth=%d|TraversalComplete=%d|CoverageComplete=%d|Exhausted=%d|Total=%d|Returned=%d|Truncated=%d"),
            Stage, int32(Result.Outcome), Result.InspectedNodeCount, static_cast<long long>(Result.NativeInspectedNodeCount),
            Result.ReusedObjectValueCount, Result.ReviewedPrimitiveValueCount, Result.MaxInspectedDepth,
            int32(Result.bTraversalComplete), int32(Result.bCoverageComplete), int32(Result.bTraversalBudgetExhausted),
            Result.TotalBlockerCount, Result.Blockers.Num(), int32(Result.bBlockersTruncated)));
        for (const auto& B : Result.Blockers)
            Record(FString::Printf(TEXT("BLOCK|Stage=%s|Kind=%d|Owner=%s|Referenced=%s|Property=%s|Dependency=%s|Item=%s|Definition=%s|Source=%s|Registration=%llu|Epoch=%llu|Reason=%s"),
                Stage, int32(B.Kind), *B.ObjectPath, *B.ReferencedObjectPath, *B.PropertyPath, *B.DependencyPath,
                *B.ItemInstanceId.ToString(), *B.DefinitionId, *B.SourceTablePath,
                static_cast<unsigned long long>(B.ProviderRegistrationId), static_cast<unsigned long long>(B.ProviderEpoch), *B.Reason));
    }
    FString Projection(UWorld& World, bool& bComplete)
    {
        TArray<FString> Lines; bComplete = true;
        for (TActorIterator<AActor> It(&World); It; ++It)
        {
            TArray<UHorizonInventoryBaseManagerComponent*> Managers; It->GetComponents(Managers);
            for (auto* Manager : Managers)
            {
                FHorizonInventoryLogicalSnapshot Snapshot;
                const bool bCaptured = Manager->CaptureLogicalSnapshot(TEXT("Dlc32Projection"), Snapshot);
                bComplete &= bCaptured;
                FString Text; FHorizonInventoryLogicalSnapshot::StaticStruct()->ExportText(Text, &Snapshot, nullptr, nullptr, PPF_None, nullptr);
                Lines.Add(Manager->GetPathName() + TEXT("|") + Text);
                TArray<UHorizonInventoryItemInstance*> Items; Manager->GetItemInstances(Items);
                for (const auto* Value : Items) if (Value)
                    Lines.Add(FString::Printf(TEXT("Item|%s|%s|%d|Outer=%s|Custody=%s"), *Value->GetInstanceId().ToString(),
                        *Value->GetGameItemDefinition().RegistryId.ToString(), Value->GetGameItemAmount(),
                        *GetPathNameSafe(Value->GetOuter()), *GetPathNameSafe(Value->GetInventoryManager())));
            }
            TArray<UHorizonEquipItemManagerComponent*> Loadouts; It->GetComponents(Loadouts);
            for (auto* Loadout : Loadouts) for (const auto& Handle : Loadout->GetEquipItemHandlesConst())
                Lines.Add(FString::Printf(TEXT("Equipment|%s|%s|State=%d"), *Loadout->GetPathName(), *GetPathNameSafe(Handle.GameItemInstance), int32(Handle.State)));
            TArray<UAbilitySystemComponent*> ASCs; It->GetComponents(ASCs);
            for (auto* ASC : ASCs)
            {
                for (const auto& Spec : ASC->GetActivatableAbilities())
                    Lines.Add(FString::Printf(TEXT("Ability|%s|%s|%s|%d"), *ASC->GetPathName(), *GetPathNameSafe(Spec.Ability), *GetPathNameSafe(Spec.SourceObject.Get()), Spec.Level));
                for (const auto Handle : ASC->GetActiveEffects(FGameplayEffectQuery())) if (const auto* Effect = ASC->GetActiveGameplayEffect(Handle))
                    Lines.Add(FString::Printf(TEXT("Effect|%s|%s|%s|%.9g|%d"), *ASC->GetPathName(), *GetPathNameSafe(Effect->Spec.Def),
                        *GetPathNameSafe(Effect->Spec.GetContext().GetSourceObject()), Effect->Spec.GetLevel(), Effect->Spec.GetStackCount()));
                TArray<FGameplayAttribute> Attributes; ASC->GetAllAttributes(Attributes);
                for (const auto& Attribute : Attributes)
                    Lines.Add(FString::Printf(TEXT("Attribute|%s|%s|%.9g|%.9g"), *ASC->GetPathName(), *Attribute.GetName(),
                        ASC->GetNumericAttributeBase(Attribute), ASC->GetNumericAttribute(Attribute)));
            }
        }
        Lines.Sort(); return FString::Join(Lines, TEXT("\n"));
    }
    UHorizonInventoryItemInstance* Add(const TCHAR* Row)
    {
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid(); Request.Operation = EHorizonInventoryOperationType::Add;
        Request.ItemDefinition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(Row));
        Request.Amount = 1; Request.bPreferExistingStacks = false;
        Request.TargetAnchorSlotID = Inventory->FindFirstFreeInventorySlotID();
        const auto Result = Inventory->SubmitInventoryOperation(Request);
        Record(FString::Printf(TEXT("ADD|Row=%s|Status=%d|Error=%d|Accepted=%d"), Row, int32(Result.Status), int32(Result.Error), Result.AcceptedAmount));
        return Result.IsCommitted() && Result.ItemDeltas.Num() == 1 ? Result.ItemDeltas[0].Item.Get() : nullptr;
    }
    bool CheckBase(const TCHAR* Stage)
    {
        const bool bPreserved = BaseItem.IsValid() && Inventory.IsValid() && BaseItem->GetInstanceId() == BaseId
            && BaseItem->GetGameItemAmount() == 1 && BaseItem->GetInventoryManager() == Inventory.Get()
            && BaseItem->GetOuter() == Inventory.Get() && Inventory->ContainItemInstance(BaseItem.Get())
            && Inventory->GetInventoryItemPlacement(BaseItem.Get()).OccupiedSlotIDs == BasePlacement;
        Record(FString::Printf(TEXT("BASE|Stage=%s|InstanceId=%s|Preserved=%d"), Stage, *BaseId.ToString(), int32(bPreserved)));
        return bPreserved;
    }
    bool Equip(EHorizonInventoryOperationType Operation, EHorizonEquipmentOperationKind Kind)
    {
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid(); Request.Operation = Operation;
        Request.SourceItem = Item.Get(); Request.Amount = 1; Request.EquipmentRequest.OperationId = Request.OperationId;
        Request.EquipmentRequest.Kind = Kind; Request.EquipmentRequest.EquipmentManager = Equipment.Get();
        Request.EquipmentRequest.Item = Item.Get(); Request.EquipmentRequest.TargetState = EHorizonEquipItemState::Active;
        const auto Result = Inventory->SubmitInventoryOperation(Request);
        Record(FString::Printf(TEXT("EQUIPMENT|Kind=%d|Status=%d|Error=%d"), int32(Kind), int32(Result.Status), int32(Result.Error)));
        return Result.IsCommitted();
    }
    bool Tick()
    {
        if (bOutputFailed) return Finish(false, TEXT("EvidenceWriteFailed"));
        if (FPlatformTime::Seconds() > Deadline) return Finish(false, TEXT("Deadline"));
        UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
        if (!World || !World->IsGameWorld() || !World->HasBegunPlay()) return true;
        auto* Player = World->GetFirstPlayerController();
        if (!Player || !Player->HasAuthority() || World->GetNetMode() != NM_Standalone) return true;
        if (Phase == 0)
        {
            if (World->GetPackage()->GetName() != TEXT("/Game/_HorizonRPGDemoMinimal/Map/MainMenu")) return Finish(false, TEXT("NotOriginalDefaultEntry"));
            for (TObjectIterator<UUserWidget> It; It; ++It) if (It->GetWorld() == World && It->IsInViewport())
                if (It->GetClass()->GetPathName() == TEXT("/Game/_HorizonRPGDemoMinimal/UI/Widget/WBP_MainMenu.WBP_MainMenu_C"))
                    if (auto* Button = Cast<UButton>(It->GetWidgetFromName(TEXT("Button_NewGame"))))
                    { Phase = 1; Record(TEXT("ENTRY|OriginalNewGameDelegate=1|NewWorld=0|OperatorInput=0")); Button->OnClicked.Broadcast(); return true; }
            return true;
        }
        if (World->GetPackage()->GetName() == TEXT("/Game/_HorizonRPGDemoMinimal/Map/MainMenu")) return true;
        if (World->GetPackage()->GetName() != TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Map/RPGDemo_Main")) return Finish(false, TEXT("NotOriginalScene"));
        if (Phase == 1)
        {
            if (!Player->PlayerState || !Player->GetPawn()) return true;
            Inventory = Player->PlayerState->FindComponentByClass<UHorizonInventorySlotBasedManagerComponent>();
            Equipment = Player->GetPawn()->FindComponentByClass<UHorizonEquipItemManagerComponent>();
            if (!Inventory.IsValid() || !Equipment.IsValid()) return true;
            Scene = World; FString Detail;
            if (!UGameFeaturesSubsystem::Get().GetPluginURLByName(TEXT("HorizonRPGDemoDLC01"), URL)
                || !UHorizonDemoDLCSessionLibrary::RequestDLCActivation(World, Detail)) return Finish(false, TEXT("ActivationRejected"));
            Phase = 2; return true;
        }
        if (Scene.Get() != World) return Finish(false, TEXT("UnexpectedWorldReplacement"));
        if (Phase == 2 || Phase == 6)
        {
            FString Detail; if (!UHorizonDemoDLCSessionLibrary::IsOriginalDLCReady(World, Detail)) return true;
            if (Phase == 6) return Finish(CheckBase(TEXT("Reactivated")) && Add(TEXT("DLC01_Weapon01")) && Add(TEXT("HealingPotion01")), TEXT("ReactivatedFreshPublicOperations"));
            BaseItem = Add(TEXT("HealingPotion01"));
            if (!BaseItem.IsValid()) return Finish(false, TEXT("BaseAddFailed"));
            BaseId = BaseItem->GetInstanceId(); BasePlacement = Inventory->GetInventoryItemPlacement(BaseItem.Get()).OccupiedSlotIDs;
            Item = Add(TEXT("DLC01_Weapon01"));
            if (!Item.IsValid() || !Equip(EHorizonInventoryOperationType::Equip, EHorizonEquipmentOperationKind::Equip)) return Finish(false, TEXT("OriginalDLCEquipFailed"));
            Phase = 3; return true;
        }
        if (Phase == 3)
        {
            bool bBefore, bAfter; const FString Before = Projection(*World, bBefore);
            uint64 BeforeRegistration = 0, AfterRegistration = 0;
            const FSoftObjectPath Table(TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01"));
            const auto BeforeProvider = FHorizonGameItemInventoryDefinitionResolver::GetProviderAvailability(Table, &BeforeRegistration);
            const auto Refused = UHorizonDemoDLCSessionLibrary::RequestDLCDeactivation(World);
            const auto AfterProvider = FHorizonGameItemInventoryDefinitionResolver::GetProviderAvailability(Table, &AfterRegistration);
            const bool bProviderPreserved = BeforeRegistration != 0 && BeforeRegistration == AfterRegistration
                && BeforeProvider.bAvailable && AfterProvider.bAvailable && BeforeProvider.ProviderEpoch == AfterProvider.ProviderEpoch;
            const FString After = Projection(*World, bAfter);
            if (!FFileHelper::SaveStringToFile(Before, *(Output + TEXT(".occupied.before.txt")))
                || !FFileHelper::SaveStringToFile(After, *(Output + TEXT(".occupied.after.txt"))))
                return Finish(false, TEXT("ProjectionWriteFailed"));
            Diagnostics(TEXT("Occupied"), Refused);
            Record(FString::Printf(TEXT("REFUSAL|Complete=%d|Equal=%d|NativeState=%d"), int32(bBefore && bAfter), int32(Before == After), int32(UGameFeaturesSubsystem::Get().GetPluginState(URL))));
            Record(FString::Printf(TEXT("PROVIDER|BeforeRegistration=%llu|AfterRegistration=%llu|BeforeEpoch=%llu|AfterEpoch=%llu|Preserved=%d"),
                static_cast<unsigned long long>(BeforeRegistration), static_cast<unsigned long long>(AfterRegistration),
                static_cast<unsigned long long>(BeforeProvider.ProviderEpoch), static_cast<unsigned long long>(AfterProvider.ProviderEpoch), int32(bProviderPreserved)));
            if (Refused.Outcome != EHorizonRPGContentDeactivationOutcome::Blocked || !bBefore || !bAfter || Before != After
                || !bProviderPreserved || UGameFeaturesSubsystem::Get().GetPluginState(URL) != EGameFeaturePluginState::Active) return Finish(false, TEXT("OccupiedRefusalInvariant"));
            UHorizonDemoDLCSessionLibrary::ReleaseDLCDeactivationResult(Refused.RequestId);
            if (!Equip(EHorizonInventoryOperationType::Unequip, EHorizonEquipmentOperationKind::Unequip)) return Finish(false, TEXT("PublicUnequipFailed"));
            FHorizonInventoryOperationRequest Remove;
            Remove.OperationId = FGuid::NewGuid(); Remove.Operation = EHorizonInventoryOperationType::Remove; Remove.SourceItem = Item.Get(); Remove.Amount = 1;
            if (!Inventory->SubmitInventoryOperation(Remove).IsCommitted()) return Finish(false, TEXT("PublicRemovalFailed"));
            Record(TEXT("RELEASE|PublicUnequipAndRemoveCommitted=1|GuardDidNotCleanup=1"));
            ReleasedFrame = GFrameCounter; Phase = 4; return true;
        }
        if (Phase == 4)
        {
            if (GFrameCounter < ReleasedFrame + 8 || !FHorizonGameItemInventoryDefinitionResolver::GetContentWorkSnapshot().IsEmpty()) return true;
            if (!CheckBase(TEXT("Released"))) return Finish(false, TEXT("BaseChangedDuringRetirement"));
            const auto Requested = UHorizonDemoDLCSessionLibrary::RequestDLCDeactivation(World);
            Diagnostics(TEXT("Released"), Requested); Pending = Requested.RequestId;
            if (Requested.Outcome != EHorizonRPGContentDeactivationOutcome::Pending && Requested.Outcome != EHorizonRPGContentDeactivationOutcome::Completed)
                return Finish(false, TEXT("ReleasedSceneStillBlocked"));
            Phase = 5; return true;
        }
        if (Phase == 5)
        {
            const auto Result = UHorizonDemoDLCSessionLibrary::GetDLCDeactivationResult(Pending);
            if (!Result.bEngineSettled) return true;
            Record(FString::Printf(TEXT("NATIVE|Outcome=%d|NativeOutcome=%d|Settled=%d|State=%d"), int32(Result.Outcome),
                int32(Result.NativeOutcome), int32(Result.bEngineSettled), int32(UGameFeaturesSubsystem::Get().GetPluginState(URL))));
            if (Result.Outcome != EHorizonRPGContentDeactivationOutcome::Completed
                || Result.NativeOutcome != EHorizonRPGContentDeactivationOutcome::Completed
                || UGameFeaturesSubsystem::Get().GetPluginState(URL) != EGameFeaturePluginState::Loaded)
                return Finish(false, TEXT("NativeInactiveNotProved"));
            if (!InactiveFrame) { InactiveFrame = GFrameCounter; return true; }
            if (GFrameCounter < InactiveFrame + 2) return true;
            if (!CheckBase(TEXT("StableInactive"))) return Finish(false, TEXT("BaseChangedWhileInactive"));
            if (!Add(TEXT("HealingPotion01"))) return Finish(false, TEXT("BaseUnavailableWhileInactive"));
            UHorizonDemoDLCSessionLibrary::ReleaseDLCDeactivationResult(Pending);
            FString Detail; if (!UHorizonDemoDLCSessionLibrary::RequestDLCActivation(World, Detail)) return Finish(false, TEXT("ReactivationRejected"));
            Phase = 6; return true;
        }
        return true;
    }
};
static TUniquePtr<FRun> Run;
static bool Tick(float)
{
    if (!Run)
    {
        FString Mode, Output;
        if (!FParse::Value(FCommandLine::Get(), TEXT("HrrDlcShutdown="), Mode)) return false;
        if (Mode != TEXT("OriginalScene") || !FParse::Value(FCommandLine::Get(), TEXT("HrrDlcShutdownOutput="), Output) || FPaths::IsRelative(Output)
            || IFileManager::Get().FileExists(*Output))
        { UE_LOG(LogTemp, Error, TEXT("DLC32|RESULT|Pass=0|Reason=InvalidOutput")); FPlatformMisc::RequestExitWithStatus(false, 1); return false; }
        Run = MakeUnique<FRun>(); Run->Mode = Mode; Run->Output = Output;
    }
    if (Run->Tick()) return true;
    Run.Reset(); return false;
}
static FTSTicker::FDelegateHandle Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
}
#endif
