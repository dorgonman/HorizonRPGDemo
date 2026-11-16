# HRR-TSK-0026 AC5 operator runbook (UE 5.9, real OS input)

This runbook records how to drive the Grid inventory weight UI with **real Windows input**
(`SendInput` mouse/keyboard) against a rendered `UnrealEditor.exe -game` session, and what is
currently proven versus still blocked. It complements `docs/grid-inventory-weight-ui.md`
(authoritative case table, recorder contract) — that document stays authoritative for *what*
to record; this one records *how* the operator session has to be driven on this machine.

## 1. Environment prerequisites

| Item | Requirement | Notes |
|---|---|---|
| Engine | `H:\EpicGames\Installed\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe` | 5.9.0, CL 60351404 |
| Zen (DDC) | persistent `zenserver.exe --port=8558 --http asio` | UE must be launched with `-NoZenAutoLaunch`; otherwise `Unable to use cache graph 'Installed'` is fatal on startup |
| Session | an **interactive console session** (`query session` → `console … Active`) | the agent shell must run inside the same session as the game window |
| Capture mode | `DefaultViewportMouseCaptureMode=CaptureDuringMouseDown` (`Config/DefaultInput.ini`) | committed as `f384f8c`; see §6 |
| Launch | `UnrealEditor.exe <uproject> /Game/_HorizonRPGDemoMinimal/Map/MainMenu -game -windowed -d3d11 -ResX=1280 -ResY=720 -NoLiveCoding -nop4 -NoSplash -NoZenAutoLaunch -ddc=NoShared -HrrGridUIManualFixture -HrrGridUIOperatorRecorder -HrrGridUIManualRun=<label> -userdir=<run>/user -forcelogflush -abslog=<run>/engine.log` | never add `ExecCmds`, `TestExit`, `unattended`, `NullRHI` for an AC5 run |

Helper scripts (session-local, not part of the product repo):
`D:\_work\_cleanup-20261112\run59-launch.ps1`, `run59-fullflow.ps1`, `console-state.ps1`,
`input-helper.ps1`, `msg-input-helper.ps1`, `game-helper.ps1`, `matrix-coords.json`.

## 2. The engine console is a short-lived overlay

* `~` opens the console only while **no UMG widget owns the keyboard focus**. With a menu
  open the key is swallowed by the focused widget and the console never opens.
* After the console key the console stays usable for roughly **one second** of keyboard
  activity. The command must be typed **immediately** (≈7 ms/character with
  `Type-AsciiFast`); a 30 ms/character typing loop loses the last characters and the
  command never executes.
* The console swallows the console key while it is open, so it cannot be closed by pressing
  `~` again. Blur/refocus of the game window closes it; a menu that is open survives that
  blur, but any later `Enter` may then be eaten by the console instead of the game.
* `Hrr.GridUI.Record begin|end|rebind|stop` must be issued with **no menu open**.
* `getall <Class>` prints actor headers to the engine log and is the cheapest functional
  probe that a console command really executed.

## 3. What the real input reaches (proven 2026-11-13/14, UE 5.9, 1280x720)

| Surface | Input | Result |
|---|---|---|
| MainMenu `New Game` | left click | loads `/Game/_HorizonRPGDemo/_Gameplay/.../RPGDemo_Main` |
| GameMenuHUD gear / next page / close | left click | opens the Grid backpack page, closes the menu |
| Grid backpack page | rendered | footer shows `Weight: 3 / 5 kg | Remaining: 2 kg` (fixture state) |
| World `Interact` prompt above the Warehouse | **left click on the prompt** | opens `WBP_InventoryMenu_Warehouse_SlotBasedToGridBased` (both surfaces rendered, warehouse tiles + backpack grid) |
| World `Interact` prompt | `Enter` / `E` | **does not** open the menu in this build/session — use the prompt click |
| Warehouse entry → Grid cell (right drag) | right press, move, release | drag ghost appears, target cell highlights, **the drop never commits** (see §5) |
| Grid item (middle click / Shift+middle click) | middle press | opens the rotation path (`UHorizonInventoryGridBasedPanelSlotWidget::NativeOnMouseButtonDown`) |

