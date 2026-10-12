# Existing Grid inventory weight UI

This integration uses the existing `WBP_InventoryMenu_GridBased_Backpack`,
`WBP_InventoryView_GridBased`, and `WBP_InventoryPanel_GridBased`. It does not
replace them with the separate Canvas weight showcase.

## Normal entry

Build the current Demo Editor with its pinned HorizonRPG plugin and the existing
UE 5.8 toolchain. Open the project, start the configured `MainMenu`, choose
**New Game**, open the existing game menu, and use its inventory page controls
to select the Grid backpack. The normal destination map is `RPGDemo_Main`.

In a Grid panel configured for right-button dragging, drag with the right mouse
button and middle-click an occupied cell to rotate clockwise. Shift+middle-click
rotates counterclockwise. A panel configured for middle-button dragging keeps
that drag control. Rotation currently requires authority; this binding does not
add a network client rotation request.

For a rendered standalone Editor-game session, use an existing built project:

```powershell
& "$UnrealEngineRoot/Engine/Binaries/Win64/UnrealEditor.exe" `
    "$DemoRoot/HorizonRPGDemo.uproject" -game -windowed -d3d11 `
    -ResX=1280 -ResY=720 -NoLiveCoding
```

`UnrealEngineRoot` is the installation root; `DemoRoot` is the project root.
Both are absolute local paths, not download/install
instructions. The existing Base build entrypoints remain responsible for build
and packaging; this document does not add a second build system.

## Weight and feedback

The panel's optional `TextBlock_WeightSummary` reads the bound manager's public
weight query. Current, maximum, and remaining mass are displayed in kilograms;
the underlying gameplay units are integral milligrams. Unlimited, disabled, and
invalid queries are distinct states, not a valid zero measurement.

`TextBlock_OperationFeedback` displays the typed admission/operation result.
An authority-queued client request is not a commit receipt. The preserved legacy
RPC route has no terminal receipt transport: the label remains queued rather
than claiming that the server committed or correlating a fabricated OperationId.

The bounded existing-flow example uses a finite 5 kg PlayerState Grid budget
and these three authored leaf rows:

| Existing row | Unit mass |
| --- | ---: |
| `DR_GameItem:HealingPotion01` | 1 kg |
| `DR_GameItem:Arrow_Wooden_Fire` | 0.25 kg |
| `DR_GameItem:Blade_BlackKnight` | 2 kg |

Equipment counting and container shell/content policy are unchanged. Other rows
are not silently given zero mass. Bringing an unweighted definition into the
enabled Grid can produce `MissingDefinitionWeight`; author that definition
explicitly before using it in a weighted workflow. CatCoin and unrelated rows
are outside this change.

## Guarded asset authoring

The editor commandlet is read-only by default:

```text
-run=HorizonRPGDemoEditor.HorizonGridWeightUIAssetsCommandlet
```

Use Unreal's supported `Module.Class` qualification. `/Script/Module.Class` is
an object path, not this commandlet entrypoint. Footer authoring requires
`-Apply -ExpectedFileBlake3=<current audited panel fingerprint>`. It wraps the
existing outer overlay without replacing the original grid, item overlay, or
their slots. An unexpected layout or changed file is rejected before mutation.
New widgets receive authoring GUIDs before structural compilation. Use
`-RequireAuthored` in a fresh process to require the saved footer, unique GUIDs,
successful compilation, and native footer bindings. Repeating `-Apply` on an
already authored panel performs an audit without writing another footer.

`-ApplyDefaults` is a separate mode for the five fixed budget/definition assets.
It requires their current BLAKE3 fingerprints through
`-ExpectedPlayerStateBlake3`, `-ExpectedPotionTableBlake3`,
`-ExpectedBowTableBlake3`, `-ExpectedMeleeTableBlake3`, and
`-ExpectedCompositeTableBlake3`. It preserves the full Demo row schema and
unrelated fields. The optional CatCoin usage tag remains empty.

