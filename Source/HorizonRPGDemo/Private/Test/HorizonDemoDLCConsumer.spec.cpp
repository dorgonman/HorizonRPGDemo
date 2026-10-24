// Opt-in diagnostics of the normal packaged consumer; never a transient test world.
#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/UserWidget.h"
#include "Component/HorizonInventorySlotBasedManagerComponent.h"
#include "Components/Button.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFeatureTypes.h"
#include "GameFeaturesSubsystem.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "HorizonInventoryItemInstance.h"
#include "HorizonInventoryOperation.h"
#include "HorizonInventorySlotBasedLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SWindow.h"

namespace HorizonDemoDLCConsumer
{
class FNormalRun
{
public:
    FNormalRun(FString InContent, FString InOutput) : Content(MoveTemp(InContent)), Output(MoveTemp(InOutput))
    {
        Started = FPlatformTime::Seconds();
        bDrive = FParse::Param(FCommandLine::Get(), TEXT("HrrDlcAuto"));
        Record(FString::Printf(TEXT("START|Content=%s|EntryMethod=%s|OperatorInput=0|NewWorld=0"),
            *Content, bDrive ? TEXT("AutomatedDelegate") : TEXT("ObserveOnly")));
    }

    bool Tick()
    {
        if (bFinished) return false;
        if (FPlatformTime::Seconds() - Started > 120.0) return Finish(false, TEXT("NormalEntryDeadline"));
        if (!GEngine || !GEngine->GameViewport) return true;
        UWorld* World = GEngine->GameViewport->GetWorld();
        if (!World || World->WorldType != EWorldType::Game || World->GetNetMode() != NM_Standalone ||
            !World->HasBegunPlay()) return true;
        APlayerController* Player = World->GetFirstPlayerController();
        if (!IsValid(Player) || !Player->IsLocalController() || !Player->HasAuthority()) return true;
        const FString Package = World->GetPackage()->GetName();
        if (Phase == 0)
        {
            if (Package != TEXT("/Game/_HorizonRPGDemoMinimal/Map/MainMenu"))
                return Finish(false, TEXT("ExpectedNormalGameDefaultMap"));
            UUserWidget* Menu = nullptr;
            for (TObjectIterator<UUserWidget> It; It; ++It)
            {
                if (It->GetWorld() == World && It->IsInViewport() && It->GetClass()->GetPathName() ==
                    TEXT("/Game/_HorizonRPGDemoMinimal/UI/Widget/WBP_MainMenu.WBP_MainMenu_C"))
                { if (Menu) return Finish(false, TEXT("DuplicateOriginalMainMenu")); Menu = *It; }
            }
            UButton* Button = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("Button_NewGame"))) : nullptr;
            if (!Button || Button->GetCachedGeometry().GetLocalSize().GetMin() <= 0.0) return true;
            const FVector2D Center = Button->GetCachedGeometry().LocalToAbsolute(
                Button->GetCachedGeometry().GetLocalSize() * 0.5);
            const auto Window = GEngine->GameViewport->GetWindow();
            Record(FString::Printf(TEXT("MAIN_MENU|World=%s|Mode=%s|Authority=1|Widget=%s|Button=%s")
                TEXT("|DelegateBound=%d|CenterScreen=%.3f,%.3f|WindowDPI=%.3f"),
                *Package, *GetPathNameSafe(World->GetAuthGameMode()), *Menu->GetPathName(), *Button->GetPathName(),
                int32(Button->OnClicked.IsBound()), Center.X, Center.Y,
                Window.IsValid() ? Window->GetDPIScaleFactor() : 0.0f));
            if (!ProbePackages()) return Finish(false, TEXT("ContentConfigurationMismatch"));
            Record(TEXT("PACKAGE_PROBE_COMPLETE|LoadabilityIsNotProviderActivation=1"));
            if (bOutputFailed) return false;
            Phase = 1;
            if (bDrive)
            {
                Record(TEXT("DRIVER|OriginalButtonDelegateInvoked=1|EntryMethod=AutomatedDelegate|OperatorInput=0"));
                Button->OnClicked.Broadcast();
            }
            return true;
        }
        if (Package == TEXT("/Game/_HorizonRPGDemoMinimal/Map/MainMenu")) return true;
        if (Package != TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Map/RPGDemo_Main"))
            return Finish(false, TEXT("UnexpectedGameplayWorld"));
        AGameStateBase* GameState = World->GetGameState();
        APlayerState* PlayerState = Player->PlayerState;
        auto* Inventory = GameState ? UHorizonInventorySlotBasedLibrary::GetInventoryManager(GameState) : nullptr;
        if (!IsValid(Inventory) || !Inventory->IsRegistered() || !GameState->HasAuthority() ||
            !IsValid(PlayerState) || !PlayerState->HasAuthority()) return true;
        if (Inventory->GetOwner() != GameState || Inventory->GetWorld() != World)
            return Finish(false, TEXT("NotOriginalWorldInventory"));
        Record(FString::Printf(TEXT("GAMEPLAY|World=%s|Mode=%s|PlayerState=%s|Inventory=%s|Authority=1|NewManager=0"),
            *Package, *GetPathNameSafe(World->GetAuthGameMode()), *PlayerState->GetPathName(), *Inventory->GetPathName()));
        if (bOutputFailed) return false;
        return RunBaseOperation(Inventory);
    }

private:
    bool ProbePackages()
    {
        bool bMatches = true;
        const TCHAR* Paths[] = {
            TEXT("/HorizonRPGDemoDLC01/HorizonRPGDemoDLC01.HorizonRPGDemoDLC01"),
            TEXT("/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01"),
            TEXT("/HorizonRPGDemoDLC01/BP_WeaponItem_Melee_DLC01_Weapon01.BP_WeaponItem_Melee_DLC01_Weapon01_C")
        };
        for (const TCHAR* Path : Paths)
        {
            const FString Package = FSoftObjectPath(Path).GetLongPackageName();
            const bool bExists = FPackageName::DoesPackageExist(Package);
            // An active load probe is distinct from the earlier existence observation.
            UObject* Loaded = FSoftObjectPath(Path).TryLoad();
            Record(FString::Printf(TEXT("PACKAGE|Path=%s|ExistsBeforeLoad=%d|TryLoad=%d"),
                Path, int32(bExists), int32(IsValid(Loaded))));
            bMatches &= Content == TEXT("Base") ? (!bExists && !Loaded) : (bExists && IsValid(Loaded));
        }
        FString URL;
        auto& Features = UGameFeaturesSubsystem::Get();
        const bool bKnown = Features.GetPluginURLByName(TEXT("HorizonRPGDemoDLC01"), URL);
        Record(FString::Printf(TEXT("PROVIDER|KnownURL=%d|State=%d|LoadabilityDoesNotAuthorize=1"),
            int32(bKnown), bKnown ? int32(Features.GetPluginState(URL)) : INDEX_NONE));
        return bMatches;
    }

