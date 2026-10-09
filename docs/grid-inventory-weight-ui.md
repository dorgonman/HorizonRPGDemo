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