`-AuditInteraction`, `-AuditInteractionParents`, `-AuditEquipmentCollision`, and
`-AuditEquipmentInput` are exclusive read-only modes for fixed existing assets.
Their graph exports and CDO/component defaults support route investigation;
they do not prove runtime input or combat behavior.

Keep recoverable copies of the fixed writable assets before authoring. File
fingerprint checks are stale-edit guards, not an atomic filesystem transaction.

## Acceptance boundary

HRR-TSK-0026 remains incomplete until the exact saved assets, genuine normal
input at two measured viewport/DPI configurations, incoming transfer rejection
and acceptance, quantity/rotation behavior, and scoped cook/package smoke are
validated and reviewed. NullRHI tests, direct handler calls, successful startup,
and the Canvas showcase do not replace these gates. Parent features are not
automatically closed by this integration.

## Saved Warehouse and Stage A public operations

The saved `BP_Demo_GameState` Warehouse Slot manager now configures the native Grid item-instance class. Previously its empty factory setting created a base item that the Grid rejected as incompatible. Guarded authoring changed only `ItemInstanceClass`; audit, dry run, one-write apply, fresh saved audit, and zero-write repeat apply passed while preserving the protected reflected/graph snapshot.

The original saved factory now creates a 2 kg Grid-compatible potion through public Add. A standalone test moved the same item Warehouse→Grid and Grid→Warehouse with one committed operation each, then restored the initial public projection. A separate nine-case public-operation matrix passed: exact 5 kg fit, overweight and spatial rejection, quantity 1/3 admission difference against a 4 kg baseline, filled-container acceptance and overweight rejection, and right/left public Blade rotation with stable weight. Each case restored its original projection and container graph. This evidence is headless public gameplay behavior, not real mouse input or rendered feedback. The rotation API exposes dirty callbacks without a canonical typed Rotate receipt.

The separate manual Warehouse checklist in the task artifacts prepares seven public setup seeds in a fresh normal-entry world. Its setup is not an acceptance operation; full GUI outcomes, including the filled child subtree, must be observed after real input. Task 0026 still requires the full real-input matrix at two measured viewport/DPI settings, current packaged input smoke, scoped review, and exact final Demo publication/pin readback.

## Passive recording after manual setup

Use the existing `manual-warehouse-current-handoff09.md` normal MainMenu → New Game → RPGDemo_Main flow,
seven public seeds and full human operation sequence at both measured display settings. This recorder adds
evidence to that flow; it does not enter the map, send input or run the acceptance operations. Retain the actual
`MeasuredViewport`, `ViewportUMGScale` and `WindowDPI` records and real screenshots. Requested resolutions alone
do not prove distinct viewport/DPI settings. Setup and recorder success do not establish GUI acceptance.

Use Root's current recorder-enabled binary/source manifest. Package07 is historical after the recorder source
change; its executable/pak hashes cannot identify a new ObserverPackage. Root must bind that package's actual
hashes before packaged operator execution. No new package success or normal-input pass is claimed here.

Add `-HrrGridUIOperatorRecorder` to the existing fresh manual launch alongside `-HrrGridUIManualFixture` and its
fresh `-HrrGridUIManualRun=<label>`. Keep the handoff's original entry, supported userdir and rendered launch;
do not add ExecCmds, TestExit, unattended, NullRHI or automated quit. Run the existing console setup command:

```text
Automation RunTests _Manual.HorizonRPGDemo.GridWeightUI.ManualWarehouseFixture
```

Require its actual passing result and persisted `setup-result.txt` with all seven verified seeds. Only after
successful persistence and setup-observer detachment does `StartAfterSetup` retain the passive recorder. There
is no console start command. Require the separate `operator-session.txt` in that same fresh
`Saved/Validation/HRR0026/Manual/<label>/` folder, including `SessionBegin` and `InitialCheckpoint` with
`Complete=1`. Setup receipts are not operator-phase receipts. If setup or recorder admission, completeness or
persistence fails, retain evidence and stop that run; do not substitute a headless driver or reuse its label.

