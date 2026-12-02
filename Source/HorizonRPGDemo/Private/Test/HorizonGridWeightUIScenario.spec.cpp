#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Blueprint/DragDropOperation.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Component/HorizonInventoryGridBasedManagerComponent.h"
#include "Component/HorizonInventorySlotBasedManagerComponent.h"
#include "Components/ActorComponent.h"
#include "Components/BoxComponent.h"
#include "Components/Button.h"
#include "Components/Overlay.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/WidgetSwitcher.h"
#include "DataTable/HorizonGameItemTableRow.h"
#include "DataTable/HorizonInventoryWeightTableRowFragment.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HorizonEquipItemLibrary.h"
#include "HorizonEquipItemManagerComponent.h"
#include "HorizonGameItem.h"
#include "HorizonInventoryDragDropPayload.h"
#include "HorizonInventoryGridBasedLibrary.h"
#include "HorizonInventoryGridBasedItemInstance.h"
#include "HorizonInventoryItemInstance.h"
#include "HorizonInventoryOperation.h"
#include "HorizonInventorySlotBasedLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Layout/WidgetPath.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Rendering/SlateRenderer.h"
#include "UnrealClient.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"
#include "Widget/HorizonInventoryGridBasedPanelWidget.h"
#include "Widget/HorizonInventoryGridBasedPanelSlotWidget.h"
#include "Widget/Blueprint/HorizonListViewItemWidget.h"
#include "Widget/Components/HorizonTileView.h"
#include "Widgets/SWindow.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
const TCHAR* MainMenuClass = TEXT("/Game/_HorizonRPGDemoMinimal/UI/Widget/")
    TEXT("WBP_MainMenu.WBP_MainMenu_C");
const TCHAR* DemoHudClass = TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/UI/Widget/")
    TEXT("WBP_DemoHUD.WBP_DemoHUD_C");
const TCHAR* GameMenuClass = TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/UI/Widget/")
    TEXT("WBP_GameMenuHUD.WBP_GameMenuHUD_C");
const TCHAR* WarehouseMenuClass = TEXT("/Game/_HorizonRPGDemo/_Subsystem/Inventory/UI/Widget/")
    TEXT("WBP_InventoryMenu_Warehouse_SlotBasedToGridBased.WBP_InventoryMenu_Warehouse_SlotBasedToGridBased_C");

enum class EGridUIPhase : uint8
{
    MainMenu, Travel, OpenMenu, Navigate, Previous, ReturnToGrid, SeedRender,
    FirstPicture, Closed, Reopen, ReopenRender, SecondPicture, FinalClosed,
    EquipmentOpenMenu, EquipmentMenuEntry, EquipmentNavigate, EquipmentClick,
    EquipmentHoverSettle, EquipmentObserve, EquipmentPicture, EquipmentClosed,
    WarehouseOverlap, WarehousePickupObserve, WarehouseEntry, WarehouseSeedRender, WarehouseSeedPicture,
    WarehouseDragActivate, WarehouseDragTarget, WarehouseDragRelease,
    WarehouseRejectObserve, WarehouseRejectPicture, WarehouseReturnObserve, WarehouseReturnPicture, WarehouseClosed
};

struct FOriginalEquipmentInput
{
    TWeakObjectPtr<AHorizonGameItem> Actor;
    TWeakObjectPtr<UHorizonInventoryItemInstance> Item;
    FString ActorPath;
    FGuid Id;
    FGameplayTag UsageTypeTag;
    FHorizonGameItemDefinition Definition;
    int32 Amount = 0;
};

// Optional Warehouse coverage uses the existing overlap, Enter, and right-drag input routes.
class FGridWeightUIRun final : public IAutomationLatentCommand
{
public:
    explicit FGridWeightUIRun(FAutomationTestBase& InTest) : Test(InTest) {}
    ~FGridWeightUIRun() override { ReleaseOwnedObservations(); }

    bool Update() override
    {
        if (bFinished) return true;
        if (bFailurePicturePending) return AwaitFailurePicture();
        if (!bStarted && !Start()) return true;
        if (FPlatformTime::Seconds() > Deadline)
        {
            if (Phase == EGridUIPhase::WarehouseOverlap || Phase == EGridUIPhase::WarehousePickupObserve)
                RecordWarehouseOverlapContext(TEXT("Timeout"));
            if (Phase == EGridUIPhase::WarehousePickupObserve) RecordPendingWorldPickup(TEXT("Timeout"));
            if (Phase == EGridUIPhase::EquipmentObserve) RecordPendingUnequip(TEXT("Timeout"));
            if (Phase == EGridUIPhase::EquipmentHoverSettle || Phase == EGridUIPhase::EquipmentObserve)
                RecordEquipmentButtonState(TEXT("Timeout"), EquipmentInputEntry.Get(), EquipmentInputPoint);
            return bWarehouseRequested
                ? FailWithPicture(TEXT("Missing prerequisite or transition timeout: ") + Reason)
                : Fail(TEXT("Missing prerequisite or transition timeout: ") + Reason);
        }
        if (bMouseHeld)
        {
            if (GFrameCounter <= PressFrame) return false;
            ReleaseMouse();
            return false;
        }
        if (bEnterHeld)
        {
            if (GFrameCounter <= EnterFrame) return false;
            const bool bHandled = FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(EKeys::Enter, {}, 0, false, 13, 13));
            Records.Add(FString::Printf(TEXT("INPUT|Key=Enter|UpHandled=%d|Frame=%llu"), bHandled, GFrameCounter));
            bEnterHeld = false;
            return false;
        }
        if (!ObserveViewport()) return false;
        switch (Phase)
        {
        case EGridUIPhase::MainMenu:
            Reason = TEXT("Waiting for normal MainMenu with rendered WBP_MainMenu.Button_NewGame");
            if (MapName() != TEXT("MainMenu") || !Rendered()) return false;
            if (auto* MainMenuWidget = FindVisible(MainMenuType.Get()))
                return Click(FindButton(MainMenuWidget, TEXT("Button_NewGame")), EGridUIPhase::Travel);
            return false;
        case EGridUIPhase::Travel:
            Reason = TEXT("Waiting for NewGame input to reach RPGDemo_Main and WBP_DemoHUD");
            if (MapName() != TEXT("RPGDemo_Main") || !Rendered()) return false;
            if (auto* Hud = FindVisible(DemoHudType.Get()))
                return Click(FindButton(Hud, TEXT("Button_OpenGameMenu")), EGridUIPhase::OpenMenu);
            return false;
        case EGridUIPhase::OpenMenu:
            Reason = TEXT("Waiting for actual WBP_GameMenuHUD.WidgetSwitcher_InventoryPage");
            Menu = FindVisible(GameMenuType.Get());
            if (!Menu.IsValid()) return false;
            Switcher = Cast<UWidgetSwitcher>(Menu->GetWidgetFromName(TEXT("WidgetSwitcher_InventoryPage")));
            if (!Switcher.IsValid()) return Fail(Reason);
            NavigationCount = 0;
            MoveTo(EGridUIPhase::Navigate);
            return false;
        case EGridUIPhase::Navigate:
            Reason = TEXT("Waiting for existing Next input to show the normal Grid backpack page");
            if (bAwaitIndex && Switcher->GetActiveWidgetIndex() == IndexBeforeClick) return false;
            bAwaitIndex = false;
            Panel = FindGridPanel();
            if (Panel.IsValid() && InWindow(Panel.Get()) && Rendered())
            {
                if (bReopening) { MoveTo(EGridUIPhase::ReopenRender); return false; }
                IndexBeforeClick = Switcher->GetActiveWidgetIndex();
                return Click(ToggleButton(TEXT("WBP_Demo_MenuToggleButton_Prev")), EGridUIPhase::Previous);
            }
            if (++NavigationCount > Switcher->GetNumWidgets())
                return Fail(TEXT("Existing Next controls never exposed a bound Grid page"));
            IndexBeforeClick = Switcher->GetActiveWidgetIndex();
            bAwaitIndex = true;
            return Click(ToggleButton(TEXT("WBP_Demo_MenuToggleButton_Next")), EGridUIPhase::Navigate);
        case EGridUIPhase::Previous:
            Reason = TEXT("Waiting for actual Prev input to leave Grid");
            if (Switcher->GetActiveWidgetIndex() == IndexBeforeClick || !Rendered()) return false;
            return Click(ToggleButton(TEXT("WBP_Demo_MenuToggleButton_Next")), EGridUIPhase::ReturnToGrid);
        case EGridUIPhase::ReturnToGrid:
            Reason = TEXT("Waiting for actual Next input to return to the existing Grid");
            Panel = FindGridPanel();
            if (!Panel.IsValid() || !InWindow(Panel.Get()) || !Rendered()) return false;
            if (!PrepareFixture()) return true;
            MoveTo(EGridUIPhase::SeedRender);
            return false;
        case EGridUIPhase::SeedRender:
            Reason = TEXT("Waiting for natural Grid/footer refresh and renderer draws at 3 kg");
            if (!GridRendered(3000000)) return false;
            Record(TEXT("GridSeed3kg"));
            return Picture(TEXT("01-grid-3kg.png"), EGridUIPhase::FirstPicture);
        case EGridUIPhase::FirstPicture:
            if (!PictureSaved()) return false;
            OldPanel = Panel;
            return Click(FindButton(Menu.Get(), TEXT("Button_Close")), EGridUIPhase::Closed);
        case EGridUIPhase::Closed:
            Reason = TEXT("Waiting for normal menu removal and native Grid event unbinding");
            if (FindVisible(GameMenuType.Get()) || (OldPanel.IsValid() && InWindow(OldPanel.Get()))) return false;
            if (OldPanel.IsValid() && (Manager->OnInventoryContainerDirtyEventNative.IsBoundToObject(OldPanel.Get()) ||
                Manager->OnNetworkReplicatedEventNative.IsBoundToObject(OldPanel.Get()))) return false;
            if (!Add(TEXT("HealingPotion01"))) return true;
            if (Manager->QueryInventoryWeight().CurrentWeightUnits != 4000000)
                return Fail(TEXT("Closed-menu fixture Add did not reach the expected 4 kg"));
            Record(TEXT("ClosedAndUnbound"));
            MoveTo(EGridUIPhase::Reopen);
            return false;
        case EGridUIPhase::Reopen:
            Reason = TEXT("Waiting for normal DemoHUD reopen control");
            if (auto* Hud = FindVisible(DemoHudType.Get()))
            {
                bReopening = true;
                return Click(FindButton(Hud, TEXT("Button_OpenGameMenu")), EGridUIPhase::OpenMenu);
            }
            return false;
        case EGridUIPhase::ReopenRender:
            Reason = TEXT("Waiting for one reopened Grid panel with fresh 4 kg labels");
            if (!GridRendered(4000000)) return false;
            if (Manager->GetInventoryCountPolicy() != CountBefore)
                return Fail(TEXT("Fixture or reopen changed the existing count policy"));
            if (!Panel->GetOperationFeedbackText().IsEmpty() ||
                !Panel->TextBlock_OperationFeedback->GetText().IsEmpty())
                return Fail(TEXT("Reopened panel retained stale operation feedback"));
            Record(TEXT("GridReopened4kg"));
            return Picture(TEXT("02-grid-reopened-4kg.png"), EGridUIPhase::SecondPicture);
        case EGridUIPhase::SecondPicture:
            if (!PictureSaved()) return false;
            OldPanel = Panel;
            return Click(FindButton(Menu.Get(), TEXT("Button_Close")), EGridUIPhase::FinalClosed);
        case EGridUIPhase::FinalClosed:
            Reason = TEXT("Waiting for final normal close and native Grid unbinding");
            if (FindVisible(GameMenuType.Get()) || (OldPanel.IsValid() && InWindow(OldPanel.Get()))) return false;
            if (OldPanel.IsValid() && (Manager->OnInventoryContainerDirtyEventNative.IsBoundToObject(OldPanel.Get()) ||
                Manager->OnNetworkReplicatedEventNative.IsBoundToObject(OldPanel.Get())))
                return false;
            Record(TEXT("FinalClosed"));
            if (bWarehouseRequested)
            {
                if (!PrepareNormalUnequip()) return bFinished;
                MoveTo(EGridUIPhase::EquipmentOpenMenu);
                return false;
            }
            return Finish(true);
        case EGridUIPhase::EquipmentOpenMenu:
            Reason = TEXT("Waiting for the normal DemoHUD control to open original equipment's Slot Backpack");
            if (auto* Hud = FindVisible(DemoHudType.Get()))
                return Click(FindButton(Hud, TEXT("Button_OpenGameMenu")), EGridUIPhase::EquipmentMenuEntry);
            return false;
        case EGridUIPhase::EquipmentMenuEntry:
            Reason = TEXT("Waiting for the actual normal GameMenu inventory switcher for Slot input");
            Menu = FindVisible(GameMenuType.Get());
            if (!Menu.IsValid() || !Rendered()) return false;
            Switcher = Cast<UWidgetSwitcher>(Menu->GetWidgetFromName(TEXT("WidgetSwitcher_InventoryPage")));
            if (!Switcher.IsValid()) return FailWithPicture(Reason);
            NavigationCount = 0;
            bAwaitIndex = false;
            MoveTo(EGridUIPhase::EquipmentNavigate);
            return false;
        case EGridUIPhase::EquipmentNavigate:
            Reason = TEXT("Waiting for actual Next clicks to expose the existing Slot Backpack");
            if (!Rendered() || (bAwaitIndex && Switcher->GetActiveWidgetIndex() == IndexBeforeClick)) return false;
            bAwaitIndex = false;
            if (auto* Page = Cast<UUserWidget>(Switcher->GetActiveWidget()))
            {
                if (Page->GetClass()->GetFName() == FName(TEXT("WBP_InventoryMenu_SlotBased_Backpack_C")))
                {
                    if (!BindNormalSlotInput(Page)) return bFinished;
                    MoveTo(EGridUIPhase::EquipmentClick);
                    Deadline = FPlatformTime::Seconds() + 10.0;
                    return false;
                }
            }
            if (++NavigationCount > Switcher->GetNumWidgets())
                return FailWithPicture(TEXT("Actual Next controls never exposed the existing Slot Backpack"));
            IndexBeforeClick = Switcher->GetActiveWidgetIndex();
            bAwaitIndex = true;
            return Click(ToggleButton(TEXT("WBP_Demo_MenuToggleButton_Next")), EGridUIPhase::EquipmentNavigate);
        case EGridUIPhase::EquipmentClick:
            Reason = TEXT("Waiting for the original equipped item's displayed Slot entry and real left click");
            if (!Rendered()) return false;
            if (UnequipIndex == OriginalEquipment.Num())
                return Picture(TEXT("03-original-equipment-unequipped.png"), EGridUIPhase::EquipmentPicture);
            return ClickOriginalEquipment(false);
        case EGridUIPhase::EquipmentHoverSettle:
            Reason = TEXT("Waiting for natural deferred Slot hover/paint before remeasuring the original item's button");
            if (!Rendered() || GFrameCounter <= EquipmentHoverFrame + 1 ||
                (EquipmentTiles.IsValid() && EquipmentTiles->IsPendingRefresh())) return false;
            return ClickOriginalEquipment(true);
        case EGridUIPhase::EquipmentObserve:
            Reason = TEXT("Waiting for the actual Slot click's canonical Unequip receipts and natural equipment actor removal");
            if (!Rendered()) return false;
            if (!bUnequipObserveRecorded)
            {
                RecordPendingUnequip(TEXT("FirstStableWait"));
                bUnequipObserveRecorded = true;
            }
            if (!ObserveNormalUnequip()) return bFinished;
            ++UnequipIndex;
            MoveTo(EGridUIPhase::EquipmentClick);
            Deadline = FPlatformTime::Seconds() + 10.0;
            return false;
        case EGridUIPhase::EquipmentPicture:
            if (!PictureSaved()) return false;
            return Click(FindButton(Menu.Get(), TEXT("Button_Close")), EGridUIPhase::EquipmentClosed);
        case EGridUIPhase::EquipmentClosed:
            Reason = TEXT("Waiting for actual Slot menu removal before natural Warehouse interaction");
            if (FindVisible(GameMenuType.Get()) || (EquipmentTiles.IsValid() && InWindow(EquipmentTiles.Get())) || !Rendered())
                return false;
            if (!UnequipGridUnchanged()) return FailWithPicture(TEXT("Original equipment input changed the full 4 kg Grid projection"));
            ReleaseUnequipObservations();
            if (!PrepareWarehouseApproach()) return bFinished;
            MoveTo(EGridUIPhase::WarehouseOverlap);
            return false;
        case EGridUIPhase::WarehouseOverlap:
            Reason = TEXT("Waiting for natural overlap and the pawn interactor's selected Warehouse object");
            if (Rendered() && !bWarehouseWaitRecorded)
            {
                RecordWarehouseOverlapContext(TEXT("FirstStableWait"));
                RememberOriginalWarehousePickups();
                bWarehouseWaitRecorded = true;
            }
            if (!WarehouseTrigger.IsValid() || !WarehousePawn.IsValid() ||
                !WarehouseTrigger->IsOverlappingActor(WarehousePawn.Get()) || !Rendered()) return false;
            if (auto* Current = Cast<UActorComponent>(ReadObject(Interactor.Get(), TEXT("CurrentInteractObject"))))
            {
                if (Current->GetOwner() != WarehouseActor.Get())
                {
                    const auto* Owner = Current->GetOwner();
                    if (IsKnownPickupActor(Owner)) return BeginSelectedWorldPickup(Current);
                    return false;
                }
                Records.Add(TEXT("WAREHOUSE_INTERACT|CurrentObject=") + Current->GetPathName() +
                    TEXT("|Owner=") + Current->GetOwner()->GetPathName());
                PressEnter(EGridUIPhase::WarehouseEntry);
            }
            return false;
        case EGridUIPhase::WarehousePickupObserve:
            Reason = TEXT("Waiting for actual Enter pickup custody, actor removal, and natural selection advancement");
            if (!Rendered()) return false;
            if (!bPickupObserveRecorded)
            {
                RecordPendingWorldPickup(TEXT("FirstStableObserve"));
                bPickupObserveRecorded = true;
            }
            if (!Manager.IsValid() || Projection(Manager.Get()) != PickupGridBefore ||
                Manager->QueryInventoryWeight().CurrentWeightUnits != 4000000)
                return FailWithPicture(TEXT("Normal world pickup changed the full 4 kg Grid projection"));
            if (!PendingPickupItem.IsValid() || !PickupInventory.IsValid())
                return FailWithPicture(TEXT("The proven world pickup item or existing Slot inventory became unavailable"));
            {
                auto* Item = PendingPickupItem.Get();
                auto* Current = Cast<UActorComponent>(ReadObject(Interactor.Get(), TEXT("CurrentInteractObject")));
                const bool bActorRemoved = !PendingPickupActor.IsValid() || PendingPickupActor->IsActorBeingDestroyed();
                const bool bCustody = Item->GetInventoryManager() == PickupInventory.Get() &&
                    Item->GetOuter() == PickupInventory.Get() && PickupInventory->ContainItemInstance(Item) &&
                    Item->GetInstanceId() == PendingPickupId && Item->GetGameItemAmount() == PendingPickupAmount;
                const bool bAdvanced = IsValid(Current) && IsValid(Current->GetOwner()) &&
                    Current->GetPathName() != PendingPickupComponentPath && ReadRegisteredInteractObject(0) == Current;
                if (!bActorRemoved || !bCustody || !bAdvanced) return false;
                Records.Add(FString::Printf(TEXT("WORLD_PICKUP_OBSERVED|Count=%d|Actor=%s|ActorRemoved=%d|Item=%s")
                    TEXT("|ItemId=%s|Amount=%d|Inventory=%s|InventoryOwner=%s|Selection=%s|GridProjectionUnchanged=1|GridWeight=4000000"),
                    PickupInputCount, *PendingPickupActorPath, bActorRemoved, *Item->GetPathName(),
                    *Item->GetInstanceId().ToString(), Item->GetGameItemAmount(), *PickupInventory->GetPathName(),
                    *GetPathNameSafe(PickupInventory->GetOwner()), *Current->GetPathName()));
                PendingPickupItem.Reset();
                PendingPickupActor.Reset();
                RecordWarehouseOverlapContext(TEXT("AfterNormalPickup"));
                MoveTo(EGridUIPhase::WarehouseOverlap);
            }
            return false;
        case EGridUIPhase::WarehouseEntry:
            Reason = TEXT("Waiting for the existing Warehouse menu opened by actual Enter input");
            WarehouseMenu = FindVisible(WarehouseMenuType.Get());
            if (!WarehouseMenu.IsValid() || !Rendered()) return false;
            if (!BindWarehouseFixture()) return bFinished;
            MoveTo(EGridUIPhase::WarehouseSeedRender);
            return false;
        case EGridUIPhase::WarehouseSeedRender:
            Reason = TEXT("Waiting for the live Warehouse potion entry and the existing 4 kg Grid to render");
            WarehouseEntry = FindWarehouseEntry(WarehouseSourceSlot);
            if (!WarehouseEntry.IsValid() || !InWindow(WarehouseEntry.Get()) || !GridRendered(4000000)) return false;
            if (!EntryMatchesOwnedPotion(WarehouseEntry.Get())) return false;
            Records.Add(TEXT("WAREHOUSE_ENTRY|Object=") + WarehouseEntry->GetPathName() +
                TEXT("|ItemObject=") + WarehouseEntry->GetListItem()->GetPathName());
            return Picture(TEXT("03-warehouse-source-2-and-grid-4kg.png"), EGridUIPhase::WarehouseSeedPicture);
        case EGridUIPhase::WarehouseSeedPicture:
            if (!PictureSaved()) return false;
            return BeginWarehouseDrag();
        case EGridUIPhase::WarehouseDragActivate:
            Reason = TEXT("Waiting for the right-button drag to cross the measured Slate threshold");
            if (GFrameCounter <= DragFrame) return false;
            {
                FVector2D Threshold = DragStart + FVector2D(FSlateApplication::Get().GetDragTriggerDistance() + 12.0, 0);
                if (!TailMovePointerChecked(Threshold, {EKeys::RightMouseButton})) return bFinished;
            }
            MoveTo(EGridUIPhase::WarehouseDragTarget);
            return false;
        case EGridUIPhase::WarehouseDragTarget:
            Reason = bReturningToWarehouse
                ? TEXT("Waiting for a Grid Slate drag before moving onto the empty Warehouse row")
                : TEXT("Waiting for a Warehouse Slate drag before moving onto the empty Grid cell");
            if (GFrameCounter <= StageFrame) return false;
            if (!FSlateApplication::Get().IsDragDropping())
                return FailWithPicture(TEXT("Right-button threshold movement did not create a Slate drag; no right-up was sent"));
            if (!TailRequireActivePayload()) return bFinished;
            if (!MeasureExactHit(DragTarget.Get(), DragEnd))
                return FailWithPicture(TEXT("The intended drop target is absent or blocked in desktop hit testing"));
            if (!TailMovePointerChecked(DragEnd, {EKeys::RightMouseButton})) return bFinished;
            {
                const auto QuantizedTargetHit = FSlateApplication::Get().LocateWindowUnderMouse(DragEnd,
                    FSlateApplication::Get().GetInteractiveTopLevelWindows());
                if (!DragTarget.IsValid() || !QuantizedTargetHit.ContainsWidget(DragTarget->GetCachedWidget().Get()))
                    return FailWithPicture(TEXT("Integral native destination no longer hits the measured drop target"));
            }
            Records.Add(FString::Printf(TEXT("DRAG|Stage=%s|SlateDragDropping=%d|TargetSlot=%d|Frame=%llu"),
                bReturningToWarehouse ? TEXT("OverWarehouse") : TEXT("OverGrid"), FSlateApplication::Get().IsDragDropping(),
                bReturningToWarehouse ? WarehouseReturnSlot : WarehouseTargetSlot, GFrameCounter));
            MoveTo(EGridUIPhase::WarehouseDragRelease);
            return false;
        case EGridUIPhase::WarehouseDragRelease:
            if (GFrameCounter <= StageFrame) return false;
            if (!FSlateApplication::Get().IsDragDropping())
                return FailWithPicture(TEXT("Slate drag ended before right-up; no non-drag right-up was sent"));
            if (!TailRequireActivePayload() || !TailPointerStillAt(DragEnd)) return bFinished;
            {
                const bool bHandled = FSlateApplication::Get().ProcessMouseButtonUpEvent(
                    FPointerEvent(FSlateApplication::CursorPointerIndex,
                        DragEnd, DragEnd, {}, EKeys::RightMouseButton, 0, {}));
                bRightHeld = false;
                Records.Add(FString::Printf(TEXT("DRAG|Stage=Drop|UpHandled=%d|Frame=%llu"), bHandled, GFrameCounter));
                if (bReturningToWarehouse && !bHandled)
                    return FailWithPicture(TEXT("The authored Warehouse row did not handle the outgoing drop"));
            }
            MoveTo(bReturningToWarehouse ? EGridUIPhase::WarehouseReturnObserve : EGridUIPhase::WarehouseRejectObserve);
            return false;
        case EGridUIPhase::WarehouseRejectObserve:
            Reason = TEXT("Waiting for natural post-drop paint and unchanged overweight projections");
            if (!Rendered()) return false;
            if (!VerifyWarehouseRejection()) return bFinished;
            return Picture(TEXT("04-warehouse-overweight-rejected.png"), EGridUIPhase::WarehouseRejectPicture);
        case EGridUIPhase::WarehouseRejectPicture:
            if (!PictureSaved()) return false;
            bWarehouseRejectPassed = true;
            return BeginWarehouseReturnDrag();
        case EGridUIPhase::WarehouseReturnObserve:
            Reason = TEXT("Waiting for the authored Warehouse row to commit the outgoing Grid drag and refresh the footer");
            if (!Rendered()) return false;
            if (!VerifyWarehouseReturn()) return bFinished;
            return Picture(TEXT("05-warehouse-return-committed.png"), EGridUIPhase::WarehouseReturnPicture);
        case EGridUIPhase::WarehouseReturnPicture:
            if (!PictureSaved()) return false;
            OldPanel = Panel;
            return Click(FindButton(WarehouseMenu.Get(), TEXT("Button_Close")), EGridUIPhase::WarehouseClosed);
        case EGridUIPhase::WarehouseClosed:
            Reason = TEXT("Waiting for normal Warehouse close and Grid delegate teardown");
            if (FindVisible(WarehouseMenuType.Get()) || (OldPanel.IsValid() && InWindow(OldPanel.Get()))) return false;
            if (OldPanel.IsValid() && (Manager->OnInventoryContainerDirtyEventNative.IsBoundToObject(OldPanel.Get()) ||
                Manager->OnNetworkReplicatedEventNative.IsBoundToObject(OldPanel.Get()))) return false;
            Record(TEXT("WarehouseClosed"));
            return Finish(true);
        default:
            return Fail(TEXT("Invalid normal-entry scenario phase"));
        }
    }

private:
    bool Start()
    {
        bStarted = true;
        Deadline = FPlatformTime::Seconds() + 45.0;
        if (!FApp::CanEverRender() || !FSlateApplication::IsInitialized() || FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
            return !Fail(TEXT("A real rendered -game viewport is required; NullRHI cannot pass"));
        MainMenuType.Reset(LoadClass<UUserWidget>(nullptr, MainMenuClass));
        DemoHudType.Reset(LoadClass<UUserWidget>(nullptr, DemoHudClass));
        GameMenuType.Reset(LoadClass<UUserWidget>(nullptr, GameMenuClass));
        if (!MainMenuType.IsValid() || !DemoHudType.IsValid() || !GameMenuType.IsValid())
            return !Fail(TEXT("An exact normal menu WidgetBlueprint class is unavailable"));
        bWarehouseRequested = FParse::Param(FCommandLine::Get(), TEXT("HrrGridUIWarehouse"));
        if (bWarehouseRequested)
        {
            WarehouseMenuType.Reset(LoadClass<UUserWidget>(nullptr, WarehouseMenuClass));
            if (!WarehouseMenuType.IsValid()) return !Fail(TEXT("The exact existing Warehouse menu class is unavailable"));
        }
        FString Label;
        FParse::Value(FCommandLine::Get(), TEXT("HrrGridUIRun="), Label);
        if (Label.IsEmpty() || Label.Len() > 64 || Label.Contains(TEXT("/")) || Label.Contains(TEXT("\\")))
            return !Fail(TEXT("Supply a unique bounded -HrrGridUIRun=<label> for this viewport/DPI run"));
        for (const TCHAR Character : Label)
            if (!FChar::IsAlnum(Character) && Character != TEXT('-') && Character != TEXT('_'))
                return !Fail(TEXT("Run label permits only letters, digits, hyphens, and underscores"));
        Output = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Validation/HRR0026/Input"), Label);
        if (IFileManager::Get().DirectoryExists(*Output) || !IFileManager::Get().MakeDirectory(*Output, true))
            return !Fail(TEXT("Evidence directory exists or cannot be created; use a fresh run label"));
        MoveTo(EGridUIPhase::MainMenu);
        return true;
    }

    bool ObserveViewport()
    {
        auto* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
        auto* World = Client ? Client->GetWorld() : nullptr;
        auto* Player = World ? World->GetFirstPlayerController() : nullptr;
        if (!Client || !World || World->WorldType != EWorldType::Game || World->GetNetMode() != NM_Standalone ||
            !Player || !Player->IsLocalController() || !Player->GetLocalPlayer() || !Client->Viewport ||
            !Client->GetWindow().IsValid())
        { Reason = TEXT("Missing standalone game world, normal local player, or viewport window"); return false; }
        Controller = Player;
        Viewport = Client;
        Window = Client->GetWindow();
        if (!bDisplayMetricsRecorded)
        {
            RecordDisplayMetrics();
            bDisplayMetricsRecorded = true;
        }
        if (!RenderHandle.IsValid())
        {
            auto* Renderer = FSlateApplication::Get().GetRenderer();
            if (!Renderer) return false;
            RenderHandle = Renderer->OnSlateWindowRendered().AddLambda([this](SWindow& Drawn)
            {
                if (IsInGameThread() && !bFinished && Window.Pin().Get() == &Drawn &&
                    GFrameCounter > StageFrame && LastDrawFrame != GFrameCounter)
                { LastDrawFrame = GFrameCounter; ++StageDraws; }
            });
        }
        return true;
    }

    void RecordDisplayMetrics()
    {
        const auto& Metrics = FSlateApplication::Get().GetCachedDisplayMetricsByRef();
        const FSlateRect Client = Window.Pin()->GetClientRectInScreen();
        int32 RequestedX = INDEX_NONE, RequestedY = INDEX_NONE;
        FParse::Value(FCommandLine::Get(), TEXT("ResX="), RequestedX);
        FParse::Value(FCommandLine::Get(), TEXT("ResY="), RequestedY);
        Records.Add(FString::Printf(TEXT("DISPLAY_CONTEXT|RequestedResX=%d|RequestedResY=%d|ForceRes=%d")
            TEXT("|PrimarySize=%dx%d|VirtualRect=%d,%d,%d,%d|WindowClientRect=%.3f,%.3f,%.3f,%.3f"),
            RequestedX, RequestedY, FParse::Param(FCommandLine::Get(), TEXT("ForceRes")),
            Metrics.PrimaryDisplayWidth, Metrics.PrimaryDisplayHeight,
            Metrics.VirtualDisplayRect.Left, Metrics.VirtualDisplayRect.Top,
            Metrics.VirtualDisplayRect.Right, Metrics.VirtualDisplayRect.Bottom,
            Client.Left, Client.Top, Client.Right, Client.Bottom));
        constexpr int32 MaxRecordedDisplays = 8;
        for (int32 Index = 0; Index < FMath::Min(Metrics.MonitorInfo.Num(), MaxRecordedDisplays); ++Index)
        {
            const auto& Monitor = Metrics.MonitorInfo[Index];
            Records.Add(FString::Printf(TEXT("DISPLAY|Index=%d|Primary=%d|DisplayRect=%d,%d,%d,%d")
                TEXT("|WorkRect=%d,%d,%d,%d"), Index, Monitor.bIsPrimary,
                Monitor.DisplayRect.Left, Monitor.DisplayRect.Top, Monitor.DisplayRect.Right, Monitor.DisplayRect.Bottom,
                Monitor.WorkArea.Left, Monitor.WorkArea.Top, Monitor.WorkArea.Right, Monitor.WorkArea.Bottom));
        }
        Records.Add(FString::Printf(TEXT("DISPLAYS|Count=%d|Truncated=%d"), Metrics.MonitorInfo.Num(),
            FMath::Max(0, Metrics.MonitorInfo.Num() - MaxRecordedDisplays)));
    }

    FString MapName() const
    {
        return Viewport.IsValid() ? FPackageName::GetShortName(Viewport->GetWorld()->GetMapName()) : FString();
    }

    bool InWindow(UWidget* Widget) const
    {
        if (!Widget || !Widget->GetCachedWidget().IsValid() || !Window.IsValid()) return false;
        FWidgetPath Path;
        FSlateApplication::Get().GeneratePathToWidgetUnchecked(Widget->GetCachedWidget().ToSharedRef(), Path);
        return Path.IsValid() && Path.GetWindow() == Window.Pin();
    }

    UUserWidget* FindVisible(UClass* Class)
    {
        TArray<UUserWidget*> Found;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(Controller->GetWorld(), Found, Class, false);
        UUserWidget* Match = nullptr;
        for (auto* Widget : Found)
        {
            if (Widget->GetOwningLocalPlayer() != Controller->GetLocalPlayer() || !InWindow(Widget)) continue;
            if (Match) { Fail(TEXT("Duplicate visible normal menu widget")); return nullptr; }
            Match = Widget;
        }
        return Match;
    }

    static UButton* FindButton(UUserWidget* Widget, const TCHAR* Name)
    { return Widget ? Cast<UButton>(Widget->GetWidgetFromName(Name)) : nullptr; }

    UButton* ToggleButton(const TCHAR* Name) const
    {
        auto* Toggle = Menu.IsValid() ? Cast<UUserWidget>(Menu->GetWidgetFromName(Name)) : nullptr;
        return FindButton(Toggle, TEXT("Button_Main"));
    }

    UHorizonInventoryGridBasedPanelWidget* FindGridPanel() const
    {
        auto* Page = Switcher.IsValid() ? Cast<UUserWidget>(Switcher->GetActiveWidget()) : nullptr;
        if (!Page || Page->GetClass()->GetName() != TEXT("WBP_InventoryMenu_GridBased_Backpack_C")) return nullptr;
        auto* View = Cast<UUserWidget>(Page->GetWidgetFromName(TEXT("WBP_InventoryView_GridBased")));
        return View ? Cast<UHorizonInventoryGridBasedPanelWidget>(
            View->GetWidgetFromName(TEXT("WBP_InventoryPanel_GridBased"))) : nullptr;
    }

    bool Click(UButton* Button, EGridUIPhase Next)
    {
        if (!Button || !Button->GetIsEnabled() || !InWindow(Button))
            return FailWithPicture(TEXT("Exact normal input control is absent, disabled, or outside the viewport"));
        // Paint geometry is window-relative; Slate mouse routing requires the cached desktop geometry.
        const FGeometry Geometry = Button->GetCachedWidget()->GetTickSpaceGeometry();
        if (Geometry.GetLocalSize().GetMin() <= 0)
            return FailWithPicture(TEXT("Input control has no desktop geometry from a natural paint"));
        auto& Slate = FSlateApplication::Get();
        const FVector2D Point = Geometry.LocalToAbsolute(Geometry.GetLocalSize() * 0.5);
        const FWidgetPath Hit = Slate.LocateWindowUnderMouse(Point, Slate.GetInteractiveTopLevelWindows());
        RecordInputGeometry(Button, Point, Hit);
        bool bExactHit = false;
        for (int32 Index = 0; Index < Hit.Widgets.Num(); ++Index)
            bExactHit |= Hit.Widgets[Index].Widget == Button->GetCachedWidget();
        if (!bExactHit)
            return FailWithPicture(TEXT("Measured desktop control center is blocked by another Slate hit target"));
        const FVector2D Previous = Slate.GetCursorPos();
        if (!RecordNativeCursorContext(TEXT("BeforeButtonMove"), Point, Previous))
            return FailWithPicture(TEXT("Actual UE child has no verified input desktop before normal button input"));
        Slate.SetCursorPos(Point);
        const FVector2D Current = Slate.GetCursorPos();
        if (!RecordNativeCursorContext(TEXT("AfterButtonMove"), Point, Current))
            return FailWithPicture(TEXT("Actual UE child lost verified input desktop during normal button movement"));
#if PLATFORM_WINDOWS
        POINT NativeAfter{};
        if (!::GetCursorPos(&NativeAfter) ||
            FVector2D::Distance(FVector2D(NativeAfter.x, NativeAfter.y), Point) > 1.0)
            return FailWithPicture(TEXT("Actual native cursor did not reach the measured normal button"));
#endif
        if (FVector2D::Distance(Current, Point) > 1.0)
            return FailWithPicture(TEXT("Actual Slate cursor did not reach the measured normal button"));
        Slate.ProcessMouseMoveEvent(FPointerEvent(0, Point, Previous, {}, EKeys::Invalid, 0, {}), false);
        MousePoint = Point;
        bMouseHeld = true;
        PressFrame = GFrameCounter;
        const bool bHandled = Slate.ProcessMouseButtonDownEvent(Window.Pin()->GetNativeWindow(),
            FPointerEvent(0, Point, Point, {EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0, {}));
        Records.Add(FString::Printf(TEXT("INPUT|Button=%s|X=%.3f|Y=%.3f|DownHandled=%d|Frame=%llu"),
            *Button->GetName(), Point.X, Point.Y, bHandled, GFrameCounter));
        if (!bHandled) return FailWithPicture(TEXT("Measured button-down input was not handled"));
        MoveTo(Next);
        return false;
    }

    void RecordInputGeometry(UWidget* Target, const FVector2D& Point, const FWidgetPath& Hit)
    {
        const auto GameWindow = Window.Pin();
        const auto Widget = Target->GetCachedWidget();
        const FGeometry& Paint = Widget->GetPaintSpaceGeometry();
        const FGeometry& Desktop = Widget->GetTickSpaceGeometry();
        const FVector2D PaintOrigin = Paint.LocalToAbsolute(FVector2D::ZeroVector);
        const FVector2D DesktopOrigin = Desktop.LocalToAbsolute(FVector2D::ZeroVector);
        const FVector2D WindowOrigin = GameWindow->GetPositionInScreen();
        const FVector2D WindowSize = GameWindow->GetSizeInScreen();
        const FSlateRect ClientRect = GameWindow->GetClientRectInScreen();
        Records.Add(FString::Printf(TEXT("HIT|Button=%s|TargetType=%s|Point=%.3f,%.3f")
            TEXT("|WindowOrigin=%.3f,%.3f|WindowSize=%.3f,%.3f|ClientRect=%.3f,%.3f,%.3f,%.3f")
            TEXT("|WindowDPI=%.6f|PaintOrigin=%.3f,%.3f|DesktopOrigin=%.3f,%.3f")
            TEXT("|LocalSize=%.3f,%.3f|PathCount=%d|SameWindow=%d"),
            *Target->GetName(), *Widget->GetTypeAsString(), Point.X, Point.Y,
            WindowOrigin.X, WindowOrigin.Y, WindowSize.X, WindowSize.Y,
            ClientRect.Left, ClientRect.Top, ClientRect.Right, ClientRect.Bottom,
            GameWindow->GetDPIScaleFactor(), PaintOrigin.X, PaintOrigin.Y, DesktopOrigin.X, DesktopOrigin.Y,
            Desktop.GetLocalSize().X, Desktop.GetLocalSize().Y, Hit.Widgets.Num(),
            Hit.IsValid() && Hit.GetWindow() == GameWindow));
        constexpr int32 MaxRecordedWidgets = 32;
        for (int32 Index = 0; Index < FMath::Min(Hit.Widgets.Num(), MaxRecordedWidgets); ++Index)
        {
            const auto& Entry = Hit.Widgets[Index];
            const FVector2D Origin = Entry.Geometry.LocalToAbsolute(FVector2D::ZeroVector);
            const FVector2D Size = Entry.Geometry.GetLocalSize();
            Records.Add(FString::Printf(TEXT("HIT_WIDGET|Index=%d|Type=%s|Target=%d")
                TEXT("|Origin=%.3f,%.3f|LocalSize=%.3f,%.3f|Visibility=%s|Enabled=%d"),
                Index, *Entry.Widget->GetTypeAsString(), Entry.Widget == Widget,
                Origin.X, Origin.Y, Size.X, Size.Y,
                *Entry.Widget->GetVisibility().ToString(), Entry.Widget->IsEnabled()));
        }
        if (Hit.Widgets.Num() > MaxRecordedWidgets)
            Records.Add(FString::Printf(TEXT("HIT_WIDGET|Truncated=%d"), Hit.Widgets.Num() - MaxRecordedWidgets));
    }

    bool FailWithPicture(const FString& Message)
    {
        Reason = Message;
        Test.AddError(Message);
        ReleaseMouse();
        if (Output.IsEmpty() || !Window.IsValid() || !FApp::CanEverRender() ||
            FScreenshotRequest::IsScreenshotRequested() || UGameViewportClient::OnScreenshotCaptured().IsBound())
        {
            Records.Add(TEXT("FAILURE_PNG|Unavailable=Missing rendered output or a foreign screenshot request/delegate"));
            return Finish(false);
        }
        PicturePath = FPaths::Combine(Output, TEXT("00-input-failure.png"));
        FScreenshotRequest::RequestScreenshot(PicturePath, true, false);
        bFailurePicturePending = true;
        FailurePictureDeadline = FPlatformTime::Seconds() + 10.0;
        StageFrame = GFrameCounter;
        StageDraws = 0;
        return false;
    }

    bool AwaitFailurePicture()
    {
        if (FPlatformTime::Seconds() > FailurePictureDeadline)
        {
            Records.Add(TEXT("FAILURE_PNG|Unavailable=Natural screenshot capture timed out after 10 seconds"));
            return Finish(false);
        }
        if (!PictureSaved()) return bFinished;
        Records.Add(FString::Printf(TEXT("FAILURE_PNG|NaturalDraws=%d|Frame=%llu"), StageDraws, GFrameCounter));
        return Finish(false);
    }

    static UObject* ReadObject(const UObject* Object, const TCHAR* Name)
    {
        const auto* Property = Object ? FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name) : nullptr;
        return Property ? Property->GetObjectPropertyValue_InContainer(Object) : nullptr;
    }

    static bool ReadSlot(const UObject* Object, int32& OutSlot)
    {
        const auto* Property = Object ? FindFProperty<FIntProperty>(Object->GetClass(), TEXT("InventorySlotID")) : nullptr;
        if (!Property) return false;
        OutSlot = Property->GetPropertyValue_InContainer(Object);
        return true;
    }

    static bool IsKnownPickupActor(const AActor* Actor)
    {
        return Actor && (Actor->GetClass()->GetFName() == FName(TEXT("BP_EquipItem_Misc_SmallBackpack_C")) ||
            Actor->GetClass()->GetFName() == FName(TEXT("BP_WeaponItem_Melee_BlackKnight_C")));
    }

    bool UnequipGridUnchanged() const
    {
        return Manager.IsValid() && Projection(Manager.Get()) == UnequipGridBefore &&
            Manager->QueryInventoryWeight().CurrentWeightUnits == 4000000 && UnequipGridReceipts.IsEmpty();
    }

    static bool HasPublicExactSlotPlacement(UHorizonInventorySlotBasedManagerComponent* Inventory,
        UHorizonInventoryItemInstance* Item)
    {
        if (!IsValid(Inventory) || !IsValid(Item) || !Item->GetInstanceId().IsValid() ||
            Item->GetOuter() != Inventory || Item->GetInventoryManager() != Inventory) return false;
        const auto Placement = Inventory->GetInventoryItemPlacement(Item);
        const auto& Slots = Inventory->GetInventoryItemSlotDatas();
        if (!Placement.IsPlaced() || Placement.ItemInstance != Item || Placement.OccupiedSlotIDs.Num() != 1 ||
            Item->GetOccupiedInventorySlotIDs() != Placement.OccupiedSlotIDs) return false;
        const int32 SlotID = Placement.OccupiedSlotIDs[0];
        if (!Slots.IsValidIndex(SlotID) || Slots[SlotID].SlotID != SlotID || Slots[SlotID].ItemInstance != Item ||
            Inventory->GetItemInstanceBySlotID(SlotID) != Item || Inventory->GetInventorySlotID(Item) != SlotID) return false;
        int32 ActualSlotCount = 0;
        for (const auto& Slot : Slots)
        {
            if (Slot.ItemInstance == Item) ++ActualSlotCount;
            else if (IsValid(Slot.ItemInstance) && Slot.ItemInstance->GetInstanceId() == Item->GetInstanceId()) return false;
        }
        return ActualSlotCount == 1;
    }

    bool PrepareNormalUnequip()
    {
        EquipmentInventory = UHorizonInventorySlotBasedLibrary::GetInventoryManager(Controller->PlayerState);
        EquipmentManager = UHorizonEquipItemLibrary::GetEquipItemManager(Controller->PlayerState);
        APawn* Pawn = Controller->GetPawn();
        if (!Pawn || !EquipmentInventory.IsValid() || !EquipmentManager.IsValid() ||
            EquipmentInventory->GetOwner() != Controller->PlayerState || EquipmentManager->GetOwner() != Controller->PlayerState ||
            UGameplayStatics::GetPlayerState(Controller->GetWorld(), 0) != Controller->PlayerState ||
            !Manager.IsValid() || Manager->QueryInventoryWeight().CurrentWeightUnits != 4000000)
        {
            FailWithPicture(TEXT("Original equipment input requires the existing PlayerState[0] Slot/equipment managers and 4 kg Grid"));
            return false;
        }
        TArray<AHorizonGameItem*> Actors;
        EquipmentManager->GetEquipItemActors(Actors);
        if (Actors.Num() > 16)
        {
            FailWithPicture(TEXT("Original equipment discovery exceeded the bounded 16-actor admission"));
            return false;
        }
        // Unequip the Blade before the capacity-bearing Backpack, using each original inventory item.
        const FName Classes[] = {FName(TEXT("BP_WeaponItem_Melee_BlackKnight_C")),
            FName(TEXT("BP_EquipItem_Misc_SmallBackpack_C"))};
        for (const FName& Class : Classes)
        {
            AHorizonGameItem* Match = nullptr;
            for (auto* Actor : Actors)
            {
                if (!IsValid(Actor) || Actor->GetClass()->GetFName() != Class) continue;
                if (Match)
                {
                    FailWithPicture(TEXT("Original equipment input found duplicate exact-class visuals"));
                    return false;
                }
                Match = Actor;
            }
            auto* Item = Match ? Cast<UHorizonInventoryItemInstance>(Match->GetGameItemInstance()) : nullptr;
            const auto* Row = Item ? Item->GetGameItemDefinition().GetGameItemTableRow() : nullptr;
            TArray<FHorizonEquipItemHandle*> RelatedHandles;
            if (Row) EquipmentManager->GetEquipItemHandlesByTag(Row->UsageTypeTag, RelatedHandles);
            if (Match) RecordRegisteredActorContext(TEXT("BeforeNormalUnequip"), OriginalEquipment.Num(), Match);
            if (!Match || Match->GetOwner() != Pawn || Match->GetAttachParentActor() != Pawn || !Item ||
                Match->GetCanonicalOwnedGameItemInstance() || Item->GetOuter() != EquipmentInventory.Get() ||
                Item->GetInventoryManager() != EquipmentInventory.Get() || !Item->GetInstanceId().IsValid() ||
                Item->GetGameItemAmount() <= 0 || EquipmentInventory->GetInventorySlotID(Item) == INDEX_NONE ||
                !EquipmentInventory->ContainItemInstance(Item) || !HasPublicExactSlotPlacement(EquipmentInventory.Get(), Item) ||
                !EquipmentManager->HasEquipItem(Item) || !Row || !Row->UsageTypeTag.IsValid() ||
                RelatedHandles.Num() != 1 || RelatedHandles[0]->GameItemInstance != Item)
            {
                FailWithPicture(TEXT("Original equipment visual failed exact attachment, Slot custody, or equipped-instance proof; no item click was sent"));
                return false;
            }
            auto& Original = OriginalEquipment.AddDefaulted_GetRef();
            Original.Actor = Match;
            Original.Item = Item;
            Original.ActorPath = Match->GetPathName();
            Original.Id = Item->GetInstanceId();
            Original.UsageTypeTag = Row->UsageTypeTag;
            Original.Definition = Item->GetGameItemDefinition();
            Original.Amount = Item->GetGameItemAmount();
        }
        if (OriginalEquipment[0].Id == OriginalEquipment[1].Id)
        {
            FailWithPicture(TEXT("Original equipment instances do not have distinct stable identities"));
            return false;
        }
        UnequipGridBefore = Projection(Manager.Get());
        UnequipEquipmentHandle = EquipmentManager->OnEquipmentOperationCommittedEventNative.AddLambda(
            [this](const FHorizonEquipmentOperationResult& Result) { UnequipEquipmentReceipts.Add(Result); });
        UnequipSlotHandle = EquipmentInventory->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult& Result) { UnequipSlotReceipts.Add(Result); });
        UnequipGridHandle = Manager->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult& Result) { UnequipGridReceipts.Add(Result); });
        Records.Add(TEXT("UNEQUIP_INPUT_ROUTE|Inventory=") + EquipmentInventory->GetPathName() + TEXT("|Equipment=") +
            EquipmentManager->GetPathName() + TEXT("|Originals=2|Order=Blade,Backpack|NormalSlotEntryLeftClick=1") +
            TEXT("|AuditSHA256=9FC0C976AEE03ECDF6069FE59E4ABFB3D09ED8F1813643365DB64C80BA0FF478|DirectUnequipCalls=0"));
        return true;
    }

    bool BindNormalSlotInput(UUserWidget* Page)
    {
        auto* View = Cast<UUserWidget>(Page->GetWidgetFromName(TEXT("WBP_InventoryView_SlotBased")));
        auto* SlotPanel = View ? Cast<UUserWidget>(View->GetWidgetFromName(TEXT("WBP_InventoryPanel_SlotBased"))) : nullptr;
        EquipmentTiles = SlotPanel ? Cast<UHorizonTileView>(SlotPanel->GetWidgetFromName(TEXT("TileView_SlotBased"))) : nullptr;
        if (!View || ReadObject(View, TEXT("CachedInventoryManager")) != EquipmentInventory.Get() ||
            !EquipmentTiles.IsValid() || !InWindow(EquipmentTiles.Get()))
        {
            FailWithPicture(TEXT("The actual Slot Backpack did not bind its existing PlayerState Slot manager and TileView"));
            return false;
        }
        Records.Add(TEXT("UNEQUIP_SLOT_BIND|Page=") + Page->GetPathName() + TEXT("|View=") + View->GetPathName() +
            TEXT("|TileView=") + EquipmentTiles->GetPathName() + TEXT("|Inventory=") + EquipmentInventory->GetPathName() +
            TEXT("|NewUI=0|NewManager=0"));
        EquipmentPressedHandle = EquipmentTiles->OnItemPressedEventNative.AddLambda(
            [this](UObject* ListObject) { RecordEquipmentInputEvent(TEXT("Pressed"), ListObject, EquipmentPressedCount); });
        EquipmentReleasedHandle = EquipmentTiles->OnItemReleasedEventNative.AddLambda(
            [this](UObject* ListObject) { RecordEquipmentInputEvent(TEXT("Released"), ListObject, EquipmentReleasedCount); });
        EquipmentClickedHandle = EquipmentTiles->OnItemClickedEventNative.AddLambda(
            [this](UObject* ListObject) { RecordEquipmentInputEvent(TEXT("Clicked"), ListObject, EquipmentClickedCount); });
        return true;
    }

    void RecordEquipmentInputEvent(const TCHAR* Event, UObject* ListObject, int32& Count)
    {
        if (!OriginalEquipment.IsValidIndex(UnequipIndex) ||
            ReadObject(ListObject, TEXT("ItemInstance")) != OriginalEquipment[UnequipIndex].Item.Get() ||
            ReadObject(ListObject, TEXT("CachedInventoryManager")) != EquipmentInventory.Get()) return;
        ++Count;
        if (Count <= 8)
            Records.Add(FString::Printf(TEXT("EQUIPMENT_BUTTON_EVENT|Event=%s|Count=%d|Index=%d|ItemId=%s")
                TEXT("|ListObject=%s|MatchesMeasuredListObject=%d|Frame=%llu"), Event, Count, UnequipIndex,
                *OriginalEquipment[UnequipIndex].Id.ToString(), *GetPathNameSafe(ListObject),
                ListObject == EquipmentInputListObject.Get(), GFrameCounter));
    }

    bool RecordNativeCursorContext(const TCHAR* Stage, const FVector2D& Point, const FVector2D& SlateCursor)
    {
#if PLATFORM_WINDOWS
        // Read in this UE process; an external desktop precheck cannot prove this thread's access.
        const uint32 ProcessId = uint32(::GetCurrentProcessId());
        const uint32 ThreadId = uint32(::GetCurrentThreadId());
        const bool bReadDesktopDetails = FCString::Strcmp(Stage, TEXT("BeforeHover")) == 0 ||
            FCString::Strcmp(Stage, TEXT("BeforeButtonMove")) == 0 ||
            FCString::Strcmp(Stage, TEXT("AfterButtonMove")) == 0 ||
            FCString::Strcmp(Stage, TEXT("AfterHoverMove")) == 0 ||
            FCString::Strcmp(Stage, TEXT("BeforeRehover")) == 0 ||
            FCString::Strcmp(Stage, TEXT("AfterRehover")) == 0;
        const HDESK ThreadDesktop = bReadDesktopDetails ? ::GetThreadDesktop(ThreadId) : nullptr;
        const uint32 ThreadDesktopError = bReadDesktopDetails && !ThreadDesktop ? uint32(::GetLastError()) : 0;
        const auto ReadDesktopInput = [](HDESK Desktop, BOOL& IsInput, uint32& Error)
        {
            IsInput = 0;
            Error = 0;
            if (!Desktop) return false;
            DWORD BytesNeeded = 0;
            const bool bOk = ::GetUserObjectInformationW(Desktop, UOI_IO, &IsInput,
                sizeof(IsInput), &BytesNeeded) != 0;
            Error = bOk ? 0 : uint32(::GetLastError());
            return bOk;
        };
        BOOL ThreadInputBefore = 0;
        uint32 ThreadInputBeforeError = 0;
        const bool bThreadInputBeforeOk = ReadDesktopInput(ThreadDesktop, ThreadInputBefore, ThreadInputBeforeError);
        POINT NativePoint{};
        const bool bCursorQueryOk = ::GetCursorPos(&NativePoint) != 0;
        const uint32 CursorQueryError = bCursorQueryOk ? 0 : uint32(::GetLastError());
        BOOL ThreadInputAfter = 0;
        uint32 ThreadInputAfterError = 0;
        const bool bThreadInputAfterOk = ReadDesktopInput(ThreadDesktop, ThreadInputAfter, ThreadInputAfterError);
        const auto ReadObjectName = [](HANDLE Object, FString& Name, uint32& Error)
        {
            Name = TEXT("Unavailable");
            Error = 0;
            if (!Object) return false;
            WCHAR Buffer[128]{};
            DWORD BytesNeeded = 0;
            const bool bOk = ::GetUserObjectInformationW(Object, UOI_NAME, Buffer,
                sizeof(Buffer), &BytesNeeded) != 0;
            Error = bOk ? 0 : uint32(::GetLastError());
            if (bOk) Name = Buffer;
            return bOk;
        };
        FString ThreadDesktopName;
        uint32 ThreadNameError = 0;
        const bool bThreadNameOk = ReadObjectName(ThreadDesktop, ThreadDesktopName, ThreadNameError);
        const HWINSTA WindowStation = bReadDesktopDetails ? ::GetProcessWindowStation() : nullptr;
        const uint32 WindowStationError = bReadDesktopDetails && !WindowStation ? uint32(::GetLastError()) : 0;
        FString WindowStationName;
        uint32 StationNameError = 0;
        const bool bStationNameOk = ReadObjectName(WindowStation, WindowStationName, StationNameError);
        USEROBJECTFLAGS StationFlags{};
        DWORD FlagBytesNeeded = 0;
        const bool bStationFlagsOk = WindowStation && ::GetUserObjectInformationW(WindowStation, UOI_FLAGS,
            &StationFlags, sizeof(StationFlags), &FlagBytesNeeded) != 0;
        const uint32 StationFlagsError = WindowStation && !bStationFlagsOk ? uint32(::GetLastError()) : 0;
        DWORD SessionId = 0;
        const bool bSessionQueryOk = ::ProcessIdToSessionId(ProcessId, &SessionId) != 0;
        const uint32 SessionQueryError = bSessionQueryOk ? 0 : uint32(::GetLastError());
        const HDESK InputDesktop = ::OpenInputDesktop(0, false, DESKTOP_READOBJECTS);
        const uint32 InputDesktopError = InputDesktop ? 0 : uint32(::GetLastError());
        FString InputDesktopName;
        uint32 InputNameError = 0;
        const bool bInputNameOk = ReadObjectName(bReadDesktopDetails ? InputDesktop : nullptr,
            InputDesktopName, InputNameError);
        BOOL InputIsInput = 0;
        uint32 InputIsInputError = 0;
        const bool bInputIsInputOk = ReadDesktopInput(bReadDesktopDetails ? InputDesktop : nullptr,
            InputIsInput, InputIsInputError);
        // GetThreadDesktop/GetProcessWindowStation return borrowed handles. Close only OpenInputDesktop's handle.
        const bool bDesktopCloseOk = InputDesktop && ::CloseDesktop(InputDesktop) != 0;
        const uint32 DesktopCloseError = InputDesktop && !bDesktopCloseOk ? uint32(::GetLastError()) : 0;
        const FString NativeCoordinates = bCursorQueryOk
            ? FString::Printf(TEXT("%ld,%ld"), NativePoint.x, NativePoint.y) : TEXT("Unavailable");
        Records.Add(FString::Printf(TEXT("NATIVE_CURSOR_CONTEXT|Stage=%s|PlatformWindows=1|ProcessId=%u|ThreadId=%u")
            TEXT("|SessionQueryOk=%d|SessionQueryError=%u|SessionId=%u|CursorQueryOk=%d|CursorQueryError=%u")
            TEXT("|NativeCursor=%s|InputDesktopOpened=%d|InputDesktopError=%u|DesktopCloseAttempted=%d")
            TEXT("|DesktopCloseOk=%d|DesktopCloseError=%u|Point=%.3f,%.3f|SlateCursor=%.3f,%.3f|Frame=%llu"),
            Stage, ProcessId, ThreadId, bSessionQueryOk, SessionQueryError, uint32(SessionId),
            bCursorQueryOk, CursorQueryError, *NativeCoordinates, InputDesktop != nullptr, InputDesktopError,
            InputDesktop != nullptr, bDesktopCloseOk, DesktopCloseError, Point.X, Point.Y,
            SlateCursor.X, SlateCursor.Y, GFrameCounter));
        if (!bReadDesktopDetails) return bCursorQueryOk && InputDesktop && bDesktopCloseOk;
        Records.Add(FString::Printf(TEXT("NATIVE_DESKTOP_CONTEXT|Stage=%s|ThreadDesktopOk=%d|ThreadDesktopError=%u")
            TEXT("|ThreadNameOk=%d|ThreadNameError=%u|ThreadName=%s|ThreadIOAttempted=%d")
            TEXT("|ThreadIOBeforeOk=%d|ThreadIOBeforeError=%u|ThreadIOBefore=%d")
            TEXT("|ThreadIOAfterOk=%d|ThreadIOAfterError=%u|ThreadIOAfter=%d")
            TEXT("|InputNameAttempted=%d|InputNameOk=%d|InputNameError=%u|InputName=%s")
            TEXT("|InputIOAttempted=%d|InputIOOk=%d|InputIOError=%u|InputIO=%d|Frame=%llu"),
            Stage, ThreadDesktop != nullptr, ThreadDesktopError, bThreadNameOk, ThreadNameError, *ThreadDesktopName,
            ThreadDesktop != nullptr, bThreadInputBeforeOk, ThreadInputBeforeError, ThreadInputBefore != 0,
            bThreadInputAfterOk, ThreadInputAfterError, ThreadInputAfter != 0, InputDesktop != nullptr,
            bInputNameOk, InputNameError, *InputDesktopName, InputDesktop != nullptr, bInputIsInputOk,
            InputIsInputError, InputIsInput != 0, GFrameCounter));
        Records.Add(FString::Printf(TEXT("NATIVE_STATION_CONTEXT|Stage=%s|StationOk=%d|StationError=%u")
            TEXT("|StationNameAttempted=%d|StationNameOk=%d|StationNameError=%u|StationName=%s")
            TEXT("|StationFlagsAttempted=%d|StationFlagsOk=%d|StationFlagsError=%u|Visible=%d|Frame=%llu"),
            Stage, WindowStation != nullptr, WindowStationError, WindowStation != nullptr,
            bStationNameOk, StationNameError, *WindowStationName, WindowStation != nullptr,
            bStationFlagsOk, StationFlagsError, bStationFlagsOk && (StationFlags.dwFlags & WSF_VISIBLE) != 0,
            GFrameCounter));
        return bCursorQueryOk && InputDesktop && bDesktopCloseOk &&
            bThreadInputBeforeOk && ThreadInputBefore && bThreadInputAfterOk && ThreadInputAfter &&
            bInputIsInputOk && InputIsInput;
#else
        Records.Add(FString::Printf(TEXT("NATIVE_CURSOR_CONTEXT|Stage=%s|PlatformWindows=0|Frame=%llu"),
            Stage, GFrameCounter));
        return true;
#endif
    }
    void RecordEquipmentButtonState(const TCHAR* Stage, UHorizonListViewItemWidget* Entry, const FVector2D& Point)
    {
        UButton* Button = Entry ? Entry->Button_ClickArea : nullptr;
        const auto Cached = Button ? Button->GetCachedWidget() : TSharedPtr<SWidget>();
        auto& Slate = FSlateApplication::Get();
        const FVector2D Cursor = Slate.GetCursorPos();
        RecordNativeCursorContext(Stage, Point, Cursor);
        const FWidgetPath Hit = Slate.LocateWindowUnderMouse(Point, Slate.GetInteractiveTopLevelWindows());
        bool bExactHit = false;
        for (int32 Index = 0; Index < Hit.Widgets.Num(); ++Index)
            bExactHit |= Cached.IsValid() && Hit.Widgets[Index].Widget == Cached;
        Records.Add(FString::Printf(TEXT("EQUIPMENT_BUTTON_STATE|Stage=%s|Index=%d|Entry=%s|ListObject=%s|Button=%s")
            TEXT("|MatchesHoverEntry=%d|MatchesHoverListObject=%d|MatchesHoverButton=%d|ClickMethod=%d")
            TEXT("|Pressed=%d|Captured=%d|Hovered=%d|PendingRefresh=%d|ExactHit=%d|SameWindow=%d")
            TEXT("|Point=%.3f,%.3f|Cursor=%.3f,%.3f|CursorDistance=%.3f|PointerIndex=%u")
            TEXT("|NativePressed=%d|NativeReleased=%d|NativeClicked=%d|Frame=%llu"),
            Stage, UnequipIndex, *GetPathNameSafe(Entry), *GetPathNameSafe(Entry ? Entry->GetListItem() : nullptr),
            *GetPathNameSafe(Button), Entry == EquipmentHoverEntry.Get(),
            Entry && Entry->GetListItem() == EquipmentHoverListObject.Get(), Button == EquipmentHoverButton.Get(),
            Button ? int32(Button->GetClickMethod()) : INDEX_NONE, Button && Button->IsPressed(),
            Cached.IsValid() && Cached->HasMouseCapture(), Cached.IsValid() && Cached->IsHovered(),
            EquipmentTiles.IsValid() && EquipmentTiles->IsPendingRefresh(), bExactHit,
            Hit.IsValid() && Hit.GetWindow() == Window.Pin(), Point.X, Point.Y,
            Cursor.X, Cursor.Y, FVector2D::Distance(Cursor, Point),
            FSlateApplication::CursorPointerIndex, EquipmentPressedCount, EquipmentReleasedCount,
            EquipmentClickedCount, GFrameCounter));
        // Record the leaf as well as the target even when the full path exceeds the generic diagnostic bound.
        for (int32 Index = FMath::Max(0, Hit.Widgets.Num() - 8); Index < Hit.Widgets.Num(); ++Index)
            Records.Add(FString::Printf(TEXT("EQUIPMENT_HIT_LEAF|Stage=%s|Index=%d|Type=%s|Target=%d"),
                Stage, Index, *Hit.Widgets[Index].Widget->GetTypeAsString(),
                Cached.IsValid() && Hit.Widgets[Index].Widget == Cached));
    }

    bool ClickOriginalEquipment(bool bAfterHover)
    {
        const auto& Original = OriginalEquipment[UnequipIndex];
        auto* Item = Original.Item.Get();
        TArray<FHorizonEquipItemHandle*> RelatedHandles;
        if (EquipmentManager.IsValid()) EquipmentManager->GetEquipItemHandlesByTag(Original.UsageTypeTag, RelatedHandles);
        if (!Item || Item->GetInstanceId() != Original.Id || Item->GetGameItemAmount() != Original.Amount ||
            Item->GetGameItemDefinition() != Original.Definition ||
            Item->GetInventoryManager() != EquipmentInventory.Get() || Item->GetOuter() != EquipmentInventory.Get() ||
            !EquipmentInventory->ContainItemInstance(Item) || !HasPublicExactSlotPlacement(EquipmentInventory.Get(), Item) ||
            !EquipmentManager.IsValid() || !EquipmentManager->HasEquipItem(Item) || RelatedHandles.Num() != 1 ||
            RelatedHandles[0]->GameItemInstance != Item || !Original.Actor.IsValid() ||
            Original.Actor->GetGameItemInstance() != Item || Original.Actor->GetCanonicalOwnedGameItemInstance() ||
            !UnequipGridUnchanged())
            return FailWithPicture(TEXT("Original item identity/custody, equipped status, or Grid changed before normal Slot click"));
        UHorizonListViewItemWidget* Match = nullptr;
        for (auto* Widget : EquipmentTiles->GetDisplayedEntryWidgets())
        {
            auto* Entry = Cast<UHorizonListViewItemWidget>(Widget);
            UObject* ListItem = Entry ? Entry->GetListItem() : nullptr;
            if (ReadObject(ListItem, TEXT("ItemInstance")) != Item ||
                ReadObject(ListItem, TEXT("CachedInventoryManager")) != EquipmentInventory.Get()) continue;
            int32 Slot = INDEX_NONE;
            if (!ReadSlot(ListItem, Slot) || Slot != EquipmentInventory->GetInventorySlotID(Item) ||
                ListItem->GetOuter() != EquipmentTiles.Get())
                return FailWithPicture(TEXT("Original item displayed entry failed exact Slot/TileView routing proof"));
            if (Match) return FailWithPicture(TEXT("Original item has duplicate displayed Slot entries"));
            Match = Entry;
        }
        if (!Match || !InWindow(Match) || !Match->Button_ClickArea) return false;
        UButton* Button = Match->Button_ClickArea;
        if (!Button->GetIsEnabled() || !InWindow(Button))
            return FailWithPicture(TEXT("Original item's real button is disabled or outside the normal menu"));
        const FGeometry Geometry = Button->GetCachedWidget()->GetTickSpaceGeometry();
        if (Geometry.GetLocalSize().GetMin() <= 0) return false;
        auto& Slate = FSlateApplication::Get();
        const FVector2D Point = Geometry.LocalToAbsolute(Geometry.GetLocalSize() * 0.5);
        const FWidgetPath Hit = Slate.LocateWindowUnderMouse(Point, Slate.GetInteractiveTopLevelWindows());
        RecordInputGeometry(Button, Point, Hit);
        bool bExactHit = false;
        for (int32 Index = 0; Index < Hit.Widgets.Num(); ++Index)
            bExactHit |= Hit.Widgets[Index].Widget == Button->GetCachedWidget();
        EquipmentInputEntry = Match;
        EquipmentInputListObject = Match->GetListItem();
        EquipmentInputPoint = Point;
        if (!bExactHit)
        {
            RecordEquipmentButtonState(bAfterHover ? TEXT("SettledBlocked") : TEXT("HoverBlocked"), Match, Point);
            return FailWithPicture(TEXT("Original item's measured button is blocked by another actual Slate target"));
        }
        if (!bAfterHover)
        {
            UnequipSlotBefore = Projection(EquipmentInventory.Get());
            UnequipBeforeSlots = EquipmentInventory->GetInventoryItemPlacement(Item).OccupiedSlotIDs;
            UnequipSlotReceipts.Reset();
            UnequipEquipmentReceipts.Reset();
            EquipmentPressedCount = EquipmentReleasedCount = EquipmentClickedCount = 0;
            bUnequipObserveRecorded = false;
            EquipmentHoverEntry = Match;
            EquipmentHoverListObject = Match->GetListItem();
            EquipmentHoverButton = Button;
            RecordEquipmentButtonState(TEXT("BeforeHover"), Match, Point);
            const FVector2D Previous = Slate.GetCursorPos();
            Slate.SetCursorPos(Point);
            Slate.ProcessMouseMoveEvent(FPointerEvent(FSlateApplication::CursorPointerIndex,
                Point, Previous, {}, EKeys::Invalid, 0, {}), true);
            EquipmentHoverFrame = GFrameCounter;
            RecordEquipmentButtonState(TEXT("AfterHoverMove"), Match, Point);
            MoveTo(EGridUIPhase::EquipmentHoverSettle);
            Deadline = FPlatformTime::Seconds() + 10.0;
            return false;
        }
        RecordEquipmentButtonState(TEXT("BeforeRehover"), Match, Point);
        const FVector2D Previous = Slate.GetCursorPos();
        Slate.SetCursorPos(Point);
        Slate.ProcessMouseMoveEvent(FPointerEvent(FSlateApplication::CursorPointerIndex,
            Point, Previous, {}, EKeys::Invalid, 0, {}), true);
        const FWidgetPath RehoverHit = Slate.LocateWindowUnderMouse(Point, Slate.GetInteractiveTopLevelWindows());
        RecordEquipmentButtonState(TEXT("AfterRehover"), Match, Point);
        if (FVector2D::Distance(Slate.GetCursorPos(), Point) > 1.0 || !Button->GetCachedWidget()->IsHovered() ||
            !RehoverHit.IsValid() || RehoverHit.GetWindow() != Window.Pin() ||
            !RehoverHit.ContainsWidget(Button->GetCachedWidget().Get()))
            return FailWithPicture(TEXT("Ordinary equipment re-hover failed actual cursor, ")
                TEXT("exact button hit, or hover verification"));
        if (Projection(EquipmentInventory.Get()) != UnequipSlotBefore || !UnequipSlotReceipts.IsEmpty() ||
            !UnequipEquipmentReceipts.IsEmpty())
            return FailWithPicture(TEXT("Normal Slot hover changed the original inventory projection or published a gameplay operation"));
        Records.Add(FString::Printf(TEXT("UNEQUIP_INPUT|Index=%d|Actor=%s|Item=%s|Id=%s|Amount=%d|Slot=%d")
            TEXT("|UsageTypeTag=%s|Entry=%s|ListObject=%s|Button=%s|DirectUseItemCalls=0|DirectUnequipCalls=0"),
            UnequipIndex, *Original.ActorPath, *Item->GetPathName(), *Original.Id.ToString(), Original.Amount,
            EquipmentInventory->GetInventorySlotID(Item), *Original.UsageTypeTag.ToString(),
            *Match->GetPathName(), *GetPathNameSafe(Match->GetListItem()),
            *Match->Button_ClickArea->GetPathName()));
        RecordEquipmentButtonState(TEXT("BeforeDown"), Match, Point);
        const bool bDown = Slate.ProcessMouseButtonDownEvent(Window.Pin()->GetNativeWindow(),
            FPointerEvent(FSlateApplication::CursorPointerIndex, Point, Point,
                {EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0, {}));
        RecordEquipmentButtonState(TEXT("AfterDown"), Match, Point);
        const bool bUp = Slate.ProcessMouseButtonUpEvent(FPointerEvent(FSlateApplication::CursorPointerIndex,
            Point, Point, {}, EKeys::LeftMouseButton, 0, {}));
        RecordEquipmentButtonState(TEXT("AfterUp"), Match, Point);
        Records.Add(FString::Printf(TEXT("EQUIPMENT_CLICK_PAIR|Index=%d|Button=%s|DownHandled=%d|UpHandled=%d")
            TEXT("|PointerIndex=%u|SameFrame=1|Frame=%llu|DeferredHoverFrames=%llu|NaturalHoverDraws=%d"),
            UnequipIndex, *Button->GetPathName(), bDown, bUp, FSlateApplication::CursorPointerIndex,
            GFrameCounter, GFrameCounter - EquipmentHoverFrame, StageDraws));
        if (!bDown || !bUp)
            return FailWithPicture(TEXT("The hovered, remeasured equipment button did not handle the normal Slate down/up pair"));
        MoveTo(EGridUIPhase::EquipmentObserve);
        Deadline = FPlatformTime::Seconds() + 10.0;
        return false;
    }

    void RecordPendingUnequip(const TCHAR* Stage)
    {
        if (!OriginalEquipment.IsValidIndex(UnequipIndex)) return;
        const auto& Original = OriginalEquipment[UnequipIndex];
        auto* Item = Original.Item.Get();
        const FString Before = UnequipSlotBefore.Left(UnequipSlotBefore.Find(TEXT("\n")));
        const FString AfterProjection = EquipmentInventory.IsValid() ? Projection(EquipmentInventory.Get()) : FString();
        const FString After = AfterProjection.Left(AfterProjection.Find(TEXT("\n")));
        Records.Add(FString::Printf(TEXT("UNEQUIP_OBSERVE|Stage=%s|Index=%d|Actor=%s|ActorRemoved=%d|Item=%s|Id=%s")
            TEXT("|Amount=%d|Outer=%s|Inventory=%s|StillEquipped=%d|EquipmentReceipts=%d|SlotReceipts=%d")
            TEXT("|GridReceipts=%d|GridProjectionUnchanged=%d|SlotProjectionChanged=%d|BeforeSlot=%s|AfterSlot=%s"),
            Stage, UnequipIndex, *Original.ActorPath, !Original.Actor.IsValid() || Original.Actor->IsActorBeingDestroyed(),
            *GetPathNameSafe(Item), Item ? *Item->GetInstanceId().ToString() : TEXT("None"), Item ? Item->GetGameItemAmount() : 0,
            *GetPathNameSafe(Item ? Item->GetOuter() : nullptr), *GetPathNameSafe(Item ? Item->GetInventoryManager() : nullptr),
            EquipmentManager.IsValid() && Item && EquipmentManager->HasEquipItem(Item), UnequipEquipmentReceipts.Num(),
            UnequipSlotReceipts.Num(), UnequipGridReceipts.Num(), UnequipGridUnchanged(), AfterProjection != UnequipSlotBefore,
            *Before, *After));
        for (int32 Index = 0; Index < FMath::Min(UnequipEquipmentReceipts.Num(), 4); ++Index)
        {
            const auto& Receipt = UnequipEquipmentReceipts[Index];
            Records.Add(FString::Printf(TEXT("UNEQUIP_EQUIPMENT_RECEIPT|Stage=%s|Index=%d|OperationId=%s|Kind=%d")
                TEXT("|Status=%d|Error=%d|Deltas=%d|FirstItemId=%s|FirstWasEquipped=%d|FirstIsEquipped=%d"),
                Stage, Index, *Receipt.OperationId.ToString(), int32(Receipt.Kind), int32(Receipt.Status),
                int32(Receipt.Error), Receipt.Deltas.Num(), Receipt.Deltas.IsEmpty() ? TEXT("None") :
                    *Receipt.Deltas[0].ItemInstanceId.ToString(),
                !Receipt.Deltas.IsEmpty() && Receipt.Deltas[0].bWasEquipped,
                !Receipt.Deltas.IsEmpty() && Receipt.Deltas[0].bIsEquipped));
        }
        for (int32 Index = 0; Index < FMath::Min(UnequipSlotReceipts.Num(), 8); ++Index)
        {
            const auto& Receipt = UnequipSlotReceipts[Index];
            Records.Add(FString::Printf(TEXT("UNEQUIP_SLOT_RECEIPT|Stage=%s|Index=%d|OperationId=%s|Operation=%d")
                TEXT("|Status=%d|Error=%d|Requested=%d|Accepted=%d|Remainder=%d|BeforeCapacity=%d|AfterCapacity=%d|Deltas=%d"),
                Stage, Index, *Receipt.OperationId.ToString(), int32(Receipt.Operation), int32(Receipt.Status),
                int32(Receipt.Error), Receipt.RequestedAmount, Receipt.AcceptedAmount, Receipt.RemainderAmount,
                Receipt.BeforeCapacity, Receipt.AfterCapacity, Receipt.ItemDeltas.Num()));
            for (int32 DeltaIndex = 0; DeltaIndex < FMath::Min(Receipt.ItemDeltas.Num(), 16); ++DeltaIndex)
            {
                const auto& Delta = Receipt.ItemDeltas[DeltaIndex];
                TArray<FString> BeforeSlots, AfterSlots;
                for (int32 Slot : Delta.BeforeSlotIDs) BeforeSlots.Add(FString::FromInt(Slot));
                for (int32 Slot : Delta.AfterSlotIDs) AfterSlots.Add(FString::FromInt(Slot));
                Records.Add(FString::Printf(TEXT("UNEQUIP_SLOT_DELTA|Stage=%s|Receipt=%d|Index=%d|ItemId=%s")
                    TEXT("|BeforeInventory=%s|AfterInventory=%s|BeforeAmount=%d|AfterAmount=%d|BeforeSlots=%s|AfterSlots=%s"),
                    Stage, Index, DeltaIndex, *Delta.ItemInstanceId.ToString(), *GetPathNameSafe(Delta.BeforeInventory),
                    *GetPathNameSafe(Delta.AfterInventory), Delta.BeforeAmount, Delta.AfterAmount,
                    *FString::Join(BeforeSlots, TEXT(",")), *FString::Join(AfterSlots, TEXT(","))));
            }
            if (Receipt.ItemDeltas.Num() > 16)
                Records.Add(FString::Printf(TEXT("UNEQUIP_SLOT_DELTA|Stage=%s|Receipt=%d|Truncated=%d"),
                    Stage, Index, Receipt.ItemDeltas.Num() - 16));
        }
    }

    bool ObserveNormalUnequip()
    {
        const auto& Original = OriginalEquipment[UnequipIndex];
        auto* Item = Original.Item.Get();
        if (!EquipmentManager.IsValid() || !EquipmentInventory.IsValid() || !UnequipGridUnchanged() ||
            !Item || Item->GetInstanceId() != Original.Id ||
            Item->GetGameItemDefinition() != Original.Definition ||
            Item->GetGameItemAmount() != Original.Amount || Item->GetOuter() != EquipmentInventory.Get() ||
            Item->GetInventoryManager() != EquipmentInventory.Get() || !EquipmentInventory->ContainItemInstance(Item) ||
            !HasPublicExactSlotPlacement(EquipmentInventory.Get(), Item))
        {
            RecordPendingUnequip(TEXT("InvariantFailure"));
            FailWithPicture(TEXT("Normal Slot unequip changed original item identity/custody/amount or the full 4 kg Grid projection"));
            return false;
        }
        if (EquipmentManager->HasEquipItem(Item) || (Original.Actor.IsValid() && !Original.Actor->IsActorBeingDestroyed()))
            return false;
        const FHorizonInventoryOperationResult* Canonical = nullptr;
        int32 ResizeCount = 0;
        for (const auto& Receipt : UnequipSlotReceipts)
        {
            if (Receipt.Operation == EHorizonInventoryOperationType::Unequip && !Canonical) Canonical = &Receipt;
            else if (Receipt.Operation == EHorizonInventoryOperationType::Resize) ++ResizeCount;
            else
            {
                RecordPendingUnequip(TEXT("UnexpectedReceipt"));
                FailWithPicture(TEXT("The normal original-item click published duplicate Unequip or unrelated Slot operations"));
                return false;
            }
        }
        if (!Canonical || UnequipEquipmentReceipts.IsEmpty()) return false;
        const auto& Equipment = UnequipEquipmentReceipts[0];
        const bool bEquipment = UnequipEquipmentReceipts.Num() == 1 && Equipment.IsCommitted() &&
            Equipment.Error == EHorizonEquipmentOperationError::None && Equipment.Kind == EHorizonEquipmentOperationKind::Unequip &&
            Equipment.Deltas.Num() == 1 && Equipment.Deltas[0].Item == Item && Equipment.Deltas[0].ItemInstanceId == Original.Id &&
            Equipment.Deltas[0].UsageTypeTag == Original.UsageTypeTag &&
            Equipment.Deltas[0].bWasEquipped && !Equipment.Deltas[0].bIsEquipped;
        bool bInventory = Canonical->IsCommitted() && Canonical->Error == EHorizonInventoryOperationError::None &&
            Canonical->RequestedAmount == 1 && Canonical->AcceptedAmount == 1 && Canonical->RemainderAmount == 0 &&
            Canonical->OperationId.IsValid() && Canonical->OperationId == Equipment.OperationId &&
            Canonical->EquipmentResult.OperationId == Equipment.OperationId && Canonical->EquipmentResult.IsCommitted() &&
            Canonical->EquipmentResult.Kind == EHorizonEquipmentOperationKind::Unequip && ResizeCount <= 1 &&
            !CompletedUnequipIds.Contains(Canonical->OperationId);
        int32 OriginalDeltas = 0;
        for (const auto& Delta : Canonical->ItemDeltas)
        {
            // Ordinary Unequip retains its admitted placement delta; a same-operation Resize can relocate it afterward.
            const FHorizonInventoryItemDelta* FinalDelta = &Delta;
            for (const auto& Receipt : UnequipSlotReceipts)
                if (Receipt.Operation == EHorizonInventoryOperationType::Resize)
                    for (const auto& ResizeDelta : Receipt.ItemDeltas)
                        if (ResizeDelta.ItemInstanceId == Delta.ItemInstanceId) FinalDelta = &ResizeDelta;
            bInventory &= Delta.Item && Delta.ItemInstanceId == Delta.Item->GetInstanceId() &&
                Delta.BeforeInventory == EquipmentInventory.Get() && Delta.AfterInventory == EquipmentInventory.Get() &&
                Delta.BeforeAmount == Delta.AfterAmount && Delta.AfterAmount == Delta.Item->GetGameItemAmount() &&
                Delta.Item->GetInventoryManager() == EquipmentInventory.Get() && Delta.Item->GetOuter() == EquipmentInventory.Get() &&
                FinalDelta->Item == Delta.Item && FinalDelta->AfterInventory == EquipmentInventory.Get() &&
                FinalDelta->AfterAmount == Delta.AfterAmount &&
                FinalDelta->AfterSlotIDs == EquipmentInventory->GetInventoryItemPlacement(Delta.Item).OccupiedSlotIDs;
            if (Delta.Item == Item)
            {
                ++OriginalDeltas;
                bInventory &= Delta.ItemInstanceId == Original.Id && Delta.BeforeAmount == Original.Amount &&
                    Delta.BeforeSlotIDs == UnequipBeforeSlots;
            }
        }
        for (const auto& Receipt : UnequipSlotReceipts)
            bInventory &= Receipt.IsCommitted() && Receipt.Error == EHorizonInventoryOperationError::None &&
                Receipt.OperationId == Canonical->OperationId;
        RecordPendingUnequip(TEXT("Terminal"));
        if (!bEquipment || !bInventory || OriginalDeltas != 1)
        {
            FailWithPicture(TEXT("Normal Slot unequip failed exact canonical receipt correlation or retained-custody delta validation"));
            return false;
        }
        CompletedUnequipIds.Add(Canonical->OperationId);
        Records.Add(FString::Printf(TEXT("UNEQUIP_INPUT_COMMITTED|Index=%d|OperationId=%s|ItemId=%s")
            TEXT("|CanonicalUnequipReceipts=1|EquipmentReceipts=1|ResizeReceipts=%d|ActorNaturallyRemoved=1|GridProjectionUnchanged=1"),
            UnequipIndex, *Canonical->OperationId.ToString(), *Original.Id.ToString(), ResizeCount));
        return true;
    }

    void ReleaseUnequipObservations()
    {
        if (EquipmentTiles.IsValid())
        {
            if (EquipmentPressedHandle.IsValid()) EquipmentTiles->OnItemPressedEventNative.Remove(EquipmentPressedHandle);
            if (EquipmentReleasedHandle.IsValid()) EquipmentTiles->OnItemReleasedEventNative.Remove(EquipmentReleasedHandle);
            if (EquipmentClickedHandle.IsValid()) EquipmentTiles->OnItemClickedEventNative.Remove(EquipmentClickedHandle);
        }
        EquipmentPressedHandle.Reset();
        EquipmentReleasedHandle.Reset();
        EquipmentClickedHandle.Reset();
        if (UnequipEquipmentHandle.IsValid() && EquipmentManager.IsValid())
            EquipmentManager->OnEquipmentOperationCommittedEventNative.Remove(UnequipEquipmentHandle);
        if (UnequipSlotHandle.IsValid() && EquipmentInventory.IsValid())
            EquipmentInventory->OnInventoryOperationCommittedEventNative.Remove(UnequipSlotHandle);
        if (UnequipGridHandle.IsValid() && Manager.IsValid())
            Manager->OnInventoryOperationCommittedEventNative.Remove(UnequipGridHandle);
        UnequipEquipmentHandle.Reset();
        UnequipSlotHandle.Reset();
        UnequipGridHandle.Reset();
    }

    UObject* ReadRegisteredInteractObject(int32 Index) const
    {
        const auto* Component = Interactor.Get();
        const auto* Array = Component ? FindFProperty<FArrayProperty>(Component->GetClass(), TEXT("InteractObjectComponents")) : nullptr;
        const auto* ObjectProperty = Array ? CastField<FObjectPropertyBase>(Array->Inner) : nullptr;
        if (!Array || !ObjectProperty) return nullptr;
        FScriptArrayHelper Objects(Array, Array->ContainerPtrToValuePtr<void>(Component));
        return Objects.IsValidIndex(Index) ? ObjectProperty->GetObjectPropertyValue(Objects.GetRawPtr(Index)) : nullptr;
    }

    void RememberOriginalWarehousePickups()
    {
        constexpr int32 MaxRecordedObjects = 16;
        for (int32 Index = 0; Index < MaxRecordedObjects; ++Index)
        {
            const auto* Component = Cast<UActorComponent>(ReadRegisteredInteractObject(Index));
            auto* Actor = Component ? Cast<AHorizonGameItem>(Component->GetOwner()) : nullptr;
            if (IsKnownPickupActor(Actor)) OriginalPickupActors.AddUnique(Actor);
        }
        Records.Add(FString::Printf(TEXT("WORLD_PICKUP_ORIGINALS|Count=%d|MaxEnterInputs=2|SyntheticPickupCalls=0"),
            OriginalPickupActors.Num()));
    }

    void PressEnter(EGridUIPhase Next)
    {
        bEnterHeld = true;
        EnterFrame = GFrameCounter;
        const bool bHandled = FSlateApplication::Get().ProcessKeyDownEvent(
            FKeyEvent(EKeys::Enter, {}, 0, false, 13, 13));
        Records.Add(FString::Printf(TEXT("INPUT|Key=Enter|DownHandled=%d|Frame=%llu"), bHandled, GFrameCounter));
        MoveTo(Next);
    }

    bool BeginSelectedWorldPickup(UActorComponent* Current)
    {
        RecordWarehouseOverlapContext(TEXT("SelectedBlocker"));
        auto* Actor = Current ? Cast<AHorizonGameItem>(Current->GetOwner()) : nullptr;
        auto* Item = Actor ? Cast<UHorizonInventoryItemInstance>(Actor->GetGameItemInstance()) : nullptr;
        const bool bWorldPickup = Item && Actor->GetCanonicalOwnedGameItemInstance() == Item &&
            Item->GetOuter() == Actor && !Item->GetInventoryManager();
        const FName PickupFunctionName(TEXT("OnInteractStarted"));
        const auto* Function = Actor ? Actor->FindFunction(PickupFunctionName) : nullptr;
        const auto* FunctionOwner = Function ? Function->GetOuterUClass() : nullptr;
        const auto* Property = Current ? FindFProperty<FMulticastDelegateProperty>(
            Current->GetClass(), TEXT("OnInteractStartedEvent")) : nullptr;
        const auto* Delegate = Property ? Property->GetMulticastDelegate(
            Property->ContainerPtrToValuePtr<void>(Current)) : nullptr;
        const TArray<UObject*> Targets = Delegate ? Delegate->GetAllObjects() : TArray<UObject*>();
        const bool bInheritedFunction = FunctionOwner && FunctionOwner->GetPathName() ==
            TEXT("/Game/_HorizonRPGDemo/_Subsystem/GameItem/_Base/Blueprint/BP_GameItem_Base.BP_GameItem_Base_C");
        const bool bExactBinding = Delegate && Targets.Num() == 1 && Targets[0] == Actor &&
            Delegate->Contains(Actor, PickupFunctionName);
        PickupInventory = UHorizonInventorySlotBasedLibrary::GetInventoryManager(Controller->PlayerState);
        const bool bSlotManager = PickupInventory.IsValid() && PickupInventory->GetOwner() == Controller->PlayerState &&
            static_cast<UHorizonInventoryBaseManagerComponent*>(PickupInventory.Get()) !=
                static_cast<UHorizonInventoryBaseManagerComponent*>(Manager.Get());
        const auto ReadIdleFlag = [this](const TCHAR* Name)
        {
            const auto* Flag = Interactor.IsValid() ? FindFProperty<FBoolProperty>(Interactor->GetClass(), Name) : nullptr;
            return Flag && !Flag->GetPropertyValue_InContainer(Interactor.Get());
        };
        const bool bNaturalSelection = Interactor.IsValid() && Interactor->IsRegistered() &&
            Interactor->IsComponentTickEnabled() && ReadObject(Interactor.Get(), TEXT("CurrentInteractObject")) == Current &&
            ReadRegisteredInteractObject(0) == Current && ReadIdleFlag(TEXT("bInteractStarted")) &&
            ReadIdleFlag(TEXT("bInteractPressed")) && !Controller->GetWorld()->IsPaused() &&
            WarehouseTrigger.IsValid() && WarehousePawn.IsValid() &&
            WarehouseTrigger->IsOverlappingActor(WarehousePawn.Get());
        const bool bOriginalActor = Actor && OriginalPickupActors.Contains(Actor) && OriginalPickupActors.Num() <= 2 &&
            PickupInputCount < 2;
        Records.Add(FString::Printf(TEXT("WORLD_PICKUP_INPUT_PROOF|Actor=%s|CanonicalWorldPickup=%d|Function=%s")
            TEXT("|FunctionOwner=%s|InheritedFunction=%d|DelegateProperty=%s|TargetCount=%d|ExactBinding=%d")
            TEXT("|Inventory=%s|PlayerStateSlotManager=%d|NaturalFirstSelection=%d|OriginalKnownActor=%d|InputCount=%d")
            TEXT("|AuditParentAssetSHA256=D1FDF52870568653F65907B5F6A3899837C51FCC6EF1CA6C85179FA067BEF6CF|SyntheticPickupCalls=0"),
            *GetPathNameSafe(Actor), bWorldPickup, *GetPathNameSafe(Function), *GetPathNameSafe(FunctionOwner),
            bInheritedFunction, Property ? *Property->GetName() : TEXT("Unavailable"), Targets.Num(), bExactBinding,
            *GetPathNameSafe(PickupInventory.Get()), bSlotManager, bNaturalSelection, bOriginalActor, PickupInputCount));
        if (!bWorldPickup)
            return FailWithPicture(TEXT("The selected Backpack or Blade is not a canonical inventory world pickup; no Enter was sent"));
        if (!bInheritedFunction || !bExactBinding || !bSlotManager || !bNaturalSelection || !bOriginalActor)
            return FailWithPicture(TEXT("The selected world pickup failed exact inherited dispatch, Slot manager, or natural-selection proof; no Enter was sent"));
        if (!Manager.IsValid() || Projection(Manager.Get()) != PickupGridBefore ||
            Manager->QueryInventoryWeight().CurrentWeightUnits != 4000000)
            return FailWithPicture(TEXT("The full 4 kg Grid projection changed before normal world pickup input"));
        PendingPickupActor = Actor;
        PendingPickupItem.Reset(Item);
        PendingPickupActorPath = Actor->GetPathName();
        PendingPickupComponentPath = Current->GetPathName();
        PendingPickupId = Item->GetInstanceId();
        PendingPickupAmount = Item->GetGameItemAmount();
        bPickupObserveRecorded = false;
        ++PickupInputCount;
        PressEnter(EGridUIPhase::WarehousePickupObserve);
        Deadline = FPlatformTime::Seconds() + 10.0;
        return false;
    }

    void RecordPendingWorldPickup(const TCHAR* Stage)
    {
        const auto* Item = PendingPickupItem.Get();
        const auto* Inventory = Item ? Item->GetInventoryManager() : nullptr;
        const auto* Current = Cast<UActorComponent>(ReadObject(Interactor.Get(), TEXT("CurrentInteractObject")));
        Records.Add(FString::Printf(TEXT("WORLD_PICKUP_PENDING|Stage=%s|Actor=%s|ActorRemoved=%d|Item=%s|ItemId=%s")
            TEXT("|ItemOuter=%s|Amount=%d|Inventory=%s|ExpectedInventory=%s|CurrentObject=%s|CurrentOwner=%s")
            TEXT("|NaturalFirstEqualsCurrent=%d|GridProjectionUnchanged=%d|GridWeight=%lld|InputCount=%d"),
            Stage, *PendingPickupActorPath, !PendingPickupActor.IsValid() || PendingPickupActor->IsActorBeingDestroyed(),
            *GetPathNameSafe(Item), Item ? *Item->GetInstanceId().ToString() : TEXT("None"),
            *GetPathNameSafe(Item ? Item->GetOuter() : nullptr), Item ? Item->GetGameItemAmount() : 0,
            *GetPathNameSafe(Inventory), *GetPathNameSafe(PickupInventory.Get()), *GetPathNameSafe(Current),
            *GetPathNameSafe(Current ? Current->GetOwner() : nullptr), Current && ReadRegisteredInteractObject(0) == Current,
            Manager.IsValid() && Projection(Manager.Get()) == PickupGridBefore,
            Manager.IsValid() ? Manager->QueryInventoryWeight().CurrentWeightUnits : 0, PickupInputCount));
    }

    void RecordActualDragPayload()
    {
        const auto* Operation = UWidgetBlueprintLibrary::GetDragDroppingContent();
        const auto* Payload = Operation ? Operation->Payload.Get() : nullptr;
        const auto* InventoryPayload = Cast<UHorizonInventoryDragDropPayload>(Payload);
        Records.Add(FString::Printf(TEXT("DRAG_PAYLOAD|UMGOperation=%d|Operation=%s|OperationClass=%s")
            TEXT("|Payload=%s|PayloadClass=%s|TypedInventoryPayload=%d|SourceInventory=%s|SourceItem=%s|SourceSlot=%d")
            TEXT("|DefaultVisual=%s|VisualEqualsLiveSourceEntry=%d|Frame=%llu"),
            Operation != nullptr, *GetPathNameSafe(Operation), *GetPathNameSafe(Operation ? Operation->GetClass() : nullptr),
            *GetPathNameSafe(Payload), *GetPathNameSafe(Payload ? Payload->GetClass() : nullptr), InventoryPayload != nullptr,
            *GetPathNameSafe(InventoryPayload ? InventoryPayload->InventoryManager.Get() : nullptr),
            *GetPathNameSafe(InventoryPayload ? InventoryPayload->ItemInstance.Get() : nullptr),
            InventoryPayload ? InventoryPayload->InventorySlotID : INDEX_NONE,
            *GetPathNameSafe(Operation ? Operation->DefaultDragVisual.Get() : nullptr),
            Operation && Operation->DefaultDragVisual.Get() == WarehouseEntry.Get(), GFrameCounter));
    }

    void RecordWarehouseOverlapContext(const TCHAR* Stage)
    {
        const auto* Pawn = WarehousePawn.Get();
        const auto* Component = Interactor.Get();
        UObject* Current = ReadObject(Component, TEXT("CurrentInteractObject"));
        const auto* CurrentComponent = Cast<UActorComponent>(Current);
        const FVector Position = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
        const bool bOverlap = WarehouseTrigger.IsValid() && Pawn && WarehouseTrigger->IsOverlappingActor(Pawn);
        const auto ReadFlag = [Component](const TCHAR* Name)
        {
            const auto* Property = Component ? FindFProperty<FBoolProperty>(Component->GetClass(), Name) : nullptr;
            return Property ? (Property->GetPropertyValue_InContainer(Component) ? TEXT("true") : TEXT("false"))
                : TEXT("Unavailable");
        };
        const auto* World = Controller.IsValid() ? Controller->GetWorld() : nullptr;
        Records.Add(FString::Printf(TEXT("WAREHOUSE_OVERLAP|Stage=%s|PawnPresent=%d|Position=%.3f,%.3f,%.3f")
            TEXT("|Trigger=%s|IsOverlappingActor=%d|Interactor=%s|Registered=%d|ComponentTickEnabled=%d")
            TEXT("|WorldPaused=%d|WorldTime=%.6f|CurrentObject=%s|CurrentOwner=%s|SelectedWarehouse=%d")
            TEXT("|bInteractStarted=%s|bInteractPressed=%s|NaturalDraws=%d|Frame=%llu"),
            Stage, Pawn != nullptr, Position.X, Position.Y, Position.Z, *GetPathNameSafe(WarehouseTrigger.Get()),
            bOverlap, *GetPathNameSafe(Component), Component && Component->IsRegistered(),
            Component && Component->IsComponentTickEnabled(), World && World->IsPaused(), World ? World->GetTimeSeconds() : 0.0,
            *GetPathNameSafe(Current), *GetPathNameSafe(CurrentComponent ? CurrentComponent->GetOwner() : nullptr),
            CurrentComponent && CurrentComponent->GetOwner() == WarehouseActor.Get(),
            ReadFlag(TEXT("bInteractStarted")), ReadFlag(TEXT("bInteractPressed")), StageDraws, GFrameCounter));
        const auto* Array = Component ? FindFProperty<FArrayProperty>(Component->GetClass(), TEXT("InteractObjectComponents")) : nullptr;
        const auto* ObjectProperty = Array ? CastField<FObjectPropertyBase>(Array->Inner) : nullptr;
        if (!Array || !ObjectProperty)
        {
            Records.Add(TEXT("WAREHOUSE_REGISTERED|Unavailable=Exact InteractObjectComponents object-array reflection is absent"));
            return;
        }
        FScriptArrayHelper Objects(Array, Array->ContainerPtrToValuePtr<void>(Component));
        constexpr int32 MaxRecordedObjects = 16;
        Records.Add(FString::Printf(TEXT("WAREHOUSE_REGISTERED|Stage=%s|Count=%d|Truncated=%d|SelectionGraphIndex=0"),
            Stage, Objects.Num(), FMath::Max(0, Objects.Num() - MaxRecordedObjects)));
        for (int32 Index = 0; Index < FMath::Min(Objects.Num(), MaxRecordedObjects); ++Index)
        {
            UObject* Object = ObjectProperty->GetObjectPropertyValue(Objects.GetRawPtr(Index));
            const auto* Registered = Cast<UActorComponent>(Object);
            const auto* Owner = Registered ? Registered->GetOwner() : nullptr;
            const FVector OwnerPosition = Owner ? Owner->GetActorLocation() : FVector::ZeroVector;
            Records.Add(FString::Printf(TEXT("WAREHOUSE_REGISTERED_OBJECT|Stage=%s|Index=%d|Object=%s|Class=%s")
                TEXT("|Owner=%s|OwnerPresent=%d|OwnerPosition=%.3f,%.3f,%.3f|Warehouse=%d|Current=%d"),
                Stage, Index, *GetPathNameSafe(Object), *GetPathNameSafe(Object ? Object->GetClass() : nullptr),
                *GetPathNameSafe(Owner), Owner != nullptr, OwnerPosition.X, OwnerPosition.Y, OwnerPosition.Z,
                Owner && Owner == WarehouseActor.Get(), Object && Object == Current));
            if (Owner) RecordRegisteredActorContext(Stage, Index, Owner);
        }
    }

    void RecordRegisteredActorContext(const TCHAR* Stage, int32 Index, const AActor* Owner)
    {
        const auto* Root = Owner->GetRootComponent();
        const auto* RootParent = Root ? Root->GetAttachParent() : nullptr;
        const auto* Actor = Cast<AHorizonGameItem>(Owner);
        const auto* Item = Actor ? Actor->GetGameItemInstance() : nullptr;
        const auto* CanonicalItem = Actor ? Actor->GetCanonicalOwnedGameItemInstance() : nullptr;
        const auto* InventoryItem = Cast<UHorizonInventoryItemInstance>(Item);
        const auto* Inventory = InventoryItem ? InventoryItem->GetInventoryManager() : nullptr;
        Records.Add(FString::Printf(TEXT("WAREHOUSE_REGISTERED_ATTACHMENT|Stage=%s|Index=%d|Actor=%s")
            TEXT("|ActorOwner=%s|AttachParentActor=%s|Root=%s|RootAttachParent=%s|RootAttachOwner=%s|RootAttachSocket=%s"),
            Stage, Index, *Owner->GetPathName(), *GetPathNameSafe(Owner->GetOwner()),
            *GetPathNameSafe(Owner->GetAttachParentActor()), *GetPathNameSafe(Root), *GetPathNameSafe(RootParent),
            *GetPathNameSafe(RootParent ? RootParent->GetOwner() : nullptr),
            Root ? *Root->GetAttachSocketName().ToString() : TEXT("None")));
        Records.Add(FString::Printf(TEXT("WAREHOUSE_REGISTERED_CUSTODY|Stage=%s|Index=%d|GameItemActor=%d")
            TEXT("|RepresentedItem=%s|ItemClass=%s|ItemId=%s|ItemOuter=%s|CanonicalWorldItem=%s")
            TEXT("|CanonicalEqualsRepresented=%d|OuterEqualsActor=%d|InventoryManager=%s|InventoryOwner=%s|PreparingDrop=%d"),
            Stage, Index, Actor != nullptr, *GetPathNameSafe(Item), *GetPathNameSafe(Item ? Item->GetClass() : nullptr),
            Item ? *Item->GetInstanceId().ToString() : TEXT("None"), *GetPathNameSafe(Item ? Item->GetOuter() : nullptr),
            *GetPathNameSafe(CanonicalItem), Item && CanonicalItem == Item, Item && Item->GetOuter() == Owner,
            *GetPathNameSafe(Inventory), *GetPathNameSafe(Inventory ? Inventory->GetOwner() : nullptr),
            Actor && Actor->IsPreparingDrop()));
    }

    bool PrepareWarehouseApproach()
    {
        APawn* Pawn = Controller->GetPawn();
        if (!Pawn) return !Fail(TEXT("Normal Warehouse input requires the existing local pawn"));
        if (!Manager.IsValid() || Manager->QueryInventoryWeight().CurrentWeightUnits != 4000000)
            return !Fail(TEXT("Normal Warehouse approach requires the existing 4 kg Grid fixture"));
        PickupGridBefore = Projection(Manager.Get());
        int32 Matches = 0;
        for (TActorIterator<AActor> It(Controller->GetWorld()); It; ++It)
        {
            AActor* Actor = *It;
            if (Actor->GetClass()->GetFName() != FName(TEXT("BP_Inventory_Warehouse_C")) ||
                !Actor->HasAnyFlags(RF_WasLoaded)) continue;
            const auto* Type = FindFProperty<FByteProperty>(Actor->GetClass(), TEXT("InventoryType"));
            if (Type && Type->GetPropertyValue_InContainer(Actor) == 1) { WarehouseActor = Actor; ++Matches; }
        }
        if (Matches != 1) return !Fail(TEXT("Expected exactly one placed SlotBasedToGridBased Warehouse"));
        TArray<UActorComponent*> Components;
        WarehouseActor->GetComponents(Components);
        TArray<FBox> SolidBounds;
        for (const auto* Component : Components)
        {
            if (Component->GetFName() == FName(TEXT("InteractObjectTrigger")))
                WarehouseTrigger = Cast<USphereComponent>(const_cast<UActorComponent*>(Component));
            if (const auto* Mesh = Cast<UStaticMeshComponent>(Component))
            {
                const FBox Bounds = Mesh->Bounds.GetBox();
                SolidBounds.Add(Bounds);
                Records.Add(FString::Printf(TEXT("SETUP_CHEST_BOUND|Component=%s|Min=%.3f,%.3f,%.3f|Max=%.3f,%.3f,%.3f"),
                    *Mesh->GetName(), Bounds.Min.X, Bounds.Min.Y, Bounds.Min.Z, Bounds.Max.X, Bounds.Max.Y, Bounds.Max.Z));
            }
        }
        Pawn->GetComponents(Components);
        for (auto* Component : Components)
            if (Component->GetClass()->GetFName() == FName(TEXT("BP_InteractorComponent_C"))) Interactor = Component;
        const auto* Capsule = Pawn->FindComponentByClass<UCapsuleComponent>();
        if (!WarehouseTrigger.IsValid() || !Interactor.IsValid() || !Capsule ||
            !WarehouseTrigger->GetGenerateOverlapEvents())
            return !Fail(TEXT("Existing Warehouse sphere, pawn interactor, or capsule is unavailable"));
        const FVector Before = Pawn->GetActorLocation();
        const FVector Center = WarehouseTrigger->GetComponentLocation();
        const double Radius = WarehouseTrigger->GetScaledSphereRadius();
        const double PawnRadius = Capsule->GetScaledCapsuleRadius();
        if (Radius <= PawnRadius + 20.0) return !Fail(TEXT("Warehouse trigger has no bounded safe approach space"));
        const FVector Directions[] = {FVector(-1, 0, 0), FVector(0, 1, 0), FVector(1, 0, 0), FVector(0, -1, 0)};
        FVector Target;
        bool bFound = false;
        for (const FVector& Direction : Directions)
        {
            Target = Center + Direction * (Radius - PawnRadius - 20.0);
            Target.Z = Before.Z;
            bool bClear = true;
            for (const FBox& Bounds : SolidBounds)
            {
                const bool bInsideXY = Target.X >= Bounds.Min.X - PawnRadius - 10.0 &&
                    Target.X <= Bounds.Max.X + PawnRadius + 10.0 && Target.Y >= Bounds.Min.Y - PawnRadius - 10.0 &&
                    Target.Y <= Bounds.Max.Y + PawnRadius + 10.0;
                bClear &= !bInsideXY;
            }
            if (bClear && FVector::Dist(Target, Center) < Radius - PawnRadius) { bFound = true; break; }
        }
        if (!bFound) return !Fail(TEXT("Actual Warehouse mesh bounds leave no safe point inside its interaction sphere"));
        WarehousePawn = Pawn;
        OriginalPawnLocation = Before;
        bPawnMoved = Pawn->SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics);
        const FVector After = Pawn->GetActorLocation();
        Records.Add(FString::Printf(TEXT("SETUP_APPROACH|Kind=PublicFixtureMove|Actor=%s|Warehouse=%s")
            TEXT("|Before=%.3f,%.3f,%.3f|After=%.3f,%.3f,%.3f|TriggerCenter=%.3f,%.3f,%.3f")
            TEXT("|ScaledRadius=%.3f|PawnRadius=%.3f|MeshBounds=%d|Moved=%d|MovementInputClaim=0"),
            *Pawn->GetPathName(), *WarehouseActor->GetPathName(), Before.X, Before.Y, Before.Z,
            After.X, After.Y, After.Z, Center.X, Center.Y, Center.Z, Radius, PawnRadius, SolidBounds.Num(), bPawnMoved));
        return bPawnMoved || !Fail(TEXT("Existing pawn could not enter the measured Warehouse approach point"));
    }

    template <typename T>
    static FString SetupStructText(const T& Value)
    {
        FString Text;
        T::StaticStruct()->ExportText(Text, &Value, nullptr, nullptr, PPF_None, nullptr);
        return Text;
    }

    FString SetupRecipeState(const UHorizonInventoryItemInstance* Item) const
    {
        if (!IsValid(Item)) return TEXT("InvalidItem");
        TArray<FString> State;
        State.Add(SetupStructText(Item->GetGameItemDefinition()));
        State.Add(SetupStructText(Item->GetGameItemData()));
        for (const auto& Fragment : Item->GetIntrinsicFragments())
        {
            if (!Fragment.IsValid()) { State.Add(TEXT("InvalidIntrinsic")); continue; }
            FString Text;
            Fragment.GetScriptStruct()->ExportText(Text, Fragment.GetMemory(), nullptr, nullptr, PPF_None, nullptr);
            State.Add(Fragment.GetScriptStruct()->GetPathName() + TEXT("|") + Text);
        }
        return FString::Join(State, TEXT("\n"));
    }

    FString SetupItemState(const UHorizonInventoryItemInstance* Item, bool bPlacement) const
    {
        if (!IsValid(Item)) return TEXT("InvalidItem");
        TArray<FString> State;
        State.Add(FString::Printf(TEXT("Id=%s|Class=%s|Amount=%d|Created=%lld"),
            *Item->GetInstanceId().ToString(), *Item->GetClass()->GetPathName(),
            Item->GetGameItemAmount(), Item->CreatedTime.GetTicks()));
        State.Add(SetupRecipeState(Item));
        if (const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item))
        {
            State.Add(SetupStructText(GridItem->GetNormalizedLiveItemGrid()));
            if (bPlacement)
            {
                const auto Anchor = GridItem->GetOccupiedInventoryGridIndex();
                State.Add(FString::Printf(TEXT("Anchor=%d,%d"), Anchor.Column, Anchor.Row));
            }
        }
        if (bPlacement)
        {
            State.Add(FString::Printf(TEXT("Path=%s|Name=%s|Outer=%s|Custody=%s|Modified=%lld"),
                *Item->GetPathName(), *Item->GetName(), *GetPathNameSafe(Item->GetOuter()),
                *GetPathNameSafe(Item->GetInventoryManager()), Item->LastModifiedTime.GetTicks()));
            for (const int32 Slot : Item->GetOccupiedInventorySlotIDs())
                State.Add(TEXT("PublicSlot=") + FString::FromInt(Slot));
        }
        return FString::Join(State, TEXT("\n"));
    }

    FString SetupOtherState(UHorizonInventoryBaseManagerComponent* Inventory,
        const UHorizonInventoryItemInstance* Ignored) const
    {
        TArray<FString> State;
        State.Add(FString::Printf(TEXT("Manager=%s|Class=%s|Owner=%s|World=%s|Factory=%s|Slots=%d"),
            *Inventory->GetPathName(), *Inventory->GetClass()->GetPathName(),
            *GetPathNameSafe(Inventory->GetOwner()), *GetPathNameSafe(Inventory->GetWorld()),
            *GetPathNameSafe(Inventory->GetItemInstanceClass().Get()), Inventory->GetInventorySlotSize()));
        State.Add(SetupStructText(Inventory->GetInventoryCountPolicy()));
        State.Add(SetupStructText(Inventory->GetInventoryWeightPolicy()));
        State.Add(SetupStructText(Inventory->GetInventoryContainerReference()));
        if (const auto* Grid = Cast<UHorizonInventoryGridBasedManagerComponent>(Inventory))
            State.Add(SetupStructText(Grid->GetInventoryGridSize()));
        for (const auto& Slot : Inventory->GetInventoryItemSlotDatas())
        {
            const auto* Item = Slot.ItemInstance;
            State.Add(FString::Printf(TEXT("Slot=%d|Item=%s|Id=%s"), Slot.SlotID,
                !Item || Item == Ignored ? TEXT("Empty") : *GetPathNameSafe(Item),
                !Item || Item == Ignored ? TEXT("Empty") : *Item->GetInstanceId().ToString()));
        }
        TArray<UHorizonInventoryItemInstance*> Items;
        Inventory->GetItemInstances(Items);
        TArray<FString> ItemStates;
        for (const auto* Item : Items)
        {
            if (Item == Ignored) continue;
            FString Text = SetupItemState(Item, true);
            for (const int32 Slot : Inventory->GetInventoryItemPlacement(Item).OccupiedSlotIDs)
                Text += TEXT("\nManagerSlot=") + FString::FromInt(Slot);
            ItemStates.Add(MoveTemp(Text));
        }
        ItemStates.Sort();
        State.Append(ItemStates);
        return FString::Join(State, TEXT("\n"));
    }

    static bool ExactSetupResult(const FHorizonInventoryOperationResult& Result,
        EHorizonInventoryOperationType Operation, const FGuid& RequestId)
    {
        return RequestId.IsValid() && Result.OperationId == RequestId && Result.Operation == Operation &&
            Result.Status == EHorizonInventoryOperationStatus::Committed &&
            Result.Error == EHorizonInventoryOperationError::None && Result.RequestedAmount == 2 &&
            Result.AcceptedAmount == 2 && Result.RemainderAmount == 0 && Result.ItemDeltas.Num() == 1;
    }

    void RecordSetupResult(const TCHAR* Stage, const FHorizonInventoryOperationResult& Result)
    {
        Records.Add(FString::Printf(TEXT("SETUP_COMPATIBLE_RECEIPT|Stage=%s|InputAcceptance=0|Id=%s")
            TEXT("|Operation=%d|Status=%d|Error=%d|Requested=%d|Accepted=%d|Remainder=%d|Deltas=%d"),
            Stage, *Result.OperationId.ToString(), int32(Result.Operation), int32(Result.Status), int32(Result.Error),
            Result.RequestedAmount, Result.AcceptedAmount, Result.RemainderAmount, Result.ItemDeltas.Num()));
    }

    bool TailRejectObservedStep(const FString& Message)
    {
        FailWithPicture(Message);
        return false; // A predicate failure stays false even while failure-PNG completion is pending.
    }

    bool TailMovePointerChecked(FVector2D& Point, const TSet<FKey>& HeldButtons,
        const FModifierKeysState& Modifiers = FModifierKeysState())
    {
    #if PLATFORM_WINDOWS
        POINT NativeBefore{};
        if (!::GetCursorPos(&NativeBefore))
        {
            Records.Add(FString::Printf(TEXT("NATIVE_CURSOR|Stage=BeforeMove|Ok=0|Error=%lu"), ::GetLastError()));
            FailWithPicture(TEXT("Actual UE child native cursor is unavailable before input"));
            return false;
        }
        auto& Slate = FSlateApplication::Get();
        const FVector2D Previous = Slate.GetCursorPos();
        if (!RecordNativeCursorContext(TEXT("BeforeButtonMove"), Point, Previous))
        {
            FailWithPicture(TEXT("Actual UE child input desktop is unavailable before measured tail input"));
            return false;
        }
        if (Previous != FVector2D(NativeBefore.x, NativeBefore.y))
        {
            FailWithPicture(TEXT("Actual native and Slate pointers disagree before input"));
            return false;
        }
        // Native cursor pixels are integral. Quantize the measured center and re-hit-test the same control.
        Point = FVector2D(FMath::RoundToInt(Point.X), FMath::RoundToInt(Point.Y));
        Slate.SetCursorPos(Point);
        POINT NativeAfter{};
        const bool bNative = ::GetCursorPos(&NativeAfter) != 0;
        const DWORD NativeAfterError = bNative ? 0UL : ::GetLastError(); // Capture before subsequent Win32 calls.
        const FVector2D SlateAfter = Slate.GetCursorPos();
        if (!RecordNativeCursorContext(TEXT("AfterButtonMove"), Point, SlateAfter))
        {
            FailWithPicture(TEXT("Actual UE child input desktop became unavailable during measured tail input"));
            return false;
        }
        const bool bExact = bNative && FVector2D(NativeAfter.x, NativeAfter.y) == Point && SlateAfter == Point;
        Records.Add(FString::Printf(TEXT("NATIVE_CURSOR|Stage=AfterMove|Ok=%d|Native=%ld,%ld|Slate=%.3f,%.3f")
            TEXT("|MeasuredTarget=%.3f,%.3f|Exact=%d|Error=%lu"), bNative, NativeAfter.x, NativeAfter.y,
            SlateAfter.X, SlateAfter.Y, Point.X, Point.Y, bExact, NativeAfterError));
        if (!bExact)
        {
            FailWithPicture(TEXT("Actual UE child native cursor did not reach the measured input target"));
            return false;
        }
        Slate.ProcessMouseMoveEvent(FPointerEvent(FSlateApplication::CursorPointerIndex,
            Point, Previous, HeldButtons, EKeys::Invalid, 0, Modifiers), false); // Nonsynthetic routing.
        return true;
    #else
        FailWithPicture(TEXT("This frozen Windows acceptance adapter has no verified native cursor guard on this platform"));
        return false;
    #endif
    }

    bool TailPointerStillAt(const FVector2D& Point)
    {
    #if PLATFORM_WINDOWS
        const auto SlatePoint = FSlateApplication::Get().GetCursorPos();
        POINT NativePoint{};
        if (!RecordNativeCursorContext(TEXT("AfterButtonMove"), Point, SlatePoint) ||
            !::GetCursorPos(&NativePoint) || FVector2D(NativePoint.x, NativePoint.y) != Point || SlatePoint != Point)
            return TailRejectObservedStep(TEXT("Actual native/Slate pointer changed before releasing measured tail input"));
        return true;
    #else
        return TailRejectObservedStep(TEXT("No verified native release guard exists on this platform"));
    #endif
    }

    bool TailRequireActivePayload()
    {
        const auto* Operation = UWidgetBlueprintLibrary::GetDragDroppingContent();
        const auto* Payload = Operation ? Cast<UHorizonInventoryDragDropPayload>(Operation->Payload.Get()) : nullptr;
        if (!FSlateApplication::Get().IsDragDropping() || !Payload || !TailExpectedInventory.IsValid() ||
            !TailExpectedItem.IsValid() || Payload->InventoryManager.Get() != TailExpectedInventory.Get() ||
            Payload->ItemInstance.Get() != TailExpectedItem.Get() || Payload->InventorySlotID != TailExpectedSlot ||
            TailExpectedItem->GetOuter() != TailExpectedInventory.Get() ||
            TailExpectedItem->GetInventoryManager() != TailExpectedInventory.Get() ||
            !TailExpectedItem->GetOccupiedInventorySlotIDs().Contains(TailExpectedSlot))
            return TailRejectObservedStep(TEXT("Active typed drag payload does not match the exact measured source custody"));
        if (TailExpectedInventory.Get() == Manager.Get() && Panel.IsValid() && Panel->Overlay_Item)
            for (int32 Index = 0; Index < Panel->Overlay_Item->GetChildrenCount(); ++Index)
                if (Operation->DefaultDragVisual.Get() == Panel->Overlay_Item->GetChildAt(Index))
                    return TailRejectObservedStep(TEXT("Grid return drag borrowed a live overlay child as its visual"));
        RecordActualDragPayload(); // Existing diagnostic capture; assertion above is the acceptance contract.
        return true;
    }

    bool BindWarehouseFixture()
    {
        auto* GridView = Cast<UUserWidget>(WarehouseMenu->GetWidgetFromName(TEXT("WBP_InventoryView_GridBased")));
        Panel = GridView ? Cast<UHorizonInventoryGridBasedPanelWidget>(
            GridView->GetWidgetFromName(TEXT("WBP_InventoryPanel_GridBased"))) : nullptr;
        auto* SlotView = Cast<UUserWidget>(WarehouseMenu->GetWidgetFromName(TEXT("WBP_InventoryView_Warehouse")));
        auto* SlotPanel = SlotView ? Cast<UUserWidget>(SlotView->GetWidgetFromName(TEXT("WBP_InventoryPanel_SlotBased"))) : nullptr;
        WarehouseTiles = SlotPanel ? Cast<UHorizonTileView>(SlotPanel->GetWidgetFromName(TEXT("TileView_SlotBased"))) : nullptr;
        WarehouseManager = UHorizonInventorySlotBasedLibrary::GetInventoryManager(Controller->GetWorld()->GetGameState());
        AGameStateBase* GameState = Controller->GetWorld()->GetGameState();
        auto* ActualSlot = Cast<UHorizonInventorySlotBasedManagerComponent>(
            ReadObject(SlotView, TEXT("CachedInventoryManager")));
        auto* ActualGrid = Panel.IsValid() ? Panel->GetCachedInventoryManager() : nullptr;
        Records.Add(FString::Printf(TEXT("WAREHOUSE_BIND_VIEWS|Menu=%s|GridView=%s|GridViewClass=%s")
            TEXT("|Panel=%s|PanelClass=%s|SlotView=%s|SlotViewClass=%s|SlotPanel=%s|Tiles=%s"),
            *GetPathNameSafe(WarehouseMenu.Get()), *GetPathNameSafe(GridView),
            *GetPathNameSafe(GridView ? GridView->GetClass() : nullptr), *GetPathNameSafe(Panel.Get()),
            *GetPathNameSafe(Panel.IsValid() ? Panel->GetClass() : nullptr), *GetPathNameSafe(SlotView),
            *GetPathNameSafe(SlotView ? SlotView->GetClass() : nullptr),
            *GetPathNameSafe(SlotPanel), *GetPathNameSafe(WarehouseTiles.Get())));
        Records.Add(FString::Printf(TEXT("WAREHOUSE_BIND_MANAGERS|GameState=%s|ExpectedSlot=%s|ExpectedSlotClass=%s")
            TEXT("|ExpectedSlotOwner=%s|ViewSlotCache=%s|ViewSlotClass=%s|ViewSlotOwner=%s")
            TEXT("|ExpectedGrid=%s|PanelGridCache=%s|PanelGridOwner=%s|ViewGridCache=%s"),
            *GetPathNameSafe(GameState), *GetPathNameSafe(WarehouseManager.Get()),
            *GetPathNameSafe(WarehouseManager.IsValid() ? WarehouseManager->GetClass() : nullptr),
            *GetPathNameSafe(WarehouseManager.IsValid() ? WarehouseManager->GetOwner() : nullptr),
            *GetPathNameSafe(ActualSlot), *GetPathNameSafe(ActualSlot ? ActualSlot->GetClass() : nullptr),
            *GetPathNameSafe(ActualSlot ? ActualSlot->GetOwner() : nullptr), *GetPathNameSafe(Manager.Get()),
            *GetPathNameSafe(ActualGrid), *GetPathNameSafe(ActualGrid ? ActualGrid->GetOwner() : nullptr),
            *GetPathNameSafe(ReadObject(GridView, TEXT("CachedInventoryManager")))));
        Records.Add(FString::Printf(TEXT("WAREHOUSE_BIND_PREDICATES|PanelPresent=%d|PanelInWindow=%d|GridCacheSame=%d")
            TEXT("|TilesPresent=%d|TilesInWindow=%d|GameStatePresent=%d|ExpectedSlotPresent=%d|SlotOwnerSame=%d")
            TEXT("|ViewSlotCacheSame=%d|PendingRefresh=%d|ListObjects=%d|NaturalDraws=%d|Frame=%llu"),
            Panel.IsValid(), Panel.IsValid() && InWindow(Panel.Get()), ActualGrid == Manager.Get(),
            WarehouseTiles.IsValid(), WarehouseTiles.IsValid() && InWindow(WarehouseTiles.Get()),
            GameState != nullptr, WarehouseManager.IsValid(),
            WarehouseManager.IsValid() && WarehouseManager->GetOwner() == GameState,
            ActualSlot && ActualSlot == WarehouseManager.Get(),
            WarehouseTiles.IsValid() && WarehouseTiles->IsPendingRefresh(),
            WarehouseTiles.IsValid() ? WarehouseTiles->GetListItems().Num() : 0, StageDraws, GFrameCounter));
        if (WarehouseTiles.IsValid())
        {
            constexpr int32 MaxRecordedListObjects = 8;
            const auto& ListObjects = WarehouseTiles->GetListItems();
            for (int32 Index = 0; Index < FMath::Min(ListObjects.Num(), MaxRecordedListObjects); ++Index)
            {
                UObject* ListObject = ListObjects[Index];
                auto* Item = Cast<UHorizonInventoryItemInstance>(ReadObject(ListObject, TEXT("ItemInstance")));
                int32 Slot = INDEX_NONE;
                const bool bSlotRead = ReadSlot(ListObject, Slot);
                Records.Add(FString::Printf(TEXT("WAREHOUSE_BIND_LIST|Index=%d|Object=%s|Class=%s|Outer=%s")
                    TEXT("|SlotRead=%d|Slot=%d|Inventory=%s|ExpectedSlotSame=%d|Item=%s|ItemId=%s"),
                    Index, *GetPathNameSafe(ListObject),
                    *GetPathNameSafe(ListObject ? ListObject->GetClass() : nullptr),
                    *GetPathNameSafe(ListObject ? ListObject->GetOuter() : nullptr), bSlotRead, Slot,
                    *GetPathNameSafe(ReadObject(ListObject, TEXT("CachedInventoryManager"))),
                    ReadObject(ListObject, TEXT("CachedInventoryManager")) == WarehouseManager.Get(),
                    *GetPathNameSafe(Item), Item ? *Item->GetInstanceId().ToString() : TEXT("None")));
            }
            Records.Add(FString::Printf(TEXT("WAREHOUSE_BIND_LISTS|Count=%d|Truncated=%d"), ListObjects.Num(),
                FMath::Max(0, ListObjects.Num() - MaxRecordedListObjects)));
        }
        if (!Panel.IsValid() || !InWindow(Panel.Get()) || Panel->GetCachedInventoryManager() != Manager.Get() ||
            !WarehouseTiles.IsValid() || !InWindow(WarehouseTiles.Get()) || !WarehouseManager.IsValid() ||
            WarehouseManager->GetOwner() != Controller->GetWorld()->GetGameState())
        {
            FailWithPicture(TEXT("Normal Warehouse views did not bind the existing ")
                TEXT("PlayerState Grid and GameState Slot managers"));
            return false;
        }
        bool bBound = false;
        for (UObject* ItemObject : WarehouseTiles->GetListItems())
            bBound |= ReadObject(ItemObject, TEXT("CachedInventoryManager")) == WarehouseManager.Get();
        if (!bBound)
        {
            FailWithPicture(TEXT("Warehouse live list objects do not reference the existing GameState Slot manager"));
            return false;
        }
        Records.Add(TEXT("WAREHOUSE_BIND|Grid=") + Manager->GetPathName() + TEXT("|Slot=") + WarehouseManager->GetPathName() +
            TEXT("|SlotClass=") + WarehouseManager->GetClass()->GetPathName() + TEXT("|ConfiguredItemClass=") +
            GetPathNameSafe(WarehouseManager->GetItemInstanceClass().Get()) + TEXT("|NewManager=0|NewUI=0"));
        WarehouseSourceSlot = WarehouseManager->FindFirstFreeInventorySlotID();
        if (WarehouseSourceSlot == INDEX_NONE) return !Fail(TEXT("Existing Warehouse has no free slot for the bounded owned fixture"));
        FHorizonInventoryOperationRequest AddRequest;
        AddRequest.OperationId = FGuid::NewGuid();
        AddRequest.Operation = EHorizonInventoryOperationType::Add;
        AddRequest.ItemDefinition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("HealingPotion01")));
        AddRequest.Amount = 2;
        AddRequest.AmountPolicy = EHorizonInventoryAmountPolicy::AllOrNothing;
        AddRequest.TargetAnchorSlotID = WarehouseSourceSlot;
        AddRequest.bPreferExistingStacks = false;
        const auto Added = WarehouseManager->SubmitInventoryOperation(AddRequest);
        RecordSetupResult(TEXT("AddOriginalWarehousePotion"), Added);
        if (!ExactSetupResult(Added, EHorizonInventoryOperationType::Add, AddRequest.OperationId))
            return !Fail(TEXT("Public Warehouse fixture Add of two potions did not commit one exact typed result"));
        for (const auto& Delta : Added.ItemDeltas)
            if (!Delta.BeforeInventory && Delta.AfterInventory == WarehouseManager.Get() && Delta.AfterAmount == 2)
                WarehousePotion = Delta.Item;
        if (!WarehousePotion.IsValid() || WarehousePotion->GetInventoryManager() != WarehouseManager.Get() ||
            WarehousePotion->GetGameItemAmount() != 2 || WarehousePotion->GetOuter() != WarehouseManager.Get() ||
            Added.ItemDeltas[0].ItemInstanceId != WarehousePotion->GetInstanceId() ||
            Added.ItemDeltas[0].BeforeAmount != 0 || !Added.ItemDeltas[0].BeforeSlotIDs.IsEmpty() ||
            Added.ItemDeltas[0].AfterAnchorSlotID != WarehouseSourceSlot ||
            Added.ItemDeltas[0].AfterSlotIDs != TArray<int32>{WarehouseSourceSlot} ||
            WarehouseManager->GetInventoryItemPlacement(WarehousePotion.Get()).OccupiedSlotIDs !=
                Added.ItemDeltas[0].AfterSlotIDs ||
            WarehousePotion->GetOccupiedInventorySlotIDs() != Added.ItemDeltas[0].AfterSlotIDs)
            return !Fail(TEXT("Public Warehouse fixture did not create one owned two-potion stack"));
        WarehouseSourceSlot = WarehouseManager->GetInventorySlotID(WarehousePotion.Get());
        FixtureIds.AddUnique(WarehousePotion->GetInstanceId());
        Records.Add(FString::Printf(TEXT("SETUP_WAREHOUSE_ITEM|Operation=PublicAdd|Id=%s|Object=%s|Class=%s|Slot=%d|Amount=2"),
            *WarehousePotion->GetInstanceId().ToString(), *WarehousePotion->GetPathName(),
            *WarehousePotion->GetClass()->GetPathName(), WarehouseSourceSlot));
        if (!Cast<UHorizonInventoryGridBasedItemInstance>(WarehousePotion.Get()))
            return !Fail(TEXT("Original GameState Warehouse factory produced a non-Grid item; ")
                TEXT("source substitution is forbidden"));
        WarehouseReceiptHandle = WarehouseManager->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult& Result) { WarehouseReceipts.Add(Result); });
        GridReceiptHandle = Manager->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult& Result) { GridReceipts.Add(Result); });
        return true;
    }

    UHorizonListViewItemWidget* FindWarehouseEntry(int32 Slot) const
    {
        if (!WarehouseTiles.IsValid()) return nullptr;
        for (auto* Entry : WarehouseTiles->GetDisplayedEntryWidgets())
        {
            auto* ItemEntry = Cast<UHorizonListViewItemWidget>(Entry);
            int32 EntrySlot = INDEX_NONE;
            UObject* ItemObject = ItemEntry ? ItemEntry->GetListItem() : nullptr;
            if (ReadSlot(ItemObject, EntrySlot) && EntrySlot == Slot &&
                ReadObject(ItemObject, TEXT("CachedInventoryManager")) == WarehouseManager.Get()) return ItemEntry;
        }
        return nullptr;
    }

    bool EntryMatchesOwnedPotion(UHorizonListViewItemWidget* Entry) const
    {
        UObject* ItemObject = IsValid(Entry) ? Entry->GetListItem() : nullptr;
        return ItemObject && ReadObject(ItemObject, TEXT("ItemInstance")) == WarehousePotion.Get() &&
            Entry->GetCachedWidget().IsValid() &&
            Entry->GetCachedWidget()->GetTickSpaceGeometry().GetLocalSize().GetMin() > 0;
    }

    bool MeasureExactHit(UWidget* Target, FVector2D& Point)
    {
        if (!Target || !Target->GetIsEnabled() || !InWindow(Target)) return false;
        const FGeometry& Geometry = Target->GetCachedWidget()->GetTickSpaceGeometry();
        if (Geometry.GetLocalSize().GetMin() <= 0) return false;
        Point = Geometry.LocalToAbsolute(Geometry.GetLocalSize() * 0.5);
        auto& Slate = FSlateApplication::Get();
        const FWidgetPath Hit = Slate.LocateWindowUnderMouse(Point, Slate.GetInteractiveTopLevelWindows());
        RecordInputGeometry(Target, Point, Hit);
        return Hit.ContainsWidget(Target->GetCachedWidget().Get());
    }

    void MoveRightPointer(const FVector2D& Point)
    {
        auto& Slate = FSlateApplication::Get();
        const FVector2D Previous = Slate.GetCursorPos();
        Slate.SetCursorPos(Point);
        const bool bHandled = Slate.ProcessMouseMoveEvent(
            FPointerEvent(FSlateApplication::CursorPointerIndex,
                Point, Previous, {EKeys::RightMouseButton}, EKeys::Invalid, 0, {}), false);
        Records.Add(FString::Printf(TEXT("DRAG|Stage=Move|Point=%.3f,%.3f|Handled=%d|SlateDragDropping=%d|Frame=%llu"),
            Point.X, Point.Y, bHandled, Slate.IsDragDropping(), GFrameCounter));
    }

    bool BeginWarehouseDrag()
    {
        const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(WarehousePotion.Get());
        FHorizonInventoryGridBasedItemGrid Footprint, CanonicalFootprint;
        if (!IsValid(GridItem) ||
            !WarehouseManager.IsValid() || !Panel.IsValid() || Panel->GetCachedInventoryManager() != Manager.Get() ||
            GridItem->GetOuter() != WarehouseManager.Get() || GridItem->GetInventoryManager() != WarehouseManager.Get() ||
            !WarehouseManager->ContainItemInstance(WarehousePotion.Get()) || GridItem->GetGameItemAmount() != 2 ||
            !GridItem->GetOccupiedInventorySlotIDs().Contains(WarehouseSourceSlot) ||
            !UHorizonInventoryGridBasedLibrary::GetLiveItemGrid(GridItem, Footprint) ||
            !UHorizonInventoryGridBasedLibrary::NormalizeItemGrid(Footprint, CanonicalFootprint) ||
            Footprint.SizeMode != EHorizonInventoryGridBasedSizeMode::ExplicitSlotID ||
            Footprint.SizeMode != CanonicalFootprint.SizeMode ||
            Footprint.Size.Column != CanonicalFootprint.Size.Column ||
            Footprint.Size.Row != CanonicalFootprint.Size.Row ||
            Footprint.ExplicitSlotIDs != CanonicalFootprint.ExplicitSlotIDs)
            return FailWithPicture(TEXT("Original Warehouse factory item is not a valid owned Grid subtype ")
                TEXT("with a public resolved footprint; mass rejection cannot be established"));
        const auto GridSize = Manager->GetInventoryGridSize();
        if (GridSize.Column <= 0 || GridSize.Row <= 0 || Manager->GetInventorySlotSize() > 1024)
            return FailWithPicture(TEXT("Normal Grid geometry is absent or outside the bounded input fixture"));
        TArray<int32> CandidateSlots;
        for (int32 Anchor = 0; Anchor < Manager->GetInventorySlotSize(); ++Anchor)
        {
            CandidateSlots.Reset();
            if (!UHorizonInventoryGridBasedLibrary::GetCandidateItemGridInventorySlotIDs(GridSize,
                FHorizonInventoryGridBasedGridIndex(Anchor % GridSize.Column, Anchor / GridSize.Column),
                Footprint, CandidateSlots)) continue;
            bool bEmpty = !CandidateSlots.IsEmpty();
            for (int32 Slot : CandidateSlots) bEmpty &= Manager->GetItemInstanceBySlotID(Slot) == nullptr;
            if (bEmpty) { WarehouseTargetSlot = Anchor; break; }
        }
        if (WarehouseTargetSlot == INDEX_NONE)
            return FailWithPicture(TEXT("Two-potion fixture has no geometrically fitting empty Grid placement"));
        DragTarget = Panel->GetGridSlotWidget(WarehouseTargetSlot);
        if (!MeasureExactHit(WarehouseEntry.Get(), DragStart) || !MeasureExactHit(DragTarget.Get(), DragEnd))
            return FailWithPicture(TEXT("Warehouse source or empty Grid destination is blocked in desktop hit testing"));
        SourceBeforeReject = Projection(WarehouseManager.Get());
        GridBeforeReject = Projection(Manager.Get());
        SourceRecipeBeforeReject = SetupOtherState(WarehouseManager.Get(), nullptr);
        GridRecipeBeforeReject = SetupOtherState(Manager.Get(), nullptr);
        TailExpectedInventory = WarehouseManager.Get();
        TailExpectedItem = WarehousePotion.Get();
        TailExpectedSlot = WarehouseSourceSlot;
        WarehouseReceipts.Reset();
        GridReceipts.Reset();
        Records.Add(FString::Printf(TEXT("DRAG_SETUP|SourceId=%s|SourceSlot=%d|TargetSlot=%d|FootprintCells=%d")
            TEXT("|SourceAmount=2|GridBefore=4000000|Incoming=2000000|WouldBe=6000000|Limit=5000000|GeometryFits=1"),
            *WarehousePotion->GetInstanceId().ToString(), WarehouseSourceSlot, WarehouseTargetSlot,
            CandidateSlots.Num()));
        if (!TailMovePointerChecked(DragStart, {})) return bFinished;
        auto& Slate = FSlateApplication::Get();
        const auto SourceHit = Slate.LocateWindowUnderMouse(DragStart, Slate.GetInteractiveTopLevelWindows());
        if (!WarehouseEntry.IsValid() || !SourceHit.ContainsWidget(WarehouseEntry->GetCachedWidget().Get()))
            return FailWithPicture(TEXT("Integral native source no longer hits the measured Warehouse entry"));
        bRightHeld = true;
        DragFrame = GFrameCounter;
        const bool bHandled = Slate.ProcessMouseButtonDownEvent(Window.Pin()->GetNativeWindow(),
            FPointerEvent(FSlateApplication::CursorPointerIndex,
                DragStart, DragStart, {EKeys::RightMouseButton}, EKeys::RightMouseButton, 0, {}));
        Records.Add(FString::Printf(TEXT("DRAG|Stage=Down|Key=RightMouseButton|Handled=%d|Frame=%llu"), bHandled, GFrameCounter));
        if (!bHandled) return FailWithPicture(TEXT("Live Warehouse entry did not handle right-button down"));
        MoveTo(EGridUIPhase::WarehouseDragActivate);
        return false;
    }

    FString Projection(UHorizonInventoryBaseManagerComponent* Inventory) const
    {
        TArray<FString> State;
        const auto& Count = Inventory->GetInventoryCountPolicy();
        const auto& Policy = Inventory->GetInventoryWeightPolicy();
        const auto Weight = Inventory->QueryInventoryWeight();
        State.Add(FString::Printf(TEXT("Manager=%s|Slots=%d|Free=%d|Occupied=%d|Count=%d,%lld")
            TEXT("|WeightPolicy=%d,%d,%lld,%d,%d,%d|Weight=%d,%lld,%lld,%lld,%d,%s,%s"),
            *Inventory->GetPathName(), Inventory->GetInventorySlotSize(), Inventory->GetNumFreeInventorySlot(),
            Inventory->GetNumOccupiedInventorySlot(), Count.bHasLimit, Count.MaxOccupiedCells,
            Policy.bEnabled, Policy.bHasLimit, Policy.MaxWeightUnits, int32(Policy.EquippedWeightPolicy),
            Policy.bCountContainerShell, Policy.bCountContainerContents, int32(Weight.Status), Weight.CurrentWeightUnits,
            Weight.MaxWeightUnits, Weight.RemainingWeightUnits, Weight.bHasLimit,
            *Weight.OffendingItemInstanceId.ToString(), *Weight.OffendingContainerKey.ToString()));
        if (const auto* Grid = Cast<UHorizonInventoryGridBasedManagerComponent>(Inventory))
            State.Add(FString::Printf(TEXT("Grid=%d,%d"), Grid->GetInventoryGridSize().Column, Grid->GetInventoryGridSize().Row));
        for (const auto& Slot : Inventory->GetInventoryItemSlotDatas())
            State.Add(FString::Printf(TEXT("Slot=%d|Item=%s|Id=%s"), Slot.SlotID, *GetPathNameSafe(Slot.ItemInstance),
                Slot.ItemInstance ? *Slot.ItemInstance->GetInstanceId().ToString() : TEXT("Empty")));
        TArray<UHorizonInventoryItemInstance*> Items;
        Inventory->GetItemInstances(Items);
        TArray<FString> ItemStates;
        for (const auto* Item : Items)
        {
            FString Data;
            const FHorizonGameItemData ItemData = Item->GetGameItemData();
            FHorizonGameItemData::StaticStruct()->ExportText(Data, &ItemData, nullptr, nullptr, PPF_None, nullptr);
            TArray<FString> ManagerSlots, PublicSlots;
            for (int32 Slot : Inventory->GetInventoryItemPlacement(Item).OccupiedSlotIDs) ManagerSlots.Add(FString::FromInt(Slot));
            for (int32 Slot : Item->GetOccupiedInventorySlotIDs()) PublicSlots.Add(FString::FromInt(Slot));
            FString GridState;
            if (const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item))
            {
                const auto Grid = GridItem->GetNormalizedLiveItemGrid();
                FHorizonInventoryGridBasedItemGrid::StaticStruct()->ExportText(GridState, &Grid, nullptr, nullptr, PPF_None, nullptr);
                const auto Anchor = GridItem->GetOccupiedInventoryGridIndex();
                GridState += FString::Printf(TEXT("|Anchor=%d,%d"), Anchor.Column, Anchor.Row);
            }
            ItemStates.Add(FString::Printf(TEXT("Id=%s|Object=%s|Class=%s|Outer=%s|Custody=%s|Name=%s|Data=%s")
                TEXT("|ManagerSlots=%s|PublicSlots=%s|Grid=%s|Created=%lld|Modified=%lld"),
                *Item->GetInstanceId().ToString(), *Item->GetPathName(), *Item->GetClass()->GetPathName(),
                *GetPathNameSafe(Item->GetOuter()), *GetPathNameSafe(Item->GetInventoryManager()), *Item->GetName(),
                *Data, *FString::Join(ManagerSlots, TEXT(",")), *FString::Join(PublicSlots, TEXT(",")), *GridState,
                Item->CreatedTime.GetTicks(), Item->LastModifiedTime.GetTicks()));
        }
        ItemStates.Sort();
        State.Append(ItemStates);
        return FString::Join(State, TEXT("\n"));
    }

    bool VerifyWarehouseRejection()
    {
        const FText Expected = FText::Format(NSLOCTEXT("HorizonInventoryGridBasedPanelWidget", "OperationReason", "{0}: {1}"),
            NSLOCTEXT("HorizonInventoryGridBasedPanelWidget", "OperationRejected", "Rejected"),
            StaticEnum<EHorizonInventoryOperationError>()->GetDisplayNameTextByValue(
                int64(EHorizonInventoryOperationError::WeightCapacityExceeded)));
        const FString SourceAfter = Projection(WarehouseManager.Get());
        const FString GridAfter = Projection(Manager.Get());
        const bool bRecipe = SourceRecipeBeforeReject == SetupOtherState(WarehouseManager.Get(), nullptr) &&
            GridRecipeBeforeReject == SetupOtherState(Manager.Get(), nullptr);
        const bool bProjection = SourceBeforeReject == SourceAfter && GridBeforeReject == GridAfter;
        if (!bProjection)
        {
            // One bounded excerpt identifies the first changed field without flooding the execution report.
            const auto RecordDifference = [this](const TCHAR* Name, const FString& Before, const FString& After)
            {
                int32 First = 0;
                while (First < FMath::Min(Before.Len(), After.Len()) && Before[First] == After[First]) ++First;
                Records.Add(FString::Printf(TEXT("PROJECTION_DIFFERENCE|Manager=%s|FirstChangedOffset=%d")
                    TEXT("|BeforeChars=%d|AfterChars=%d|BeforeExcerpt=%s|AfterExcerpt=%s"),
                    Name, First, Before.Len(), After.Len(),
                    *Before.Mid(FMath::Max(0, First - 80), 240).Replace(TEXT("\n"), TEXT(";")),
                    *After.Mid(FMath::Max(0, First - 80), 240).Replace(TEXT("\n"), TEXT(";"))));
            };
            if (SourceBeforeReject != SourceAfter) RecordDifference(TEXT("Warehouse"), SourceBeforeReject, SourceAfter);
            if (GridBeforeReject != GridAfter) RecordDifference(TEXT("Grid"), GridBeforeReject, GridAfter);
        }
        // The TileView can recycle the source widget when the drag ends. Verify the realized row's binding.
        auto* CurrentEntry = FindWarehouseEntry(WarehouseSourceSlot);
        FVector2D CurrentEntryPoint;
        const bool bEntry = EntryMatchesOwnedPotion(CurrentEntry) && MeasureExactHit(CurrentEntry, CurrentEntryPoint);
        Records.Add(FString::Printf(TEXT("WAREHOUSE_REJECT_ENTRY|Previous=%s|Current=%s|SameWidget=%d|HitMeasured=%d"),
            *GetPathNameSafe(WarehouseEntry.Get()), *GetPathNameSafe(CurrentEntry),
            CurrentEntry == WarehouseEntry.Get(), bEntry));
        const bool bFeedback = Panel->GetOperationFeedbackText().EqualTo(Expected) &&
            Panel->TextBlock_OperationFeedback && Panel->TextBlock_OperationFeedback->GetText().EqualTo(Expected);
        const bool bNoGhost = !FSlateApplication::Get().IsDragDropping();
        Records.Add(FString::Printf(TEXT("WAREHOUSE_REJECT|ProjectionUnchanged=%d|SourceAmount=%d|Custody=%s")
            TEXT("|GridWeight=%lld|SourceEntryPresentAndPainted=%d|SourceReceipts=%d|GridReceipts=%d")
            TEXT("|NoSlateGhost=%d|TypedFeedbackMatches=%d|Feedback=%s|ActualDragInput=1"),
            bProjection, WarehousePotion->GetGameItemAmount(), *GetPathNameSafe(WarehousePotion->GetInventoryManager()),
            Manager->QueryInventoryWeight().CurrentWeightUnits, bEntry, WarehouseReceipts.Num(), GridReceipts.Num(),
            bNoGhost, bFeedback, *Panel->GetOperationFeedbackText().ToString()));
        Records.Add(FString::Printf(TEXT("WAREHOUSE_REJECT_RECIPE|DefinitionIntrinsicsFactoryPoliciesUnchanged=%d"), bRecipe));
        if (!bProjection || !bRecipe || !bEntry || !bFeedback || !bNoGhost || WarehouseReceipts.Num() != 0 || GridReceipts.Num() != 0 ||
            WarehousePotion->GetGameItemAmount() != 2 || !GridMatches(4000000))
        {
            FailWithPicture(TEXT("Actual Warehouse overweight drag failed projection, receipt, live-entry, ghost, or feedback invariants"));
            return false;
        }
        Record(TEXT("WarehouseOverweightRejected4kg"));
        return true;
    }

    bool BeginWarehouseReturnDrag()
    {
        TArray<UHorizonInventoryItemInstance*> Items;
        Manager->GetItemInstances(Items);
        const FDataRegistryId PotionDefinition(FName(TEXT("DR_GameItem")), FName(TEXT("HealingPotion01")));
        auto** Potion = Items.FindByPredicate([&](const UHorizonInventoryItemInstance* Item)
        {
            return IsValid(Item) && FixtureIds.Contains(Item->GetInstanceId()) && Item->GetGameItemAmount() > 0 &&
                Item->GetGameItemDefinition().RegistryId == PotionDefinition;
        });
        if (!Potion)
            return FailWithPicture(TEXT("The bound Grid has no owned positive-quantity potion for the return drag"));
        auto* Item = *Potion;
        const int32 SourceSlot = Manager->GetInventorySlotID(Item);
        auto* SourceEntry = Panel->GetGridSlotWidget(SourceSlot);
        WarehouseReturnSlot = WarehouseManager->FindFirstFreeInventorySlotID();
        DragTarget = FindWarehouseEntry(WarehouseReturnSlot);
        if (SourceSlot == INDEX_NONE || WarehouseReturnSlot == INDEX_NONE ||
            !IsValid(SourceEntry) || !DragTarget.IsValid() || !MeasureExactHit(SourceEntry, DragStart))
            return FailWithPicture(TEXT("Could not resolve the potion Grid cell and a live empty Warehouse row"));

        ReturnItemId = Item->GetInstanceId();
        ReturnAmount = Item->GetGameItemAmount();
        ReturnExpectedWeight = Manager->QueryInventoryWeight().CurrentWeightUnits - int64(ReturnAmount) * 1000000;
        GridBeforeReturn = SetupOtherState(Manager.Get(), Item);
        WarehouseBeforeReturn = SetupOtherState(WarehouseManager.Get(), nullptr);
        TailExpectedInventory = Manager.Get();
        TailExpectedItem = Item;
        TailExpectedSlot = SourceSlot;
        bReturningToWarehouse = true;

        if (!TailMovePointerChecked(DragStart, {})) return bFinished;
        auto& Slate = FSlateApplication::Get();
        const auto Hit = Slate.LocateWindowUnderMouse(DragStart, Slate.GetInteractiveTopLevelWindows());
        if (!Hit.ContainsWidget(SourceEntry->GetCachedWidget().Get()))
            return FailWithPicture(TEXT("Integral native source no longer hits the measured Grid cell"));
        bRightHeld = true;
        DragFrame = GFrameCounter;
        const bool bHandled = Slate.ProcessMouseButtonDownEvent(Window.Pin()->GetNativeWindow(),
            FPointerEvent(FSlateApplication::CursorPointerIndex,
                DragStart, DragStart, {EKeys::RightMouseButton}, EKeys::RightMouseButton, 0, {}));
        if (!bHandled) return FailWithPicture(TEXT("The live Grid cell did not handle right-button down"));
        MoveTo(EGridUIPhase::WarehouseDragActivate);
        return false;
    }

    bool VerifyWarehouseReturn()
    {
        auto* Returned = WarehouseManager->GetItemInstanceBySlotID(WarehouseReturnSlot);
        const bool bCustody = IsValid(Returned) && Returned->GetInstanceId() == ReturnItemId &&
            Returned->GetGameItemAmount() == ReturnAmount && Returned->GetOuter() == WarehouseManager.Get() &&
            Returned->GetInventoryManager() == WarehouseManager.Get() &&
            WarehouseManager->GetInventoryItemPlacement(Returned).OccupiedSlotIDs == TArray<int32>{WarehouseReturnSlot} &&
            Manager->GetItemInstanceBySlotID(TailExpectedSlot) == nullptr;
        const bool bOtherState = bCustody && GridBeforeReturn == SetupOtherState(Manager.Get(), nullptr) &&
            WarehouseBeforeReturn == SetupOtherState(WarehouseManager.Get(), Returned);
        const auto* Receipt = GridReceipts.Num() == 1 ? &GridReceipts[0] : nullptr;
        const bool bReceipt = Receipt && WarehouseReceipts.IsEmpty() && Receipt->OperationId.IsValid() &&
            Receipt->Operation == EHorizonInventoryOperationType::Move &&
            Receipt->Status == EHorizonInventoryOperationStatus::Committed &&
            Receipt->Error == EHorizonInventoryOperationError::None && Receipt->RequestedAmount == ReturnAmount &&
            Receipt->AcceptedAmount == ReturnAmount && Receipt->RemainderAmount == 0 && Receipt->ItemDeltas.Num() == 1 &&
            Receipt->ItemDeltas[0].ItemInstanceId == ReturnItemId &&
            Receipt->ItemDeltas[0].AfterAnchorSlotID == WarehouseReturnSlot;
        const FText Expected = NSLOCTEXT("HorizonInventoryGridBasedPanelWidget", "OperationCommitted", "Committed");
        const bool bFeedback = Panel->GetOperationFeedbackText().EqualTo(Expected) &&
            Panel->TextBlock_OperationFeedback && Panel->TextBlock_OperationFeedback->GetText().EqualTo(Expected);
        const bool bNoGhost = !FSlateApplication::Get().IsDragDropping();
        const bool bWeight = GridMatches(ReturnExpectedWeight);
        Records.Add(FString::Printf(TEXT("WAREHOUSE_RETURN|Id=%s|Slot=%d|Amount=%d|Operation=%s|Receipts=%d")
            TEXT("|Custody=%d|OtherState=%d|Weight=%d|NoSlateGhost=%d|TypedFeedbackMatches=%d|Feedback=%s"),
            *ReturnItemId.ToString(), WarehouseReturnSlot, ReturnAmount,
            Receipt ? *Receipt->OperationId.ToString() : TEXT(""), GridReceipts.Num(),
            bCustody, bOtherState, bWeight, bNoGhost, bFeedback, *Panel->GetOperationFeedbackText().ToString()));
        bWarehouseReturnPassed = bCustody && bOtherState && bReceipt && bFeedback && bNoGhost && bWeight;
        if (!bWarehouseReturnPassed)
        {
            FailWithPicture(TEXT("Grid return did not update the Warehouse row and Grid footer from one typed commit"));
            return false;
        }
        Record(TEXT("WarehouseReturnCommitted"));
        return true;
    }

    void ReleaseMouse()
    {
        if (!bMouseHeld || !FSlateApplication::IsInitialized()) return;
        const bool bHandled = FSlateApplication::Get().ProcessMouseButtonUpEvent(
            FPointerEvent(0, MousePoint, MousePoint, {}, EKeys::LeftMouseButton, 0, {}));
        Records.Add(FString::Printf(TEXT("INPUT|UpHandled=%d|Frame=%llu"), bHandled, GFrameCounter));
        bMouseHeld = false;
    }

    bool PrepareFixture()
    {
        Manager = UHorizonInventoryGridBasedLibrary::GetInventoryManager(Controller->PlayerState);
        if (!Manager.IsValid() || Manager->GetOwner() != Controller->PlayerState ||
            Panel->GetCachedInventoryManager() != Manager.Get())
            return !Fail(TEXT("Visible Grid is not bound to the normal local PlayerState Grid"));
        const auto& Policy = Manager->GetInventoryWeightPolicy();
        const auto Weight = Manager->QueryInventoryWeight();
        if (!Policy.bEnabled || !Policy.bHasLimit || Policy.MaxWeightUnits != 5000000 ||
            Policy.EquippedWeightPolicy != EHorizonInventoryEquippedWeightPolicy::Count ||
            Weight.Status != EHorizonInventoryWeightQueryStatus::Valid || Weight.CurrentWeightUnits != 0)
            return !Fail(TEXT("Actual empty Grid does not expose the intended enabled 5 kg Count policy"));
        CountBefore = Manager->GetInventoryCountPolicy();
        Record(TEXT("GridEmpty5kg"));
        const TPair<FName, int64> Rows[] = {{TEXT("HealingPotion01"), 1000000},
            {TEXT("Arrow_Wooden_Fire"), 250000}, {TEXT("Blade_BlackKnight"), 2000000}};
        for (const auto& Expected : Rows)
        {
            FHorizonGameItemDefinition Definition;
            Definition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), Expected.Key);
            const auto* Row = Definition.GetGameItemTableRow();
            const FHorizonInventoryWeightTableRowFragment* Fragment = nullptr;
            bool bDuplicate = false;
            if (Row) for (const auto& Entry : Row->InventoryDataFragments)
            {
                if (const auto* Candidate = Entry.GetPtr<FHorizonInventoryWeightTableRowFragment>())
                { bDuplicate |= Fragment != nullptr; Fragment = Candidate; }
            }
            if (!Fragment || bDuplicate || Fragment->UnitWeightUnits != Expected.Value)
                return !Fail(FString::Printf(TEXT("Actual DR_GameItem:%s lacks unique intended weight %lld"),
                    *Expected.Key.ToString(), Expected.Value));
        }
        return Add(TEXT("HealingPotion01")) && Add(TEXT("Blade_BlackKnight"));
    }

    bool Add(const TCHAR* Row)
    {
        FHorizonInventoryOperationRequest Request;
        Request.ItemDefinition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(Row));
        const auto Result = Manager->SubmitInventoryOperation(Request);
        if (!Result.IsCommitted()) return !Fail(TEXT("Bounded public fixture Add failed: ") + FString(Row));
        for (const auto& Delta : Result.ItemDeltas)
            if (Delta.AfterInventory == Manager.Get()) FixtureIds.AddUnique(Delta.ItemInstanceId);
        return true;
    }

    bool GridMatches(int64 Current)
    {
        if (!Panel.IsValid() || Panel->GetCachedInventoryManager() != Manager.Get() || !InWindow(Panel.Get()) ||
            !Panel->TextBlock_WeightSummary || !Panel->TextBlock_OperationFeedback || !Panel->UniformGridPanel_Slot)
            return false;
        if (FindVisible(Panel->GetClass()) != Panel.Get() || !InWindow(Panel->TextBlock_WeightSummary)) return false;
        const auto Weight = Manager->QueryInventoryWeight();
        return Weight.Status == EHorizonInventoryWeightQueryStatus::Valid && Weight.CurrentWeightUnits == Current &&
            Weight.MaxWeightUnits == 5000000 && Weight.RemainingWeightUnits == 5000000 - Current &&
            Panel->TextBlock_WeightSummary->GetText().EqualTo(Panel->QueryWeightSummaryText()) &&
            Panel->UniformGridPanel_Slot->GetCachedGeometry().GetLocalSize().GetMin() > 0 &&
            Panel->TextBlock_WeightSummary->GetCachedGeometry().GetLocalSize().GetMin() > 0;
    }

    bool GridRendered(int64 Current)
    {
        if (!GridMatches(Current)) { ReadyWeight = INDEX_NONE; return false; }
        if (ReadyWeight != Current)
        {
            ReadyWeight = Current;
            StageFrame = GFrameCounter;
            StageDraws = 0;
            return false;
        }
        return Rendered();
    }

    bool Rendered() const { return StageDraws >= 2 && GFrameCounter > StageFrame; }
    void MoveTo(EGridUIPhase Next)
    {
        Phase = Next;
        StageFrame = GFrameCounter;
        StageDraws = 0;
        ReadyWeight = INDEX_NONE;
        Deadline = FPlatformTime::Seconds() + 45.0;
    }

    void Record(const TCHAR* Stage)
    {
        const FIntPoint Size = Viewport->Viewport->GetSizeXY();
        const float Dpi = UWidgetLayoutLibrary::GetViewportScale(Controller.Get());
        const auto Weight = Manager.IsValid() ? Manager->QueryInventoryWeight() : FHorizonInventoryWeightQueryResult();
        Records.Add(FString::Printf(TEXT("STAGE|Name=%s|Map=%s|Viewport=%dx%d|ViewportDPI=%.6f|WindowDPI=%.6f")
            TEXT("|NaturalDraws=%d|Frame=%llu|Manager=%s|ManagerClass=%s|Owner=%s")
            TEXT("|WeightStatus=%d|Current=%lld|Max=%lld|Remaining=%lld"),
            Stage, *MapName(), Size.X, Size.Y, Dpi, Window.Pin()->GetDPIScaleFactor(), StageDraws, GFrameCounter,
            *GetPathNameSafe(Manager.Get()), *GetPathNameSafe(Manager.IsValid() ? Manager->GetClass() : nullptr),
            *GetPathNameSafe(Manager.IsValid() ? Manager->GetOwner() : nullptr),
            int32(Weight.Status), Weight.CurrentWeightUnits, Weight.MaxWeightUnits, Weight.RemainingWeightUnits));
        if (FCString::Strcmp(Stage, TEXT("GridSeed3kg")) == 0) RecordRuntimeContext();
    }

    void RecordComponentContext(const TCHAR* Context, AActor* Actor, APawn* Pawn, bool bCollisionOnly)
    {
        TArray<UActorComponent*> Components;
        Actor->GetComponents(Components);
        constexpr int32 MaxRecordedComponents = 32;
        int32 Recorded = 0;
        bool bTruncated = false;
        for (const auto* Component : Components)
        {
            if (!Component) continue;
            const auto* Scene = Cast<USceneComponent>(Component);
            const auto* Primitive = Cast<UPrimitiveComponent>(Component);
            if (bCollisionOnly && (!Primitive || (Primitive->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
                !Primitive->GetGenerateOverlapEvents()))) continue;
            if (Recorded == MaxRecordedComponents) { bTruncated = true; break; }
            ++Recorded;
            Records.Add(FString::Printf(TEXT("CONTEXT_COMPONENT|Context=%s|Actor=%s|Name=%s|Class=%s|Scene=%d"),
                Context, *Actor->GetPathName(), *Component->GetName(), *Component->GetClass()->GetPathName(), Scene != nullptr));
            if (Scene)
            {
                const FVector Location = Scene->GetComponentLocation();
                Records.Add(FString::Printf(TEXT("CONTEXT_COMPONENT_LOCATION|Context=%s|Name=%s|Location=%.3f,%.3f,%.3f"),
                    Context, *Component->GetName(), Location.X, Location.Y, Location.Z));
            }
            if (Primitive)
            {
                const FVector Extent = Primitive->Bounds.BoxExtent;
                Records.Add(FString::Printf(TEXT("CONTEXT_COLLISION|Context=%s|Name=%s|CollisionEnabled=%d")
                    TEXT("|GenerateOverlapEvents=%d|WorldAABBExtent=%.3f,%.3f,%.3f|PawnPresent=%d|OverlappingPawn=%d"),
                    Context, *Component->GetName(), int32(Primitive->GetCollisionEnabled()),
                    Primitive->GetGenerateOverlapEvents(), Extent.X, Extent.Y, Extent.Z,
                    Pawn != nullptr, Pawn && Primitive->IsOverlappingActor(Pawn)));
                if (const auto* Box = Cast<UBoxComponent>(Primitive))
                {
                    const FVector BoxExtent = Box->GetScaledBoxExtent();
                    Records.Add(FString::Printf(TEXT("CONTEXT_BOX|Context=%s|Name=%s|ScaledBoxExtent=%.3f,%.3f,%.3f"),
                        Context, *Component->GetName(), BoxExtent.X, BoxExtent.Y, BoxExtent.Z));
                }
            }
        }
        Records.Add(FString::Printf(TEXT("CONTEXT_COMPONENTS|Context=%s|Actor=%s|Recorded=%d|Truncated=%d|CollisionOnly=%d"),
            Context, *Actor->GetPathName(), Recorded, bTruncated, bCollisionOnly));
    }

    void RecordRuntimeContext()
    {
        TArray<UHorizonInventoryItemInstance*> Items;
        Manager->GetItemInstances(Items);
        constexpr int32 MaxRecordedItems = 32;
        for (int32 Index = 0; Index < FMath::Min(Items.Num(), MaxRecordedItems); ++Index)
        {
            const auto* Item = Items[Index];
            Records.Add(FString::Printf(TEXT("CONTEXT_ITEM|Index=%d|Object=%s|Class=%s"), Index,
                *GetPathNameSafe(Item), *GetPathNameSafe(Item ? Item->GetClass() : nullptr)));
        }
        Records.Add(FString::Printf(TEXT("CONTEXT_ITEMS|Count=%d|Truncated=%d"),
            Items.Num(), FMath::Max(0, Items.Num() - MaxRecordedItems)));
        APawn* Pawn = Controller->GetPawn();
        if (Pawn)
        {
            const FVector Location = Pawn->GetActorLocation();
            Records.Add(FString::Printf(TEXT("CONTEXT_PAWN|Object=%s|Class=%s|Location=%.3f,%.3f,%.3f"),
                *Pawn->GetPathName(), *Pawn->GetClass()->GetPathName(), Location.X, Location.Y, Location.Z));
            RecordComponentContext(TEXT("Pawn"), Pawn, Pawn, false);
        }
        else Records.Add(TEXT("CONTEXT_PAWN|Unavailable=Normal local controller has no current pawn"));
        constexpr int32 MaxRecordedWarehouses = 16;
        int32 Recorded = 0;
        bool bTruncated = false;
        for (TActorIterator<AActor> It(Controller->GetWorld()); It; ++It)
        {
            AActor* Actor = *It;
            if (Actor->GetClass()->GetFName() != FName(TEXT("BP_Inventory_Warehouse_C")) ||
                !Actor->HasAnyFlags(RF_WasLoaded)) continue;
            if (Recorded == MaxRecordedWarehouses) { bTruncated = true; break; }
            ++Recorded;
            const FVector Location = Actor->GetActorLocation();
            Records.Add(FString::Printf(TEXT("CONTEXT_WAREHOUSE|Object=%s|Class=%s|PlacedLoaded=1|Location=%.3f,%.3f,%.3f")
                TEXT("|PawnPresent=%d|OverlappingPawn=%d"),
                *Actor->GetPathName(), *Actor->GetClass()->GetPathName(), Location.X, Location.Y, Location.Z,
                Pawn != nullptr, Pawn && Actor->IsOverlappingActor(Pawn)));
            const auto* Property = FindFProperty<FProperty>(Actor->GetClass(), TEXT("InventoryType"));
            if (const auto* Byte = CastField<FByteProperty>(Property))
            {
                const uint8 Value = Byte->GetPropertyValue_InContainer(Actor);
                const FString Display = Byte->Enum ? Byte->Enum->GetDisplayNameTextByValue(Value).ToString()
                    : TEXT("Unavailable: byte has no enum");
                Records.Add(FString::Printf(TEXT("CONTEXT_INVENTORY_TYPE|Actor=%s|Property=Byte|Value=%u|Enum=%s|Display=%s"),
                    *Actor->GetPathName(), uint32(Value), *GetPathNameSafe(Byte->Enum), *Display));
            }
            else Records.Add(FString::Printf(TEXT("CONTEXT_INVENTORY_TYPE|Actor=%s|Unavailable=InventoryType is absent or not a byte property"),
                *Actor->GetPathName()));
            RecordComponentContext(TEXT("Warehouse"), Actor, Pawn, true);
        }
        Records.Add(FString::Printf(TEXT("CONTEXT_WAREHOUSES|ExactClass=BP_Inventory_Warehouse_C|Recorded=%d|Truncated=%d"),
            Recorded, bTruncated));
    }

    bool Picture(const TCHAR* Name, EGridUIPhase Next)
    {
        if (FScreenshotRequest::IsScreenshotRequested() || UGameViewportClient::OnScreenshotCaptured().IsBound())
            return Fail(TEXT("A foreign screenshot request/delegate prevents exclusive capture"));
        PicturePath = FPaths::Combine(Output, Name);
        FScreenshotRequest::RequestScreenshot(PicturePath, true, false);
        MoveTo(Next);
        return false;
    }

    bool PictureSaved()
    {
        if (FScreenshotRequest::IsScreenshotRequested() || !IFileManager::Get().FileExists(*PicturePath)) return false;
        TArray<uint8> Bytes;
        const uint8 Signature[] = {137, 80, 78, 71, 13, 10, 26, 10};
        if (!FFileHelper::LoadFileToArray(Bytes, *PicturePath) || Bytes.Num() < 24 ||
            FMemory::Memcmp(Bytes.GetData(), Signature, sizeof(Signature)) != 0)
            return !Fail(TEXT("Actual UI screenshot is not a valid PNG"));
        const auto Read32 = [&Bytes](int32 Offset)
        { return (uint32(Bytes[Offset]) << 24) | (uint32(Bytes[Offset + 1]) << 16) |
            (uint32(Bytes[Offset + 2]) << 8) | uint32(Bytes[Offset + 3]); };
        Records.Add(FString::Printf(TEXT("PNG|Path=%s|MeasuredImage=%ux%u"),
            *PicturePath, Read32(16), Read32(20)));
        PicturePath.Reset();
        return true;
    }

    bool Fail(const FString& Message)
    { Reason = Message; Test.AddError(Message); return Finish(false); }

    bool Finish(bool bSuccess)
    {
        bFinished = true;
        if (bPawnMoved && WarehousePawn.IsValid())
        {
            const bool bRestored = WarehousePawn->SetActorLocation(
                OriginalPawnLocation, false, nullptr, ETeleportType::TeleportPhysics);
            Records.Add(FString::Printf(TEXT("SETUP_APPROACH_CLEANUP|Restored=%d|MovementInputClaim=0"), bRestored));
            bPawnMoved = false;
        }
        Records.Add(FString::Printf(TEXT("RESULT|Passed=%d|Reason=%s|Coverage=NormalEntry,GridRender,CloseReopen")
            TEXT("|WarehouseRequested=%d|OriginalEquipmentUnequipCommitted=%d|WarehouseOverweightDragPassed=%d|WarehouseReturnPassed=%d")
            TEXT("|RemainingAC=ExactWeightTransfer,SpatialReject,QuantityInput,Rotation,DisabledInput,Package%s")
            TEXT("|Cleanup=Fixture items belong to this standalone world and are released on its process exit"),
            bSuccess, bSuccess ? TEXT("") : *Reason, bWarehouseRequested, CompletedUnequipIds.Num(),
            bWarehouseRejectPassed, bWarehouseReturnPassed, bWarehouseReturnPassed ? TEXT("") : TEXT(",ReturnTransfer")));
        for (const FGuid& Id : FixtureIds) Records.Add(TEXT("FIXTURE|OwnedItem=") + Id.ToString());
        if (!Output.IsEmpty() && !FFileHelper::SaveStringToFile(FString::Join(Records, TEXT("\n")),
            *FPaths::Combine(Output, TEXT("result.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
            Test.AddError(TEXT("Could not persist Grid UI scenario evidence"));
        ReleaseOwnedObservations();
        return true;
    }

    void ReleaseOwnedObservations()
    {
        ReleaseMouse();
        ReleaseUnequipObservations();
        if (bEnterHeld && FSlateApplication::IsInitialized())
            FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(EKeys::Enter, {}, 0, false, 13, 13));
        bEnterHeld = false;
        if (bRightHeld && FSlateApplication::IsInitialized())
        {
            // Never send a non-drag right-up to a Slot entry: its normal path can drop an item into the world.
            if (FSlateApplication::Get().IsDragDropping()) FSlateApplication::Get().CancelDragDrop();
            bRightHeld = false;
        }
        if (WarehouseReceiptHandle.IsValid() && WarehouseManager.IsValid())
            WarehouseManager->OnInventoryOperationCommittedEventNative.Remove(WarehouseReceiptHandle);
        if (GridReceiptHandle.IsValid() && Manager.IsValid())
            Manager->OnInventoryOperationCommittedEventNative.Remove(GridReceiptHandle);
        WarehouseReceiptHandle.Reset();
        GridReceiptHandle.Reset();
        if (RenderHandle.IsValid() && FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
            FSlateApplication::Get().GetRenderer()->OnSlateWindowRendered().Remove(RenderHandle);
        RenderHandle.Reset();
        if (!PicturePath.IsEmpty() && FScreenshotRequest::IsScreenshotRequested() &&
            FScreenshotRequest::GetFilename() == PicturePath) FScreenshotRequest::Reset();
    }

    FAutomationTestBase& Test;
    TStrongObjectPtr<UClass> MainMenuType;
    TStrongObjectPtr<UClass> DemoHudType;
    TStrongObjectPtr<UClass> GameMenuType;
    TStrongObjectPtr<UClass> WarehouseMenuType;
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakObjectPtr<UUserWidget> Menu;
    TWeakObjectPtr<UWidgetSwitcher> Switcher;
    TWeakObjectPtr<UHorizonInventoryGridBasedPanelWidget> Panel;
    TWeakObjectPtr<UHorizonInventoryGridBasedPanelWidget> OldPanel;
    TWeakObjectPtr<UHorizonInventoryGridBasedManagerComponent> Manager;
    TWeakObjectPtr<UHorizonEquipItemManagerComponent> EquipmentManager;
    TWeakObjectPtr<UHorizonInventorySlotBasedManagerComponent> EquipmentInventory;
    TWeakObjectPtr<UHorizonTileView> EquipmentTiles;
    TWeakObjectPtr<UHorizonListViewItemWidget> EquipmentInputEntry;
    TWeakObjectPtr<UObject> EquipmentInputListObject;
    TWeakObjectPtr<UHorizonListViewItemWidget> EquipmentHoverEntry;
    TWeakObjectPtr<UObject> EquipmentHoverListObject;
    TWeakObjectPtr<UButton> EquipmentHoverButton;
    TArray<FOriginalEquipmentInput> OriginalEquipment;
    TSet<FGuid> CompletedUnequipIds;
    TWeakObjectPtr<UUserWidget> WarehouseMenu;
    TWeakObjectPtr<UHorizonInventorySlotBasedManagerComponent> WarehouseManager;
    TWeakObjectPtr<UHorizonTileView> WarehouseTiles;
    TWeakObjectPtr<UHorizonListViewItemWidget> WarehouseEntry;
    TWeakObjectPtr<UHorizonInventoryItemInstance> WarehousePotion;
    TWeakObjectPtr<UWidget> DragTarget;
    TWeakObjectPtr<AActor> WarehouseActor;
    TWeakObjectPtr<USphereComponent> WarehouseTrigger;
    TWeakObjectPtr<UActorComponent> Interactor;
    TWeakObjectPtr<APawn> WarehousePawn;
    TArray<TWeakObjectPtr<AHorizonGameItem>> OriginalPickupActors;
    TWeakObjectPtr<AHorizonGameItem> PendingPickupActor;
    TStrongObjectPtr<UHorizonInventoryItemInstance> PendingPickupItem;
    TWeakObjectPtr<UHorizonInventorySlotBasedManagerComponent> PickupInventory;
    TWeakPtr<SWindow> Window;
    FHorizonInventoryCountPolicyConfig CountBefore;
    TArray<FGuid> FixtureIds;
    TArray<FString> Records;
    FDelegateHandle RenderHandle;
    FDelegateHandle WarehouseReceiptHandle;
    FDelegateHandle GridReceiptHandle;
    FDelegateHandle UnequipEquipmentHandle;
    FDelegateHandle UnequipSlotHandle;
    FDelegateHandle UnequipGridHandle;
    FDelegateHandle EquipmentPressedHandle;
    FDelegateHandle EquipmentReleasedHandle;
    FDelegateHandle EquipmentClickedHandle;
    TArray<FHorizonEquipmentOperationResult> UnequipEquipmentReceipts;
    TArray<FHorizonInventoryOperationResult> UnequipSlotReceipts;
    TArray<FHorizonInventoryOperationResult> UnequipGridReceipts;
    TArray<int32> UnequipBeforeSlots;
    TArray<FHorizonInventoryOperationResult> WarehouseReceipts;
    TArray<FHorizonInventoryOperationResult> GridReceipts;
    FString Output;
    FString PicturePath;
    FString Reason;
    FString SourceBeforeReject;
    FString GridBeforeReject;
    FString SourceRecipeBeforeReject;
    FString GridRecipeBeforeReject;
    FString GridBeforeReturn;
    FString WarehouseBeforeReturn;
    TWeakObjectPtr<UHorizonInventoryBaseManagerComponent> TailExpectedInventory;
    TWeakObjectPtr<UHorizonInventoryItemInstance> TailExpectedItem;
    int32 TailExpectedSlot = INDEX_NONE;
    FString PickupGridBefore;
    FString UnequipGridBefore;
    FString UnequipSlotBefore;
    FString PendingPickupActorPath;
    FString PendingPickupComponentPath;
    FGuid PendingPickupId;
    FGuid ReturnItemId;
    FVector2D MousePoint;
    FVector2D EquipmentInputPoint;
    FVector2D DragStart;
    FVector2D DragEnd;
    FVector OriginalPawnLocation;
    uint64 PressFrame = 0;
    uint64 EquipmentHoverFrame = 0;
    uint64 StageFrame = 0;
    uint64 LastDrawFrame = 0;
    uint64 EnterFrame = 0;
    uint64 DragFrame = 0;
    int32 StageDraws = 0;
    int32 NavigationCount = 0;
    int32 IndexBeforeClick = INDEX_NONE;
    int32 WarehouseSourceSlot = INDEX_NONE;
    int32 WarehouseTargetSlot = INDEX_NONE;
    int32 WarehouseReturnSlot = INDEX_NONE;
    int32 ReturnAmount = 0;
    int32 PickupInputCount = 0;
    int32 PendingPickupAmount = 0;
    int32 UnequipIndex = 0;
    int32 EquipmentPressedCount = 0;
    int32 EquipmentReleasedCount = 0;
    int32 EquipmentClickedCount = 0;
    int64 ReadyWeight = INDEX_NONE;
    int64 ReturnExpectedWeight = INDEX_NONE;
    double Deadline = 0;
    double FailurePictureDeadline = 0;
    EGridUIPhase Phase = EGridUIPhase::MainMenu;
    bool bStarted = false;
    bool bFinished = false;
    bool bMouseHeld = false;
    bool bAwaitIndex = false;
    bool bReopening = false;
    bool bFailurePicturePending = false;
    bool bWarehouseRequested = false;
    bool bWarehouseRejectPassed = false;
    bool bReturningToWarehouse = false;
    bool bWarehouseReturnPassed = false;
    bool bEnterHeld = false;
    bool bRightHeld = false;
    bool bPawnMoved = false;
    bool bWarehouseWaitRecorded = false;
    bool bPickupObserveRecorded = false;
    bool bUnequipObserveRecorded = false;
    bool bDisplayMetricsRecorded = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHorizonGridWeightUINormalEntryScenario,
    "_Input.HorizonRPGDemo.GridWeightUI.NormalEntryLifecycle",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)

bool FHorizonGridWeightUINormalEntryScenario::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FGridWeightUIRun(*this));
    return true;
}

namespace HrrGridViewHeadless01
{
const TCHAR* MapPackage = TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Map/RPGDemo_Main");
const TCHAR* PlayerStateClass = TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Blueprint/GameMode/")
    TEXT("BP_Demo_PlayerState.BP_Demo_PlayerState_C");
const TCHAR* ViewClassPath = TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/")
    TEXT("WBP_InventoryView_GridBased.WBP_InventoryView_GridBased_C");
const TCHAR* PanelClassPath = TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventoryGridBased/UI/Widget/")
    TEXT("WBP_InventoryPanel_GridBased.WBP_InventoryPanel_GridBased_C");

class FRun final : public IAutomationLatentCommand
{
public:
    explicit FRun(FAutomationTestBase& InTest) : Test(InTest) {}
    ~FRun() override { Cleanup(); }

    bool Update() override
    {
        if (!Deadline) Deadline = FPlatformTime::Seconds() + 25.0;
        if (!FParse::Param(FCommandLine::Get(), TEXT("nullrhi")) || !FSlateApplication::IsInitialized())
        { Check(false, TEXT("Headless Blueprint lifecycle requires NullRHI and initialized Slate")); return true; }
        if (!ObserveOriginalOwner())
        {
            if (FPlatformTime::Seconds() < Deadline) return false;
            Check(false, TEXT("Exact standalone RPGDemo_Main and original local PlayerState Grid were not ready"));
            return true;
        }
        const bool bPassed = Execute();
        Cleanup();
        Test.AddInfo(FString::Printf(TEXT("HEADLESS_BP_LIFECYCLE|Passed=%d|GUIAcceptance=0")
            TEXT("|Coverage=SavedBlueprintPreConstruct,NativePanelBinding,Preview,OwnedSlateWrapperLifetime")
            TEXT("|WarehouseInput=0|BoundPanelDestructs=%d|PreviewPanelDestructs=%d"),
            int32(bPassed), BoundDestructs, PreviewDestructs));
        return true;
    }

private:
    bool Check(bool bOk, const TCHAR* Message)
    { if (!bOk) Test.AddError(Message); return bOk; }

    bool ObserveOriginalOwner()
    {
        if (!GEngine) return false;
        UWorld* Match = nullptr;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            UWorld* Candidate = Context.World();
            if (!Candidate || Candidate->WorldType != EWorldType::Game ||
                Candidate->GetPackage()->GetName() != MapPackage) continue;
            if (Match) return false;
            Match = Candidate;
        }
        APlayerController* Player = Match ? Match->GetFirstPlayerController() : nullptr;
        APlayerState* State = Player ? Player->PlayerState : nullptr;
        auto* OriginalGrid = State ? UHorizonInventoryGridBasedLibrary::GetInventoryManager(State) : nullptr;
        if (!Match || Match->GetNetMode() != NM_Standalone || !Match->HasBegunPlay() ||
            !IsValid(Player) || !Player->IsLocalController() || !Player->GetLocalPlayer() || !Player->HasAuthority() ||
            !IsValid(State) || !State->HasAuthority() || State->GetClass()->GetPathName() != PlayerStateClass ||
            UGameplayStatics::GetPlayerState(Match, 0) != State || !IsValid(OriginalGrid) ||
            !OriginalGrid->IsRegistered() || OriginalGrid->GetOwner() != State || OriginalGrid->GetWorld() != Match)
            return false;
        TArray<UHorizonInventoryGridBasedManagerComponent*> ExistingGrids;
        State->GetComponents<UHorizonInventoryGridBasedManagerComponent>(ExistingGrids);
        if (ExistingGrids.Num() != 1 || ExistingGrids[0] != OriginalGrid) return false;
        Controller = Player;
        Grid = OriginalGrid;
        return true;
    }

    static UObject* Cache(UUserWidget* View)
    {
        const auto* Property = View ? FindFProperty<FObjectPropertyBase>(
            View->GetClass(), TEXT("CachedInventoryManager")) : nullptr;
        return Property ? Property->GetObjectPropertyValue_InContainer(View) : nullptr;
    }

    FProperty* InitParameter(UUserWidget* View, const TCHAR* FunctionName, const TCHAR* ParameterName,
        UFunction*& Function)
    {
        Function = View ? View->FindFunction(FName(FunctionName)) : nullptr;
        if (!Function || Function->GetOuter() != View->GetClass() ||
            !Function->HasAnyFunctionFlags(FUNC_BlueprintCallable)) return nullptr;
        FProperty* Parameter = nullptr;
        int32 Count = 0;
        for (TFieldIterator<FProperty> It(Function); It; ++It)
        {
            if (!It->HasAnyPropertyFlags(CPF_Parm)) continue;
            if (It->HasAnyPropertyFlags(CPF_ReturnParm | CPF_OutParm | CPF_ReferenceParm)) return nullptr;
            Parameter = *It;
            ++Count;
        }
        return Count == 1 && Parameter->GetFName() == FName(ParameterName) ? Parameter : nullptr;
    }

    bool Bind(UUserWidget* View)
    {
        UFunction* Function = nullptr;
        auto* Parameter = CastField<FObjectPropertyBase>(
            InitParameter(View, TEXT("InitByInventoryManager"), TEXT("InInventoryManager"), Function));
        if (!Check(Parameter && Parameter->PropertyClass == UHorizonInventoryGridBasedManagerComponent::StaticClass(),
            TEXT("Actual Blueprint InitByInventoryManager signature differs"))) return false;
        FStructOnScope Parameters(Function);
        Parameter->SetObjectPropertyValue_InContainer(Parameters.GetStructMemory(), Grid.Get());
        View->ProcessEvent(Function, Parameters.GetStructMemory());
        return true;
    }

    bool SetPreview(UUserWidget* View, FHorizonInventoryGridBasedGridSize Size)
    {
        UFunction* Function = nullptr;
        auto* Parameter = CastField<FStructProperty>(
            InitParameter(View, TEXT("InitByGridSize"), TEXT("InGridSize"), Function));
        if (!Check(Parameter && Parameter->Struct == FHorizonInventoryGridBasedGridSize::StaticStruct(),
            TEXT("Actual Blueprint InitByGridSize signature differs"))) return false;
        FStructOnScope Parameters(Function);
        *Parameter->ContainerPtrToValuePtr<FHorizonInventoryGridBasedGridSize>(Parameters.GetStructMemory()) = Size;
        View->ProcessEvent(Function, Parameters.GetStructMemory());
        return true;
    }

    bool Create(TStrongObjectPtr<UUserWidget>& View,
        TWeakObjectPtr<UHorizonInventoryGridBasedPanelWidget>& Panel)
    {
        UClass* Class = LoadClass<UUserWidget>(nullptr, ViewClassPath);
        if (!Check(Class && Class->GetPathName() == ViewClassPath, TEXT("Exact saved GridView class is unavailable")))
            return false;
        View.Reset(CreateWidget<UUserWidget>(Controller.Get(), Class));
        Panel = View.IsValid() ? Cast<UHorizonInventoryGridBasedPanelWidget>(
            View->GetWidgetFromName(TEXT("WBP_InventoryPanel_GridBased"))) : nullptr;
        const auto* CacheProperty = View.IsValid() ? FindFProperty<FObjectPropertyBase>(
            View->GetClass(), TEXT("CachedInventoryManager")) : nullptr;
        return Check(View.IsValid() && View->GetClass() == Class && View->GetOwningPlayer() == Controller.Get() &&
            !View->IsDesignTime() && CacheProperty &&
            CacheProperty->PropertyClass == UHorizonInventoryGridBasedManagerComponent::StaticClass() &&
            Cache(View.Get()) == nullptr && Panel.IsValid() && Panel->GetClass()->GetPathName() == PanelClassPath &&
            Panel->GetOwningPlayer() == Controller.Get() && Panel->GetCachedInventoryManager() == nullptr,
            TEXT("Fresh actual GridView/Panel identity, owner or default-null cache differs"));
    }

    bool NativeBindings(UHorizonInventoryGridBasedPanelWidget* Panel, bool bExpected)
    {
        return Check(Panel && Grid.IsValid() &&
            Grid->OnInventoryContainerDirtyEventNative.IsBoundToObject(Panel) == bExpected &&
            Grid->OnNetworkReplicatedEventNative.IsBoundToObject(Panel) == bExpected,
            TEXT("Native Panel dirty/network delegate binding differs"));
    }

    FString EmptyManagerSnapshot()
    {
        TArray<UHorizonInventoryItemInstance*> Items;
        Grid->GetItemInstances(Items);
        if (!Check(Items.IsEmpty() && Grid->GetNumOccupiedInventorySlot() == 0,
            TEXT("Original headless fixture Grid must stay empty"))) return FString();
        const auto& Count = Grid->GetInventoryCountPolicy();
        const auto& Policy = Grid->GetInventoryWeightPolicy();
        const auto Weight = Grid->QueryInventoryWeight();
        const auto Size = Grid->GetInventoryGridSize();
        FString Result = FString::Printf(TEXT("Owner=%s|Grid=%s|Size=%d,%d|Slots=%d,%d,%d|Count=%d,%lld")
            TEXT("|Policy=%d,%d,%lld,%d,%d,%d|Weight=%d,%lld,%lld,%lld,%d,%s,%s"),
            *GetPathNameSafe(Grid->GetOwner()), *Grid->GetPathName(), Size.Column, Size.Row,
            Grid->GetInventorySlotSize(), Grid->GetNumFreeInventorySlot(), Grid->GetNumOccupiedInventorySlot(),
            int32(Count.bHasLimit), Count.MaxOccupiedCells, int32(Policy.bEnabled), int32(Policy.bHasLimit),
            Policy.MaxWeightUnits, int32(Policy.EquippedWeightPolicy), int32(Policy.bCountContainerShell),
            int32(Policy.bCountContainerContents), int32(Weight.Status), Weight.CurrentWeightUnits,
            Weight.MaxWeightUnits, Weight.RemainingWeightUnits, int32(Weight.bHasLimit),
            *Weight.OffendingItemInstanceId.ToString(), *Weight.OffendingContainerKey.ToString());
        for (const auto& Slot : Grid->GetInventoryItemSlotDatas())
        {
            if (!Check(Slot.ItemInstance == nullptr, TEXT("Original empty Grid acquired a slot occupant"))) return FString();
            Result += FString::Printf(TEXT("|Slot=%d:Empty"), Slot.SlotID);
        }
        return Result;
    }

    bool Bound()
    {
        return Check(Cache(BoundView.Get()) == Grid.Get() &&
            BoundPanel->GetCachedInventoryManager() == Grid.Get() &&
            BoundPanel->InventoryGridSize.Column == Grid->GetInventoryGridSize().Column &&
            BoundPanel->InventoryGridSize.Row == Grid->GetInventoryGridSize().Row,
            TEXT("Actual guarded PreConstruct detached or changed the original PlayerState Grid binding")) &&
            NativeBindings(BoundPanel.Get(), true);
    }

    void Close(TStrongObjectPtr<UUserWidget>& View, TSharedPtr<SWidget>& Slate)
    {
        Slate.Reset();
        if (View.IsValid()) View->ReleaseSlateResources(true);
    }

    bool Execute()
    {
        const FString Before = EmptyManagerSnapshot();
        if (Before.IsEmpty() || !Create(BoundView, BoundPanel)) return false;
        BoundDestructHandle = BoundPanel->OnNativeDestruct.AddLambda(
            [this](UUserWidget*) { ++BoundDestructs; });
        CommitHandle = Grid->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult&) { ++Commits; });
        Test.AddInfo(TEXT("HEADLESS_BP_CONTEXT|Map=") + Controller->GetWorld()->GetPackage()->GetName() +
            TEXT("|PlayerState=") + Controller->PlayerState->GetPathName() + TEXT("|Grid=") + Grid->GetPathName() +
            TEXT("|View=") + BoundView->GetPathName() + TEXT("|Panel=") + BoundPanel->GetPathName());

        if (!Bind(BoundView.Get())) return false;
        BoundView->PreConstruct(false);
        if (!Bound()) return false;
        BoundSlate = BoundView->TakeWidget();
        if (!Bound()) return false;
        Test.AddInfo(TEXT("HEADLESS_BP_STAGE|BoundPreConstructPreserved=1|GUIAcceptance=0"));

        if (!Create(PreviewView, PreviewPanel)) return false;
        PreviewDestructHandle = PreviewPanel->OnNativeDestruct.AddLambda(
            [this](UUserWidget*) { ++PreviewDestructs; });
        if (!SetPreview(PreviewView.Get(), FHorizonInventoryGridBasedGridSize(4, 2))) return false;
        // Public preview setup creates a distinct witness for the Blueprint invalid branch.
        PreviewPanel->InitByGridSize(FHorizonInventoryGridBasedGridSize(1, 1));
        PreviewView->PreConstruct(false);
        PreviewSlate = PreviewView->TakeWidget();
        if (!Check(Cache(PreviewView.Get()) == nullptr && PreviewPanel->GetCachedInventoryManager() == nullptr &&
            PreviewPanel->InventoryGridSize.Column == 4 && PreviewPanel->InventoryGridSize.Row == 2 &&
            PreviewPanel->UniformGridPanel_Slot && PreviewPanel->UniformGridPanel_Slot->GetChildrenCount() == 8,
            TEXT("Actual unbound PreConstruct did not restore the View's 4x2 preview")) ||
            !NativeBindings(PreviewPanel.Get(), false)) return false;
        Close(PreviewView, PreviewSlate);
        if (!Check(PreviewDestructs == 1,
            TEXT("Owned preview Slate wrapper did not naturally destruct"))) return false;
        Test.AddInfo(TEXT("HEADLESS_BP_STAGE|UnboundPreviewBranchExecuted=1|GUIAcceptance=0"));

        Close(BoundView, BoundSlate);
        if (!NativeBindings(BoundPanel.Get(), false) ||
            !Check(BoundDestructs == 1 &&
                BoundPanel->GetOperationFeedbackText().IsEmpty() &&
                BoundPanel->TextBlock_WeightSummary && BoundPanel->TextBlock_WeightSummary->GetText().IsEmpty() &&
                Cache(BoundView.Get()) == Grid.Get(),
                TEXT("Owned bound Slate teardown did not remove native delegates/feedback"))) return false;
        if (!Bind(BoundView.Get())) return false;
        BoundView->PreConstruct(false);
        BoundSlate = BoundView->TakeWidget();
        if (!Bound() || !Check(BoundDestructs == 1, TEXT("Reopened actual View lost its retained instance"))) return false;
        Close(BoundView, BoundSlate);
        if (!NativeBindings(BoundPanel.Get(), false) ||
            !Check(BoundDestructs == 2,
                TEXT("Second owned Slate-wrapper teardown differs"))) return false;
        Test.AddInfo(TEXT("HEADLESS_BP_STAGE|SameViewRebindAndSlateReopen=1|GUIAcceptance=0"));
        const FString After = EmptyManagerSnapshot();
        return Check(!After.IsEmpty() && Before == After && Commits == 0,
            TEXT("Widget lifecycle changed original inventory projection or published a business commit"));
    }

    void Cleanup()
    {
        Close(PreviewView, PreviewSlate);
        Close(BoundView, BoundSlate);
        if (BoundPanel.IsValid() && BoundDestructHandle.IsValid()) BoundPanel->OnNativeDestruct.Remove(BoundDestructHandle);
        if (PreviewPanel.IsValid() && PreviewDestructHandle.IsValid()) PreviewPanel->OnNativeDestruct.Remove(PreviewDestructHandle);
        BoundDestructHandle.Reset();
        PreviewDestructHandle.Reset();
        if (Grid.IsValid())
        {
            if (CommitHandle.IsValid()) Grid->OnInventoryOperationCommittedEventNative.Remove(CommitHandle);
            // Remove only this test's Blueprint callbacks, after native teardown assertions.
            for (UUserWidget* View : { BoundView.Get(), PreviewView.Get() })
            {
                if (!View) continue;
                Grid->OnInventoryContainerDirtyEvent.RemoveAll(View);
                Grid->OnNetworkReplicatedEvent.RemoveAll(View);
            }
        }
        CommitHandle.Reset();
        PreviewView.Reset();
        BoundView.Reset();
    }

    FAutomationTestBase& Test;
    double Deadline = 0;
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<UHorizonInventoryGridBasedManagerComponent> Grid;
    TStrongObjectPtr<UUserWidget> BoundView;
    TStrongObjectPtr<UUserWidget> PreviewView;
    TWeakObjectPtr<UHorizonInventoryGridBasedPanelWidget> BoundPanel;
    TWeakObjectPtr<UHorizonInventoryGridBasedPanelWidget> PreviewPanel;
    TSharedPtr<SWidget> BoundSlate;
    TSharedPtr<SWidget> PreviewSlate;
    FDelegateHandle BoundDestructHandle;
    FDelegateHandle PreviewDestructHandle;
    FDelegateHandle CommitHandle;
    int32 BoundDestructs = 0;
    int32 PreviewDestructs = 0;
    int32 Commits = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHrr0026GridViewHeadlessBlueprintLifecycle,
    "_Validation.HorizonRPGDemo.GridWeightUI.HeadlessBlueprintLifecycle",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)

bool FHrr0026GridViewHeadlessBlueprintLifecycle::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HrrGridViewHeadless01::FRun(*this));
    return true;
}

namespace HrrWarehouseHeadless01
{
const TCHAR* SlotViewClass = TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventorySlotBased/UI/Widget/")
    TEXT("WBP_InventoryView_SlotBased.WBP_InventoryView_SlotBased_C");
const TCHAR* SlotPanelClass = TEXT("/Game/_HorizonRPGDemo/_Subsystem/InventorySlotBased/UI/Widget/")
    TEXT("WBP_InventoryPanel_SlotBased.WBP_InventoryPanel_SlotBased_C");

class FRun final : public IAutomationLatentCommand
{
public:
    explicit FRun(FAutomationTestBase& InTest) : Test(InTest) {}
    ~FRun() override { Cleanup(); }

    bool Update() override
    {
        if (!Deadline) Deadline = FPlatformTime::Seconds() + 25.0;
        if (!FParse::Param(FCommandLine::Get(), TEXT("nullrhi")) || !FSlateApplication::IsInitialized())
        { Check(false, TEXT("Headless Warehouse binding requires NullRHI and initialized Slate")); return true; }
        if (!ObserveOriginalOwners())
        {
            if (FPlatformTime::Seconds() < Deadline) return false;
            Check(false, TEXT("Exact standalone map and original local PlayerState/Grid")
                TEXT(" and GameState/Slot were not ready"));
            return true;
        }
        const bool bPassed = Execute();
        Cleanup();
        Test.AddInfo(FString::Printf(TEXT("HEADLESS_WAREHOUSE_BINDING|Passed=%d|GUIAcceptance=0|WarehouseInput=0")
            TEXT("|GameplayOperations=0|Commits=%d|PanelDestructs=%d|MenuDestructs=%d"),
            int32(bPassed), Commits, PanelDestructs, MenuDestructs));
        return true;
    }

private:
    bool Check(bool bOk, const TCHAR* Message)
    { if (!bOk) Test.AddError(Message); return bOk; }

    bool ObserveOriginalOwners()
    {
        if (!GEngine) return false;
        UWorld* Match = nullptr;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            UWorld* Candidate = Context.World();
            if (!Candidate || Candidate->WorldType != EWorldType::Game ||
                Candidate->GetPackage()->GetName() != HrrGridViewHeadless01::MapPackage) continue;
            if (Match) return false;
            Match = Candidate;
        }
        APlayerController* Player = Match ? Match->GetFirstPlayerController() : nullptr;
        APlayerState* State = Player ? Player->PlayerState : nullptr;
        AGameStateBase* GameState = Match ? Match->GetGameState() : nullptr;
        auto* OriginalGrid = State ? UHorizonInventoryGridBasedLibrary::GetInventoryManager(State) : nullptr;
        auto* OriginalSlot = GameState ? UHorizonInventorySlotBasedLibrary::GetInventoryManager(GameState) : nullptr;
        if (!Match || Match->GetNetMode() != NM_Standalone || !Match->HasBegunPlay() ||
            !IsValid(Player) || !Player->IsLocalController() || !Player->GetLocalPlayer() || !Player->HasAuthority() ||
            !IsValid(State) || !State->HasAuthority() ||
            State->GetClass()->GetPathName() != HrrGridViewHeadless01::PlayerStateClass ||
            UGameplayStatics::GetPlayerState(Match, 0) != State || !IsValid(GameState) || !GameState->HasAuthority() ||
            !IsValid(OriginalGrid) || !OriginalGrid->IsRegistered() || OriginalGrid->GetOwner() != State ||
            OriginalGrid->GetWorld() != Match || !IsValid(OriginalSlot) || !OriginalSlot->IsRegistered() ||
            OriginalSlot->GetOwner() != GameState || OriginalSlot->GetWorld() != Match) return false;
        TArray<UHorizonInventoryGridBasedManagerComponent*> ExistingGrids;
        TArray<UHorizonInventorySlotBasedManagerComponent*> ExistingSlots;
        State->GetComponents<UHorizonInventoryGridBasedManagerComponent>(ExistingGrids);
        GameState->GetComponents<UHorizonInventorySlotBasedManagerComponent>(ExistingSlots);
        if (ExistingGrids.Num() != 1 || ExistingGrids[0] != OriginalGrid ||
            ExistingSlots.Num() != 1 || ExistingSlots[0] != OriginalSlot) return false;
        Controller = Player;
        Grid = OriginalGrid;
        Slot = OriginalSlot;
        return true;
    }

    static UObject* ReadObject(const UObject* Object, const TCHAR* Name)
    {
        const auto* Property = Object ? FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name) : nullptr;
        return Property ? Property->GetObjectPropertyValue_InContainer(Object) : nullptr;
    }

    FString Projection(UHorizonInventoryBaseManagerComponent* Inventory) const
    {
        TArray<FString> State;
        const auto& Count = Inventory->GetInventoryCountPolicy();
        const auto& Policy = Inventory->GetInventoryWeightPolicy();
        const auto Weight = Inventory->QueryInventoryWeight();
        State.Add(FString::Printf(TEXT("Manager=%s|Owner=%s|Class=%s|Registered=%d|Slots=%d|Free=%d|Occupied=%d")
            TEXT("|Count=%d,%lld|WeightPolicy=%d,%d,%lld,%d,%d,%d|Weight=%d,%lld,%lld,%lld,%d,%s,%s"),
            *Inventory->GetPathName(), *GetPathNameSafe(Inventory->GetOwner()), *Inventory->GetClass()->GetPathName(),
            int32(Inventory->IsRegistered()), Inventory->GetInventorySlotSize(), Inventory->GetNumFreeInventorySlot(),
            Inventory->GetNumOccupiedInventorySlot(), int32(Count.bHasLimit), Count.MaxOccupiedCells,
            int32(Policy.bEnabled), int32(Policy.bHasLimit), Policy.MaxWeightUnits, int32(Policy.EquippedWeightPolicy),
            int32(Policy.bCountContainerShell), int32(Policy.bCountContainerContents), int32(Weight.Status),
            Weight.CurrentWeightUnits, Weight.MaxWeightUnits, Weight.RemainingWeightUnits, int32(Weight.bHasLimit),
            *Weight.OffendingItemInstanceId.ToString(), *Weight.OffendingContainerKey.ToString()));
        if (const auto* GridInventory = Cast<UHorizonInventoryGridBasedManagerComponent>(Inventory))
            State.Add(FString::Printf(TEXT("Grid=%d,%d"), GridInventory->GetInventoryGridSize().Column,
                GridInventory->GetInventoryGridSize().Row));
        for (const auto& ItemSlot : Inventory->GetInventoryItemSlotDatas())
            State.Add(FString::Printf(TEXT("Slot=%d|Item=%s|Id=%s"), ItemSlot.SlotID,
                *GetPathNameSafe(ItemSlot.ItemInstance),
                ItemSlot.ItemInstance ? *ItemSlot.ItemInstance->GetInstanceId().ToString() : TEXT("Empty")));
        TArray<UHorizonInventoryItemInstance*> Items;
        Inventory->GetItemInstances(Items);
        TArray<FString> ItemStates;
        for (const auto* Item : Items)
        {
            FString Data, Footprint;
            const FHorizonGameItemData ItemData = Item->GetGameItemData();
            FHorizonGameItemData::StaticStruct()->ExportText(Data, &ItemData, nullptr, nullptr, PPF_None, nullptr);
            TArray<FString> ManagerSlots, PublicSlots;
            for (int32 Id : Inventory->GetInventoryItemPlacement(Item).OccupiedSlotIDs)
                ManagerSlots.Add(FString::FromInt(Id));
            for (int32 Id : Item->GetOccupiedInventorySlotIDs()) PublicSlots.Add(FString::FromInt(Id));
            if (const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item))
            {
                const auto Shape = GridItem->GetNormalizedLiveItemGrid();
                FHorizonInventoryGridBasedItemGrid::StaticStruct()->ExportText(
                    Footprint, &Shape, nullptr, nullptr, PPF_None, nullptr);
                const auto Anchor = GridItem->GetOccupiedInventoryGridIndex();
                Footprint += FString::Printf(TEXT("|Anchor=%d,%d"), Anchor.Column, Anchor.Row);
            }
            ItemStates.Add(FString::Printf(TEXT("Id=%s|Object=%s|Class=%s|Outer=%s|Custody=%s|Data=%s")
                TEXT("|ManagerSlots=%s|PublicSlots=%s|Grid=%s|Created=%lld|Modified=%lld"),
                *Item->GetInstanceId().ToString(), *Item->GetPathName(), *Item->GetClass()->GetPathName(),
                *GetPathNameSafe(Item->GetOuter()), *GetPathNameSafe(Item->GetInventoryManager()), *Data,
                *FString::Join(ManagerSlots, TEXT(",")), *FString::Join(PublicSlots, TEXT(",")), *Footprint,
                Item->CreatedTime.GetTicks(), Item->LastModifiedTime.GetTicks()));
        }
        ItemStates.Sort();
        State.Append(ItemStates);
        return FString::Join(State, TEXT("\n"));
    }

    bool Bound(const TCHAR* Stage)
    {
        const bool bGridCache = ReadObject(GridView.Get(), TEXT("CachedInventoryManager")) == Grid.Get();
        const bool bPanelCache = Panel.IsValid() && Panel->GetCachedInventoryManager() == Grid.Get();
        const bool bSlotCache = ReadObject(SlotView.Get(), TEXT("CachedInventoryManager")) == Slot.Get();
        Test.AddInfo(FString::Printf(TEXT("HEADLESS_WAREHOUSE_STAGE|Stage=%s|GridViewCache=%d|PanelCache=%d")
            TEXT("|SlotViewCache=%d|ListObjects=%d|GUIAcceptance=0"), Stage, int32(bGridCache),
            int32(bPanelCache), int32(bSlotCache), Tiles.IsValid() ? Tiles->GetListItems().Num() : -1));
        return Check(bGridCache && bPanelCache && bSlotCache &&
            Panel->InventoryGridSize.Column == Grid->GetInventoryGridSize().Column &&
            Panel->InventoryGridSize.Row == Grid->GetInventoryGridSize().Row &&
            Grid->OnInventoryContainerDirtyEventNative.IsBoundToObject(Panel.Get()) &&
            Grid->OnNetworkReplicatedEventNative.IsBoundToObject(Panel.Get()),
            TEXT("Saved Warehouse lifecycle did not retain both exact original manager bindings"));
    }

    void RecordConfiguredFactory()
    {
        UClass* Configured = Slot->GetItemInstanceClass().Get();
        UClass* Effective = Configured ? Configured : UHorizonInventoryItemInstance::StaticClass();
        const auto* ItemCDO = Cast<UHorizonInventoryItemInstance>(Effective->GetDefaultObject(false));
        const auto* GridCDO = Cast<UHorizonInventoryGridBasedItemInstance>(ItemCDO);
        FString NormalizedCDO, DefinitionFallback;
        if (GridCDO)
        {
            const auto Shape = GridCDO->GetNormalizedLiveItemGrid();
            FHorizonInventoryGridBasedItemGrid::StaticStruct()->ExportText(
                NormalizedCDO, &Shape, nullptr, nullptr, PPF_None, nullptr);
        }
        if (ItemCDO)
        {
            const auto Shape = UHorizonInventoryGridBasedLibrary::GetItemGrid(ItemCDO->GetGameItemDefinition());
            FHorizonInventoryGridBasedItemGrid::StaticStruct()->ExportText(
                DefinitionFallback, &Shape, nullptr, nullptr, PPF_None, nullptr);
        }
        Test.AddInfo(FString::Printf(TEXT("HEADLESS_WAREHOUSE_FACTORY|Configured=%s|Effective=%s|NullUsesNativeBase=%d")
            TEXT("|GridSubtype=%d|ExistingCDO=%s|CDOFlag=%d|CDOHasNormalizedGrid=%d|CDONormalizedGrid=%s")
            TEXT("|CDODefinitionFallbackGrid=%s|ExplicitDefaultObjectCreation=0|FactoryInvocation=0")
            TEXT("|CreatedItemFootprintProof=0"),
            *GetPathNameSafe(Configured), *GetPathNameSafe(Effective), int32(Configured == nullptr),
            int32(Effective->IsChildOf(UHorizonInventoryGridBasedItemInstance::StaticClass())),
            *GetPathNameSafe(ItemCDO), int32(ItemCDO && ItemCDO->HasAnyFlags(RF_ClassDefaultObject)),
            int32(GridCDO && GridCDO->HasNormalizedLiveItemGrid()), *NormalizedCDO, *DefinitionFallback));
    }

    bool Execute()
    {
        const FString GridBefore = Projection(Grid.Get()), SlotBefore = Projection(Slot.Get());
        GridCommitHandle = Grid->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult&) { ++Commits; });
        SlotCommitHandle = Slot->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult&) { ++Commits; });
        UClass* Class = LoadClass<UUserWidget>(nullptr, WarehouseMenuClass);
        if (!Check(Class && Class->GetPathName() == WarehouseMenuClass,
            TEXT("Exact saved Warehouse Blueprint class is unavailable"))) return false;
        // The saved OnInitialized graph resolves the original owners; no manual init or cache writes.
        Menu.Reset(CreateWidget<UUserWidget>(Controller.Get(), Class));
        GridView = Menu.IsValid() ? Cast<UUserWidget>(
            Menu->GetWidgetFromName(TEXT("WBP_InventoryView_GridBased"))) : nullptr;
        SlotView = Menu.IsValid() ? Cast<UUserWidget>(
            Menu->GetWidgetFromName(TEXT("WBP_InventoryView_Warehouse"))) : nullptr;
        Panel = GridView.IsValid() ? Cast<UHorizonInventoryGridBasedPanelWidget>(
            GridView->GetWidgetFromName(TEXT("WBP_InventoryPanel_GridBased"))) : nullptr;
        SlotPanel = SlotView.IsValid() ? Cast<UUserWidget>(
            SlotView->GetWidgetFromName(TEXT("WBP_InventoryPanel_SlotBased"))) : nullptr;
        Tiles = SlotPanel.IsValid() ? Cast<UHorizonTileView>(
            SlotPanel->GetWidgetFromName(TEXT("TileView_SlotBased"))) : nullptr;
        if (!Check(Menu.IsValid() && Menu->GetClass() == Class && Menu->GetOwningPlayer() == Controller.Get() &&
            !Menu->IsDesignTime() && GridView.IsValid() && SlotView.IsValid() && Panel.IsValid() &&
            SlotPanel.IsValid() && Tiles.IsValid() &&
            GridView->GetClass()->GetPathName() == HrrGridViewHeadless01::ViewClassPath &&
            Panel->GetClass()->GetPathName() == HrrGridViewHeadless01::PanelClassPath &&
            SlotView->GetClass()->GetPathName() == SlotViewClass &&
            SlotPanel->GetClass()->GetPathName() == SlotPanelClass &&
            GridView->GetOwningPlayer() == Controller.Get() && SlotView->GetOwningPlayer() == Controller.Get() &&
            Panel->GetOwningPlayer() == Controller.Get() && SlotPanel->GetOwningPlayer() == Controller.Get(),
            TEXT("Exact saved Warehouse child classes or original local owning player differ")) ||
            !Bound(TEXT("OnInitialized"))) return false;
        PanelDestructHandle = Panel->OnNativeDestruct.AddLambda([this](UUserWidget*) { ++PanelDestructs; });
        MenuDestructHandle = Menu->OnNativeDestruct.AddLambda([this](UUserWidget*) { ++MenuDestructs; });
        Test.AddInfo(TEXT("HEADLESS_WAREHOUSE_CONTEXT|Map=") + Controller->GetWorld()->GetPackage()->GetName() +
            TEXT("|PlayerState=") + Controller->PlayerState->GetPathName() +
            TEXT("|GameState=") + Controller->GetWorld()->GetGameState()->GetPathName() +
            TEXT("|Grid=") + Grid->GetPathName() + TEXT("|Slot=") + Slot->GetPathName());
        // Construct naturally requests UIOnly/self focus and flushes input in this disposable headless process.
        MenuSlate = Menu->TakeWidget();
        if (!Bound(TEXT("TakeWidget"))) return false;
        const auto& List = Tiles->GetListItems();
        const auto& Slots = Slot->GetInventoryItemSlotDatas();
        if (!Check(List.Num() == Slots.Num(), TEXT("Saved Warehouse All list does not cover original Slot projection")))
            return false;
        for (int32 Index = 0; Index < List.Num(); ++Index)
        {
            const UObject* Object = List[Index];
            const auto* Id = Object ? FindFProperty<FIntProperty>(
                Object->GetClass(), TEXT("InventorySlotID")) : nullptr;
            if (!Check(Object && Object->GetOuter() == Tiles.Get() && Id &&
                Id->GetPropertyValue_InContainer(Object) == Slots[Index].SlotID &&
                ReadObject(Object, TEXT("CachedInventoryManager")) == Slot.Get() &&
                ReadObject(Object, TEXT("ItemInstance")) == Slots[Index].ItemInstance,
                TEXT("Warehouse list object differs from exact original ordered Slot/item/manager binding")))
                return false;
        }
        RecordConfiguredFactory();
        Close();
        if (!Check(PanelDestructs == 1 && MenuDestructs == 1 &&
            !Grid->OnInventoryContainerDirtyEventNative.IsBoundToObject(Panel.Get()) &&
            !Grid->OnNetworkReplicatedEventNative.IsBoundToObject(Panel.Get()) &&
            Panel->GetOperationFeedbackText().IsEmpty() && Panel->TextBlock_WeightSummary &&
            Panel->TextBlock_WeightSummary->GetText().IsEmpty(),
            TEXT("Owned Warehouse Slate teardown did not remove native Panel bindings and feedback"))) return false;
        return Check(GridBefore == Projection(Grid.Get()) && SlotBefore == Projection(Slot.Get()) && Commits == 0,
            TEXT("Warehouse lifecycle changed original inventory projection or published a business commit"));
    }

    void Close()
    {
        MenuSlate.Reset();
        if (Menu.IsValid()) Menu->ReleaseSlateResources(true);
    }

    void Cleanup()
    {
        Close();
        if (Panel.IsValid() && PanelDestructHandle.IsValid()) Panel->OnNativeDestruct.Remove(PanelDestructHandle);
        if (Menu.IsValid() && MenuDestructHandle.IsValid()) Menu->OnNativeDestruct.Remove(MenuDestructHandle);
        for (auto* Inventory : { static_cast<UHorizonInventoryBaseManagerComponent*>(Grid.Get()),
            static_cast<UHorizonInventoryBaseManagerComponent*>(Slot.Get()) })
        {
            if (!Inventory) continue;
            for (UUserWidget* Widget : { Menu.Get(), GridView.Get(), SlotView.Get(), SlotPanel.Get() })
            {
                if (!Widget) continue;
                Inventory->OnInventoryContainerDirtyEvent.RemoveAll(Widget);
                Inventory->OnNetworkReplicatedEvent.RemoveAll(Widget);
            }
        }
        if (Grid.IsValid() && GridCommitHandle.IsValid())
            Grid->OnInventoryOperationCommittedEventNative.Remove(GridCommitHandle);
        if (Slot.IsValid() && SlotCommitHandle.IsValid())
            Slot->OnInventoryOperationCommittedEventNative.Remove(SlotCommitHandle);
        GridCommitHandle.Reset();
        SlotCommitHandle.Reset();
        PanelDestructHandle.Reset();
        MenuDestructHandle.Reset();
        Menu.Reset();
    }

    FAutomationTestBase& Test;
    double Deadline = 0;
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<UHorizonInventoryGridBasedManagerComponent> Grid;
    TWeakObjectPtr<UHorizonInventorySlotBasedManagerComponent> Slot;
    TStrongObjectPtr<UUserWidget> Menu;
    TWeakObjectPtr<UUserWidget> GridView, SlotView, SlotPanel;
    TWeakObjectPtr<UHorizonInventoryGridBasedPanelWidget> Panel;
    TWeakObjectPtr<UHorizonTileView> Tiles;
    TSharedPtr<SWidget> MenuSlate;
    FDelegateHandle GridCommitHandle, SlotCommitHandle, PanelDestructHandle, MenuDestructHandle;
    int32 Commits = 0, PanelDestructs = 0, MenuDestructs = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHrr0026HeadlessWarehouseBinding,
    "_Validation.HorizonRPGDemo.GridWeightUI.HeadlessWarehouseBinding",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)

bool FHrr0026HeadlessWarehouseBinding::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HrrWarehouseHeadless01::FRun(*this));
    return true;
}

#include "Type/HorizonGameItemInventoryDefinition.h"

namespace HrrWarehousePublicOperations08
{
template <typename T>
FString StructText(const T& Value)
{
    FString Text;
    T::StaticStruct()->ExportText(Text, &Value, nullptr, nullptr, PPF_None, nullptr);
    return Text;
}

class FRun final : public IAutomationLatentCommand
{
public:
    explicit FRun(FAutomationTestBase& InTest, bool bInMatrix = false)
        : Test(InTest), bMatrix(bInMatrix) {}
    ~FRun() override { CleanupWidgets(); }

    bool Update() override
    {
        if (!Deadline) Deadline = FPlatformTime::Seconds() + 25.0;
        if (!FParse::Param(FCommandLine::Get(), TEXT("nullrhi")) || !FSlateApplication::IsInitialized())
        { Check(false, TEXT("Stage A requires the existing NullRHI and initialized Slate context")); return true; }
        Definition.RegistryId = FDataRegistryId(FName(TEXT("DR_GameItem")), FName(TEXT("HealingPotion01")));
        if (!ObserveOriginalOwners() || !Definition.GetGameItemTableRow())
        {
            if (FPlatformTime::Seconds() < Deadline) return false;
            Check(false, TEXT("Stage A original standalone owners or saved HealingPotion01 definition were not ready"));
            return true;
        }
        const bool bPassed = bMatrix ? ExecuteMatrix() : Execute();
        CleanupWidgets();
        Test.AddInfo(FString::Printf(TEXT("STAGE_A_RESULT|Passed=%d|FactoryInvoked=%d|TransferAccepted=%d")
            TEXT("|Returned=%d|Restored=%d|GUIAcceptance=0|SourceSubstitution=0|PolicyMutation=0"),
            int32(bPassed), int32(bFactoryInvoked), int32(bTransferred), int32(bReturned), int32(bRestored)));
        return true;
    }

private:
    bool Check(bool bOk, const FString& Message)
    { if (!bOk) Test.AddError(Message); return bOk; }

    bool ObserveOriginalOwners()
    {
        if (!GEngine) return false;
        UWorld* Match = nullptr;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            UWorld* Candidate = Context.World();
            if (!Candidate || Candidate->WorldType != EWorldType::Game ||
                Candidate->GetPackage()->GetName() != HrrGridViewHeadless01::MapPackage) continue;
            if (Match) return false;
            Match = Candidate;
        }
        APlayerController* Player = Match ? Match->GetFirstPlayerController() : nullptr;
        APlayerState* State = Player ? Player->PlayerState : nullptr;
        AGameStateBase* GameState = Match ? Match->GetGameState() : nullptr;
        auto* OriginalGrid = State ? UHorizonInventoryGridBasedLibrary::GetInventoryManager(State) : nullptr;
        auto* OriginalSlot = GameState ? UHorizonInventorySlotBasedLibrary::GetInventoryManager(GameState) : nullptr;
        if (!Match || Match->GetNetMode() != NM_Standalone || !Match->HasBegunPlay() ||
            !IsValid(Player) || !Player->IsLocalController() || !Player->GetLocalPlayer() || !Player->HasAuthority() ||
            !IsValid(State) || !State->HasAuthority() ||
            State->GetClass()->GetPathName() != HrrGridViewHeadless01::PlayerStateClass ||
            UGameplayStatics::GetPlayerState(Match, 0) != State || !IsValid(GameState) || !GameState->HasAuthority() ||
            !IsValid(OriginalGrid) || !OriginalGrid->IsRegistered() || OriginalGrid->GetOwner() != State ||
            OriginalGrid->GetWorld() != Match || !IsValid(OriginalSlot) || !OriginalSlot->IsRegistered() ||
            OriginalSlot->GetOwner() != GameState || OriginalSlot->GetWorld() != Match) return false;
        TArray<UHorizonInventoryGridBasedManagerComponent*> Grids;
        TArray<UHorizonInventorySlotBasedManagerComponent*> Slots;
        State->GetComponents<UHorizonInventoryGridBasedManagerComponent>(Grids);
        GameState->GetComponents<UHorizonInventorySlotBasedManagerComponent>(Slots);
        if (Grids.Num() != 1 || Grids[0] != OriginalGrid || Slots.Num() != 1 || Slots[0] != OriginalSlot) return false;
        Controller = Player;
        Grid = OriginalGrid;
        Slot = OriginalSlot;
        return true;
    }

    static UObject* ReadObject(const UObject* Object, const TCHAR* Name)
    {
        const auto* Property = Object ? FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name) : nullptr;
        return Property ? Property->GetObjectPropertyValue_InContainer(Object) : nullptr;
    }

    FString ItemState(const UHorizonInventoryItemInstance* Item, bool bPlacement) const
    {
        TArray<FString> State;
        State.Add(FString::Printf(TEXT("Id=%s|Class=%s|Amount=%d|Created=%lld"),
            *Item->GetInstanceId().ToString(), *Item->GetClass()->GetPathName(),
            Item->GetGameItemAmount(), Item->CreatedTime.GetTicks()));
        State.Add(StructText(Item->GetGameItemDefinition()));
        State.Add(StructText(Item->GetGameItemData()));
        for (const auto& Fragment : Item->GetIntrinsicFragments())
        {
            if (!Fragment.IsValid()) { State.Add(TEXT("InvalidIntrinsic")); continue; }
            FString Text;
            Fragment.GetScriptStruct()->ExportText(Text, Fragment.GetMemory(), nullptr, nullptr, PPF_None, nullptr);
            State.Add(Fragment.GetScriptStruct()->GetPathName() + TEXT("|") + Text);
        }
        if (bPlacement)
        {
            State.Add(FString::Printf(TEXT("Object=%s|Outer=%s|Custody=%s|Modified=%lld"), *Item->GetPathName(),
                *GetPathNameSafe(Item->GetOuter()), *GetPathNameSafe(Item->GetInventoryManager()),
                Item->LastModifiedTime.GetTicks()));
            for (int32 Id : Item->GetOccupiedInventorySlotIDs()) State.Add(TEXT("PublicSlot=") + FString::FromInt(Id));
            if (const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item))
            {
                State.Add(StructText(GridItem->GetNormalizedLiveItemGrid()));
                const auto Anchor = GridItem->GetOccupiedInventoryGridIndex();
                State.Add(FString::Printf(TEXT("Anchor=%d,%d"), Anchor.Column, Anchor.Row));
            }
        }
        return FString::Join(State, TEXT("\n"));
    }

    FString Projection(UHorizonInventoryBaseManagerComponent* Inventory,
        const UHorizonInventoryItemInstance* Ignored = nullptr, bool bTotals = true) const
    {
        TArray<FString> State;
        State.Add(FString::Printf(TEXT("Manager=%s|Owner=%s|Class=%s|Registered=%d|Slots=%d|Factory=%s"),
            *Inventory->GetPathName(), *GetPathNameSafe(Inventory->GetOwner()), *Inventory->GetClass()->GetPathName(),
            int32(Inventory->IsRegistered()), Inventory->GetInventorySlotSize(),
            *GetPathNameSafe(Inventory->GetItemInstanceClass().Get())));
        State.Add(StructText(Inventory->GetInventoryCountPolicy()));
        State.Add(StructText(Inventory->GetInventoryWeightPolicy()));
        State.Add(StructText(Inventory->GetInventoryContainerReference()));
        if (bTotals)
        {
            State.Add(FString::Printf(TEXT("Free=%d|Occupied=%d"), Inventory->GetNumFreeInventorySlot(),
                Inventory->GetNumOccupiedInventorySlot()));
            State.Add(StructText(Inventory->QueryInventoryWeight()));
        }
        if (const auto* GridInventory = Cast<UHorizonInventoryGridBasedManagerComponent>(Inventory))
            State.Add(StructText(GridInventory->GetInventoryGridSize()));
        for (const auto& Entry : Inventory->GetInventoryItemSlotDatas())
            State.Add(FString::Printf(TEXT("Slot=%d|Item=%s|Id=%s"), Entry.SlotID,
                !Entry.ItemInstance || Entry.ItemInstance == Ignored
                    ? TEXT("Empty") : *Entry.ItemInstance->GetPathName(),
                !Entry.ItemInstance || Entry.ItemInstance == Ignored
                    ? TEXT("Empty") : *Entry.ItemInstance->GetInstanceId().ToString()));
        TArray<UHorizonInventoryItemInstance*> Items;
        Inventory->GetItemInstances(Items);
        TArray<FString> ItemStates;
        for (const auto* Item : Items)
        {
            if (Item == Ignored) continue;
            FString Text = ItemState(Item, true);
            for (int32 Id : Inventory->GetInventoryItemPlacement(Item).OccupiedSlotIDs)
                Text += TEXT("\nManagerSlot=") + FString::FromInt(Id);
            ItemStates.Add(MoveTemp(Text));
        }
        ItemStates.Sort();
        State.Append(ItemStates);
        return FString::Join(State, TEXT("\n"));
    }

    bool CreateConsumer()
    {
        UClass* Class = LoadClass<UUserWidget>(nullptr, WarehouseMenuClass);
        if (!Check(Class && Class->GetPathName() == WarehouseMenuClass,
            TEXT("Stage A exact saved Warehouse consumer is unavailable"))) return false;
        Menu.Reset(CreateWidget<UUserWidget>(Controller.Get(), Class));
        GridView = Menu.IsValid() ? Cast<UUserWidget>(
            Menu->GetWidgetFromName(TEXT("WBP_InventoryView_GridBased"))) : nullptr;
        SlotView = Menu.IsValid() ? Cast<UUserWidget>(
            Menu->GetWidgetFromName(TEXT("WBP_InventoryView_Warehouse"))) : nullptr;
        Panel = GridView.IsValid() ? Cast<UHorizonInventoryGridBasedPanelWidget>(
            GridView->GetWidgetFromName(TEXT("WBP_InventoryPanel_GridBased"))) : nullptr;
        if (!Check(Menu.IsValid() && Menu->GetOwningPlayer() == Controller.Get() && !Menu->IsDesignTime() &&
            GridView.IsValid() && SlotView.IsValid() && Panel.IsValid() &&
            GridView->GetOwningPlayer() == Controller.Get() && SlotView->GetOwningPlayer() == Controller.Get() &&
            Panel->GetOwningPlayer() == Controller.Get() &&
            GridView->GetClass()->GetPathName() == HrrGridViewHeadless01::ViewClassPath &&
            SlotView->GetClass()->GetPathName() == HrrWarehouseHeadless01::SlotViewClass &&
            Panel->GetClass()->GetPathName() == HrrGridViewHeadless01::PanelClassPath && Bound(),
            TEXT("Stage A authored OnInitialized did not bind the exact original managers"))) return false;
        MenuSlate = Menu->TakeWidget();
        return Check(Bound(), TEXT("Stage A natural TakeWidget detached the original consumer binding"));
    }

    bool Bound() const
    {
        return ReadObject(GridView.Get(), TEXT("CachedInventoryManager")) == Grid.Get() &&
            ReadObject(SlotView.Get(), TEXT("CachedInventoryManager")) == Slot.Get() && Panel.IsValid() &&
            Panel->GetCachedInventoryManager() == Grid.Get() &&
            Panel->InventoryGridSize.Column == Grid->GetInventoryGridSize().Column &&
            Panel->InventoryGridSize.Row == Grid->GetInventoryGridSize().Row;
    }

    FHorizonInventoryOperationResult Submit(const TCHAR* Stage, UHorizonInventoryBaseManagerComponent* Owner,
        const FHorizonInventoryOperationRequest& Request)
    {
        GridReceipts.Reset();
        SlotReceipts.Reset();
        const auto Result = Owner->SubmitInventoryOperation(Request);
        Test.AddInfo(FString::Printf(TEXT("STAGE_A_OPERATION|Stage=%s|Owner=%s|ErrorName=%s|GUIAcceptance=0|Raw=%s"),
            Stage, *Owner->GetPathName(),
            *StaticEnum<EHorizonInventoryOperationError>()->GetNameStringByValue(int64(Result.Error)),
            *StructText(Result)));
        return Result;
    }

    bool ExactCommitted(const FHorizonInventoryOperationRequest& Request,
        const FHorizonInventoryOperationResult& Result, UHorizonInventoryBaseManagerComponent* Owner) const
    {
        const auto& Source = Owner == Grid.Get() ? GridReceipts : SlotReceipts;
        const auto& Other = Owner == Grid.Get() ? SlotReceipts : GridReceipts;
        return Request.OperationId.IsValid() && Result.OperationId == Request.OperationId &&
            Result.Operation == Request.Operation && Result.Status == EHorizonInventoryOperationStatus::Committed &&
            Result.Error == EHorizonInventoryOperationError::None && Result.RequestedAmount == Request.Amount &&
            Result.AcceptedAmount == Request.Amount && Result.RemainderAmount == 0 && Result.ItemDeltas.Num() == 1 &&
            Source.Num() == 1 && Other.IsEmpty() && StructText(Source[0]) == StructText(Result);
    }

    bool Placed(UHorizonInventoryBaseManagerComponent* Owner, const TArray<int32>& Slots) const
    {
        auto* Item = FactoryItem.Get();
        if (!IsValid(Item) || Item->GetInventoryManager() != Owner || Item->GetOuter() != Owner ||
            !Owner->ContainItemInstance(Item) || Owner->GetInventoryItemPlacement(Item).OccupiedSlotIDs != Slots ||
            Item->GetOccupiedInventorySlotIDs() != Slots || Slots.IsEmpty()) return false;
        TArray<int32> Actual;
        for (const auto& Entry : Owner->GetInventoryItemSlotDatas())
            if (Entry.ItemInstance == Item) Actual.Add(Entry.SlotID);
        return Actual == Slots;
    }

    bool WeightDelta(const FHorizonInventoryWeightQueryResult& Before,
        const FHorizonInventoryWeightQueryResult& After, int64 Delta) const
    {
        // Disabled is unavailable budget measurement, never an assertion of physical zero mass.
        if (Before.Status == EHorizonInventoryWeightQueryStatus::Disabled)
            return StructText(Before) == StructText(After);
        if (Before.Status != EHorizonInventoryWeightQueryStatus::Valid) return false;
        auto Expected = Before;
        Expected.CurrentWeightUnits += Delta;
        Expected.RemainingWeightUnits = Expected.bHasLimit
            ? FMath::Max<int64>(0, Expected.MaxWeightUnits - Expected.CurrentWeightUnits) : 0;
        return StructText(Expected) == StructText(After);
    }

    bool Move(const TCHAR* Stage, UHorizonInventoryBaseManagerComponent* From,
        UHorizonInventoryBaseManagerComponent* To, int32 Anchor, const TArray<int32>& TargetSlots,
        int32 Amount = 2, int64 PhysicalMass = 2000000)
    {
        auto* Item = FactoryItem.Get();
        const auto BeforeSlots = From->GetInventoryItemPlacement(Item).OccupiedSlotIDs;
        const FString FromBefore = Projection(From), ToBefore = Projection(To), Recipe = ItemState(Item, false);
        const FString FromOther = Projection(From, Item, false), ToOther = Projection(To, nullptr, false);
        const auto FromWeight = From->QueryInventoryWeight(), ToWeight = To->QueryInventoryWeight();
        const int32 FromOccupied = From->GetNumOccupiedInventorySlot(), ToOccupied = To->GetNumOccupiedInventorySlot();
        const int32 FromFree = From->GetNumFreeInventorySlot(), ToFree = To->GetNumFreeInventorySlot();
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.Operation = EHorizonInventoryOperationType::Move;
        Request.SourceItem = Item;
        Request.ItemDefinition = Item->GetGameItemDefinition();
        Request.TargetInventory = To;
        Request.TargetAnchorSlotID = Anchor;
        Request.Amount = Amount;
        Request.AmountPolicy = EHorizonInventoryAmountPolicy::AllOrNothing;
        Request.bPreferExistingStacks = false;
        const auto Result = Submit(Stage, From, Request);
        if (!Result.IsCommitted())
        {
            const bool bUnchanged = FromBefore == Projection(From) && ToBefore == Projection(To) &&
                GridReceipts.IsEmpty() && SlotReceipts.IsEmpty() && Placed(From, BeforeSlots);
            const bool bTyped = Result.OperationId == Request.OperationId && Result.Operation == Request.Operation &&
                Result.Status == EHorizonInventoryOperationStatus::Rejected &&
                Result.Error != EHorizonInventoryOperationError::None && Result.RequestedAmount == Amount &&
                Result.AcceptedAmount == 0 && Result.RemainderAmount == Amount && Result.ItemDeltas.IsEmpty();
            Test.AddInfo(FString::Printf(TEXT("STAGE_A_REJECT|Stage=%s|StateUnchanged=%d|TypedTerminal=%d")
                TEXT("|FactoryClass=%s|Custody=%s|Amount=%d|GridWeight=%s|GUIAcceptance=0"),
                Stage, int32(bUnchanged), int32(bTyped), *Item->GetClass()->GetPathName(),
                *GetPathNameSafe(Item->GetInventoryManager()), Item->GetGameItemAmount(),
                *StructText(Grid->QueryInventoryWeight())));
            Check(bUnchanged && bTyped,
                TEXT("Stage A rejected transfer mutated state or lost typed terminal evidence"));
            return Check(false, FString(TEXT("Stage A intended-success original-factory transfer failed: ")) +
                StaticEnum<EHorizonInventoryOperationError>()->GetNameStringByValue(int64(Result.Error)));
        }
        if (!Check(ExactCommitted(Request, Result, From),
            TEXT("Stage A transfer did not publish one exact source receipt")))
            return false;
        const auto& Delta = Result.ItemDeltas[0];
        FHorizonInventoryGridBasedItemGrid Live;
        const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item);
        const bool bShape = GridItem && UHorizonInventoryGridBasedLibrary::GetLiveItemGrid(GridItem, Live) &&
            StructText(Live) == EffectiveFootprint && GridItem->HasNormalizedLiveItemGrid() &&
            StructText(GridItem->GetNormalizedLiveItemGrid()) == EffectiveFootprint;
        bool bGridAnchor = true;
        if (const auto* TargetGrid = Cast<UHorizonInventoryGridBasedManagerComponent>(To))
        {
            const auto Size = TargetGrid->GetInventoryGridSize();
            const auto ActualAnchor = GridItem ? GridItem->GetOccupiedInventoryGridIndex()
                : FHorizonInventoryGridBasedGridIndex();
            bGridAnchor = Size.Column > 0 && ActualAnchor.Column == Anchor % Size.Column &&
                ActualAnchor.Row == Anchor / Size.Column;
        }
        return Check(Delta.Item == Item && Delta.ItemInstanceId == Item->GetInstanceId() &&
            Delta.BeforeInventory == From && Delta.AfterInventory == To && Delta.BeforeAmount == Amount &&
            Delta.AfterAmount == Amount && Delta.BeforeSlotIDs == BeforeSlots && Delta.AfterSlotIDs == TargetSlots &&
            Delta.AfterAnchorSlotID == Anchor && !From->ContainItemInstance(Item) && Placed(To, TargetSlots) &&
            ItemState(Item, false) == Recipe && bShape && bGridAnchor &&
            Projection(From, nullptr, false) == FromOther &&
            Projection(To, Item, false) == ToOther &&
            WeightDelta(FromWeight, From->QueryInventoryWeight(), -PhysicalMass) &&
            WeightDelta(ToWeight, To->QueryInventoryWeight(), PhysicalMass) &&
            From->GetNumOccupiedInventorySlot() == FromOccupied - BeforeSlots.Num() &&
            To->GetNumOccupiedInventorySlot() == ToOccupied + TargetSlots.Num() &&
            From->GetNumFreeInventorySlot() == FromFree + BeforeSlots.Num() &&
            To->GetNumFreeInventorySlot() == ToFree - TargetSlots.Num() && Bound(),
            TEXT("Stage A committed transfer changed identity, recipe, mass, placement, custody or unrelated state"));
    }

    bool FactoryAdd()
    {
        SourceAnchor = Slot->FindFirstFreeInventorySlotID();
        if (!Check(SourceAnchor != INDEX_NONE && !Slot->GetItemInstanceBySlotID(SourceAnchor),
            TEXT("Stage A original Warehouse has no empty setup Slot"))) return false;
        UClass* Configured = Slot->GetItemInstanceClass().Get();
        UClass* Effective = Configured ? Configured : UHorizonInventoryItemInstance::StaticClass();
        const auto SlotWeightBefore = Slot->QueryInventoryWeight();
        const int32 Occupied = Slot->GetNumOccupiedInventorySlot(), Free = Slot->GetNumFreeInventorySlot();
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.ItemDefinition = Definition;
        Request.TargetAnchorSlotID = SourceAnchor;
        Request.Amount = 2;
        Request.AmountPolicy = EHorizonInventoryAmountPolicy::AllOrNothing;
        Request.bPreferExistingStacks = false;
        bFactoryInvoked = true;
        const auto Result = Submit(TEXT("Setup.OriginalSlotFactoryAdd"), Slot.Get(), Request);
        if (Result.ItemDeltas.Num() == 1) FactoryItem.Reset(Result.ItemDeltas[0].Item.Get());
        if (!Check(ExactCommitted(Request, Result, Slot.Get()) && FactoryItem.IsValid(),
            TEXT("Stage A actual original Slot Add did not create one fully committed factory item"))) return false;
        auto* Item = FactoryItem.Get();
        const auto Mass = FHorizonGameItemInventoryDefinitionResolver::Resolve<FHorizonInventoryWeightTableRowFragment>(
            Item->GetGameItemDefinition());
        const auto Containers = FHorizonGameItemInventoryDefinitionResolver::Resolve<
            FHorizonInventoryContainerTableRowFragment>(Item->GetGameItemDefinition());
        FHorizonInventoryGridBasedItemGrid Footprint;
        auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item);
        const bool bLive = GridItem && UHorizonInventoryGridBasedLibrary::GetLiveItemGrid(GridItem, Footprint);
        if (!bLive && !UHorizonInventoryGridBasedLibrary::NormalizeItemGrid(
            UHorizonInventoryGridBasedLibrary::GetItemGrid(Item->GetGameItemDefinition()), Footprint))
            return Check(false, TEXT("Stage A definition candidate footprint is unavailable"));
        EffectiveFootprint = StructText(Footprint);
        Test.AddInfo(FString::Printf(TEXT("STAGE_A_FACTORY|Configured=%s|Effective=%s|Actual=%s|Id=%s")
            TEXT("|Amount=%d|Outer=%s|Custody=%s|GridSubtype=%d|HasNormalizedLiveItemGrid=%d")
            TEXT("|PublicGetLiveGridResolved=%d|CandidateFootprint=%s")
            TEXT("|UnitMassAvailable=%d|UnitMass=%lld|PhysicalMass=%lld|SlotPolicyEnabled=%d|SlotQuery=%s")
            TEXT("|Recipe=%s|GUIAcceptance=0|OriginalFactory=1"), *GetPathNameSafe(Configured),
            *GetPathNameSafe(Effective), *Item->GetClass()->GetPathName(), *Item->GetInstanceId().ToString(),
            Item->GetGameItemAmount(), *GetPathNameSafe(Item->GetOuter()),
            *GetPathNameSafe(Item->GetInventoryManager()), int32(GridItem != nullptr),
            int32(GridItem && GridItem->HasNormalizedLiveItemGrid()), int32(bLive),
            *EffectiveFootprint, int32(Mass.Fragment != nullptr), Mass.Fragment ? Mass.Fragment->UnitWeightUnits : 0,
            Mass.Fragment && Mass.Fragment->UnitWeightUnits == 1000000 && Item->GetGameItemAmount() == 2
                ? 2000000LL : -1LL,
            int32(Slot->GetInventoryWeightPolicy().bEnabled), *StructText(Slot->QueryInventoryWeight()),
            *ItemState(Item, true)));
        for (const auto& Fragment : Item->GetIntrinsicFragments())
            if (!Check(Fragment.IsValid(), TEXT("Stage A original factory returned an invalid intrinsic fragment")))
                return false;
        const auto& Delta = Result.ItemDeltas[0];
        return Check(Item->GetClass() == Effective && Item->GetInstanceId().IsValid() &&
            Item->GetGameItemAmount() == 2 && StructText(Item->GetGameItemDefinition()) == StructText(Definition) &&
            Item->GetGameItemDefinition().GetGameItemTableRow() == Definition.GetGameItemTableRow() &&
            Delta.ItemInstanceId == Item->GetInstanceId() && Delta.BeforeInventory == nullptr &&
            Delta.AfterInventory == Slot.Get() && Delta.BeforeAmount == 0 && Delta.AfterAmount == 2 &&
            Delta.BeforeSlotIDs.IsEmpty() && Delta.AfterSlotIDs == TArray<int32>{SourceAnchor} &&
            Delta.AfterAnchorSlotID == SourceAnchor && Placed(Slot.Get(), {SourceAnchor}) &&
            Slot->GetNumOccupiedInventorySlot() == Occupied + 1 && Slot->GetNumFreeInventorySlot() == Free - 1 &&
            Mass.Fragment && Mass.Fragment->UnitWeightUnits == 1000000 &&
            (!Containers.Fragment || Containers.Fragment->OwnedContainers.IsEmpty()) &&
            WeightDelta(SlotWeightBefore, Slot->QueryInventoryWeight(), 2000000) &&
            Projection(Slot.Get(), Item, false) == SlotOtherBefore && Projection(Grid.Get()) == GridBefore && Bound(),
            TEXT("Stage A original factory item definition, identity, quantity, mass, placement")
                TEXT(" or unrelated state differs"));
    }

    bool RestoreSetup()
    {
        if (!FactoryItem.IsValid()) return Check(false, TEXT("Stage A setup item unavailable for public restoration"));
        auto* Item = FactoryItem.Get();
        if (Item->GetInventoryManager() == Grid.Get() &&
            !Move(TEXT("Restore.ReturnOriginalFactoryItem"), Grid.Get(), Slot.Get(), SourceAnchor, {SourceAnchor}))
            return false;
        if (!Check(Placed(Slot.Get(), {SourceAnchor}) && Item->GetGameItemAmount() == 2,
            TEXT("Stage A restoration refused unknown item custody or quantity"))) return false;
        const FString GridRestoreBefore = Projection(Grid.Get());
        const FGuid OriginalId = Item->GetInstanceId();
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.Operation = EHorizonInventoryOperationType::Remove;
        Request.SourceItem = Item;
        Request.ItemDefinition = Item->GetGameItemDefinition();
        Request.Amount = 2;
        const auto Result = Submit(TEXT("Restore.RemoveOnlyFactorySetupItem"), Slot.Get(), Request);
        if (!Check(ExactCommitted(Request, Result, Slot.Get()),
            TEXT("Stage A public setup removal did not publish one exact receipt"))) return false;
        const auto& Delta = Result.ItemDeltas[0];
        bRestored = Delta.Item == Item && Delta.ItemInstanceId == OriginalId &&
            Delta.BeforeInventory == Slot.Get() && Delta.AfterInventory == nullptr &&
            Delta.BeforeAmount == 2 && Delta.AfterAmount == 0 &&
            Delta.BeforeSlotIDs == TArray<int32>{SourceAnchor} && Delta.AfterSlotIDs.IsEmpty() &&
            !Slot->ContainItemInstance(Item) && !Grid->ContainItemInstance(Item) &&
            Projection(Grid.Get()) == GridRestoreBefore && Projection(Grid.Get()) == GridBefore &&
            Projection(Slot.Get()) == SlotBefore;
        Test.AddInfo(FString::Printf(TEXT("STAGE_A_RESTORATION|OriginalProjectionRestored=%d|GUIAcceptance=0"),
            int32(bRestored)));
        return Check(bRestored, TEXT("Stage A public restoration did not restore both original inventory projections"));
    }

    bool Execute()
    {
        const auto Weight = Grid->QueryInventoryWeight();
        const auto& Policy = Grid->GetInventoryWeightPolicy();
        const auto* Row = Definition.GetGameItemTableRow();
        if (!Check(Policy.bEnabled && Policy.bHasLimit && Policy.MaxWeightUnits == 5000000 &&
            Policy.EquippedWeightPolicy == EHorizonInventoryEquippedWeightPolicy::Count &&
            Weight.Status == EHorizonInventoryWeightQueryStatus::Valid && Weight.CurrentWeightUnits == 0 &&
            Weight.MaxWeightUnits == 5000000 && Weight.RemainingWeightUnits == 5000000 && Weight.bHasLimit &&
            Grid->GetNumOccupiedInventorySlot() == 0 && Grid->GetInventorySlotSize() > 0 &&
            Grid->GetInventorySlotSize() <= 1024 && Row && Row->MaxStackAmount >= 2,
            TEXT("Stage A requires unchanged empty original 5 kg Grid and saved Potion2 stack capability")))
            return false;
        GridBefore = Projection(Grid.Get());
        SlotBefore = Projection(Slot.Get());
        SlotOtherBefore = Projection(Slot.Get(), nullptr, false);
        if (!CreateConsumer() || !Check(GridBefore == Projection(Grid.Get()) && SlotBefore == Projection(Slot.Get()),
            TEXT("Stage A saved consumer creation changed original inventory state"))) return false;
        GridHandle = Grid->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult& Result) { GridReceipts.Add(Result); });
        SlotHandle = Slot->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult& Result) { SlotReceipts.Add(Result); });
        bool bPassed = FactoryAdd();
        if (bPassed)
        {
            FHorizonInventoryGridBasedItemGrid Footprint;
            const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(FactoryItem.Get());
            const bool bLive = GridItem && UHorizonInventoryGridBasedLibrary::GetLiveItemGrid(GridItem, Footprint);
            if (!bLive) UHorizonInventoryGridBasedLibrary::NormalizeItemGrid(
                UHorizonInventoryGridBasedLibrary::GetItemGrid(FactoryItem->GetGameItemDefinition()), Footprint);
            TArray<int32> TargetSlots;
            const auto Size = Grid->GetInventoryGridSize();
            const bool bFits = UHorizonInventoryGridBasedLibrary::GetCandidateItemGridInventorySlotIDs(
                Size, FHorizonInventoryGridBasedGridIndex(0, 0), Footprint, TargetSlots) && !TargetSlots.IsEmpty();
            bPassed = Check(bFits, TEXT("Stage A saved definition candidate does not fit the unchanged empty Grid"));
            if (bPassed)
            {
                bPassed = Move(TEXT("Acceptance.OriginalFactorySlotToGrid"), Slot.Get(), Grid.Get(), 0, TargetSlots);
                bTransferred = bPassed;
                if (bPassed)
                {
                    bPassed = Check(Grid->QueryInventoryWeight().CurrentWeightUnits == 2000000,
                        TEXT("Stage A accepted original factory stack did not measure exactly 2 kg")) &&
                        Move(TEXT("Acceptance.ReturnSameFactoryItem"), Grid.Get(), Slot.Get(),
                            SourceAnchor, {SourceAnchor});
                    bReturned = bPassed;
                }
            }
        }
        // Public restoration is separate evidence; it cannot turn an earlier acceptance failure into success.
        const bool bRestorePassed = FactoryItem.IsValid() && RestoreSetup();
        return bPassed && bRestorePassed;
    }

    struct FMatrixFixture
    {
        TWeakObjectPtr<UHorizonInventoryItemInstance> Item;
        FGuid Id;
        FHorizonGameItemDefinition Definition;
        FHorizonInventoryContainerReference InitialContainer;
        int32 Amount = 0;
    };

    static FHorizonGameItemDefinition MatrixDefinition(const TCHAR* Registry, const TCHAR* Row)
    {
        FHorizonGameItemDefinition Value;
        Value.RegistryId = FDataRegistryId(FName(Registry), FName(Row));
        return Value;
    }

    FString MatrixActorProjection(AActor* Owner) const
    {
        TArray<UHorizonInventoryBaseManagerComponent*> Components;
        Owner->GetComponents<UHorizonInventoryBaseManagerComponent>(Components);
        TArray<FString> States;
        for (auto* Component : Components)
        {
            if (!IsValid(Component)) continue;
            States.Add(FString::Printf(TEXT("Graph=%d|Staged=%d|Retiring=%d|%s"),
                int32(Component->IsInventoryContainerGraphParticipant()), int32(Component->IsOwnedContainerStaged()),
                int32(Component->IsOwnedContainerRetiring()), *Projection(Component)));
        }
        States.Sort();
        return FString::Join(States, TEXT("\n"));
    }

    UHorizonInventorySlotBasedManagerComponent* MatrixChild(AActor* Owner, const FGuid& ParentId) const
    {
        TArray<UHorizonInventoryBaseManagerComponent*> Components;
        Owner->GetComponents<UHorizonInventoryBaseManagerComponent>(Components);
        if (Components.Num() > 128) return nullptr;
        UHorizonInventorySlotBasedManagerComponent* Match = nullptr;
        for (auto* Component : Components)
        {
            if (!IsValid(Component) || !Component->IsRegistered() ||
                !Component->IsInventoryContainerGraphParticipant() || Component->IsOwnedContainerStaged() ||
                Component->IsOwnedContainerRetiring()) continue;
            const auto Ref = Component->GetInventoryContainerReference();
            if (Ref.OwnerItemInstanceId != ParentId || Ref.ContainerKey != FName(TEXT("BagContents"))) continue;
            auto* Child = Cast<UHorizonInventorySlotBasedManagerComponent>(Component);
            if (Match || !Child || Child->GetOwner() != Owner || Child->GetWorld() != Controller->GetWorld())
                return nullptr;
            Match = Child;
        }
        return Match;
    }

    FString MatrixChildRecipe(UHorizonInventorySlotBasedManagerComponent* Child,
        UHorizonInventoryItemInstance* Cargo) const
    {
        TArray<FString> State;
        State.Add(Child->GetClass()->GetPathName());
        State.Add(StructText(Child->GetInventoryContainerReference()));
        State.Add(StructText(Child->GetInventoryCountPolicy()));
        State.Add(StructText(Child->GetInventoryWeightPolicy()));
        State.Add(StructText(Child->QueryInventoryWeight()));
        State.Add(FString::Printf(TEXT("Capacity=%d|Free=%d|Occupied=%d|Factory=%s"),
            Child->GetInventorySlotSize(), Child->GetNumFreeInventorySlot(), Child->GetNumOccupiedInventorySlot(),
            *GetPathNameSafe(Child->GetItemInstanceClass().Get())));
        State.Add(ItemState(Cargo, false));
        for (const auto& SlotData : Child->GetInventoryItemSlotDatas())
            State.Add(FString::Printf(TEXT("Slot=%d|Id=%s"), SlotData.SlotID,
                SlotData.ItemInstance ? *SlotData.ItemInstance->GetInstanceId().ToString() : TEXT("Empty")));
        for (int32 Id : Child->GetInventoryItemPlacement(Cargo).OccupiedSlotIDs)
            State.Add(TEXT("ManagerSlot=") + FString::FromInt(Id));
        for (int32 Id : Cargo->GetOccupiedInventorySlotIDs()) State.Add(TEXT("PublicSlot=") + FString::FromInt(Id));
        return FString::Join(State, TEXT("\n"));
    }

    bool MatrixCargoBound(AActor* Owner, UHorizonInventoryItemInstance* Bag,
        UHorizonInventoryItemInstance* Cargo, const FString& ExpectedRecipe)
    {
        auto* Child = MatrixChild(Owner, Bag->GetInstanceId());
        return Check(Child && Cargo->GetInventoryManager() == Child && Cargo->GetOuter() == Child &&
            Child->ContainItemInstance(Cargo) && Cargo->GetGameItemAmount() == 1 &&
            MatrixChildRecipe(Child, Cargo) == ExpectedRecipe,
            TEXT("Stage A filled move did not retain exact Cargo identity, recipe, child configuration or custody"));
    }

    FHorizonInventoryOperationResult MatrixSubmit(const TCHAR* Stage,
        UHorizonInventoryBaseManagerComponent* Owner, const FHorizonInventoryOperationRequest& Request)
    {
        MatrixChildReceipts.Reset();
        FDelegateHandle ChildHandle;
        if (Owner != Grid.Get() && Owner != Slot.Get())
            ChildHandle = Owner->OnInventoryOperationCommittedEventNative.AddLambda(
                [this](const FHorizonInventoryOperationResult& Result) { MatrixChildReceipts.Add(Result); });
        const auto Result = Submit(Stage, Owner, Request);
        if (ChildHandle.IsValid()) Owner->OnInventoryOperationCommittedEventNative.Remove(ChildHandle);
        return Result;
    }

    bool MatrixCommitted(const FHorizonInventoryOperationRequest& Request,
        const FHorizonInventoryOperationResult& Result, UHorizonInventoryBaseManagerComponent* Owner) const
    {
        if (Owner == Grid.Get() || Owner == Slot.Get()) return ExactCommitted(Request, Result, Owner);
        return Result.OperationId == Request.OperationId && Request.OperationId.IsValid() &&
            Result.Operation == Request.Operation && Result.Status == EHorizonInventoryOperationStatus::Committed &&
            Result.Error == EHorizonInventoryOperationError::None && Result.RequestedAmount == Request.Amount &&
            Result.AcceptedAmount == Request.Amount && Result.RemainderAmount == 0 && Result.ItemDeltas.Num() == 1 &&
            MatrixChildReceipts.Num() == 1 && StructText(MatrixChildReceipts[0]) == StructText(Result) &&
            GridReceipts.IsEmpty() && SlotReceipts.IsEmpty();
    }

    int64 MatrixUnitMass(const UHorizonInventoryItemInstance* Item) const
    {
        const auto Weight = FHorizonGameItemInventoryDefinitionResolver::Resolve<
            FHorizonInventoryWeightTableRowFragment>(Item->GetGameItemDefinition());
        return Weight.Fragment ? Weight.Fragment->UnitWeightUnits : -1;
    }

    bool MatrixAdd(const TCHAR* Stage, UHorizonInventoryBaseManagerComponent* Owner,
        const FHorizonGameItemDefinition& ItemDefinition, int32 Amount, int64 ExpectedUnitMass,
        TWeakObjectPtr<UHorizonInventoryItemInstance>& OutItem)
    {
        const int32 Anchor = Owner->FindFirstFreeInventorySlotID();
        if (!Check(Anchor != INDEX_NONE && !Owner->GetItemInstanceBySlotID(Anchor),
            TEXT("Stage A independent setup has no empty destination anchor"))) return false;
        const FString OtherBefore = Projection(Owner, nullptr, false);
        const auto WeightBefore = Owner->QueryInventoryWeight();
        const int32 Occupied = Owner->GetNumOccupiedInventorySlot(), Free = Owner->GetNumFreeInventorySlot();
        UClass* Configured = Owner->GetItemInstanceClass().Get();
        UClass* Effective = Configured ? Configured : UHorizonInventoryItemInstance::StaticClass();
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.ItemDefinition = ItemDefinition;
        Request.TargetAnchorSlotID = Anchor;
        Request.Amount = Amount;
        Request.AmountPolicy = EHorizonInventoryAmountPolicy::AllOrNothing;
        Request.bPreferExistingStacks = false;
        bFactoryInvoked |= Owner == Slot.Get();
        const auto Result = MatrixSubmit(Stage, Owner, Request);
        if (Result.ItemDeltas.Num() == 1 && IsValid(Result.ItemDeltas[0].Item.Get()))
        {
            OutItem = Result.ItemDeltas[0].Item.Get();
            FMatrixFixture Fixture;
            Fixture.Item = OutItem;
            Fixture.Id = OutItem->GetInstanceId();
            Fixture.Definition = ItemDefinition;
            Fixture.InitialContainer = Owner->GetInventoryContainerReference();
            Fixture.Amount = Amount;
            MatrixFixtures.Add(MoveTemp(Fixture));
        }
        if (!Check(MatrixCommitted(Request, Result, Owner) && OutItem.IsValid(),
            TEXT("Stage A independent setup did not return one exact source-only Add receipt"))) return false;
        auto* Item = OutItem.Get();
        const auto& Delta = Result.ItemDeltas[0];
        const auto Placement = Owner->GetInventoryItemPlacement(Item).OccupiedSlotIDs;
        int32 SlotOccurrences = 0;
        for (const auto& Entry : Owner->GetInventoryItemSlotDatas()) if (Entry.ItemInstance == Item) ++SlotOccurrences;
        for (const auto& Fragment : Item->GetIntrinsicFragments())
            if (!Check(Fragment.IsValid(), TEXT("Stage A fixture factory returned an invalid intrinsic fragment")))
                return false;
        FHorizonInventoryGridBasedItemGrid Live;
        const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item);
        const bool bGridCapable = GridItem && UHorizonInventoryGridBasedLibrary::GetLiveItemGrid(GridItem, Live);
        Test.AddInfo(FString::Printf(TEXT("STAGE_A_MATRIX_FACTORY|Stage=%s|Factory=%s|Actual=%s|Id=%s|Amount=%d")
            TEXT("|UnitMass=%lld|GridSubtype=%d|HasNormalizedLiveItemGrid=%d|PublicGetLiveGridResolved=%d")
            TEXT("|Shape=%s|Custody=%s|Weight=%s|Recipe=%s|GUIAcceptance=0"), Stage,
            *GetPathNameSafe(Configured), *Item->GetClass()->GetPathName(), *Item->GetInstanceId().ToString(),
            Item->GetGameItemAmount(), MatrixUnitMass(Item), int32(GridItem != nullptr),
            int32(GridItem && GridItem->HasNormalizedLiveItemGrid()), int32(bGridCapable),
            bGridCapable ? *StructText(Live) : TEXT("Unavailable"),
            *GetPathNameSafe(Item->GetInventoryManager()), *StructText(Owner->QueryInventoryWeight()),
            *ItemState(Item, true)));
        return Check(Item->GetClass() == Effective && Item->GetInstanceId().IsValid() &&
            !Item->HasAnyFlags(RF_ClassDefaultObject) && Item->GetGameItemAmount() == Amount &&
            StructText(Item->GetGameItemDefinition()) == StructText(ItemDefinition) &&
            Item->GetGameItemDefinition().GetGameItemTableRow() == ItemDefinition.GetGameItemTableRow() &&
            Item->GetInventoryManager() == Owner && Item->GetOuter() == Owner && Owner->ContainItemInstance(Item) &&
            Placement == Item->GetOccupiedInventorySlotIDs() && SlotOccurrences == Placement.Num() &&
            Delta.ItemInstanceId == Item->GetInstanceId() && Delta.BeforeInventory == nullptr &&
            Delta.AfterInventory == Owner && Delta.BeforeAmount == 0 && Delta.AfterAmount == Amount &&
            Delta.BeforeSlotIDs.IsEmpty() && Delta.AfterSlotIDs == Placement && Delta.AfterAnchorSlotID == Anchor &&
            Owner->GetNumOccupiedInventorySlot() == Occupied + Placement.Num() &&
            Owner->GetNumFreeInventorySlot() == Free - Placement.Num() &&
            MatrixUnitMass(Item) == ExpectedUnitMass &&
            WeightDelta(WeightBefore, Owner->QueryInventoryWeight(), ExpectedUnitMass * Amount) &&
            Projection(Owner, Item, false) == OtherBefore && (Owner != Slot.Get() || bGridCapable) && Bound(),
            TEXT("Stage A original saved factory setup changed recipe, quantity, mass, placement or unrelated state"));
    }

    bool MatrixTargets(UHorizonInventoryItemInstance* Item, int32& Fit, TArray<int32>& FitSlots,
        int32& RejectEdge, bool& CountFits)
    {
        Fit = RejectEdge = INDEX_NONE;
        FitSlots.Reset();
        const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item);
        FHorizonInventoryGridBasedItemGrid Shape;
        if (!Check(GridItem && UHorizonInventoryGridBasedLibrary::GetLiveItemGrid(GridItem, Shape),
            TEXT("Stage A original Slot factory item has no public live Grid capability"))) return false;
        const auto Size = Grid->GetInventoryGridSize();
        const auto& Count = Grid->GetInventoryCountPolicy();
        CountFits = Shape.ExplicitSlotIDs.Num() > 0 && Count.IsValid() &&
            (!Count.bHasLimit || int64(Grid->GetNumOccupiedInventorySlot()) + Shape.ExplicitSlotIDs.Num()
                <= Count.MaxOccupiedCells);
        for (int32 Anchor = 0; Anchor < Grid->GetInventorySlotSize(); ++Anchor)
        {
            if (Grid->GetItemInstanceBySlotID(Anchor)) continue;
            TArray<int32> Slots;
            const bool bFits = UHorizonInventoryGridBasedLibrary::GetCandidateItemGridInventorySlotIDs(Size,
                FHorizonInventoryGridBasedGridIndex(Anchor % Size.Column, Anchor / Size.Column), Shape, Slots);
            bool bEmpty = bFits && Slots.Num() == Shape.ExplicitSlotIDs.Num();
            for (int32 Id : Slots) bEmpty &= Grid->GetItemInstanceBySlotID(Id) == nullptr;
            if (bEmpty && Fit == INDEX_NONE) { Fit = Anchor; FitSlots = Slots; }
            const bool bEdge = Anchor % Size.Column == Size.Column - 1 || Anchor / Size.Column == Size.Row - 1;
            if (!bFits && bEdge && (Shape.Size.Column > 1 || Shape.Size.Row > 1) && RejectEdge == INDEX_NONE)
                RejectEdge = Anchor;
        }
        return Check(Fit != INDEX_NONE && CountFits,
            TEXT("Stage A source footprint lacks an empty fitting/count-admitted target"));
    }

    bool MatrixMove(const TCHAR* Stage, UHorizonInventoryItemInstance* Item,
        UHorizonInventoryBaseManagerComponent* From, UHorizonInventoryBaseManagerComponent* To,
        int32 Anchor, const TArray<int32>& TargetSlots, int32 Amount, int64 PhysicalMass)
    {
        const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item);
        FHorizonInventoryGridBasedItemGrid Shape;
        if (!Check(GridItem && UHorizonInventoryGridBasedLibrary::GetLiveItemGrid(GridItem, Shape),
            TEXT("Stage A original factory item lost its public live footprint before Move"))) return false;
        FactoryItem.Reset(Item);
        EffectiveFootprint = StructText(Shape);
        return Move(Stage, From, To, Anchor, TargetSlots, Amount, PhysicalMass);
    }

    bool MatrixReject(const TCHAR* Stage, UHorizonInventoryItemInstance* Item, int32 Anchor,
        EHorizonInventoryOperationError ExpectedError, int32 Amount, int64 PhysicalMass)
    {
        const FString SourceBefore = Projection(Slot.Get()), TargetBefore = Projection(Grid.Get());
        const FString SourceActorBefore = MatrixActorProjection(Slot->GetOwner());
        const FString TargetActorBefore = MatrixActorProjection(Grid->GetOwner());
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.Operation = EHorizonInventoryOperationType::Move;
        Request.SourceItem = Item;
        Request.ItemDefinition = Item->GetGameItemDefinition();
        Request.TargetInventory = Grid.Get();
        Request.TargetAnchorSlotID = Anchor;
        Request.Amount = Amount;
        Request.AmountPolicy = EHorizonInventoryAmountPolicy::AllOrNothing;
        Request.bPreferExistingStacks = false;
        const auto Result = Submit(Stage, Slot.Get(), Request);
        const bool bUnchanged = SourceBefore == Projection(Slot.Get()) && TargetBefore == Projection(Grid.Get()) &&
            SourceActorBefore == MatrixActorProjection(Slot->GetOwner()) &&
            TargetActorBefore == MatrixActorProjection(Grid->GetOwner());
        Test.AddInfo(FString::Printf(TEXT("STAGE_A_MATRIX_REJECTION|Stage=%s|StateUnchanged=%d|ExpectedError=%s")
            TEXT("|ProjectedMass=%lld|MaxMass=%lld|SourceQty=%d|SourceId=%s|GUIAcceptance=0"), Stage,
            int32(bUnchanged),
            *StaticEnum<EHorizonInventoryOperationError>()->GetNameStringByValue(int64(ExpectedError)),
            Grid->QueryInventoryWeight().CurrentWeightUnits + PhysicalMass,
            Grid->QueryInventoryWeight().MaxWeightUnits, Item->GetGameItemAmount(), *Item->GetInstanceId().ToString()));
        return Check(Result.OperationId == Request.OperationId && Result.Operation == Request.Operation &&
            Result.Status == EHorizonInventoryOperationStatus::Rejected && Result.Error == ExpectedError &&
            Result.RequestedAmount == Amount && Result.AcceptedAmount == 0 && Result.RemainderAmount == Amount &&
            Result.ItemDeltas.IsEmpty() && GridReceipts.IsEmpty() && SlotReceipts.IsEmpty() && bUnchanged && Bound(),
            TEXT("Stage A expected rejection changed root/subtree state")
                TEXT(" or returned a different typed terminal result"));
    }

    bool MatrixRotate(const TCHAR* Stage, UHorizonInventoryItemInstance* Item,
        EHorizonInventoryRotationDirection Direction)
    {
        const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item);
        FHorizonInventoryGridBasedItemGrid BeforeShape, ExpectedShape;
        if (!Check(GridItem && Grid->CanRotate(Item) &&
            UHorizonInventoryGridBasedLibrary::GetLiveItemGrid(GridItem, BeforeShape) &&
            UHorizonInventoryGridBasedLibrary::RotateNormalizedItemGrid(BeforeShape, Direction, ExpectedShape) &&
            StructText(BeforeShape) != StructText(ExpectedShape),
            TEXT("Stage A saved Blade does not expose a non-symmetric public rotation"))) return false;
        const auto Anchor = GridItem->GetOccupiedInventoryGridIndex();
        TArray<int32> ExpectedSlots;
        if (!Check(UHorizonInventoryGridBasedLibrary::GetCandidateItemGridInventorySlotIDs(
            Grid->GetInventoryGridSize(), Anchor, ExpectedShape, ExpectedSlots) &&
            ExpectedSlots.Num() == BeforeShape.ExplicitSlotIDs.Num(),
            TEXT("Stage A rotation candidate does not fit at the unchanged original anchor"))) return false;
        const FString Stable = ItemState(Item, false), Other = Projection(Grid.Get(), Item, false);
        const FString SourceBefore = Projection(Slot.Get()), WeightBefore = StructText(Grid->QueryInventoryWeight());
        GridReceipts.Reset();
        SlotReceipts.Reset();
        int32 Dirty = 0;
        const auto Handle = Grid->OnInventoryContainerDirtyEventNative.AddLambda([&Dirty] { ++Dirty; });
        TArray<int32> NewSlots;
        const bool bRotated = Grid->TryRotate(Item, Direction, NewSlots);
        Grid->OnInventoryContainerDirtyEventNative.Remove(Handle);
        FHorizonInventoryGridBasedItemGrid ActualShape;
        const bool bShape = UHorizonInventoryGridBasedLibrary::GetLiveItemGrid(GridItem, ActualShape) &&
            StructText(ActualShape) == StructText(ExpectedShape) && GridItem->HasNormalizedLiveItemGrid() &&
            StructText(GridItem->GetNormalizedLiveItemGrid()) == StructText(ExpectedShape);
        FactoryItem.Reset(Item);
        Test.AddInfo(FString::Printf(TEXT("STAGE_A_MATRIX_ROTATION|Stage=%s|Returned=%d|Direction=%d|DirtyCallbacks=%d")
            TEXT("|CanonicalCommitCallbacks=%d|TypedRotateReceiptAvailable=0|Anchor=%d,%d|Before=%s|After=%s")
            TEXT("|Weight=%s|GUIAcceptance=0"), Stage, int32(bRotated), int32(Direction), Dirty,
            GridReceipts.Num() + SlotReceipts.Num(), Anchor.Column, Anchor.Row,
            *StructText(BeforeShape), *StructText(ActualShape), *StructText(Grid->QueryInventoryWeight())));
        const auto ActualAnchor = GridItem->GetOccupiedInventoryGridIndex();
        return Check(bRotated && Dirty == 1 && GridReceipts.IsEmpty() && SlotReceipts.IsEmpty() &&
            NewSlots == ExpectedSlots && Placed(Grid.Get(), ExpectedSlots) && bShape &&
            ActualAnchor.Column == Anchor.Column && ActualAnchor.Row == Anchor.Row &&
            ItemState(Item, false) == Stable && Projection(Grid.Get(), Item, false) == Other &&
            Projection(Slot.Get()) == SourceBefore &&
            StructText(Grid->QueryInventoryWeight()) == WeightBefore && Bound(),
            TEXT("Stage A public rotation changed identity, mass, quantity, anchor, unrelated state")
                TEXT(" or callback contract"));
    }

    bool MatrixRemove(const FMatrixFixture& Fixture)
    {
        auto* Item = Fixture.Item.Get();
        auto* Owner = Item ? Item->GetInventoryManager() : nullptr;
        if (!Check(IsValid(Item) && IsValid(Owner) && Owner->IsRegistered() &&
            Owner->IsInventoryContainerGraphParticipant() && !Owner->IsOwnedContainerStaged() &&
            !Owner->IsOwnedContainerRetiring() && Item->GetInstanceId() == Fixture.Id &&
            Item->GetGameItemAmount() == Fixture.Amount && Item->GetOuter() == Owner &&
            Owner->ContainItemInstance(Item) &&
            StructText(Item->GetGameItemDefinition()) == StructText(Fixture.Definition) &&
            (Owner == Grid.Get() || Owner == Slot.Get() ||
                Owner->GetInventoryContainerReference() == Fixture.InitialContainer),
            TEXT("Stage A restoration refused an unknown or modified setup fixture"))) return false;
        TStrongObjectPtr<UHorizonInventoryItemInstance> Held(Item);
        const auto BeforeSlots = Owner->GetInventoryItemPlacement(Item).OccupiedSlotIDs;
        const FString Other = Projection(Owner, Item, false);
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.Operation = EHorizonInventoryOperationType::Remove;
        Request.SourceItem = Item;
        Request.ItemDefinition = Item->GetGameItemDefinition();
        Request.Amount = Fixture.Amount;
        const auto Result = MatrixSubmit(TEXT("Matrix.Restore.RemoveExactSetupIdentity"), Owner, Request);
        if (!Check(MatrixCommitted(Request, Result, Owner),
            TEXT("Stage A restoration Remove did not publish one exact source receipt"))) return false;
        const auto& Delta = Result.ItemDeltas[0];
        return Check(Delta.Item == Item && Delta.ItemInstanceId == Fixture.Id && Delta.BeforeInventory == Owner &&
            Delta.AfterInventory == nullptr && Delta.BeforeAmount == Fixture.Amount && Delta.AfterAmount == 0 &&
            Delta.BeforeSlotIDs == BeforeSlots && Delta.AfterSlotIDs.IsEmpty() && !Owner->ContainItemInstance(Item) &&
            Projection(Owner, nullptr, false) == Other,
            TEXT("Stage A restoration Remove affected a different fixture or unrelated state"));
    }

    bool MatrixRestore(UHorizonInventoryItemInstance* OriginalSource, int32 OriginalAnchor,
        int32 Amount, int64 PhysicalMass, const FString& SourceBefore, const FString& TargetBefore,
        const FString& SourceActorBefore, const FString& TargetActorBefore)
    {
        if (IsValid(OriginalSource) && OriginalSource->GetInventoryManager() == Grid.Get() &&
            !MatrixMove(TEXT("Matrix.Restore.ReturnOriginalSource"), OriginalSource, Grid.Get(), Slot.Get(),
                OriginalAnchor, {OriginalAnchor}, Amount, PhysicalMass)) return false;
        for (int32 Index = MatrixFixtures.Num() - 1; Index >= 0; --Index)
            if (!MatrixRemove(MatrixFixtures[Index])) return false;
        const bool bCaseRestored = Projection(Slot.Get()) == SourceBefore && Projection(Grid.Get()) == TargetBefore &&
            MatrixActorProjection(Slot->GetOwner()) == SourceActorBefore &&
            MatrixActorProjection(Grid->GetOwner()) == TargetActorBefore;
        Test.AddInfo(FString::Printf(TEXT("STAGE_A_MATRIX_RESTORE|ProjectionAndContainerGraphRestored=%d")
            TEXT("|PublicOperationsOnly=1|GUIAcceptance=0"), int32(bCaseRestored)));
        return Check(bCaseRestored,
            TEXT("Stage A independent public restoration did not restore original root/container state"));
    }

    bool MatrixCase(const TCHAR* Name, const TCHAR* SourceRow, int32 Amount, int32 GridFill,
        EHorizonInventoryOperationError ExpectedError, bool bSpatial, bool bFilled, bool bRotate,
        bool& OutRestored)
    {
        MatrixFixtures.Reset();
        const FString SourceBefore = Projection(Slot.Get()), TargetBefore = Projection(Grid.Get());
        const FString SourceActorBefore = MatrixActorProjection(Slot->GetOwner());
        const FString TargetActorBefore = MatrixActorProjection(Grid->GetOwner());
        TWeakObjectPtr<UHorizonInventoryItemInstance> Fill, Source, Cargo;
        int32 CaseSourceAnchor = INDEX_NONE;
        int64 PhysicalMass = 0;
        bool bPassed = true;
        Test.AddInfo(FString::Printf(TEXT("STAGE_A_MATRIX_CASE_BEGIN|Case=%s|SourceQty=%d|GridFixtureQty=%d")
            TEXT("|ExpectedError=%d|SetupAndAcceptanceSeparate=1|GUIAcceptance=0"), Name, Amount, GridFill,
            int32(ExpectedError)));
        if (GridFill > 0)
            bPassed = MatrixAdd(TEXT("Matrix.Setup.GridWeightFixture"), Grid.Get(),
                MatrixDefinition(TEXT("DR_GameItem"), TEXT("HealingPotion01")), GridFill, 1000000, Fill);
        if (bPassed)
            bPassed = MatrixAdd(TEXT("Matrix.Setup.OriginalSlotFactorySource"), Slot.Get(),
                MatrixDefinition(bFilled ? TEXT("DR_WeightDemo") : TEXT("DR_GameItem"), SourceRow), Amount,
                bFilled ? 250000 : (FString(SourceRow) == TEXT("Blade_BlackKnight") ? 2000000 : 1000000), Source);
        FString ChildRecipe;
        if (bPassed)
        {
            CaseSourceAnchor = Slot->GetInventorySlotID(Source.Get());
            PhysicalMass = MatrixUnitMass(Source.Get()) * Amount;
        }
        if (bPassed && bFilled)
        {
            auto* Child = MatrixChild(Slot->GetOwner(), Source->GetInstanceId());
            const auto Capability = FHorizonGameItemInventoryDefinitionResolver::Resolve<
                FHorizonInventoryContainerTableRowFragment>(Source->GetGameItemDefinition());
            const FHorizonInventoryOwnedContainerDefinition* Declared = nullptr;
            if (Capability.Fragment) for (const auto& Entry : Capability.Fragment->OwnedContainers)
                if (Entry.ContainerKey == FName(TEXT("BagContents"))) Declared = &Entry;
            bPassed = Check(Child && Child->GetClass() == UHorizonInventorySlotBasedManagerComponent::StaticClass() &&
                Declared && Declared->Layout == EHorizonInventoryOwnedContainerLayout::Slot &&
                Declared->Capacity == 8 &&
                Child->GetInventorySlotSize() == 8 && Child->GetNumOccupiedInventorySlot() == 0 &&
                StructText(Child->GetInventoryCountPolicy()) == StructText(Declared->CountPolicy) &&
                StructText(Child->GetInventoryWeightPolicy()) == StructText(Declared->WeightPolicy) &&
                Child->GetInventoryWeightPolicy().bEnabled && Child->GetInventoryWeightPolicy().bHasLimit &&
                Child->GetInventoryWeightPolicy().MaxWeightUnits == 5000000 &&
                Child->QueryInventoryWeight().Status == EHorizonInventoryWeightQueryStatus::Valid &&
                Child->QueryInventoryWeight().CurrentWeightUnits == 0 &&
                Grid->GetInventoryWeightPolicy().bCountContainerShell &&
                Grid->GetInventoryWeightPolicy().bCountContainerContents,
                TEXT("Stage A saved CanvasBag did not naturally materialize its exact declared finite BagContents"));
            if (bPassed)
                bPassed = MatrixAdd(TEXT("Matrix.Setup.SavedCargoInDeclaredChild"), Child,
                    MatrixDefinition(TEXT("DR_WeightDemo"), TEXT("Cargo")), 1, 1000000, Cargo);
            if (bPassed)
            {
                ChildRecipe = MatrixChildRecipe(Child, Cargo.Get());
                PhysicalMass += Child->QueryInventoryWeight().CurrentWeightUnits;
                bPassed = Check(PhysicalMass == 1250000,
                    TEXT("Stage A actual saved filled parent does not measure exactly 1.25 kg"));
            }
        }
        int32 Fit = INDEX_NONE, Edge = INDEX_NONE;
        TArray<int32> FitSlots;
        bool CountFits = false;
        if (bPassed) bPassed = MatrixTargets(Source.Get(), Fit, FitSlots, Edge, CountFits);
        if (bPassed && ExpectedError != EHorizonInventoryOperationError::None)
        {
            const auto Weight = Grid->QueryInventoryWeight();
            bPassed = Check(Weight.Status == EHorizonInventoryWeightQueryStatus::Valid && CountFits &&
                (bSpatial ? Edge != INDEX_NONE && Weight.CurrentWeightUnits + PhysicalMass <= Weight.MaxWeightUnits
                    : Weight.CurrentWeightUnits + PhysicalMass > Weight.MaxWeightUnits),
                TEXT("Stage A rejection setup did not isolate mass admission from geometric placement"));
            if (bPassed) bPassed = MatrixReject(Name, Source.Get(), bSpatial ? Edge : Fit,
                ExpectedError, Amount, PhysicalMass);
        }
        else if (bPassed)
        {
            bPassed = MatrixMove(Name, Source.Get(), Slot.Get(), Grid.Get(), Fit, FitSlots, Amount, PhysicalMass);
            bTransferred |= bPassed;
            if (bPassed) bPassed = Check(Grid->QueryInventoryWeight().CurrentWeightUnits ==
                int64(GridFill) * 1000000 + PhysicalMass,
                TEXT("Stage A accepted original source did not produce the exact final physical mass"));
            if (bPassed && FString(Name) == TEXT("ExactFit5kg"))
                bPassed = Check(Grid->QueryInventoryWeight().CurrentWeightUnits == 5000000 &&
                    Grid->QueryInventoryWeight().RemainingWeightUnits == 0,
                    TEXT("Stage A exact-fit case did not reach exactly 5/5 kg"));
            if (bPassed && bFilled)
                bPassed = MatrixCargoBound(Grid->GetOwner(), Source.Get(), Cargo.Get(), ChildRecipe) &&
                    Check(!MatrixChild(Slot->GetOwner(), Source->GetInstanceId()),
                        TEXT("Stage A filled move left an active source child container"));
            if (bPassed && bRotate)
                bPassed = MatrixRotate(TEXT("RotateRight"), Source.Get(), EHorizonInventoryRotationDirection::Right) &&
                    MatrixRotate(TEXT("RotateLeft"), Source.Get(), EHorizonInventoryRotationDirection::Left);
            if (bPassed)
            {
                bPassed = MatrixMove(TEXT("Matrix.Acceptance.ReturnSameOriginalSource"), Source.Get(),
                    Grid.Get(), Slot.Get(), CaseSourceAnchor, {CaseSourceAnchor}, Amount, PhysicalMass);
                bReturned |= bPassed;
            }
            if (bPassed && bFilled)
                bPassed = MatrixCargoBound(Slot->GetOwner(), Source.Get(), Cargo.Get(), ChildRecipe) &&
                    Check(!MatrixChild(Grid->GetOwner(), Source->GetInstanceId()),
                        TEXT("Stage A filled return left an active destination child container"));
        }
        OutRestored = MatrixRestore(Source.Get(), CaseSourceAnchor, Amount, PhysicalMass,
            SourceBefore, TargetBefore, SourceActorBefore, TargetActorBefore);
        bRestored = OutRestored;
        Test.AddInfo(FString::Printf(TEXT("STAGE_A_MATRIX_CASE_END|Case=%s|AcceptancePassed=%d|Restored=%d")
            TEXT("|FixtureCount=%d|GUIAcceptance=0"), Name, int32(bPassed), int32(OutRestored), MatrixFixtures.Num()));
        return bPassed && OutRestored;
    }

    bool ExecuteMatrix()
    {
        UClass* SavedFactory = Slot->GetItemInstanceClass().Get();
        const auto Weight = Grid->QueryInventoryWeight();
        if (!Check(SavedFactory && SavedFactory->IsChildOf(UHorizonInventoryGridBasedItemInstance::StaticClass()) &&
            Grid->IsRegistered() && Slot->IsRegistered() && Grid->GetNumOccupiedInventorySlot() == 0 &&
            Weight.Status == EHorizonInventoryWeightQueryStatus::Valid && Weight.CurrentWeightUnits == 0 &&
            Weight.bHasLimit && Weight.MaxWeightUnits == 5000000 && Weight.RemainingWeightUnits == 5000000 &&
            Grid->GetInventorySlotSize() > 0 && Grid->GetInventorySlotSize() <= 1024 &&
            Grid->GetInventoryGridSize().Column > 0 && Grid->GetInventoryGridSize().Row > 0,
            TEXT("Stage A matrix requires the admitted saved Grid-capable Warehouse factory")
                TEXT(" and original empty 5 kg Grid")))
            return false;
        const FString SourceBefore = Projection(Slot.Get()), TargetBefore = Projection(Grid.Get());
        if (!CreateConsumer() || !Check(SourceBefore == Projection(Slot.Get()) &&
            TargetBefore == Projection(Grid.Get()),
            TEXT("Stage A matrix saved consumer lifecycle changed original inventory state"))) return false;
        GridHandle = Grid->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult& Result) { GridReceipts.Add(Result); });
        SlotHandle = Slot->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult& Result) { SlotReceipts.Add(Result); });
        struct FCase
        {
            const TCHAR* Name;
            const TCHAR* Row;
            int32 Amount, Fill;
            EHorizonInventoryOperationError Error;
            bool bSpatial, bFilled, bRotate;
        };
        const FCase Cases[] = {
            { TEXT("Scalar2RoundTrip"), TEXT("HealingPotion01"), 2, 0,
                EHorizonInventoryOperationError::None, false, false, false },
            { TEXT("ExactFit5kg"), TEXT("HealingPotion01"), 2, 3,
                EHorizonInventoryOperationError::None, false, false, false },
            { TEXT("Overweight4Plus2"), TEXT("HealingPotion01"), 2, 4,
                EHorizonInventoryOperationError::WeightCapacityExceeded, false, false, false },
            { TEXT("SpatialBladeMassFits"), TEXT("Blade_BlackKnight"), 1, 0,
                EHorizonInventoryOperationError::InsufficientCapacity, true, false, false },
            { TEXT("PotionQuantity1"), TEXT("HealingPotion01"), 1, 4,
                EHorizonInventoryOperationError::None, false, false, false },
            { TEXT("PotionQuantity3"), TEXT("HealingPotion01"), 3, 4,
                EHorizonInventoryOperationError::WeightCapacityExceeded, false, false, false },
            { TEXT("Filled3Plus1Point25"), TEXT("CanvasBag"), 1, 3,
                EHorizonInventoryOperationError::None, false, true, false },
            { TEXT("FilledOverweight4Plus1Point25"), TEXT("CanvasBag"), 1, 4,
                EHorizonInventoryOperationError::WeightCapacityExceeded, false, true, false },
            { TEXT("PublicBladeRotation"), TEXT("Blade_BlackKnight"), 1, 0,
                EHorizonInventoryOperationError::None, false, false, true },
        };
        bool bAllPassed = true;
        int32 Completed = 0;
        for (const auto& Case : Cases)
        {
            bool Restored = false;
            const bool Passed = MatrixCase(Case.Name, Case.Row, Case.Amount, Case.Fill, Case.Error,
                Case.bSpatial, Case.bFilled, Case.bRotate, Restored);
            bAllPassed &= Passed;
            ++Completed;
            if (!Restored) break; // Preserve unresolved state; never manufacture an independent baseline.
        }
        Test.AddInfo(FString::Printf(TEXT("STAGE_A_MATRIX_RESULT|Passed=%d|CompletedCases=%d|ExpectedCases=%d")
            TEXT("|RuntimeFactoryOverride=0|SourceSubstitution=0|GUIAcceptance=0"),
            int32(bAllPassed && Completed == UE_ARRAY_COUNT(Cases)), Completed, int32(UE_ARRAY_COUNT(Cases))));
        return bAllPassed && Completed == UE_ARRAY_COUNT(Cases);
    }

    TArray<FMatrixFixture> MatrixFixtures;
    TArray<FHorizonInventoryOperationResult> MatrixChildReceipts;

    void CleanupWidgets()
    {
        MenuSlate.Reset();
        if (Menu.IsValid()) Menu->ReleaseSlateResources(true);
        for (auto* Inventory : { static_cast<UHorizonInventoryBaseManagerComponent*>(Grid.Get()),
            static_cast<UHorizonInventoryBaseManagerComponent*>(Slot.Get()) })
        {
            if (!Inventory) continue;
            for (UUserWidget* Widget : { Menu.Get(), GridView.Get(), SlotView.Get() })
            {
                if (!Widget) continue;
                Inventory->OnInventoryContainerDirtyEvent.RemoveAll(Widget);
                Inventory->OnNetworkReplicatedEvent.RemoveAll(Widget);
            }
        }
        if (Grid.IsValid() && GridHandle.IsValid()) Grid->OnInventoryOperationCommittedEventNative.Remove(GridHandle);
        if (Slot.IsValid() && SlotHandle.IsValid()) Slot->OnInventoryOperationCommittedEventNative.Remove(SlotHandle);
        GridHandle.Reset();
        SlotHandle.Reset();
        Menu.Reset();
        FactoryItem.Reset();
    }

    FAutomationTestBase& Test;
    bool bMatrix = false;
    double Deadline = 0;
    FHorizonGameItemDefinition Definition;
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<UHorizonInventoryGridBasedManagerComponent> Grid;
    TWeakObjectPtr<UHorizonInventorySlotBasedManagerComponent> Slot;
    TStrongObjectPtr<UUserWidget> Menu;
    TStrongObjectPtr<UHorizonInventoryItemInstance> FactoryItem;
    TWeakObjectPtr<UUserWidget> GridView, SlotView;
    TWeakObjectPtr<UHorizonInventoryGridBasedPanelWidget> Panel;
    TSharedPtr<SWidget> MenuSlate;
    TArray<FHorizonInventoryOperationResult> GridReceipts, SlotReceipts;
    FDelegateHandle GridHandle, SlotHandle;
    FString GridBefore, SlotBefore, SlotOtherBefore, EffectiveFootprint;
    int32 SourceAnchor = INDEX_NONE;
    bool bFactoryInvoked = false, bTransferred = false, bReturned = false, bRestored = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHrr0026WarehousePublicOperations,
    "_Validation.HorizonRPGDemo.GridWeightUI.WarehousePublicOperations",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)

bool FHrr0026WarehousePublicOperations::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HrrWarehousePublicOperations08::FRun(*this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHrr0026WarehousePublicOperationMatrix,
    "_Validation.HorizonRPGDemo.GridWeightUI.WarehousePublicOperationMatrix",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)

bool FHrr0026WarehousePublicOperationMatrix::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HrrWarehousePublicOperations08::FRun(*this, true));
    return true;
}

// Artifact-only append before the existing WITH_DEV_AUTOMATION_TESTS closing guard.
// Public setup only. No menu/input/transfer/consume/rotation or saved-property assignment.
// Passive operator-phase evidence for the existing Warehouse test fixture.
// This entire fragment remains inside WITH_DEV_AUTOMATION_TESTS.


namespace HrrManualOperatorRecorder13
{
using HrrWarehousePublicOperations08::StructText;

static bool ValidLabel(const FString& Value)
{
    if (Value.IsEmpty() || Value.Len() > 64) return false;
    for (TCHAR Character : Value)
        if (!FChar::IsAlnum(Character) && Character != TEXT('-') && Character != TEXT('_')) return false;
    return true;
}

static FString Escape(FString Value)
{
    Value.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
    Value.ReplaceInline(TEXT("\r"), TEXT("\\r"));
    Value.ReplaceInline(TEXT("\n"), TEXT("\\n"));
    Value.ReplaceInline(TEXT("\t"), TEXT("\\t"));
    Value.ReplaceInline(TEXT("|"), TEXT("\\p"));
    return Value;
}

struct FSnapshot
{
    FString PublicState;
    FString UIState;
    bool bComplete = true;
    int32 ManagerCount = 0;
    int32 ItemCount = 0;
};

struct FCaseObservation
{
    FString Id;
    FSnapshot Before, After;
    int32 TypedResults = 0;
    int32 DomainEvents = 0;
    int32 Notifications = 0;
    bool bClosed = false;
};

// Only text/value records and weak object references survive a capture call.
// No receipt struct containing UObject pointers, manager/item, or widget is retained strongly.
class FRecorder final
{
public:
    ~FRecorder() { Stop(TEXT("RecorderDestruction")); }

    bool Start(UWorld* InWorld, UHorizonInventoryGridBasedManagerComponent* InGrid,
        UHorizonInventorySlotBasedManagerComponent* InSlot,
        const TArray<TWeakObjectPtr<UHorizonInventoryItemInstance>>& InKnownItems, const FString& InOutput,
        const TCHAR* Phase = TEXT("RecorderHarnessAfterDriverSetup"))
    {
        if (bStarted || !IsInGameThread() || !IsValid(InWorld) || !IsValid(InGrid) || !IsValid(InSlot) ||
            InGrid->GetWorld() != InWorld || InSlot->GetWorld() != InWorld ||
            !InGrid->IsRegistered() || !InSlot->IsRegistered() || InOutput.IsEmpty()) return false;
        World = InWorld;
        Grid = InGrid;
        Slot = InSlot;
        KnownItems = InKnownItems;
        for (const auto& Item : KnownItems) KnownIds.Add(Item.IsValid() ? Item->GetInstanceId() : FGuid());
        Output = InOutput;
        bStarted = bActive = true;
        CleanupHandle = FWorldDelegates::OnWorldCleanup.AddLambda(
            [this](UWorld* CleanedWorld, bool, bool)
            {
                if (CleanedWorld == World.Get()) Stop(TEXT("WorldCleanup"));
            });
        if (!Rebind(false)) return false;
        Initial = Capture();
        Append(TEXT("SessionBegin"), TEXT("Recorder"),
            FString(TEXT("Phase=")) + Phase + TEXT("|GUIAcceptance=0|InputObserved=0|SyntheticInput=0") +
            TEXT("|Correlation=ObservationWindowOnly|TypedRotateReceiptAvailable=0"));
        SnapshotRow(TEXT("InitialCheckpoint"), Initial);
        if (!Flush()) { Stop(TEXT("InitialFlushFailed")); return false; }
        if (!Initial.bComplete) { Stop(TEXT("InitialCheckpointIncomplete")); return false; }
        return bActive;
    }

    bool BeginCase(const FString& Id)
    {
        if (!bActive || !IsInGameThread() || !ValidLabel(Id) || !Current.Id.IsEmpty() ||
            ClosedIds.Contains(Id) || ClosedIds.Num() >= 64) return false;
        if (!Rebind(false)) return false;
        Current = FCaseObservation();
        Current.Id = Id;
        Current.Before = Capture();
        Append(TEXT("BeginCase"), TEXT("OperatorCheckpoint"),
            TEXT("InputObserved=0|GUIAcceptance=0|BeforeIsReadOnly=1"));
        SnapshotRow(TEXT("BeforeCheckpoint"), Current.Before);
        return Flush() && bActive && Current.Before.bComplete;
    }

    bool EndCase(const FString& Id, const FString& OperatorAttestation, const FString& Annotation)
    {
        if (!bActive || !IsInGameThread() || Current.Id != Id || Id.IsEmpty() ||
            (OperatorAttestation != TEXT("executed") && OperatorAttestation != TEXT("unexecuted")) ||
            Annotation.Len() > 512) return false;
        if (!Rebind(false)) return false;
        Current.After = Capture();
        Current.bClosed = true;
        SnapshotRow(TEXT("AfterExplicitCheckpoint"), Current.After);
        const bool bComparable = Current.Before.bComplete && Current.After.bComplete;
        const bool bUnchanged = bComparable && Current.Before.PublicState == Current.After.PublicState;
        Append(TEXT("EndCase"), TEXT("OperatorCheckpoint"), FString::Printf(
            TEXT("OperatorAttestation=%s|AnnotationOnly=%s|TypedResultsObserved=%d|DomainEventsObserved=%d")
            TEXT("|NotificationsObserved=%d|PublicStateComparable=%d|PublicStateUnchanged=%d")
            TEXT("|StateObservation=%s|OperatorInputObservation=UnobservedInput|GUIAcceptance=0")
            TEXT("|CanonicalOutcome=NotInferred|TimestampCausality=NotInferred"),
            *OperatorAttestation, *Annotation, Current.TypedResults, Current.DomainEvents, Current.Notifications,
            int32(bComparable), int32(bUnchanged), !bComparable ? TEXT("Incomplete") :
                bUnchanged ? TEXT("UnchangedAtExplicitCheckpoint") : TEXT("ObservedStateChange")));
        ClosedIds.Add(Current.Id);
        LastClosed = Current;
        Current = FCaseObservation();
        return Flush() && bActive && LastClosed.Before.bComplete && LastClosed.After.bComplete;
    }

    // Test/real observing call sites may supply only the actual returned public result.
    // Console commands never accept status/error/OperationId or synthesize this record.
    void RecordReturnedResult(const TCHAR* ObservingCallSite, const FHorizonInventoryOperationResult& Result)
    {
        ObserveTyped(TEXT("ReturnedInventoryResult"), ObservingCallSite, Result.OperationId, StructText(Result));
    }

    bool Rebind(bool bCheckpoint = true)
    {
        if (!bActive || !IsInGameThread()) return false;
        TArray<TWeakObjectPtr<UHorizonInventoryBaseManagerComponent>> PreviouslyBound;
        for (const auto& Binding : Bindings) PreviouslyBound.Add(Binding.Manager);
        UnbindManagers();
        TArray<UHorizonInventoryBaseManagerComponent*> Managers;
        bool bComplete = true;
        FString Diagnostics;
        CollectGraph(Managers, bComplete, Diagnostics);
        for (auto* Manager : Managers)
        {
            FBinding Binding;
            Binding.Manager = Manager;
            const TWeakObjectPtr<UHorizonInventoryBaseManagerComponent> Weak = Manager;
            const FString SubscribedPath = Manager->GetPathName();
            if (!PreviouslyBound.Contains(Weak))
                Append(TEXT("NewManagerSubscription"), *SubscribedPath,
                    TEXT("CoveragePriorToCheckpoint=NotObserved|HistoricalChildReceipts=NotSynthesized"));
            if (!bActive) return false;
            Binding.Commit = Manager->OnInventoryOperationCommittedEventNative.AddLambda(
                [this, Weak, SubscribedPath](const FHorizonInventoryOperationResult& Result)
                {
                    const FString Source = TEXT("Subscribed=") + SubscribedPath + TEXT("|Current=") + GetPathNameSafe(Weak.Get());
                    ObserveTyped(TEXT("InventoryCommitDelegate"), *Source,
                        Result.OperationId, StructText(Result));
                });
            Binding.Dirty = Manager->OnInventoryContainerDirtyEventNative.AddLambda(
                [this, Weak, SubscribedPath]()
                { ObserveNotification(TEXT("ContainerDirty"), *ObservedSource(SubscribedPath, Weak.Get())); });
            Binding.Network = Manager->OnNetworkReplicatedEventNative.AddLambda(
                [this, Weak, SubscribedPath]()
                { ObserveNotification(TEXT("NetworkProjection"), *ObservedSource(SubscribedPath, Weak.Get())); });
            Binding.Use = Manager->OnUseItemEventNative.AddLambda(
                [this, Weak, SubscribedPath](bool bSuccess, int32 SlotId, const FHorizonGameItemDefinition& Definition)
                {
                    ObserveDomain(TEXT("LegacyUseEvent"), *ObservedSource(SubscribedPath, Weak.Get()), FString::Printf(
                        TEXT("ReportedSuccess=%d|Slot=%d|Definition=%s|OperationIdAvailable=0"),
                        int32(bSuccess), SlotId, *StructText(Definition)));
                });
            Bindings.Add(MoveTemp(Binding));
        }
        // The existing Grid owner is the existing equipment domain owner; no alternate owner is created.
        if (Grid.IsValid() && IsValid(Grid->GetOwner()))
        {
            auto* EquipmentManager = UHorizonEquipItemLibrary::GetEquipItemManager(Grid->GetOwner());
            if (IsValid(EquipmentManager))
            {
                Equipment = EquipmentManager;
                const TWeakObjectPtr<UHorizonEquipItemManagerComponent> Weak = EquipmentManager;
                const FString SubscribedPath = EquipmentManager->GetPathName();
                EquipmentHandle = EquipmentManager->OnEquipmentOperationCommittedEventNative.AddLambda(
                    [this, Weak, SubscribedPath](const FHorizonEquipmentOperationResult& Result)
                    {
                        ObserveTyped(TEXT("EquipmentCommitDelegate"), *ObservedSource(SubscribedPath, Weak.Get()),
                            Result.OperationId, StructText(Result));
                    });
            }
        }
        if (!bCheckpoint) return bActive;
        const FSnapshot Checkpoint = Capture();
        SnapshotRow(TEXT("RebindCheckpoint"), Checkpoint);
        return Flush() && bActive && Checkpoint.bComplete;
    }

    bool Stop(const FString& Reason)
    {
        if (!bActive) return bFlushSuccessful && !bBoundExceeded;
        bool bCheckpointComplete = true;
        // World cleanup retains captured values and never queries dying UObject graphs/widgets.
        if (Reason == TEXT("WorldCleanup"))
            Append(TEXT("StopCheckpointUnavailable"), TEXT("Lifecycle"),
                TEXT("Reason=WorldCleanup|RetainedPriorCaptures=1|DyingObjectsQueried=0|GUIAcceptance=0"));
        else
        {
            const FSnapshot Checkpoint = Capture();
            bCheckpointComplete = Checkpoint.bComplete;
            SnapshotRow(TEXT("StopCheckpoint"), Checkpoint);
        }
        if (!Current.Id.IsEmpty())
            Append(TEXT("InterruptedCase"), TEXT("Recorder"),
                TEXT("OperatorInputObservation=UnobservedInput|CanonicalOutcome=NotInferred|GUIAcceptance=0"));
        Append(TEXT("SessionStop"), TEXT("Recorder"), TEXT("Reason=") + Reason);
        bActive = false;
        Unsubscribe();
        return Flush() && !bBoundExceeded && bCheckpointComplete;
    }

    bool IsActive() const { return bActive; }
    bool IsBoundWorld(const UWorld* Candidate) const { return World.Get() == Candidate; }
    bool WasFlushSuccessful() const { return bFlushSuccessful; }
    int32 GetBindingCount() const { return Bindings.Num(); }
    bool HasLifecycleBinding() const { return CleanupHandle.IsValid(); }
    const FSnapshot& GetInitialSnapshot() const { return Initial; }
    const FCaseObservation& GetLastClosedCase() const { return LastClosed; }
    const TArray<FString>& GetRows() const { return Rows; }

    FSnapshot Capture() const
    {
        FSnapshot Snapshot;
        TArray<UHorizonInventoryBaseManagerComponent*> Managers;
        FString Diagnostics;
        CollectGraph(Managers, Snapshot.bComplete, Diagnostics);
        TArray<FString> States;
        States.Add(Diagnostics);
        for (auto* Manager : Managers)
        {
            ++Snapshot.ManagerCount;
            FHorizonInventoryLogicalSnapshot Logical;
            if (!Manager->CaptureLogicalSnapshot(FName(TEXT("OperatorRecorder13")), Logical))
            {
                Snapshot.bComplete = false;
                States.Add(TEXT("Manager=") + Manager->GetPathName() +
                    TEXT("|CheckpointUnavailable=CaptureLogicalSnapshotFailed|FailureReasonNotExposed=1"));
                continue;
            }
            States.Add(TEXT("LogicalSnapshot=") + StructText(Logical));
            States.Add(FString::Printf(TEXT("Manager=%s|Owner=%s|Outer=%s|Class=%s|World=%s")
                TEXT("|Registered=%d|Participant=%d|Staged=%d|Retiring=%d|Capacity=%d|Free=%d|Occupied=%d|Factory=%s"),
                *GetPathNameSafe(Manager), *GetPathNameSafe(Manager->GetOwner()), *GetPathNameSafe(Manager->GetOuter()),
                *Manager->GetClass()->GetPathName(), *GetPathNameSafe(Manager->GetWorld()),
                int32(Manager->IsRegistered()), int32(Manager->IsInventoryContainerGraphParticipant()),
                int32(Manager->IsOwnedContainerStaged()), int32(Manager->IsOwnedContainerRetiring()),
                Manager->GetInventorySlotSize(), Manager->GetNumFreeInventorySlot(),
                Manager->GetNumOccupiedInventorySlot(), *GetPathNameSafe(Manager->GetItemInstanceClass().Get())));
            States.Add(TEXT("Reference=") + StructText(Manager->GetInventoryContainerReference()));
            States.Add(TEXT("CountPolicy=") + StructText(Manager->GetInventoryCountPolicy()));
            States.Add(TEXT("WeightPolicy=") + StructText(Manager->GetInventoryWeightPolicy()));
            States.Add(TEXT("WeightQuery=") + StructText(Manager->QueryInventoryWeight()));
            if (const auto* GridManager = Cast<UHorizonInventoryGridBasedManagerComponent>(Manager))
                States.Add(TEXT("GridSize=") + StructText(GridManager->GetInventoryGridSize()));
            TArray<FString> Slots;
            for (const auto& Entry : Manager->GetInventoryItemSlotDatas())
                Slots.Add(FString::Printf(TEXT("Slot=%d|Item=%s|Id=%s"), Entry.SlotID,
                    *GetPathNameSafe(Entry.ItemInstance), Entry.ItemInstance ?
                        *Entry.ItemInstance->GetInstanceId().ToString() : TEXT("None")));
            Slots.Sort();
            States.Append(Slots);
            TArray<UHorizonInventoryItemInstance*> Items;
            Manager->GetItemInstances(Items);
            TArray<FString> ItemStates;
            for (auto* Item : Items)
            {
                ++Snapshot.ItemCount;
                if (!IsValid(Item)) { Snapshot.bComplete = false; ItemStates.Add(TEXT("InvalidItem")); continue; }
                ItemStates.Add(ItemState(Item));
            }
            ItemStates.Sort();
            States.Append(ItemStates);
        }
        TArray<FString> Tracked;
        for (int32 Index = 0; Index < KnownItems.Num(); ++Index)
            Tracked.Add(TEXT("KnownId=") + KnownIds[Index].ToString() + TEXT("|") +
                (KnownItems[Index].IsValid() ? ItemState(KnownItems[Index].Get()) : TEXT("KnownItem=Expired")));
        Tracked.Sort();
        States.Append(Tracked);
        Snapshot.PublicState = FString::Join(States, TEXT("\n"));
        Snapshot.UIState = UIState();
        return Snapshot;
    }

private:
    static FString ObservedSource(const FString& SubscribedPath, const UObject* ObservedObject)
    {
        return TEXT("Subscribed=") + SubscribedPath + TEXT("|Current=") + GetPathNameSafe(ObservedObject);
    }

    struct FBinding
    {
        TWeakObjectPtr<UHorizonInventoryBaseManagerComponent> Manager;
        FDelegateHandle Commit, Dirty, Network, Use;
    };

    static FString ItemState(const UHorizonInventoryItemInstance* Item)
    {
        FString Text = FString::Printf(TEXT("Item=%s|Class=%s|Id=%s|Amount=%d|Outer=%s|Custody=%s")
            TEXT("|Created=%lld|Modified=%lld|Definition=%s|Data=%s"), *Item->GetPathName(),
            *Item->GetClass()->GetPathName(), *Item->GetInstanceId().ToString(), Item->GetGameItemAmount(),
            *GetPathNameSafe(Item->GetOuter()), *GetPathNameSafe(Item->GetInventoryManager()),
            Item->CreatedTime.GetTicks(), Item->LastModifiedTime.GetTicks(),
            *StructText(Item->GetGameItemDefinition()), *StructText(Item->GetGameItemData()));
        for (int32 Id : Item->GetOccupiedInventorySlotIDs()) Text += TEXT("|PublicSlot=") + FString::FromInt(Id);
        if (IsValid(Item->GetInventoryManager()))
            Text += TEXT("|Placement=") + StructText(Item->GetInventoryManager()->GetInventoryItemPlacement(Item));
        if (const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item))
        {
            const auto Anchor = GridItem->GetOccupiedInventoryGridIndex();
            Text += FString::Printf(TEXT("|HasNormalizedGrid=%d|GridAnchor=%d,%d|NormalizedGrid=%s"),
                int32(GridItem->HasNormalizedLiveItemGrid()), Anchor.Column, Anchor.Row,
                *StructText(GridItem->GetNormalizedLiveItemGrid()));
        }
        const auto Mass = FHorizonGameItemInventoryDefinitionResolver::Resolve<FHorizonInventoryWeightTableRowFragment>(
            Item->GetGameItemDefinition());
        Text += Mass.Fragment ? TEXT("|ResolvedUnitMass=") + FString::Printf(TEXT("%lld"), Mass.Fragment->UnitWeightUnits)
            : TEXT("|ResolvedUnitMass=Unavailable");
        for (const auto& Fragment : Item->GetIntrinsicFragments())
        {
            if (!Fragment.IsValid()) { Text += TEXT("|InvalidIntrinsic"); continue; }
            FString Value;
            Fragment.GetScriptStruct()->ExportText(Value, Fragment.GetMemory(), nullptr, nullptr, PPF_None, nullptr);
            Text += TEXT("|Intrinsic=") + Fragment.GetScriptStruct()->GetPathName() + TEXT(":") + Value;
        }
        return Text;
    }

    void CollectGraph(TArray<UHorizonInventoryBaseManagerComponent*>& Managers,
        bool& bComplete, FString& Diagnostics) const
    {
        TArray<UHorizonInventoryBaseManagerComponent*> Candidates;
        TArray<AActor*> Actors;
        for (auto* Root : {static_cast<UHorizonInventoryBaseManagerComponent*>(Grid.Get()),
            static_cast<UHorizonInventoryBaseManagerComponent*>(Slot.Get())})
        {
            if (!IsValid(Root) || Root->GetWorld() != World.Get())
            { bComplete = false; Diagnostics += TEXT("RootUnavailable\n"); continue; }
            if (!Root->IsRegistered() || !Root->IsInventoryContainerGraphParticipant())
            { bComplete = false; Diagnostics += TEXT("RootNotRegisteredOrParticipating\n"); }
            Managers.AddUnique(Root);
            if (IsValid(Root->GetOwner())) Actors.AddUnique(Root->GetOwner());
        }
        for (auto* Actor : Actors)
        {
            TArray<UHorizonInventoryBaseManagerComponent*> Components;
            Actor->GetComponents<UHorizonInventoryBaseManagerComponent>(Components);
            for (auto* Component : Components) Candidates.AddUnique(Component);
        }
        // The bounded seven-seed scenario supports at most 32 managers/256 distinct item observations.
        // Bounds/missing/ambiguous/cycle states are explicitly incomplete, never silently successful.
        int32 ItemCount = 0;
        for (int32 Index = 0; Index < Managers.Num(); ++Index)
        {
            auto* Manager = Managers[Index];
            FHorizonInventoryLogicalSnapshot Logical;
            if (!Manager->CaptureLogicalSnapshot(FName(TEXT("OperatorRecorder13")), Logical))
            { bComplete = false; Diagnostics += TEXT("GraphCheckpointUnavailable|FailureReasonNotExposed=1\n"); continue; }
            TArray<UHorizonInventoryItemInstance*> Items;
            Manager->GetItemInstances(Items);
            for (auto* Item : Items)
            {
                if (++ItemCount > 256)
                { bComplete = false; Diagnostics += TEXT("ItemBoundExceeded\n"); return; }
                if (!IsValid(Item)) { bComplete = false; Diagnostics += TEXT("InvalidGraphItem\n"); continue; }
                const auto Definition = FHorizonGameItemInventoryDefinitionResolver::GetDefinitionView(Item->GetGameItemDefinition());
                if (!Definition.Row) { bComplete = false; Diagnostics += TEXT("DefinitionUnavailable\n"); continue; }
                const auto Capability = FHorizonGameItemInventoryDefinitionResolver::Resolve<
                    FHorizonInventoryContainerTableRowFragment>(Item->GetGameItemDefinition());
                if (!Capability.Fragment) continue;
                for (const auto& Declared : Capability.Fragment->OwnedContainers)
                {
                    UHorizonInventoryBaseManagerComponent* Child = nullptr;
                    int32 Matches = 0;
                    for (auto* Candidate : Candidates)
                    {
                        if (!IsValid(Candidate) || Candidate->GetWorld() != World.Get()) continue;
                        const auto Reference = Candidate->GetInventoryContainerReference();
                        if (Reference.OwnerItemInstanceId == Item->GetInstanceId() && Reference.ContainerKey == Declared.ContainerKey)
                        {
                            Diagnostics += FString::Printf(TEXT("DeclaredChildCandidate|Path=%s|Owner=%s|Outer=%s")
                                TEXT("|Registered=%d|Participant=%d|Staged=%d|Retiring=%d|Reference=%s\n"),
                                *Candidate->GetPathName(), *GetPathNameSafe(Candidate->GetOwner()), *GetPathNameSafe(Candidate->GetOuter()),
                                int32(Candidate->IsRegistered()), int32(Candidate->IsInventoryContainerGraphParticipant()),
                                int32(Candidate->IsOwnedContainerStaged()), int32(Candidate->IsOwnedContainerRetiring()),
                                *StructText(Reference));
                            if (!Candidate->IsRegistered() || !Candidate->IsInventoryContainerGraphParticipant() ||
                                Candidate->IsOwnedContainerStaged() || Candidate->IsOwnedContainerRetiring()) continue;
                            Child = Candidate;
                            ++Matches;
                        }
                    }
                    Diagnostics += FString::Printf(TEXT("DeclaredChild|ParentItem=%s|Declaration=%s|Matches=%d|Child=%s\n"),
                        *Item->GetInstanceId().ToString(), *StructText(Declared), Matches, *GetPathNameSafe(Child));
                    const bool bLayout = Child && (Declared.Layout == EHorizonInventoryOwnedContainerLayout::Grid
                        ? Child->GetClass() == UHorizonInventoryGridBasedManagerComponent::StaticClass()
                        : Child->GetClass() == UHorizonInventorySlotBasedManagerComponent::StaticClass());
                    if (Matches != 1 || !Declared.IsValid() || !bLayout ||
                        !Child || Child->GetOwner() != Manager->GetOwner() || Managers.Contains(Child))
                    { bComplete = false; Diagnostics += TEXT("MissingAmbiguousUnsupportedOrRepeatedChild\n"); continue; }
                    if (Managers.Num() >= 32)
                    { bComplete = false; Diagnostics += TEXT("ManagerBoundExceeded\n"); return; }
                    Managers.Add(Child);
                }
            }
        }
        Managers.Sort([](const UHorizonInventoryBaseManagerComponent& A, const UHorizonInventoryBaseManagerComponent& B)
            { return A.GetPathName() < B.GetPathName(); });
    }

    FString UIState() const
    {
        if (!World.IsValid()) return TEXT("WorldUnavailable|PaintVerified=0|InputObserved=0");
        TArray<UUserWidget*> Widgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World.Get(), Widgets,
            UHorizonInventoryGridBasedPanelWidget::StaticClass(), false);
        TArray<FString> State;
        for (auto* Widget : Widgets)
        {
            const auto* Panel = Cast<UHorizonInventoryGridBasedPanelWidget>(Widget);
            if (!Panel || Panel->GetWorld() != World.Get() || Panel->GetCachedInventoryManager() != Grid.Get()) continue;
            State.Add(FString::Printf(TEXT("Panel=%s|Visible=%d|FeedbackTextOnly=%s|WeightQueryText=%s|DisplayedWeight=%s")
                TEXT("|DisplayedFeedback=%s|PaintVerified=0|TypedFeedbackAvailable=0"), *Panel->GetPathName(),
                int32(Panel->IsVisible()), *Panel->GetOperationFeedbackText().ToString(), *Panel->QueryWeightSummaryText().ToString(),
                Panel->TextBlock_WeightSummary ? *Panel->TextBlock_WeightSummary->GetText().ToString() : TEXT("Unavailable"),
                Panel->TextBlock_OperationFeedback ? *Panel->TextBlock_OperationFeedback->GetText().ToString() : TEXT("Unavailable")));
        }
        State.Sort();
        return TEXT("DragDropping=") + FString::FromInt(UWidgetBlueprintLibrary::IsDragDropping()) +
            TEXT("|InputObserved=0\n") + FString::Join(State, TEXT("\n"));
    }

    void ObserveTyped(const TCHAR* Kind, const TCHAR* Source, const FGuid& OperationId, const FString& Text)
    {
        if (!bActive) return;
        if (!Current.Id.IsEmpty()) ++Current.TypedResults;
        Append(Kind, Source, TEXT("Observation=ObservedTypedResult|OperationId=") + OperationId.ToString() +
            TEXT("|Raw=") + Text + TEXT("|CausalInputVerified=0"));
    }

    void ObserveNotification(const TCHAR* Kind, const TCHAR* Source)
    {
        if (!bActive) return;
        if (!Current.Id.IsEmpty()) ++Current.Notifications;
        Append(Kind, Source, TEXT("Observation=NotificationOnly|CanonicalResultAvailable=0"));
    }

    void ObserveDomain(const TCHAR* Kind, const TCHAR* Source, const FString& Text)
    {
        if (!bActive) return;
        if (!Current.Id.IsEmpty()) ++Current.DomainEvents;
        Append(Kind, Source, TEXT("Observation=ObservedDomainEvent|") + Text);
    }

    void SnapshotRow(const TCHAR* Kind, const FSnapshot& Snapshot)
    {
        Append(Kind, TEXT("PublicQueries"), FString::Printf(TEXT("Complete=%d|Managers=%d|Items=%d|State=%s|UI=%s"),
            int32(Snapshot.bComplete), Snapshot.ManagerCount, Snapshot.ItemCount,
            *Snapshot.PublicState, *Snapshot.UIState));
    }

    void Append(const TCHAR* Kind, const TCHAR* Source, const FString& Payload)
    {
        if (!bActive) return;
        // Retain all receipts in arrival order, including duplicate OperationIds and multi-domain fanout.
        const FString Row = FString::Printf(TEXT("OPERATOR|Sequence=%d|Utc=%s|Seconds=%.9f|Frame=%llu|Case=%s")
            TEXT("|Kind=%s|Source=%s|Payload=%s"), Rows.Num() + 1, *FDateTime::UtcNow().ToIso8601(),
            FPlatformTime::Seconds(), GFrameCounter, *Escape(Current.Id), Kind, *Escape(Source), *Escape(Payload));
        if (Rows.Num() >= 4096 || RecordedCharacters + Row.Len() > 8 * 1024 * 1024)
        {
            Rows.Add(TEXT("OPERATOR|Kind=CaptureBoundExceeded|ObservationIncomplete=1|GUIAcceptance=0"));
            bBoundExceeded = true;
            bActive = false;
            Unsubscribe();
            Flush();
            return;
        }
        RecordedCharacters += Row.Len();
        Rows.Add(Row);
    }

    bool Flush()
    {
        const bool bSaved = !Output.IsEmpty() && FFileHelper::SaveStringToFile(FString::Join(Rows, TEXT("\n")),
            *FPaths::Combine(Output, TEXT("operator-session.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        bFlushSuccessful &= bSaved;
        if (!bSaved) UE_LOG(LogTemp, Error, TEXT("HRR0026 operator recorder could not flush its evidence"));
        return bSaved && bFlushSuccessful;
    }

    void UnbindManagers()
    {
        for (const auto& Binding : Bindings)
        {
            if (!Binding.Manager.IsValid()) continue;
            Binding.Manager->OnInventoryOperationCommittedEventNative.Remove(Binding.Commit);
            Binding.Manager->OnInventoryContainerDirtyEventNative.Remove(Binding.Dirty);
            Binding.Manager->OnNetworkReplicatedEventNative.Remove(Binding.Network);
            Binding.Manager->OnUseItemEventNative.Remove(Binding.Use);
        }
        Bindings.Reset();
        if (Equipment.IsValid() && EquipmentHandle.IsValid())
            Equipment->OnEquipmentOperationCommittedEventNative.Remove(EquipmentHandle);
        EquipmentHandle.Reset();
        Equipment.Reset();
    }

    void Unsubscribe()
    {
        UnbindManagers();
        if (CleanupHandle.IsValid()) FWorldDelegates::OnWorldCleanup.Remove(CleanupHandle);
        CleanupHandle.Reset();
    }

    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<UHorizonInventoryGridBasedManagerComponent> Grid;
    TWeakObjectPtr<UHorizonInventorySlotBasedManagerComponent> Slot;
    TWeakObjectPtr<UHorizonEquipItemManagerComponent> Equipment;
    TArray<TWeakObjectPtr<UHorizonInventoryItemInstance>> KnownItems;
    TArray<FGuid> KnownIds;
    TArray<FBinding> Bindings;
    FDelegateHandle CleanupHandle, EquipmentHandle;
    FSnapshot Initial;
    FCaseObservation Current, LastClosed;
    TSet<FString> ClosedIds;
    TArray<FString> Rows;
    FString Output;
    int32 RecordedCharacters = 0;
    bool bStarted = false, bActive = false, bFlushSuccessful = true, bBoundExceeded = false;
};

static TUniquePtr<FRecorder> Session;

// The only manual-session admission is the successful existing fixture Finish hook.
// The caller has already verified exact original owners/seven seeds and persisted setup-result.txt.
static bool StartAfterSetup(UWorld* World, UHorizonInventoryGridBasedManagerComponent* Grid,
    UHorizonInventorySlotBasedManagerComponent* Slot,
    const TArray<TWeakObjectPtr<UHorizonInventoryItemInstance>>& KnownItems, const FString& Output)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("HrrGridUIOperatorRecorder"))) return true;
    if ((Session && Session->IsActive()) || KnownItems.Num() != 7 ||
        !IFileManager::Get().FileExists(*FPaths::Combine(Output, TEXT("setup-result.txt"))) ||
        IFileManager::Get().FileExists(*FPaths::Combine(Output, TEXT("operator-session.txt")))) return false;
    Session = MakeUnique<FRecorder>();
    return Session->Start(World, Grid, Slot, KnownItems, Output, TEXT("AfterPersistedSetup"));
}

static void Console(const TArray<FString>& Args, UWorld* World)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("HrrGridUIOperatorRecorder")) || !Session ||
        !Session->IsActive() || Args.IsEmpty() || !World || !Session->IsBoundWorld(World)) return;
    bool bOk = false;
    if (Args[0] == TEXT("begin") && Args.Num() == 2) bOk = Session->BeginCase(Args[1]);
    else if (Args[0] == TEXT("end") && Args.Num() >= 3)
    {
        FString Annotation;
        for (int32 Index = 3; Index < Args.Num(); ++Index)
        { if (!Annotation.IsEmpty()) Annotation += TEXT(" "); Annotation += Args[Index]; }
        bOk = Session->EndCase(Args[1], Args[2], Annotation);
    }
    else if (Args[0] == TEXT("rebind") && Args.Num() == 1) bOk = Session->Rebind();
    else if (Args[0] == TEXT("stop") && Args.Num() == 1) bOk = Session->Stop(TEXT("OperatorStop"));
    UE_LOG(LogTemp, Display, TEXT("HRR0026 recorder command accepted=%d; GUIAcceptance=0; input remains unobserved"), int32(bOk));
}

static FAutoConsoleCommandWithWorldAndArgs RecorderCommand(TEXT("Hrr.GridUI.Record"),
    TEXT("Opt-in passive recorder: begin <case>; end <case> executed|unexecuted [annotation]; rebind; stop."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Console));
}

namespace HrrManualWarehouseFixture02
{
using HrrWarehousePublicOperations08::StructText;

class FRun final : public IAutomationLatentCommand
{
public:
    explicit FRun(FAutomationTestBase& InTest) : Test(InTest) {}
    ~FRun() override { ReleaseObservers(); }

    bool Update() override
    {
        if (bFinished) return true;
        FString Label, TestExit, ExecCmds;
        FParse::Value(FCommandLine::Get(), TEXT("HrrGridUIManualRun="), Label);
        if (!Check(FParse::Param(FCommandLine::Get(), TEXT("HrrGridUIManualFixture")) &&
            !FParse::Param(FCommandLine::Get(), TEXT("nullrhi")) && FApp::CanEverRender() &&
            FSlateApplication::IsInitialized() &&
            !FParse::Value(FCommandLine::Get(), TEXT("TestExit="), TestExit) &&
            !FParse::Value(FCommandLine::Get(), TEXT("ExecCmds="), ExecCmds),
            TEXT("Manual setup requires explicit -HrrGridUIManualFixture, rendering, and no automated ExecCmds/TestExit")))
            return Finish(false);
        bool bLabel = !Label.IsEmpty() && Label.Len() <= 64;
        for (TCHAR Character : Label)
            bLabel &= FChar::IsAlnum(Character) || Character == TEXT('-') || Character == TEXT('_');
        if (!Check(bLabel, TEXT("Supply a fresh bounded -HrrGridUIManualRun=<label>"))) return Finish(false);
        Output = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Validation/HRR0026/Manual"), Label);
        if (!Check(!IFileManager::Get().DirectoryExists(*Output) &&
            IFileManager::Get().MakeDirectory(*Output, true),
            TEXT("Manual setup evidence directory already exists or cannot be created")))
        { Output.Reset(); return Finish(false); }
        Record(TEXT("MANUAL_SETUP_BEGIN|GUIAcceptance=0|AcceptanceOperations=0|SyntheticInput=0")
            TEXT("|NewGameHistory=OperatorRequiredNotObserved|SavedFactoryOverride=0|NewOwners=0"));
        if (!ObserveOriginalOwners()) return Finish(false);
        const auto EmptyWeight = Grid->QueryInventoryWeight();
        const auto& Policy = Grid->GetInventoryWeightPolicy();
        TArray<UHorizonInventoryItemInstance*> GridItems, SlotItems;
        Grid->GetItemInstances(GridItems);
        Slot->GetItemInstances(SlotItems);
        UClass* SlotFactory = Slot->GetItemInstanceClass().Get();
        UClass* GridFactory = Grid->GetItemInstanceClass().Get();
        if (!Check(GridItems.IsEmpty() && SlotItems.IsEmpty() &&
            Grid->GetNumOccupiedInventorySlot() == 0 && Slot->GetNumOccupiedInventorySlot() == 0 &&
            Policy.bEnabled && Policy.bHasLimit && Policy.MaxWeightUnits == 5000000 &&
            Policy.EquippedWeightPolicy == EHorizonInventoryEquippedWeightPolicy::Count &&
            Policy.bCountContainerShell && Policy.bCountContainerContents &&
            EmptyWeight.Status == EHorizonInventoryWeightQueryStatus::Valid &&
            EmptyWeight.CurrentWeightUnits == 0 && EmptyWeight.MaxWeightUnits == 5000000 &&
            SlotFactory == UHorizonInventoryGridBasedItemInstance::StaticClass() && GridFactory &&
            GridFactory->IsChildOf(UHorizonInventoryGridBasedItemInstance::StaticClass()),
            TEXT("Manual setup requires empty original roots, unchanged 5 kg Grid, and the admitted saved Warehouse Grid factory")))
            return Finish(false);
        GridInvariant = Invariant(Grid.Get());
        SlotInvariant = Invariant(Slot.Get());
        GridHandle = Grid->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult& Result) { GridReceipts.Add(Result); });
        SlotHandle = Slot->OnInventoryOperationCommittedEventNative.AddLambda(
            [this](const FHorizonInventoryOperationResult& Result) { SlotReceipts.Add(Result); });
        const bool bAdded = Add(TEXT("GridPotion1"), Grid.Get(), TEXT("HealingPotion01"), 1, 1000000) &&
            Add(TEXT("GridBlade1"), Grid.Get(), TEXT("Blade_BlackKnight"), 1, 2000000) &&
            Add(TEXT("WarehousePotion2"), Slot.Get(), TEXT("HealingPotion01"), 2, 1000000) &&
            Add(TEXT("WarehousePotion1"), Slot.Get(), TEXT("HealingPotion01"), 1, 1000000) &&
            Add(TEXT("WarehouseBlade1"), Slot.Get(), TEXT("Blade_BlackKnight"), 1, 2000000) &&
            Add(TEXT("WarehouseCanvasBag1"), Slot.Get(), TEXT("CanvasBag"), 1, 250000,
                TEXT("DR_WeightDemo"), &FilledBag) && FillBag();
        Grid->GetItemInstances(GridItems);
        Slot->GetItemInstances(SlotItems);
        const bool bReady = bAdded && Check(GridItems.Num() == 2 && SlotItems.Num() == 4 &&
            KnownItems.Num() == 7 && KnownIds.Num() == 7 && BagContents.IsValid() &&
            FilledBag.IsValid() && FilledCargo.IsValid() &&
            FindBagContents(FilledBag.Get()) == BagContents.Get() &&
            BagContents->GetNumOccupiedInventorySlot() == 1 &&
            FilledCargo->GetInventoryManager() == BagContents.Get() &&
            BagContents->ContainItemInstance(FilledCargo.Get()) &&
            Invariant(BagContents.Get()) == ChildInvariant &&
            BagContents->QueryInventoryWeight().Status == EHorizonInventoryWeightQueryStatus::Valid &&
            BagContents->QueryInventoryWeight().CurrentWeightUnits == 1000000 &&
            BagContents->QueryInventoryWeight().RemainingWeightUnits == 4000000 &&
            Grid->QueryInventoryWeight().Status == EHorizonInventoryWeightQueryStatus::Valid &&
            Grid->QueryInventoryWeight().CurrentWeightUnits == 3000000 &&
            Grid->QueryInventoryWeight().RemainingWeightUnits == 2000000 &&
            Invariant(Grid.Get()) == GridInvariant && Invariant(Slot.Get()) == SlotInvariant,
            TEXT("Manual setup final root counts, identities, budget, or protected configuration differs"));
        if (!bReady) return Finish(false);
        bool bItemsUnchanged = true;
        for (int32 Index = 0; Index < KnownItems.Num(); ++Index)
            bItemsUnchanged &= KnownItems[Index].IsValid() && ItemState(KnownItems[Index].Get()) == KnownStates[Index];
        return Finish(Check(bItemsUnchanged, TEXT("A later setup Add changed an earlier fixture item")));
    }

private:
    bool Check(bool bOk, const FString& Message)
    {
        if (!bOk) { Test.AddError(Message); Record(TEXT("MANUAL_SETUP_ERROR|Message=") + Message); }
        return bOk;
    }

    void Record(const FString& Text) { Records.Add(Text); Test.AddInfo(Text); }

    bool ObserveOriginalOwners()
    {
        auto* Viewport = GEngine ? GEngine->GameViewport.Get() : nullptr;
        UWorld* World = Viewport ? Viewport->GetWorld() : nullptr;
        auto* Player = World ? World->GetFirstPlayerController() : nullptr;
        auto* State = Player ? Player->PlayerState.Get() : nullptr;
        auto* GameState = World ? World->GetGameState() : nullptr;
        auto* OriginalGrid = State ? UHorizonInventoryGridBasedLibrary::GetInventoryManager(State) : nullptr;
        auto* OriginalSlot = GameState ? UHorizonInventorySlotBasedLibrary::GetInventoryManager(GameState) : nullptr;
        if (!Check(World && World->WorldType == EWorldType::Game && World->GetNetMode() == NM_Standalone &&
            World->HasBegunPlay() && World->GetPackage()->GetName() == HrrGridViewHeadless01::MapPackage &&
            Viewport->Viewport && Viewport->GetWindow().IsValid() && IsValid(Player) &&
            Player->IsLocalController() && Player->GetLocalPlayer() && Player->HasAuthority() &&
            IsValid(State) && State->HasAuthority() &&
            State->GetClass()->GetPathName() == HrrGridViewHeadless01::PlayerStateClass &&
            UGameplayStatics::GetPlayerState(World, 0) == State && IsValid(GameState) && GameState->HasAuthority() &&
            GameState->GetClass()->GetPathName() == TEXT("/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Blueprint/GameMode/")
                TEXT("BP_Demo_GameState.BP_Demo_GameState_C") &&
            IsValid(OriginalGrid) && OriginalGrid->IsRegistered() && OriginalGrid->GetOwner() == State &&
            OriginalGrid->GetWorld() == World && IsValid(OriginalSlot) && OriginalSlot->IsRegistered() &&
            OriginalSlot->GetOwner() == GameState && OriginalSlot->GetWorld() == World &&
            OriginalSlot->GetFName() == FName(TEXT("InventorySlotBasedManager_Warehouse")),
            TEXT("Run manual setup only after the operator enters original RPGDemo_Main; no world/menu will be created")))
            return false;
        TArray<UHorizonInventoryGridBasedManagerComponent*> Grids;
        TArray<UHorizonInventorySlotBasedManagerComponent*> Slots;
        State->GetComponents<UHorizonInventoryGridBasedManagerComponent>(Grids);
        GameState->GetComponents<UHorizonInventorySlotBasedManagerComponent>(Slots);
        if (!Check(Grids.Num() == 1 && Grids[0] == OriginalGrid && Slots.Num() == 1 && Slots[0] == OriginalSlot,
            TEXT("Manual setup original root component identity is ambiguous"))) return false;
        Grid = OriginalGrid;
        Slot = OriginalSlot;
        Record(TEXT("MANUAL_SETUP_OWNERS|Grid=") + Grid->GetPathName() + TEXT("|Slot=") + Slot->GetPathName() +
            TEXT("|World=") + World->GetPathName() + TEXT("|OriginalOwners=1|UIBindingVerified=0"));
        const FIntPoint MeasuredSize = Viewport->Viewport->GetSizeXY();
        Record(FString::Printf(TEXT("MANUAL_SETUP_DISPLAY|MeasuredViewport=%dx%d|ViewportUMGScale=%.6f")
            TEXT("|WindowDPI=%.6f|PaintVerified=0|NativePointerReadinessVerified=0"),
            MeasuredSize.X, MeasuredSize.Y, UWidgetLayoutLibrary::GetViewportScale(Player),
            Viewport->GetWindow()->GetDPIScaleFactor()));
        return true;
    }

    FString Invariant(const UHorizonInventoryBaseManagerComponent* Inventory) const
    {
        FString Text = FString::Printf(TEXT("Manager=%s|Owner=%s|World=%s|Class=%s|Registered=%d|Size=%d|Factory=%s"),
            *Inventory->GetPathName(), *GetPathNameSafe(Inventory->GetOwner()),
            *GetPathNameSafe(Inventory->GetWorld()), *Inventory->GetClass()->GetPathName(),
            int32(Inventory->IsRegistered()), Inventory->GetInventorySlotSize(),
            *GetPathNameSafe(Inventory->GetItemInstanceClass().Get()));
        Text += StructText(Inventory->GetInventoryCountPolicy()) + StructText(Inventory->GetInventoryWeightPolicy()) +
            StructText(Inventory->GetInventoryContainerReference());
        if (const auto* GridInventory = Cast<UHorizonInventoryGridBasedManagerComponent>(Inventory))
            Text += StructText(GridInventory->GetInventoryGridSize());
        return Text;
    }

    FString ItemState(const UHorizonInventoryItemInstance* Item) const
    {
        FString Text = FString::Printf(TEXT("Object=%s|Class=%s|Id=%s|Amount=%d|Outer=%s|Custody=%s")
            TEXT("|Created=%lld|Modified=%lld|Registry=%s"),
            *Item->GetPathName(), *Item->GetClass()->GetPathName(), *Item->GetInstanceId().ToString(),
            Item->GetGameItemAmount(), *GetPathNameSafe(Item->GetOuter()), *GetPathNameSafe(Item->GetInventoryManager()),
            Item->CreatedTime.GetTicks(), Item->LastModifiedTime.GetTicks(),
            *Item->GetGameItemDefinition().RegistryId.ToString());
        Text += StructText(Item->GetGameItemData());
        for (int32 Id : Item->GetOccupiedInventorySlotIDs()) Text += TEXT("|Slot=") + FString::FromInt(Id);
        if (IsValid(Item->GetInventoryManager())) Text += StructText(Item->GetInventoryManager()->GetInventoryItemPlacement(Item));
        if (const auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item))
            Text += StructText(GridItem->GetNormalizedLiveItemGrid());
        for (const auto& Fragment : Item->GetIntrinsicFragments())
        {
            if (!Fragment.IsValid()) { Text += TEXT("|InvalidIntrinsic"); continue; }
            FString Value;
            Fragment.GetScriptStruct()->ExportText(Value, Fragment.GetMemory(), nullptr, nullptr, PPF_None, nullptr);
            Text += Fragment.GetScriptStruct()->GetPathName() + TEXT("|") + Value;
        }
        return Text;
    }

    FString ItemsState(const UHorizonInventoryBaseManagerComponent* Inventory,
        const UHorizonInventoryItemInstance* Excluded = nullptr) const
    {
        TArray<UHorizonInventoryItemInstance*> Items;
        Inventory->GetItemInstances(Items);
        TArray<FString> States;
        for (auto* Item : Items)
            if (Item != Excluded) States.Add(IsValid(Item) ? ItemState(Item) : TEXT("InvalidItem"));
        return FString::Join(States, TEXT("\n"));
    }

    UHorizonInventorySlotBasedManagerComponent* FindBagContents(UHorizonInventoryItemInstance* Bag) const
    {
        if (!Slot.IsValid() || !IsValid(Bag)) return nullptr;
        AActor* OriginalOwner = Slot->GetOwner();
        TArray<UHorizonInventoryBaseManagerComponent*> Components;
        OriginalOwner->GetComponents<UHorizonInventoryBaseManagerComponent>(Components);
        if (Components.Num() > 128) return nullptr;
        UHorizonInventorySlotBasedManagerComponent* Match = nullptr;
        for (auto* Component : Components)
        {
            if (!IsValid(Component) || !Component->IsRegistered() ||
                !Component->IsInventoryContainerGraphParticipant() || Component->IsOwnedContainerStaged() ||
                Component->IsOwnedContainerRetiring()) continue;
            const auto Reference = Component->GetInventoryContainerReference();
            if (Reference.OwnerItemInstanceId != Bag->GetInstanceId() ||
                Reference.ContainerKey != FName(TEXT("BagContents"))) continue;
            auto* Child = Cast<UHorizonInventorySlotBasedManagerComponent>(Component);
            if (Match || !Child || Child->GetClass() != UHorizonInventorySlotBasedManagerComponent::StaticClass() ||
                Child->GetOwner() != OriginalOwner || Child->GetOuter() != OriginalOwner ||
                Child->GetWorld() != Slot->GetWorld()) return nullptr;
            Match = Child;
        }
        return Match;
    }

    bool FillBag()
    {
        auto* Child = FindBagContents(FilledBag.Get());
        const auto Capability = FHorizonGameItemInventoryDefinitionResolver::Resolve<
            FHorizonInventoryContainerTableRowFragment>(FilledBag->GetGameItemDefinition());
        const auto ShellMass = FHorizonGameItemInventoryDefinitionResolver::Resolve<
            FHorizonInventoryWeightTableRowFragment>(FilledBag->GetGameItemDefinition());
        const FHorizonInventoryOwnedContainerDefinition* Declared =
            Capability.Fragment && Capability.Fragment->OwnedContainers.Num() == 1
                ? &Capability.Fragment->OwnedContainers[0] : nullptr;
        if (!Check(Child && Declared && Declared->ContainerKey == FName(TEXT("BagContents")) &&
            Declared->Layout == EHorizonInventoryOwnedContainerLayout::Slot && Declared->Capacity == 8 &&
            Child->GetInventorySlotSize() == 8 && Child->GetNumOccupiedInventorySlot() == 0 &&
            Child->GetNumFreeInventorySlot() == 8 &&
            StructText(Child->GetInventoryCountPolicy()) == StructText(Declared->CountPolicy) &&
            StructText(Child->GetInventoryWeightPolicy()) == StructText(Declared->WeightPolicy) &&
            Child->GetInventoryWeightPolicy().bEnabled && Child->GetInventoryWeightPolicy().bHasLimit &&
            Child->GetInventoryWeightPolicy().MaxWeightUnits == 5000000 &&
            Child->QueryInventoryWeight().Status == EHorizonInventoryWeightQueryStatus::Valid &&
            Child->QueryInventoryWeight().CurrentWeightUnits == 0 &&
            Child->QueryInventoryWeight().MaxWeightUnits == 5000000 &&
            ShellMass.Fragment && ShellMass.Fragment->UnitWeightUnits == 250000 &&
            FilledBag->GetGameItemAmount() == 1,
            TEXT("Manual saved CanvasBag did not automatically declare its exact original-owner finite BagContents")))
            return false;
        BagContents = Child;
        ChildInvariant = Invariant(Child);
        if (!Add(TEXT("BagContentsCargo1"), Child, TEXT("Cargo"), 1, 1000000,
            TEXT("DR_WeightDemo"), &FilledCargo)) return false;
        const auto ContentsWeight = Child->QueryInventoryWeight();
        const int64 PhysicalMass = ShellMass.Fragment->UnitWeightUnits * FilledBag->GetGameItemAmount() +
            ContentsWeight.CurrentWeightUnits;
        if (!Check(FindBagContents(FilledBag.Get()) == Child && FilledCargo.IsValid() &&
            FilledCargo->GetOuter() == Child && FilledCargo->GetInventoryManager() == Child &&
            Child->ContainItemInstance(FilledCargo.Get()) && Child->GetNumOccupiedInventorySlot() == 1 &&
            Child->GetNumFreeInventorySlot() == 7 && Invariant(Child) == ChildInvariant &&
            ContentsWeight.Status == EHorizonInventoryWeightQueryStatus::Valid &&
            ContentsWeight.CurrentWeightUnits == 1000000 && ContentsWeight.RemainingWeightUnits == 4000000 &&
            PhysicalMass == 1250000,
            TEXT("Manual public child Add did not retain Cargo custody, declaration, or actual 1.25 kg filled mass")))
            return false;
        Record(FString::Printf(TEXT("MANUAL_SETUP_FILLED|BagId=%s|CargoId=%s|Child=%s|ChildOwner=%s")
            TEXT("|Reference=%s|ChildPolicy=%s|ChildWeight=%s|Capacity=%d|ShellMass=%lld|PhysicalMass=%lld")
            TEXT("|GridBaseline=%lld|ProjectedFrom3kg=%lld|ProjectedFrom4kg=%lld|GUIAcceptance=0|UIProjectionObserved=0"),
            *FilledBag->GetInstanceId().ToString(), *FilledCargo->GetInstanceId().ToString(), *Child->GetPathName(),
            *GetPathNameSafe(Child->GetOwner()), *StructText(Child->GetInventoryContainerReference()),
            *StructText(Child->GetInventoryWeightPolicy()), *StructText(ContentsWeight), Child->GetInventorySlotSize(),
            ShellMass.Fragment->UnitWeightUnits, PhysicalMass, Grid->QueryInventoryWeight().CurrentWeightUnits,
            Grid->QueryInventoryWeight().CurrentWeightUnits + PhysicalMass, 4000000 + PhysicalMass));
        return true;
    }

    bool Add(const TCHAR* Name, UHorizonInventoryBaseManagerComponent* Owner, const TCHAR* Row,
        int32 Amount, int64 UnitMass, const TCHAR* Registry = TEXT("DR_GameItem"),
        TStrongObjectPtr<UHorizonInventoryItemInstance>* OutItem = nullptr)
    {
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.Operation = EHorizonInventoryOperationType::Add;
        Request.ItemDefinition.RegistryId = FDataRegistryId(FName(Registry), FName(Row));
        Request.Amount = Amount;
        Request.AmountPolicy = EHorizonInventoryAmountPolicy::AllOrNothing;
        Request.bPreferExistingStacks = false;
        const bool bRoot = Owner == Grid.Get() || Owner == Slot.Get();
        if (Owner != Grid.Get()) Request.TargetAnchorSlotID = Owner->FindFirstFreeInventorySlotID();
        const auto* Recipe = Request.ItemDefinition.GetGameItemTableRow();
        const auto Mass = FHorizonGameItemInventoryDefinitionResolver::Resolve<FHorizonInventoryWeightTableRowFragment>(
            Request.ItemDefinition);
        if (!Check(Recipe && Recipe->MaxStackAmount >= Amount && Mass.Fragment &&
            Mass.Fragment->UnitWeightUnits == UnitMass &&
            (FString(Registry) != TEXT("DR_WeightDemo") || (Mass.Provenance.bSourceVerified &&
                Mass.Provenance.TablePath == TEXT("/Game/_HorizonRPGWeightDemo/Data/DT_WeightDemoItems.DT_WeightDemoItems"))) &&
            (Owner == Grid.Get() || (Request.TargetAnchorSlotID != INDEX_NONE &&
                !Owner->GetItemInstanceBySlotID(Request.TargetAnchorSlotID))),
            TEXT("Manual setup saved definition/mass or empty original Slot prerequisite failed"))) return false;
        const auto BeforeWeight = Owner->QueryInventoryWeight();
        auto* OtherRoot = Owner == Grid.Get() ? static_cast<UHorizonInventoryBaseManagerComponent*>(Slot.Get())
            : static_cast<UHorizonInventoryBaseManagerComponent*>(Grid.Get());
        const auto OtherRootWeight = OtherRoot->QueryInventoryWeight();
        const FString BeforeGridItems = ItemsState(Grid.Get()), BeforeSlotItems = ItemsState(Slot.Get());
        const FString BeforeOwnerItems = ItemsState(Owner), BeforeOwnerInvariant = Invariant(Owner);
        const int32 BeforeOccupied = Owner->GetNumOccupiedInventorySlot();
        const int32 BeforeFree = Owner->GetNumFreeInventorySlot();
        GridReceipts.Reset();
        SlotReceipts.Reset();
        TArray<FHorizonInventoryOperationResult> ChildReceipts;
        FDelegateHandle ChildHandle;
        if (!bRoot) ChildHandle = Owner->OnInventoryOperationCommittedEventNative.AddLambda(
            [&ChildReceipts](const FHorizonInventoryOperationResult& Value) { ChildReceipts.Add(Value); });
        const auto Result = Owner->SubmitInventoryOperation(Request);
        if (ChildHandle.IsValid()) Owner->OnInventoryOperationCommittedEventNative.Remove(ChildHandle);
        ++Submitted;
        Record(FString::Printf(TEXT("MANUAL_SETUP_OPERATION|Name=%s|Owner=%s|GUIAcceptance=0|Raw=%s"),
            Name, *Owner->GetPathName(), *StructText(Result)));
        const auto& SourceReceipts = Owner == Grid.Get() ? GridReceipts :
            Owner == Slot.Get() ? SlotReceipts : ChildReceipts;
        const bool bOtherReceiptsEmpty = Owner == Grid.Get() ? SlotReceipts.IsEmpty() :
            Owner == Slot.Get() ? GridReceipts.IsEmpty() : GridReceipts.IsEmpty() && SlotReceipts.IsEmpty();
        if (!Check(Result.OperationId == Request.OperationId && Result.Operation == EHorizonInventoryOperationType::Add &&
            Result.Status == EHorizonInventoryOperationStatus::Committed && Result.Error == EHorizonInventoryOperationError::None &&
            Result.RequestedAmount == Amount && Result.AcceptedAmount == Amount && Result.RemainderAmount == 0 &&
            Result.ItemDeltas.Num() == 1 && SourceReceipts.Num() == 1 && bOtherReceiptsEmpty &&
            StructText(SourceReceipts[0]) == StructText(Result),
            TEXT("Manual setup public Add or canonical source receipt did not exactly commit"))) return false;
        ++VerifiedReceipts;
        const auto& Delta = Result.ItemDeltas[0];
        auto* Item = Delta.Item.Get();
        auto* GridItem = Cast<UHorizonInventoryGridBasedItemInstance>(Item);
        FHorizonInventoryGridBasedItemGrid Footprint;
        const bool bGridShape = GridItem && UHorizonInventoryGridBasedLibrary::GetLiveItemGrid(GridItem, Footprint);
        if (!Check(IsValid(Item) && (!bRoot || bGridShape),
            TEXT("Manual setup actual original root factory did not create a Grid-capable item"))) return false;
        const auto Placement = Owner->GetInventoryItemPlacement(Item);
        UClass* Configured = Owner->GetItemInstanceClass().Get();
        UClass* Effective = Configured ? Configured : UHorizonInventoryItemInstance::StaticClass();
        int32 SlotOccurrences = 0;
        for (const auto& Entry : Owner->GetInventoryItemSlotDatas()) if (Entry.ItemInstance == Item) ++SlotOccurrences;
        if (!Check(Item->GetClass() == Effective && !Item->HasAnyFlags(RF_ClassDefaultObject) &&
            Item->GetInstanceId().IsValid() && !KnownIds.Contains(Item->GetInstanceId()) &&
            Item->GetOuter() == Owner && Item->GetInventoryManager() == Owner && Owner->ContainItemInstance(Item) &&
            Item->GetGameItemAmount() == Amount && Item->GetGameItemDefinition().RegistryId == Request.ItemDefinition.RegistryId &&
            Item->GetGameItemDefinition().GetGameItemTableRow() == Recipe && Delta.ItemInstanceId == Item->GetInstanceId() &&
            !Delta.BeforeInventory && Delta.BeforeAmount == 0 && Delta.BeforeSlotIDs.IsEmpty() &&
            Delta.AfterInventory == Owner && Delta.AfterAmount == Amount && !Delta.AfterSlotIDs.IsEmpty() &&
            Delta.AfterSlotIDs == Placement.OccupiedSlotIDs && Delta.AfterSlotIDs == Item->GetOccupiedInventorySlotIDs() &&
            Delta.AfterAnchorSlotID != INDEX_NONE &&
            (Owner == Grid.Get() || (Delta.AfterAnchorSlotID == Request.TargetAnchorSlotID &&
                Delta.AfterSlotIDs == TArray<int32>{Request.TargetAnchorSlotID})) &&
            SlotOccurrences == Placement.OccupiedSlotIDs.Num() &&
            Owner->GetNumOccupiedInventorySlot() == BeforeOccupied + Placement.OccupiedSlotIDs.Num() &&
            Owner->GetNumFreeInventorySlot() == BeforeFree - Placement.OccupiedSlotIDs.Num() &&
            (Owner != Grid.Get() || (GridItem && GridItem->HasNormalizedLiveItemGrid())),
            TEXT("Manual setup actual configured-factory item, definition, quantity, custody, shape, or placement differs")))
            return false;
        const auto AfterWeight = Owner->QueryInventoryWeight();
        const bool bWeight = BeforeWeight.Status == EHorizonInventoryWeightQueryStatus::Disabled
            ? StructText(BeforeWeight) == StructText(AfterWeight)
            : BeforeWeight.Status == EHorizonInventoryWeightQueryStatus::Valid &&
                AfterWeight.Status == EHorizonInventoryWeightQueryStatus::Valid &&
                BeforeWeight.MaxWeightUnits == AfterWeight.MaxWeightUnits && BeforeWeight.bHasLimit == AfterWeight.bHasLimit &&
                AfterWeight.CurrentWeightUnits == BeforeWeight.CurrentWeightUnits + UnitMass * Amount;
        if (!Check(bWeight && Invariant(Grid.Get()) == GridInvariant && Invariant(Slot.Get()) == SlotInvariant &&
            Invariant(Owner) == BeforeOwnerInvariant && ItemsState(Owner, Item) == BeforeOwnerItems &&
            ItemsState(Grid.Get(), Item) == BeforeGridItems && ItemsState(Slot.Get(), Item) == BeforeSlotItems &&
            StructText(OtherRoot->QueryInventoryWeight()) == StructText(OtherRootWeight),
            TEXT("Manual setup weight delta or protected original root configuration differs"))) return false;
        for (int32 Index = 0; Index < KnownItems.Num(); ++Index)
            if (!Check(KnownItems[Index].IsValid() && ItemState(KnownItems[Index].Get()) == KnownStates[Index],
                TEXT("Manual setup Add changed an earlier seed's identity, definition, quantity, custody or placement")))
                return false;
        if (OutItem) OutItem->Reset(Item);
        KnownItems.Add(Item);
        KnownIds.Add(Item->GetInstanceId());
        KnownStates.Add(ItemState(Item));
        Record(FString::Printf(TEXT("MANUAL_SETUP_ITEM|Name=%s|Object=%s|Id=%s|Class=%s|Amount=%d")
            TEXT("|Registry=%s|Outer=%s|Custody=%s|Anchor=%d")
            TEXT("|Created=%lld|Modified=%lld|Normalized=%d|Footprint=%s|Placement=%s|Data=%s|Weight=%s"),
            Name, *Item->GetPathName(), *Item->GetInstanceId().ToString(), *Item->GetClass()->GetPathName(), Amount,
            *Item->GetGameItemDefinition().RegistryId.ToString(),
            *GetPathNameSafe(Item->GetOuter()), *GetPathNameSafe(Item->GetInventoryManager()), Delta.AfterAnchorSlotID,
            Item->CreatedTime.GetTicks(), Item->LastModifiedTime.GetTicks(), int32(GridItem && GridItem->HasNormalizedLiveItemGrid()),
            bGridShape ? *StructText(Footprint) : TEXT("UnavailableForNativeBaseCargo"),
            *StructText(Placement), *StructText(Item->GetGameItemData()), *StructText(AfterWeight)));
        return true;
    }

    void ReleaseObservers()
    {
        if (Grid.IsValid() && GridHandle.IsValid()) Grid->OnInventoryOperationCommittedEventNative.Remove(GridHandle);
        if (Slot.IsValid() && SlotHandle.IsValid()) Slot->OnInventoryOperationCommittedEventNative.Remove(SlotHandle);
        GridHandle.Reset();
        SlotHandle.Reset();
    }

    bool Finish(bool bReady)
    {
        ReleaseObservers();
        FilledCargo.Reset();
        FilledBag.Reset();
        bFinished = true;
        Record(FString::Printf(TEXT("MANUAL_SETUP_RESULT|FixtureReady=%d|Submitted=%d|VerifiedSetupReceipts=%d")
            TEXT("|KnownItems=%d|GUIAcceptance=0|AcceptanceOperations=0|PostSetupReceiptObserver=0")
            TEXT("|InputInjected=0|NewGameHistoryVerified=0|RenderVerified=0|WorldShutdownRequested=0")
            TEXT("|StrongSetupOwnersReleased=1|PartialFailureRequiresFreshWorld=%d"), int32(bReady), Submitted, VerifiedReceipts,
            KnownItems.Num(), int32(!bReady && Submitted > 0)));
        const bool bSetupSaved = !Output.IsEmpty() && FFileHelper::SaveStringToFile(
            FString::Join(Records, TEXT("\n")), *FPaths::Combine(Output, TEXT("setup-result.txt")),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        if (!Output.IsEmpty() && !bSetupSaved)
            Test.AddError(TEXT("Manual setup evidence could not be saved"));
        if (bReady && bSetupSaved && !HrrManualOperatorRecorder13::StartAfterSetup(
            Grid->GetWorld(), Grid.Get(), Slot.Get(), KnownItems, Output))
            Test.AddError(TEXT("Manual operator recorder admission or initial persistence failed"));
        return true;
    }

    FAutomationTestBase& Test;
    TWeakObjectPtr<UHorizonInventoryGridBasedManagerComponent> Grid;
    TWeakObjectPtr<UHorizonInventorySlotBasedManagerComponent> Slot;
    TWeakObjectPtr<UHorizonInventorySlotBasedManagerComponent> BagContents;
    TStrongObjectPtr<UHorizonInventoryItemInstance> FilledBag, FilledCargo;
    TArray<TWeakObjectPtr<UHorizonInventoryItemInstance>> KnownItems;
    TArray<FString> KnownStates;
    TSet<FGuid> KnownIds;
    TArray<FHorizonInventoryOperationResult> GridReceipts, SlotReceipts;
    FDelegateHandle GridHandle, SlotHandle;
    TArray<FString> Records;
    FString Output, GridInvariant, SlotInvariant, ChildInvariant;
    int32 Submitted = 0, VerifiedReceipts = 0;
    bool bFinished = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHrr0026ManualWarehouseFixture,
    "_Manual.HorizonRPGDemo.GridWeightUI.ManualWarehouseFixture",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)

bool FHrr0026ManualWarehouseFixture::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HrrManualWarehouseFixture02::FRun(*this));
    return true;
}

// Preparation fragment: paste after the existing manual fixture selector, before the closing guard.
namespace HrrOperatorRecorderHarness13
{
using HrrManualOperatorRecorder13::FRecorder;
using HrrWarehousePublicOperations08::StructText;

static int32 CountRows(const FRecorder& Recorder, const TCHAR* Kind)
{
    int32 Count = 0;
    const FString Match = FString(TEXT("|Kind=")) + Kind + TEXT("|");
    for (const auto& Row : Recorder.GetRows()) if (Row.Contains(Match)) ++Count;
    return Count;
}

static FString FreshOutput(const TCHAR* Name)
{
    const FString Output = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Validation/HRR0026/RecorderHarness"),
        FString(Name) + TEXT("-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
    return IFileManager::Get().MakeDirectory(*Output, true) ? Output : FString();
}

// All mutations below are test-driver setup/actions/cleanup. The recorder never calls them.
// Reuse the saved original managers/factories/definitions; no replacement UI owner or input simulation.
class FPublicRun final : public IAutomationLatentCommand
{
public:
    explicit FPublicRun(FAutomationTestBase& InTest) : Test(InTest) {}
    ~FPublicRun() override { Recorder.Stop(TEXT("HarnessDestruction")); }

    bool Update() override
    {
        if (!Deadline) Deadline = FPlatformTime::Seconds() + 25.0;
        if (!FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
        { Check(false, TEXT("Recorder public-operation harness requires the existing NullRHI validation context")); return true; }
        if (!FindOriginalOwners())
        {
            if (FPlatformTime::Seconds() < Deadline) return false;
            Check(false, TEXT("Original standalone RPGDemo_Main Grid/Warehouse were not ready"));
            return true;
        }
        const FString GridBefore = Invariant(Grid.Get()), SlotBefore = Invariant(Slot.Get());
        const bool bPassed = Execute();
        Check(bPassed, TEXT("Recorder public-operation harness did not complete its required checks"));
        Recorder.Stop(TEXT("HarnessComplete"));
        const bool bRestored = Cleanup();
        Check(bRestored && Invariant(Grid.Get()) == GridBefore && Invariant(Slot.Get()) == SlotBefore,
            TEXT("Harness cleanup did not preserve original root public configuration"));
        Test.AddInfo(FString::Printf(TEXT("RECORDER_HARNESS_RESULT|Passed=%d|Restored=%d|RecorderHarness=1")
            TEXT("|GUIAcceptance=0|InputInjected=0|WorldShutdownRequested=0|Output=%s"), int32(bPassed), int32(bRestored), *Output));
        return true;
    }

private:
    bool Check(bool bValue, const TCHAR* Message)
    { if (!bValue) Test.AddError(Message); return bValue; }

    bool FindOriginalOwners()
    {
        UWorld* Match = nullptr;
        if (!GEngine) return false;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            auto* Candidate = Context.World();
            if (!Candidate || Candidate->WorldType != EWorldType::Game ||
                Candidate->GetPackage()->GetName() != HrrGridViewHeadless01::MapPackage) continue;
            if (Match) return false;
            Match = Candidate;
        }
        auto* Player = Match ? Match->GetFirstPlayerController() : nullptr;
        auto* State = Player ? Player->PlayerState.Get() : nullptr;
        auto* GameState = Match ? Match->GetGameState() : nullptr;
        auto* OriginalGrid = State ? UHorizonInventoryGridBasedLibrary::GetInventoryManager(State) : nullptr;
        auto* OriginalSlot = GameState ? UHorizonInventorySlotBasedLibrary::GetInventoryManager(GameState) : nullptr;
        if (!Match || Match->GetNetMode() != NM_Standalone || !Match->HasBegunPlay() ||
            !IsValid(Player) || !Player->IsLocalController() || !Player->HasAuthority() ||
            !IsValid(State) || State->GetClass()->GetPathName() != HrrGridViewHeadless01::PlayerStateClass ||
            !IsValid(OriginalGrid) || !OriginalGrid->IsRegistered() || OriginalGrid->GetOwner() != State ||
            !IsValid(OriginalSlot) || !OriginalSlot->IsRegistered() || OriginalSlot->GetOwner() != GameState ||
            OriginalSlot->GetFName() != FName(TEXT("InventorySlotBasedManager_Warehouse"))) return false;
        World = Match;
        Grid = OriginalGrid;
        Slot = OriginalSlot;
        return true;
    }

    FString Invariant(UHorizonInventoryBaseManagerComponent* Manager) const
    {
        FString Value = GetPathNameSafe(Manager) + StructText(Manager->GetInventoryContainerReference()) +
            StructText(Manager->GetInventoryCountPolicy()) + StructText(Manager->GetInventoryWeightPolicy()) +
            FString::FromInt(Manager->GetInventorySlotSize()) + GetPathNameSafe(Manager->GetItemInstanceClass().Get());
        if (const auto* GridManager = Cast<UHorizonInventoryGridBasedManagerComponent>(Manager))
            Value += StructText(GridManager->GetInventoryGridSize());
        return Value;
    }

    UHorizonInventoryItemInstance* Add(UHorizonInventoryBaseManagerComponent* Manager, const TCHAR* Row,
        int32 Amount, const TCHAR* Registry = TEXT("DR_GameItem"))
    {
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.Operation = EHorizonInventoryOperationType::Add;
        Request.ItemDefinition.RegistryId = FDataRegistryId(FName(Registry), FName(Row));
        Request.Amount = Amount;
        Request.bPreferExistingStacks = false;
        if (Manager != Grid.Get()) Request.TargetAnchorSlotID = Manager->FindFirstFreeInventorySlotID();
        const auto Result = Manager->SubmitInventoryOperation(Request);
        if (!Check(Result.OperationId == Request.OperationId && Result.IsCommitted() &&
            Result.Error == EHorizonInventoryOperationError::None && Result.ItemDeltas.Num() == 1 &&
            Result.AcceptedAmount == Amount && Result.RemainderAmount == 0,
            TEXT("Recorder harness public setup Add did not commit exactly"))) return nullptr;
        auto* Item = Result.ItemDeltas[0].Item.Get();
        if (!Check(IsValid(Item) && Item->GetInventoryManager() == Manager &&
            Item->GetGameItemAmount() == Amount, TEXT("Recorder harness setup custody/quantity differs"))) return nullptr;
        KnownItems.Add(Item);
        return Item;
    }

    UHorizonInventorySlotBasedManagerComponent* FindChild(UHorizonInventoryItemInstance* Bag) const
    {
        TArray<UHorizonInventoryBaseManagerComponent*> Components;
        auto* ParentManager = IsValid(Bag) ? Bag->GetInventoryManager() : nullptr;
        if (!IsValid(ParentManager) || !IsValid(ParentManager->GetOwner())) return nullptr;
        ParentManager->GetOwner()->GetComponents<UHorizonInventoryBaseManagerComponent>(Components);
        UHorizonInventorySlotBasedManagerComponent* Match = nullptr;
        for (auto* Component : Components)
        {
            if (!IsValid(Component) || !Component->IsRegistered() || !Component->IsInventoryContainerGraphParticipant()) continue;
            const auto Reference = Component->GetInventoryContainerReference();
            if (Reference.OwnerItemInstanceId != Bag->GetInstanceId() || Reference.ContainerKey != FName(TEXT("BagContents"))) continue;
            if (Match) return nullptr;
            Match = Cast<UHorizonInventorySlotBasedManagerComponent>(Component);
        }
        return Match;
    }

    FHorizonInventoryOperationResult Transfer(UHorizonInventoryItemInstance* Item,
        UHorizonInventoryBaseManagerComponent* Target, int32 Amount, const TCHAR* DriverLabel)
    {
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.Operation = EHorizonInventoryOperationType::Move;
        Request.SourceItem = Item;
        Request.TargetInventory = Target;
        Request.TargetAnchorSlotID = Target->FindFirstFreeInventorySlotID();
        Request.Amount = Amount;
        Request.bPreferExistingStacks = false;
        if (const auto* TargetGrid = Cast<UHorizonInventoryGridBasedManagerComponent>(Target))
        {
            FHorizonInventoryGridBasedItemGrid Shape;
            if (UHorizonInventoryGridBasedLibrary::GetLiveItemGrid(Cast<UHorizonInventoryGridBasedItemInstance>(Item), Shape))
            {
                const auto Size = TargetGrid->GetInventoryGridSize();
                for (int32 Anchor = 0; Anchor < TargetGrid->GetInventorySlotSize(); ++Anchor)
                {
                    TArray<int32> Slots;
                    if (!UHorizonInventoryGridBasedLibrary::GetCandidateItemGridInventorySlotIDs(Size,
                        FHorizonInventoryGridBasedGridIndex(Anchor % Size.Column, Anchor / Size.Column), Shape, Slots)) continue;
                    bool bEmpty = !Slots.IsEmpty();
                    for (int32 SlotId : Slots) bEmpty &= TargetGrid->GetItemInstanceBySlotID(SlotId) == nullptr;
                    if (bEmpty) { Request.TargetAnchorSlotID = Anchor; break; }
                }
            }
        }
        const auto Result = Item->GetInventoryManager()->SubmitInventoryOperation(Request);
        Recorder.RecordReturnedResult(DriverLabel, Result);
        return Result;
    }

    bool Execute()
    {
        TArray<UHorizonInventoryItemInstance*> ExistingGrid, ExistingSlot;
        Grid->GetItemInstances(ExistingGrid);
        Slot->GetItemInstances(ExistingSlot);
        if (!Check(ExistingGrid.IsEmpty() && ExistingSlot.IsEmpty() &&
            Grid->QueryInventoryWeight().Status == EHorizonInventoryWeightQueryStatus::Valid &&
            Grid->QueryInventoryWeight().CurrentWeightUnits == 0 && Grid->QueryInventoryWeight().MaxWeightUnits == 5000000,
            TEXT("Recorder harness requires the existing empty original 5 kg roots"))) return false;
        if (!Add(Grid.Get(), TEXT("HealingPotion01"), 1) || !Add(Grid.Get(), TEXT("Blade_BlackKnight"), 1)) return false;
        auto* Potion2 = Add(Slot.Get(), TEXT("HealingPotion01"), 2);
        auto* Potion1 = Add(Slot.Get(), TEXT("HealingPotion01"), 1);
        if (!Potion2 || !Potion1 || !Add(Slot.Get(), TEXT("Blade_BlackKnight"), 1)) return false;
        auto* Bag = Add(Slot.Get(), TEXT("CanvasBag"), 1, TEXT("DR_WeightDemo"));
        auto* Child = Bag ? FindChild(Bag) : nullptr;
        if (!Check(Child != nullptr, TEXT("Recorder harness declared original bag child is unavailable")) ||
            !Add(Child, TEXT("Cargo"), 1, TEXT("DR_WeightDemo"))) return false;
        Output = FreshOutput(TEXT("PublicOperations"));
        if (!Check(KnownItems.Num() == 7 && Recorder.Start(World.Get(), Grid.Get(), Slot.Get(), KnownItems, Output),
            TEXT("Recorder did not start after seven driver setup operations"))) return false;
        const auto Initial = Recorder.GetInitialSnapshot();
        if (!Check(CountRows(Recorder, TEXT("InventoryCommitDelegate")) == 0 &&
            Initial.bComplete && Initial.ManagerCount == 3 && Initial.ItemCount == 7 &&
            Initial.PublicState.Contains(Child->GetPathName()) &&
            Initial.PublicState.Contains(KnownItems.Last()->GetInstanceId().ToString()),
            TEXT("Recorder captured setup receipts or omitted the full filled child graph"))) return false;

        // Rebind twice while roots/child remain the same; a real operation must still yield exactly one source receipt.
        Recorder.Rebind();
        Recorder.Rebind();
        if (!Check(Recorder.GetBindingCount() == 3 && Recorder.BeginCase(TEXT("DriverAcceptedTransfer")),
            TEXT("Recorder did not remain active after setup/rebind"))) return false;
        const int32 BeforeCommits = CountRows(Recorder, TEXT("InventoryCommitDelegate"));
        const auto Accepted = Transfer(Potion1, Grid.Get(), 1, TEXT("Harness.Transfer.ReturnValue"));
        if (!Check(Accepted.IsCommitted() && Potion1->GetInventoryManager() == Grid.Get() &&
            Grid->QueryInventoryWeight().CurrentWeightUnits == 4000000 &&
            CountRows(Recorder, TEXT("InventoryCommitDelegate")) == BeforeCommits + 1 &&
            Recorder.EndCase(TEXT("DriverAcceptedTransfer"), TEXT("executed"), TEXT("Test driver; no operator input")),
            TEXT("Recorder changed transfer outcomes or duplicated/lost source receipts"))) return false;
        const auto AcceptedCase = Recorder.GetLastClosedCase();
        if (!Check(AcceptedCase.TypedResults == 2 && AcceptedCase.Before.PublicState == Initial.PublicState &&
            AcceptedCase.After.PublicState != AcceptedCase.Before.PublicState,
            TEXT("Accepted capture did not preserve immutable before/after values and raw result fanout"))) return false;

        // Actual rejected return result, with no commit callback, is separate from unchanged checkpoint evidence.
        if (!Recorder.BeginCase(TEXT("DriverOverweightRejected"))) return false;
        const auto Rejected = Transfer(Potion2, Grid.Get(), 2, TEXT("Harness.RejectedTransfer.ReturnValue"));
        if (!Check(Rejected.Status == EHorizonInventoryOperationStatus::Rejected &&
            Rejected.Error == EHorizonInventoryOperationError::WeightCapacityExceeded &&
            Rejected.ItemDeltas.IsEmpty() && Potion2->GetInventoryManager() == Slot.Get() &&
            Potion2->GetGameItemAmount() == 2 && Grid->QueryInventoryWeight().CurrentWeightUnits == 4000000 &&
            CountRows(Recorder, TEXT("InventoryCommitDelegate")) == BeforeCommits + 1 &&
            Recorder.EndCase(TEXT("DriverOverweightRejected"), TEXT("executed"), TEXT("Actual driver result recorded")),
            TEXT("Actual rejection or read-only postcheckpoint was lost or mutated"))) return false;
        const auto RejectedCase = Recorder.GetLastClosedCase();
        if (!Check(RejectedCase.TypedResults == 1 && RejectedCase.Before.bComplete && RejectedCase.After.bComplete &&
            RejectedCase.Before.PublicState == RejectedCase.After.PublicState,
            TEXT("Rejected result and unchanged public state must remain distinct observations"))) return false;

        // No operation: an operator annotation cannot turn absence of receipts into typed rejection/success/input proof.
        if (!Check(Recorder.BeginCase(TEXT("NoActionCheckpoint")) &&
            Recorder.EndCase(TEXT("NoActionCheckpoint"), TEXT("executed"), TEXT("Rejected is annotation only")),
            TEXT("No-action checkpoint failed"))) return false;
        const auto NoAction = Recorder.GetLastClosedCase();
        if (!Check(NoAction.TypedResults == 0 && NoAction.Before.PublicState == NoAction.After.PublicState &&
            Recorder.GetRows().Last().Contains(TEXT("CanonicalOutcome=NotInferred")) &&
            Recorder.GetRows().Last().Contains(TEXT("OperatorInputObservation=UnobservedInput")),
            TEXT("No receipt/unchanged state was promoted into typed outcome or input proof"))) return false;
        if (!Check(Recorder.BeginCase(TEXT("NotExecuted")) &&
            Recorder.EndCase(TEXT("NotExecuted"), TEXT("unexecuted"), TEXT("Harness case deliberately not run")) &&
            Recorder.GetRows().Last().Contains(TEXT("OperatorAttestation=unexecuted")),
            TEXT("Unexecuted attestation was not preserved distinctly"))) return false;

        if (!Recorder.BeginCase(TEXT("DriverReturn"))) return false;
        const auto Returned = Transfer(Potion1, Slot.Get(), 1, TEXT("Harness.Return.ReturnValue"));
        if (!Check(Returned.IsCommitted() && Potion1->GetInventoryManager() == Slot.Get() &&
            Grid->QueryInventoryWeight().CurrentWeightUnits == 3000000 &&
            Recorder.EndCase(TEXT("DriverReturn"), TEXT("executed"), TEXT("Test driver return")),
            TEXT("Return operation changed under passive recording"))) return false;
        if (!Check(Recorder.GetInitialSnapshot().PublicState == Initial.PublicState &&
            AcceptedCase.Before.PublicState == Initial.PublicState &&
            AcceptedCase.After.PublicState != Recorder.GetLastClosedCase().After.PublicState,
            TEXT("Later mutations changed value-owned historical snapshots"))) return false;

        // Filled-child custody moves to the other original actor. Explicit End rescans and rebinds it;
        // receipts before a newly discovered child subscription remain explicitly unobserved.
        if (!Recorder.BeginCase(TEXT("DriverFilledBagMove"))) return false;
        const auto BagMoved = Transfer(Bag, Grid.Get(), 1, TEXT("Harness.FilledMove.ReturnValue"));
        auto* MovedChild = FindChild(Bag);
        if (!Check(BagMoved.IsCommitted() && MovedChild && MovedChild->GetOwner() == Grid->GetOwner() &&
            KnownItems.Last()->GetInventoryManager() == MovedChild &&
            Grid->QueryInventoryWeight().CurrentWeightUnits == 4250000 &&
            Recorder.EndCase(TEXT("DriverFilledBagMove"), TEXT("executed"), TEXT("Test driver filled graph move")),
            TEXT("Filled graph move changed custody/mass under recording"))) return false;
        const auto FilledCase = Recorder.GetLastClosedCase();
        if (!Check(FilledCase.After.bComplete && FilledCase.After.ManagerCount == 3 && FilledCase.After.ItemCount == 7 &&
            FilledCase.After.PublicState.Contains(MovedChild->GetPathName()) && Recorder.GetBindingCount() == 3,
            TEXT("Recorder omitted or duplicated the filled graph after original-actor custody transfer"))) return false;
        if (!Recorder.BeginCase(TEXT("DriverFilledBagReturn"))) return false;
        const auto BagReturned = Transfer(Bag, Slot.Get(), 1, TEXT("Harness.FilledReturn.ReturnValue"));
        if (!Check(BagReturned.IsCommitted() && FindChild(Bag) && FindChild(Bag)->GetOwner() == Slot->GetOwner() &&
            Grid->QueryInventoryWeight().CurrentWeightUnits == 3000000 &&
            Recorder.EndCase(TEXT("DriverFilledBagReturn"), TEXT("executed"), TEXT("Test driver filled graph return")),
            TEXT("Filled graph did not return through the original public operation"))) return false;
        Recorder.Stop(TEXT("ExplicitHarnessStop"));
        const int32 StoppedRows = Recorder.GetRows().Num();
        const int32 StoppedCommits = CountRows(Recorder, TEXT("InventoryCommitDelegate"));
        Recorder.Stop(TEXT("IdempotentStop"));
        const auto Removed = Remove(KnownItems.Last().Get());
        return Check(Removed.IsCommitted() && !Recorder.IsActive() && Recorder.GetBindingCount() == 0 &&
            !Recorder.HasLifecycleBinding() && Recorder.GetRows().Num() == StoppedRows &&
            CountRows(Recorder, TEXT("InventoryCommitDelegate")) == StoppedCommits && Recorder.WasFlushSuccessful(),
            TEXT("Stop retained a live delegate or changed the driver's post-stop outcome"));
    }

    static FHorizonInventoryOperationResult Remove(UHorizonInventoryItemInstance* Item)
    {
        FHorizonInventoryOperationRequest Request;
        Request.OperationId = FGuid::NewGuid();
        Request.Operation = EHorizonInventoryOperationType::Remove;
        Request.SourceItem = Item;
        Request.Amount = Item->GetGameItemAmount();
        return Item->GetInventoryManager()->SubmitInventoryOperation(Request);
    }

    bool Cleanup()
    {
        bool bOk = true;
        for (int32 Index = KnownItems.Num() - 1; Index >= 0; --Index)
        {
            auto* Item = KnownItems[Index].Get();
            if (!IsValid(Item) || !IsValid(Item->GetInventoryManager()) ||
                !Item->GetInventoryManager()->ContainItemInstance(Item)) continue;
            bOk &= Remove(Item).IsCommitted();
        }
        TArray<UHorizonInventoryItemInstance*> GridItems, SlotItems;
        Grid->GetItemInstances(GridItems);
        Slot->GetItemInstances(SlotItems);
        return Check(bOk && GridItems.IsEmpty() && SlotItems.IsEmpty() &&
            Grid->QueryInventoryWeight().CurrentWeightUnits == 0,
            TEXT("Recorder harness could not remove only its tracked public setup items"));
    }

    FAutomationTestBase& Test;
    FRecorder Recorder;
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<UHorizonInventoryGridBasedManagerComponent> Grid;
    TWeakObjectPtr<UHorizonInventorySlotBasedManagerComponent> Slot;
    TArray<TWeakObjectPtr<UHorizonInventoryItemInstance>> KnownItems;
    FString Output;
    double Deadline = 0.0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHrr0026OperatorRecorderPublicOperations,
    "_Validation.HorizonRPGDemo.GridWeightUI.OperatorRecorder.PublicOperations",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)

bool FHrr0026OperatorRecorderPublicOperations::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(HrrOperatorRecorderHarness13::FPublicRun(*this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHrr0026OperatorRecorderLifecycle,
    "_Validation.HorizonRPGDemo.GridWeightUI.OperatorRecorder.Lifecycle",
    EAutomationTestFlags::ProductFilter | EAutomationTestFlags_ApplicationContextMask)

bool FHrr0026OperatorRecorderLifecycle::RunTest(const FString&)
{
    using namespace HrrOperatorRecorderHarness13;
    UWorld::InitializationValues Values;
    Values.RequiresHitProxies(false).ShouldSimulatePhysics(false).EnableTraceCollision(false)
        .CreateNavigation(false).CreateAISystem(false).AllowAudioPlayback(false).CreatePhysicsScene(false);
    TStrongObjectPtr<UWorld> World(UWorld::CreateWorld(EWorldType::Game, false,
        MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass(), TEXT("HrrRecorderLifecycleWorld")),
        GetTransientPackage(), false, ERHIFeatureLevel::Num, &Values));
    if (!TestTrue(TEXT("Actual isolated recorder harness UWorld was created"), World.IsValid())) return false;
    AActor* Owner = World->SpawnActor<AActor>();
    if (!Owner) { World->DestroyWorld(false); AddError(TEXT("Lifecycle harness actor unavailable")); return false; }
    auto* Grid = NewObject<UHorizonInventoryGridBasedManagerComponent>(Owner);
    auto* Slot = NewObject<UHorizonInventorySlotBasedManagerComponent>(Owner);
    Owner->AddInstanceComponent(Grid);
    Owner->AddInstanceComponent(Slot);
    Grid->RegisterComponent();
    Slot->RegisterComponent();
    Grid->InitInventoryGrid(FHorizonInventoryGridBasedGridSize(4, 4), false);
    Slot->InitInventorySlot(4, false);
    FRecorder Recorder;
    const FString Output = FreshOutput(TEXT("Lifecycle"));
    bool bPassed = TestTrue(TEXT("Recorder binds only weak native harness roots"),
        Recorder.Start(World.Get(), Grid, Slot, {}, Output));
    bPassed &= TestTrue(TEXT("Begin open case before real world teardown"), Recorder.BeginCase(TEXT("WorldTeardown")));
    // Actual engine destruction dispatches FWorldDelegates::OnWorldCleanup; no manual global broadcast.
    World->DestroyWorld(false);
    bPassed &= TestFalse(TEXT("Actual UWorld cleanup stopped the recorder"), Recorder.IsActive());
    bPassed &= TestEqual(TEXT("Actual cleanup unsubscribed managers"), Recorder.GetBindingCount(), 0);
    bPassed &= TestFalse(TEXT("Actual cleanup unsubscribed world lifecycle"), Recorder.HasLifecycleBinding());
    bPassed &= TestEqual(TEXT("Actual cleanup wrote one session stop"), CountRows(Recorder, TEXT("SessionStop")), 1);
    bPassed &= TestEqual(TEXT("Open case is interrupted, never passed"), CountRows(Recorder, TEXT("InterruptedCase")), 1);
    bPassed &= TestTrue(TEXT("Stop reason comes from actual WorldCleanup"), Recorder.GetRows().Last().Contains(TEXT("WorldCleanup")));
    bPassed &= TestTrue(TEXT("Actual cleanup flushed evidence"), Recorder.WasFlushSuccessful());
    const int32 RowCount = Recorder.GetRows().Num();
    Recorder.Stop(TEXT("RepeatedStopAfterWorldCleanup"));
    bPassed &= TestEqual(TEXT("Repeated stop is idempotent"), Recorder.GetRows().Num(), RowCount);
    World.Reset();
    AddInfo(TEXT("RECORDER_LIFECYCLE|RecorderHarness=1|ActualDestroyWorld=1|GUIAcceptance=0|InputInjected=0|Output=") + Output);
    return bPassed;
}

#endif // WITH_DEV_AUTOMATION_TESTS
