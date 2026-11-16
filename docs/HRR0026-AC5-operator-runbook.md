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

## 5. Open defect: the OS-level drop does not commit

Reproduction (rendered 1280x720 session, manual fixture, Warehouse menu open):

1. right-press on the warehouse potion tile (client `104,160`),
2. move to the Grid cell centre (e.g. `960,153`) — the drag ghost follows and the target
   cell highlights, so the drag **and** the hover payload are live,
3. right-release.

Observed: the ghost disappears, **no item moves**, the warehouse and grid contents are
unchanged, and the engine log contains **no** inventory-operation or rejection feedback
after the release. The same target highlighted correctly, so the hover/accept path works.

Cross-checks:

* The Slate-level drop used by the automation harness *does* reach the operation: the
  warehouse rejection case renders the typed feedback `Rejected: Weight Capacity Exceeded`
  and leaves the projection unchanged.
* Therefore the failure is specific to the **real OS release event**, not to the drop
  handler, the payload, the weight policy or the target geometry.

Most likely mechanism (needs an engine-side confirmation): with
`EMouseCaptureMode::CaptureDuringMouseDown` the viewport owns the mouse capture for the
duration of the press and restores the cursor position on release, so the release is
delivered at the restored (source) position and the UMG drop handler is invoked with the
source widget instead of the hovered Grid slot. The capture mode cannot simply be changed
to work around this — see §6.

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

Cases still open for AC5: the weight-changing drag cases (exact 5 kg fit, 4 kg stack,
overweight rejection, return transfers, filled-container transfer, spatial rejection,
rotation, reopen/rebind) and the 1920x1080 run, because the OS-level drop does not commit
(§5).

## 8. Documented deviation

The Warehouse used for the operator matrix is fabricated next to the operator with the
cheat `summon BP_Inventory_Warehouse_C` and opened by clicking the world `Interact` prompt.
The original checklist expects walking roughly 2000 units to the level chest; that walk is
not reproducible in this build because the mouse-look rotation is not bound, so the
operator cannot steer towards the chest. The deviation only changes *how the surface is
reached*; every case is still executed on the existing Warehouse → Grid surface.