    bool RunBaseOperation(UHorizonInventorySlotBasedManagerComponent* Inventory)
    {
        const int32 Anchor = Inventory->FindFirstFreeInventorySlotID();
        if (Anchor == INDEX_NONE) return Finish(false, TEXT("NoFreeOriginalWarehouseSlot"));
        TArray<FHorizonInventoryOperationResult> CommitEvents;
        const FDelegateHandle CommitHandle = Inventory->OnInventoryOperationCommittedEventNative.AddLambda(
            [&CommitEvents](const FHorizonInventoryOperationResult& Result) { CommitEvents.Add(Result); });
        ON_SCOPE_EXIT { Inventory->OnInventoryOperationCommittedEventNative.Remove(CommitHandle); };
        FHorizonInventoryOperationRequest Add;
        Add.OperationId = FGuid::NewGuid();
        Add.Operation = EHorizonInventoryOperationType::Add;
        Add.ItemDefinition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("HealingPotion01")));
        Add.Amount = 2;
        Add.AmountPolicy = EHorizonInventoryAmountPolicy::AllOrNothing;
        Add.TargetAnchorSlotID = Anchor;
        Add.bPreferExistingStacks = false;
        const auto Added = Inventory->SubmitInventoryOperation(Add);
        Record(FString::Printf(TEXT("BASE_ADD|OperationId=%s|Status=%d|Error=%d|Requested=2|Accepted=%d|Deltas=%d"),
            *Added.OperationId.ToString(), int32(Added.Status), int32(Added.Error), Added.AcceptedAmount, Added.ItemDeltas.Num()));
        if (bOutputFailed) return false;
        if (!Added.IsCommitted() || Added.AcceptedAmount != 2 || Added.ItemDeltas.Num() != 1 ||
            CommitEvents.Num() != 1 || CommitEvents[0].OperationId != Add.OperationId || !CommitEvents[0].IsCommitted())
            return Finish(false, TEXT("PublicBaseAddRejected"));
        UHorizonInventoryItemInstance* Item = Added.ItemDeltas[0].Item;
        if (!IsValid(Item) || Item->GetInventoryManager() != Inventory || Item->GetGameItemAmount() != 2 ||
            Item->GetOuter() != Inventory || Added.ItemDeltas[0].BeforeInventory ||
            Added.ItemDeltas[0].AfterInventory != Inventory || Added.ItemDeltas[0].BeforeAmount != 0 ||
            Added.ItemDeltas[0].AfterAmount != 2 || Added.ItemDeltas[0].ItemInstanceId != Item->GetInstanceId())
            return Finish(false, TEXT("PublicBaseAddStateMismatch"));
        const FGuid Id = Item->GetInstanceId();
        FHorizonInventoryOperationRequest Remove;
        Remove.OperationId = FGuid::NewGuid();
        Remove.Operation = EHorizonInventoryOperationType::Remove;
        Remove.SourceItem = Item;
        Remove.Amount = 1;
        const auto Removed = Inventory->SubmitInventoryOperation(Remove);
        const bool bMatches = Removed.IsCommitted() && Removed.AcceptedAmount == 1 &&
            Removed.ItemDeltas.Num() == 1 && Removed.ItemDeltas[0].BeforeAmount == 2 &&
            Removed.ItemDeltas[0].AfterAmount == 1 && Item->GetGameItemAmount() == 1 &&
            Item->GetInstanceId() == Id && Item->GetInventoryManager() == Inventory &&
            CommitEvents.Num() == 2 && CommitEvents[1].OperationId == Remove.OperationId && CommitEvents[1].IsCommitted();
        Record(FString::Printf(TEXT("BASE_REMOVE|OperationId=%s|Status=%d|Error=%d|Accepted=%d|InstanceId=%s")
            TEXT("|Before=2|After=%d|SameIdentityAndCustody=%d|OperationDriver=AutomatedPublicAPI|OperatorInput=0"),
            *Removed.OperationId.ToString(), int32(Removed.Status), int32(Removed.Error), Removed.AcceptedAmount,
            *Id.ToString(), Item->GetGameItemAmount(), int32(bMatches)));
        Record(FString::Printf(TEXT("COMMIT_EVENTS|Count=%d|ExpectedOperationIdsMatched=%d|ScopedObserver=1"),
            CommitEvents.Num(), int32(bMatches)));
        return Finish(bMatches, bMatches ? TEXT("NormalWorldPublicBaseOperations") : TEXT("PublicBaseRemoveMismatch"));
    }

    void Record(const FString& Value)
    {
        Rows.Add(Value);
        if (bOutputFailed) return;
        if (!FFileHelper::SaveStringArrayToFile(Rows, *Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        {
            bOutputFailed = true;
            bFinished = true;
            UE_LOG(LogTemp, Error, TEXT("DLC31|RESULT|Pass=0|Reason=DiagnosticWriteFailed|OperatorInput=0"));
            return;
        }
        UE_LOG(LogTemp, Display, TEXT("DLC31|%s"), *Value);
    }
    bool Finish(bool bPassed, const TCHAR* Reason)
    {
        if (bOutputFailed) return false;
        bFinished = true;
        Record(FString::Printf(TEXT("RESULT|Pass=%d|Reason=%s|EntryMethod=%s|OperatorInput=0|TickerRetired=1"),
            int32(bPassed), Reason, bDrive ? TEXT("AutomatedDelegate") : TEXT("ObserveOnly")));
        return false;
    }
    FString Content, Output;
    TArray<FString> Rows;
    double Started = 0;
    int32 Phase = 0;
    bool bDrive = false, bFinished = false, bOutputFailed = false;
};

static TUniquePtr<FNormalRun> NormalRun;
static bool Tick(float)
{
    if (!NormalRun)
    {
        FString Content, Output;
        if (!FParse::Value(FCommandLine::Get(), TEXT("HrrDlcConsumer="), Content)) return false;
        if ((Content != TEXT("Base") && Content != TEXT("Full")) ||
            !FParse::Value(FCommandLine::Get(), TEXT("HrrDlcOutput="), Output) ||
            FPaths::IsRelative(Output) || IFileManager::Get().FileExists(*Output) ||
            !IFileManager::Get().DirectoryExists(*FPaths::GetPath(Output)))
        { UE_LOG(LogTemp, Error, TEXT("DLC31|RESULT|Pass=0|Reason=InvalidDiagnosticOutputOrContent|OperatorInput=0")); return false; }
        NormalRun = MakeUnique<FNormalRun>(MoveTemp(Content), MoveTemp(Output));
    }
    if (NormalRun->Tick()) return true;
    NormalRun.Reset();
    return false;
}
static FTSTicker::FDelegateHandle Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
}
#endif