## 4. Measured geometry (1280x720 client coordinates)

Measured from the rendered Warehouse menu and confirmed against the input harness HIT rows
(`WBP_InventoryPanel_SlotBased_Slot_C_64` → client `(35,160)`):

* Warehouse TileView entries (widget centres, pitch 69 px, row 0):
  slot0 HealingPotion01 x2 `(35,160)`, slot1 HealingPotion01 x1 `(104,160)`,
  slot2 Blade_BlackKnight `(173,160)`, slot3 CanvasBag `(242,160)`.
* Backpack Grid 8x8: cell interiors are 51x42 px.
  **Column centres** `x = 759, 826, 893, 960, 1026, 1093, 1160, 1227` (pitch 66.9),
  **row centres** `y = 152, 208, 262, 316, 371, 425, 480, 534` (pitch 54.5).
  Earlier operator coordinates used the cell **left edges** (726/793/860/927/…) — that
  address lands in the gap between cells and is not a valid drop target.
* Seeded Grid content: slot0 GridPotion01, slots 1/2/9/10/17/18 GridBlade1 (cols 1-2, rows 0-2);
  Grid capacity 5 kg, baseline 3 kg.

## 5. The OS-level drop: it commits from a Grid slot and fails from a Warehouse tile

### 5.1 What works (real OS input, rendered)

A right-button drag whose **source is a Grid slot widget** commits normally:

* Session `accept59-griddrag` (1280x720, manual fixture, `Inventory(GridBased)` page):
  the seeded `GridPotion01` was dragged with the real right button from Grid slot 0
  (col 0 row 0) to the empty cell at client `(1087,399)`; the rendered shot
  `shots/gridcell-drag-dropped.png` shows the potion in the new cell while the blade stayed
  in place, and the footer still reads `Weight: 3 / 5 kg | Remaining: 2 kg` because the item
  moved inside the same inventory. The case is recorder-bracketed (`grid-cell-drag`).

### 5.2 What fails

A right-button drag whose **source is a Warehouse TileView entry** starts but never commits:

* the drag ghost follows the pointer and the target Grid cell highlights, so the drag
  payload and the hover accept path are live;
* the release changes nothing - no item moves, the warehouse and grid contents are
  unchanged, and the engine log contains **no** inventory-operation or rejection feedback;
* re-asserting the absolute pointer position on the target immediately before the release
  changes nothing, and a left-button drag behaves the same;
* on the `Inventory(GridBased)` page a drag that starts on the **equipment list** does not
  even start (the tile only highlights, no ghost appears, and the pointer does not track
  the move).

The operator helper had a real defect of its own: it released the button with
`MOUSEEVENTF_RIGHTDOWN` (`0x0008`) instead of `MOUSEEVENTF_RIGHTUP` (`0x0010`), so those
runs never delivered a release at all. Fixed in `D:\_work\_cleanup-20261112\input-helper.ps1`
(`Drag-Right`); every result quoted here was reproduced again with a correct release event.

### 5.3 Diagnosis (bounded, and it names the product fix)

`UHorizonInventoryGridBasedPanelSlotWidget::NativeOnMouseButtonDown` returns the
`UWidgetBlueprintLibrary::DetectDragIfPressed` reply (Handled + DetectDrag), so the press is
consumed by the UMG widget, the viewport never takes the mouse capture for that gesture and
the release is delivered at the hovered cell - which is exactly the working case in 5.1.