For each individual action, open the original console, begin a unique case, close the console, perform the real
control, capture the rendered outcome, release held buttons, then reopen the console for the read-only end:

```text
Hrr.GridUI.Record begin scalar2-in
```

Require the command's `accepted=1` and persisted `BeginCase`/`BeforeCheckpoint` with `Complete=1` before acting.
RIGHT-drag the recorded WarehousePotion2 across the real drag threshold to its fitting empty Grid anchor.
Record the actual 5 kg footer, amount2 and custody, then:

```text
Hrr.GridUI.Record end scalar2-in executed observed_5kg_screenshot04
```

`executed` is only the operator's report that input was attempted. Use `unexecuted` when it was not performed:

```text
Hrr.GridUI.Record end scalar2-in unexecuted target_not_ready
```

Never issue both ends. IDs are unique within a session, 1–64 alphanumeric/hyphen/underscore characters; only one
case can be open. Keep annotations concise, at most 512 characters. An annotation cannot supply a status,
OperationId or fabricated receipt. Use a new case ID for any separately recorded preparation or later attempt.
Require `accepted=1`, the persisted matching `EndCase` and its complete `AfterExplicitCheckpoint`. Begin/end
acceptance requires complete checkpoints and successful current plus cumulative persistence. A failed or
incomplete checkpoint may persist truthful rows with `accepted=0`; retain them and stop that run.

Bracket every operation in the existing handoff, with a separate begin/end for each direction:

| Case ID | Actual control and existing checkpoint |
| --- | --- |
| `scalar2-in`, `scalar2-out` | RIGHT-drag Potion2 into an empty Grid anchor, then back to its empty Slot: 3→5→3 kg. |
| `p1-in`, `scalar-reject`, `p1-out` | RIGHT-drag Potion1 in, attempt Potion2 at 4 kg, then return Potion1. |
| `blade-spatial-reject` | RIGHT-drag WarehouseBlade1 to the empty edge where geometry fails while mass fits. |
| `filled-in`, `filled-out` | RIGHT-drag the same filled CanvasBag into the Grid and back: 3→4.25→3 kg. |
| `p1-filled-in`, `filled-reject`, `p1-filled-out` | RIGHT-drag Potion1 in, attempt the bag, then return Potion1. |
| `rotate-right` | Middle-click an occupied GridBlade1 cell, with Right released and no active drag: clockwise. |
| `rotate-left` | Shift+Middle-click the same occupied item: counterclockwise, restoring its original shape. |
| `drag-cancel` | Start a real right drag, press Escape while active, release Right; capture cancellation. |
| `reopen` | Close/reopen through existing controls; capture retained footer, identities, quantities and placements. |

For each table entry, use `Hrr.GridUI.Record begin <case-id>`, the actual described control, and
`Hrr.GridUI.Record end <case-id> executed [annotation]`; use `unexecuted` instead when no input was attempted.
Keep the original empty-target, identity, mass, source-quantity, filled-child and screenshot requirements.
Record any needed normal UI/equipment or drag preparation separately. A plain right-click can drop an item;
an occupied target can merge stacks. Neither substitutes for the specified empty-anchor drag.

`operator-session.txt` contains escaped `OPERATOR` rows with `Sequence`, `Utc`, `Seconds`, `Frame`, `Case`,
`Kind`, `Source` and `Payload`, in arrival order. Interpret their evidence precisely:

| Observation | What it establishes |
| --- | --- |
| `InventoryCommitDelegate`, `EquipmentCommitDelegate` | Actual raw typed receipt and OperationId. |
| `ReturnedInventoryResult` | Actual public result from its observing call site, including the focused harness. |
| `LegacyUseEvent` | The actual legacy domain notification and reported success; it has no OperationId. |
| `ContainerDirty`, `NetworkProjection` | Notifications only; neither is a canonical operation result. |
| `BeforeCheckpoint`, `AfterExplicitCheckpoint` | Read-only public state at that time. |
| `EndCase` | Attestation/counts and public-state comparison; never a canonical outcome. |

Typed rows preserve their raw status/error fields, duplicate IDs and domain fanout in arrival order. Checkpoints
include roots/children, item identities/amounts/custody/shapes, policies and weight queries. End fields
`PublicStateComparable`, `PublicStateUnchanged` and `StateObservation` describe that comparison only.

`StateObservation` is `Incomplete`, `UnchangedAtExplicitCheckpoint` or `ObservedStateChange`. Counts of zero and
unchanged endpoints do not prove rejection, a no-op, rollback or that input was not executed. Preserve an actual
returned typed rejection if an actual observing call site supplies it. The passive GUI observer does not
intercept returned rejection results: absent such evidence, retain rendered feedback as text/screenshots and
mark the typed outcome unobserved. Harness-returned results must not be relabeled as GUI receipts. Timestamp
proximity and the case window do not prove input causality. Rows retain
`OperatorInputObservation=UnobservedInput`, `CanonicalOutcome=NotInferred` and `GUIAcceptance=0`, even when the
operator reports `executed`. An `unexecuted` attestation is distinct from that recorder observation limit.
Rotation has `TypedRotateReceiptAvailable=0`: compare the actual shape/anchor/quantity/weight and observed dirty
notifications; never invent a Rotate receipt. Captured UI text has `PaintVerified=0` and
`TypedFeedbackAvailable=0`; genuine rendering and input still require the operator's separate evidence.

The recorder holds weak references to original roots, seven known items and observed children. Begin/end
refresh subscriptions. After normal close/reopen or child-scope changes, refresh recorder coverage explicitly:

```text
Hrr.GridUI.Record rebind
```

This refreshes observers, not product widget bindings or gameplay state. Newly discovered child coverage logs
`CoveragePriorToCheckpoint=NotObserved`; no historical child receipts are synthesized. Retain missing/expired
scope diagnostics rather than declaring custody preservation from shell mass alone. Callbacks capture raw
receipts/notifications only; full state snapshots occur at explicit checkpoints, not during an operation.
Require `accepted=1` and a persisted `RebindCheckpoint` with `Complete=1`; otherwise retain evidence and stop.

After the final normal UI close, with no held button or lingering drag, flush and detach the recorder:

```text
Hrr.GridUI.Record stop
```

Explicit stop requires `accepted=1`, a persisted `StopCheckpoint` with `Complete=1` and `SessionStop`. It always
detaches, even if completeness or flushing fails; it does not quit the world or perform gameplay cleanup.
Actual world cleanup also detaches and flushes, but never queries dying objects. It records
`StopCheckpointUnavailable|Reason=WorldCleanup|RetainedPriorCaptures=1|DyingObjectsQueried=0` and `SessionStop`
instead of a new state snapshot. An unfinished case records `InterruptedCase`, not a completed outcome.
Retain write errors, missing final records or `CaptureBoundExceeded` as incomplete evidence. Close normally and
preserve the setup file, recorder file, engine log, measured display records, screenshots and operator notes
for each fresh run.

The focused automated checks are `_Validation.HorizonRPGDemo.GridWeightUI.OperatorRecorder.PublicOperations`
and `_Validation.HorizonRPGDemo.GridWeightUI.OperatorRecorder.Lifecycle`. They exercise public-operation recording
and recorder teardown under a `RecorderHarness` boundary with `GUIAcceptance=0`; they do not run the human
handoff, establish normal GUI input, or replace `_Input` acceptance. Their actual build/runtime results and the
future ObserverPackage manifest remain Root-owned evidence.