The Warehouse entry is a Blueprint list-view item
(`WBP_InventoryPanel_SlotBased_Slot_C_64`) whose mouse-down is **not** consumed, so with
`CaptureDuringMouseDown` the viewport owns the mouse capture for the gesture, restores the
cursor position on release and delivers the release at the restored (source) position. The
UMG drop handler is then invoked with the source widget instead of the hovered Grid slot,
`UHorizonInventoryGridBasedPanelSlotWidget::NativeOnDrop` never runs and no operation is
submitted - which matches the empty engine log.

Cross-check: the Slate-level drop used by the automation harness *does* reach the operation
(the warehouse rejection case renders the typed feedback `Rejected: Weight Capacity
Exceeded` and leaves the projection unchanged), so the drop handler, the payload and the
weight policy are healthy.

The product fix is therefore bounded: the Warehouse entry widget has to consume the
mouse-down (return the drag-detect reply), or the viewport has to release its mouse capture
while a UMG drag is active. No capture-mode setting can replace it - see section 6, where
every alternative capture mode breaks the UMG clicks altogether.

### 5.4 The implemented fix (Demo C++, HRR-TSK-0026)

`UHorizonListViewItemWidget::NativeOnMouseButtonDown` now consumes the right mouse button
with the same drag-detect reply the Grid slot widget already uses:

```cpp
FReply UHorizonListViewItemWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    FReply Result = Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
    if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton && !Result.IsEventHandled())
    {
        Result = UWidgetBlueprintLibrary::DetectDragIfPressed(InMouseEvent, this, EKeys::RightMouseButton).NativeReply;
    }
    return Result;
}
```

`Super::NativeOnMouseButtonDown` is `UUserWidget::NativeOnMouseButtonDown`, which returns the
Blueprint event's reply, so a Blueprint that already prepares the press (with its own drag
payload) keeps it untouched - the replacement only happens when the Blueprint leaves the press
unhandled, which is exactly the case that let the viewport take the mouse capture. The UE
5.9 editor target rebuilds clean with this change (119/119 actions, 158 s, Result: Succeeded).

Verification status: the code path is built and loaded by the rendered session, but the
end-to-end proof still needs one Warehouse-menu session in which the right-button drag from a
Warehouse tile commits. Opening that menu from the operator side is itself the remaining
procedural obstacle: the level chest and the summoned Warehouse expose a world "Pick"
interaction hint (the Enter key picks the crate up) while the original "Interact" hint that
opened the Warehouse in the earlier session is not reproducible from the current spawn
position - see section 8.

## 6. Capture-mode A/B/C result (measured, same session, UE 5.9)

| `DefaultViewportMouseCaptureMode` | MainMenu `New Game` click | UMG clicks in menus |
|---|---|---|
| `CapturePermanently_IncludingInitialMouseDown` (UE default, pre-`f384f8c`) | ignored | none reachable |
| `CaptureDuringMouseDown` (**current, committed**) | works | work (menu, gear, prompt) |
| `NoCapture` | ignored | — |
| `CapturePermanently_ExcludingInitialMouseDown` | ignored | — |

`CaptureDuringMouseDown` is therefore the only configuration in which the UMG surfaces are
reachable at all; it stays committed. Fixing the drop needs a different change (release the
viewport capture while a drag is active, or consume the initial press inside the UMG widget)
and must not be solved by reverting the capture mode.

## 7. Evidence produced so far (rendered, real input)

Session `D:\_work\_cleanup-20261112\runs59\accept59-wh720c` (1280x720, UE 5.9):

| Artefact | Content |
|---|---|
| `shots/03-grid-3kg.png` | GameMenuHUD Grid backpack page, footer `Weight: 3 / 5 kg | Remaining: 2 kg` |
| `shots/04-warehouse-sources.png` | Warehouse menu, both surfaces rendered (4 warehouse tiles, backpack grid) |
| `shots/05-scalar-5kg.png` | Warehouse menu after the attempted 2 kg drag — unchanged, documenting §5 |
| `user/Saved/Validation/HRR0026/Manual/accept59-wh720c/operator-session.txt` | recorder rows `BeginCase`/`BeforeCheckpoint`/`EndCase`/`AfterExplicitCheckpoint` for `open-grid`, `warehouse-open`, `scalar2-in` (plus `SessionBegin`, `InitialCheckpoint`) |
| `.../setup-result.txt` | `MANUAL_SETUP_RESULT|FixtureReady=1|Submitted=7|VerifiedSetupReceipts=7|KnownItems=7`, measured viewport 1280x720, UMG scale 0.666667 |

Session `D:\_work\_cleanup-20261112\runs59\accept59-interact720` (1280x720, recorder
brackets around every case):

| Case | Artefact | Content |
|---|---|---|
| `grid-page-720` | `shots/10-grid-page-3kg.png` | `Inventory(GridBased)` debug surface with the rendered footer `Weight: 3 / 5 kg | Remaining: 2 kg` (AC5 labels) |
| `warehouse-open-720` | `shots/11-interact-prompt.png`, `shots/12-warehouse-menu.png` | world `Interact` prompt and the open Warehouse surface |
| `rotation-720` | `shots/13-rotation-middle.png` | GridBased page, middle-click path exercised on the seeded blade |
| `equipbest-720` | `shots/14-equipbestitem-feedback.png` | GridBased page, `EquipBestItem` control exercised |

Session `D:\_work\_cleanup-20261112\runs59\accept59-droptest3` (1280x720) documents the
drop defect with the corrected release event: `shots/11-dragging.png` (drag ghost on the
Grid cell), `shots/12-dropped.png` (release, contents unchanged).

Session `D:\_work\_cleanup-20261112\runs59\accept59-1080pb` — the **second viewport/DPI
configuration**:

| Fact | Value |
|---|---|
| Measured viewport | `1920x1080` (`MANUAL_SETUP_DISPLAY|MeasuredViewport=1920x1080`) |
| Viewport UMG scale | `1.000000` |
| Window DPI | `1.000000` |
| Recorder cases | `grid-page-1080`, `warehouse-1080` (BeginCase/BeforeCheckpoint + EndCase/AfterExplicitCheckpoint persisted) |
| `shots/11-grid-page-1080-gridbased.png` | full `Inventory(GridBased)` surface, footer `Weight: 3 / 5 kg | Remaining: 2 kg` rendered at 1920x1080 with real mouse input |

Operator notes for this viewport: the launcher parks the 1936x1119 frame at `(-8,-31)` so the
whole 1920x1080 client area stays on screen; moving the frame (for example onto the second
3840x2160 display) clips the bottom of the UI and hides the weight footer. The Warehouse
case of this session did **not** reach the Warehouse menu (the Interact-prompt click missed
because the GameMenuHUD page was still open), so the second configuration currently covers
the rendered Grid surface and its weight labels only.

The consolidated evidence pack (screenshots, recorder sessions, setup results and an index
with the SHA256 of every file) is stored under
`C:\Users\dorgon.chang\.agents\skills\kano\_kano\backlog\products\horizon-rpg\artifacts\HRR-TSK-0026\ac5-operator-evidence\2026-11-14-ue59-1280x720`.

Cases still open for AC5: the weight-changing drag cases (exact 5 kg fit, 4 kg stack,
overweight rejection, return transfers, filled-container transfer, spatial rejection,
rotation, reopen/rebind) at both viewports, because the OS-level drop does not commit
(§5).

## 8. Documented deviation

The Warehouse used for the operator matrix is fabricated next to the operator with the
cheat `summon BP_Inventory_Warehouse_C` and opened by clicking the world `Interact` prompt.
The original checklist expects walking roughly 2000 units to the level chest; that walk is
not reproducible in this build because the mouse-look rotation is not bound, so the
operator cannot steer towards the chest. The deviation only changes *how the surface is
reached*; every case is still executed on the existing Warehouse → Grid surface.
