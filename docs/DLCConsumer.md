# Bounded DLC01 consumer

Use the existing Demo, `DR_GameItem`, GameFeatures lifecycle, inventory/equipment
managers and snapshot caller. This adds project session controls and development
observations; it does not change Core authority, save formats or the inventory UI.

## Content and authoring

The original definition is `DR_GameItem:DLC01_Weapon01`, from
`/HorizonRPGDemoDLC01/DT_Item_DLC01.DT_Item_DLC01`. Its optional actor is
`/HorizonRPGDemoDLC01/BP_WeaponItem_Melee_DLC01_Weapon01.BP_WeaponItem_Melee_DLC01_Weapon01_C`.
Keep the registration-only Meta Source rules and canonical RegistryId lookup.
Availability requires current verified leaf provenance; a cache miss alone does
not prove that content is uninstalled. Unintended duplicate IDs remain errors.

The original DLC equipment UI uses the PlayerState **Slot** manager and equipment
manager. The existing DLC row has no weight fragment and retains its original
1x1 default footprint. Public Add correctly refuses it in the Grid's enabled
weight policy. Use its original Slot flow; do not disable the Grid policy, invent
zero mass, or replace the definition. The network control uses a separate Base
`HealingPotion01` stack in Grid and the original DLC weapon in Slot.

Changing an existing row's required type/path closure can make a saved content
manifest stale even when the new type is in Base. Preserve published row identity
and closure for compatible restore. A different authored contract needs an
explicit content/ID decision; this wave introduces no migration mechanism.

For package-absence validation, omit the complete original DLC plugin closure in
an isolated staged product: descriptor, configuration, GameFeatureData, table and
weapon package members. Keep shared source/installed content intact. Verify pak
membership **and** runtime resolution. Mounted, registered, loaded, active and
source-available are separate states; none establishes storefront entitlement.

## Local controls

Launch the packaged game normally through MainMenu and its original RPG Demo
button. The following console commands call the same bounded C++ helper exposed
to Blueprint for readiness, activation and Connect:

| Command | Result |
| --- | --- |
| `Hrr.Dlc.Status` | Actual local package/type/current-definition readiness |
| `Hrr.Dlc.Activate` | Native activation, owned definition request and async class preparation |
| `Hrr.Dlc.Deactivate` | Existing cooperative preflight/request and its request ID |
| `Hrr.Dlc.Result <guid>` | Existing outcome, detail, count and returned blocker diagnostics |
| `Hrr.Dlc.Release <guid>` | Release a terminal receipt owned by that caller |
| `Hrr.Dlc.Connect 127.0.0.1:38601` | Normal ClientTravel with actual local readiness |

These commands emit DLC31 records to the native game log. The in-game console
may display only command echoes; read the log for outcomes and reasons.
Result retains the native summary and prints each returned blocker's kind,
reason, owner/world/referenced-object/property/dependency paths, definition source
and registration/epoch, and any supplied item/operation IDs. The returned list is
limited to 64 rows; traversal continues after that output limit. Each synchronous
inspection separately allows 16,384 traversal steps and depth 48. Result reports
encountered blocker count, truncation, inspected nodes/depth, traversal completion,
coverage completion and budget exhaustion. Blocker count describes encountered
closures, not an exhaustive reference census. Native child-inspection nodes are
reported separately. The console does not re-inspect or alter results.
Unknown-coverage entries may have no item ID. Truncation, incomplete traversal and
unknown coverage must never be interpreted as Safe.

The caller must recheck readiness after asynchronous activation/preparation.
Completion never automatically connects or authorizes work in an old world.
The existing definition lease retains epoch/provenance and owner/world fences.
Class preparation owns its streamable handle and admission token through native
completion and a later retirement tick, including after consumer world loss.
Its completed class pin belongs to that world/provider and is released on world
loss, provider change or a replacement preparation; it does not retain IO work.
PreLogin readiness only resolves the already-prepared class. Local cancellation
does not complete native IO.

For an authority caller, obtain the authored Slot manager with
`UHorizonInventorySlotBasedLibrary::GetInventoryManager(PlayerState)`, submit an
Add request for the canonical DLC ID, and require `Committed`. Then use that same
item and PlayerState's equipment manager through the public Equip operation.
An eligible client's `QueuedForAuthority` result is only transport submission;
verify the server result and coherent replication separately.

Use the original inventory/equipment controls for the rendered walkthrough.
Record real input, resulting identity/custody/quantity, optional actor and native
outcomes. Development handler calls or API-driven mutations are automation,
even when a window is rendered. A missing GUI capability leaves this proof open.

For a clean operator run, omit the consumer/network drivers, manual fixtures and
automation selectors. In particular, -HrrDlcConsumer runs public Add/Remove
after travel even without -HrrDlcAuto; it is not a passive operator recorder.
Use the original NewGame button (keyboard Tab/Return is supported), the gear
menu and its Slot/Grid page arrows.

After explicit activation and current-world readiness, open the original
**SlotBased Debug Menu**. It enumerates current registry IDs and includes
**DLC Weapon 01**. Click that control to add the original item to PlayerState
Slot, then click its inventory entry to equip it in LeftHand. This is the
pre-existing Debug Menu's built-in cheat-extension Add route, not a world pickup
or a console grant. The Base Blade can remain in its separate RightHand slot.
For a Base control, use the original Healing Potion control. Slot Add can create
separate one-item stacks; do not infer a merge from two button clicks. In Grid,
single click selects/previews while double click uses the potion.

Screenshots of entries, E markers, tooltips and weight footers prove rendered
state and input outcomes. They do not expose a committed OperationId or complete
custody/GAS state. Keep those stronger claims attached to the native transaction
tests or actual returned blocker fields, not inferred from UI previews.

Shutdown can refuse live items, equipment, GAS, pending work or unknown dependency
coverage. Keep the full result, retire only dependencies the caller owns through
their normal APIs, and explicitly retry. Never force an unload or clear Registry.
The supported original full scene can complete this cycle after public retirement
of its real DLC dependencies. The guard never performs that retirement. Retain
the request receipt until native completion, require Completed with engine-settled
state, and verify the actual Feature is stably Loaded (inactive). Provider query
withdrawal alone is not deactivation. Explicit activation and fresh readiness are
required before new DLC work. Base items remain usable while DLC is inactive.
This does not promise unregister, unload, unmount, uninstall or native DLL unload.

## Finite dependency coverage and owner extensions

The collector supports the original scene's exact `FGameplayAttribute` shape:
empty identity or an already-loaded supported attribute field with matching
AttributeSet/ASC owner and cached name. Stale, unresolved or inconsistent identity
remains UnknownCoverage. Other generic field paths remain unsupported. No content
is loaded by this inspection.

Exact `FGameplayTag`, `FGameplayTagContainer` and `FGameplayTagQuery` schemas contain
only names, primitive tokens and strings. Their reflected fields are validated
before treating them as primitive leaves; a changed schema or opaque native
referenced-object storage still refuses. Stable UObject/CDO values are reused
only within one synchronous inspection, after their actual values were scanned.
Transient definition-row copies are never memoized by address. Prepare and commit
retain the existing admission and fresh reinspection; no cross-frame snapshot is
authorized by this optimization. Caps are unchanged.

Native custom item actions default to unknown executable dependencies, including
Blueprint classes whose nearest native implementation is custom. A trusted native
owner may implement `CollectContentDependencyPaths` to declare its complete optional
content-asset closure (at most 64 valid paths). The method must be synchronous,
read-only and load-free, and include inherited native behavior. Reflected defaults
and authored parameters still traverse normally. Returning true with no paths is
appropriate only after auditing a pure native implementation that accesses no
optional content assets. Do not omit real assets or declare unrelated native
actor CDOs as proxies for compiled code/type references.

The Demo health admission action opts in only for its exact native class. It
reads the current native character/attribute/ASC and boolean parameters, and has
no optional asset dependency, retained output or content load. Subclasses do not
inherit this declaration. Arbitrary native/custom owners, bound delegates,
unsupported field paths and opaque structs still refuse; the actual native
DemoCharacter CDO's RootMotionSourceGroup remains an explicit refusal control.
There is no map/package whitelist or general CDO/worldless-object exemption.

For a new owner, review exact executable paths, asset references, reflected type
schemas and lifetime/admission responsibility first. Add positive dependency and
unknown/late-blocker controls before opting in. An incomplete owner declaration
is not a safe fallback. Preserve provider epoch, shared-world inspection, pending
native work and source-owned GAS. Cancellation only cancels local intent; it does
not assert native completion. Connected-client and server fixed-profile rules
below remain in force.

## Fixed session policy

The original `BP_Demo_GameMode` inherits the native Demo gate. Its profile is fixed
from server InitGame options, never selected by a client's readiness declaration.
No option means `BaseOnly`; explicit unknown/duplicate/empty profiles fail closed.

```text
/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Map/RPGDemo_Main?listen?HrrDlcSession=BaseOnly
/Game/_HorizonRPGDemo/_Gameplay/RPGDemo/Map/RPGDemo_Main?listen?HrrDlcSession=Dlc01Required
```

PreLogin preserves parent errors and rejects before Welcome. Required sessions
check current server-local content before accepting the client's `HrrDlcReady=1`.
BaseOnly refuses an active or transitioning original provider. Supported network
server activation requires the Required profile; client activation/deactivation
refuses while connected, connecting or scheduling travel. Disconnect and finish
travel before a client content transition. Server travel must explicitly carry
the desired profile; reconnect tests reuse the same server world.

Stable errors include `HRR_DLC_CLIENT_NOT_READY`,
`HRR_DLC_SERVER_CONTENT_NOT_READY`, `HRR_DLC_CLIENT_DECLARATION_INVALID`,
`HRR_DLC_SESSION_PROFILE_INVALID`, `HRR_DLC_AUTHORITY_CONTEXT_INVALID`,
`HRR_DLC_BASE_PROFILE_PROVIDER_ACTIVE` and
`HRR_DLC_BASE_PROFILE_PROVIDER_TRANSITION`.

Connect accepts bounded ASCII IPv4/DNS `host:port`, ports 1–65535, with no map path,
travel options, whitespace or IPv6 syntax. Readiness is a self-reported compatible
consumer declaration, not authenticated entitlement. Server-local definition,
authority and per-operation checks remain required. Raw Engine calls outside the
supported project controls are outside this gate's contract.

## Reproduce separate-process checks

Build/stage a Development Win64 consumer through the existing project build/cook
route. The dev driver is opt-in and absent from Shipping. Prepare Base/Full stage
manifests with absolute `nativeExe`, `nativeExeSha256`, `pak`, `pakSha256` fields.
Both content sets must use the same native build. Use PowerShell 7 on Windows:

```powershell
./Build/Script/Validation/Invoke-DlcConsumerNetwork.ps1 `
  -BaseManifest C:/DlcStages/Base/manifest.json `
  -FullManifest C:/DlcStages/Full/manifest.json `
  -OutputRoot C:/DlcResults/Matched-Legacy-01 `
  -Case Matched -Backend Legacy -Port 38601
```

Run each case in its own fresh pair: `Base`, `Matched`, `AbsentClient`, `Retry`,
`ServerUnavailable`, `Withdrawal`, `Reconnect`, for `Legacy` and `Iris`.
The runner binds the server to loopback, records PID/creation time and immutable
inputs, requires both native exit 0 and semantic PASS, and stops only its owned
processes on timeout. Reusing an output directory is refused. It uses the actual
original map as a listen server; the pre-existing local player is recorded as a
baseline. A null-RHI network invocation is not normal rendered-entry proof.

Iris uses the existing explicit module-load pattern plus `-UseIrisReplication=1`;
the driver verifies both the actual NetDriver mode and replication-system pointer.
The control files coordinate observations only. Admission/error, item/equipment
replication and client RPCs use actual UE transport. Per-admission and rejected-RPC
state files include every captured manager, item identity/quantity/custody,
equipment and source-aware GAS/attributes. The RPC comparison brackets the same
network dispatch, without a reset or unrelated later actor-tick comparison.

`Withdrawal` first preserves any real cooperative refusal and its unchanged state.
If the full scene refuses, it reuses DLC28's controlled provider-query revocation
in that fresh test process. It labels this as source unavailability, keeps native
GameFeatures active, and removes only its own query at the end. The replaced
production query is not restored; the isolated process exits. This lane proves
server operation refusal, not native deactivation/unmount. Never use this test
override as a production shutdown control.

## Snapshot retry and caller policy

Keep the original opaque bytes. Use the existing prepared-restore byte API and
report requirements/outcome without reconstructing partial data or saving a
failed decode. After compatible content becomes ready, explicitly prepare again
from those same bytes. An old cancelled/stale preparation remains unusable.

Use `UHorizonRPGDemoLibrary::SaveLogicalSnapshotAfterRestore` only after a committed
restore. Its rejection guard preserves the previous successful Demo save. The
project still owns autosave policy; the plugin cannot prevent arbitrary external
file writes. This wave changes neither holder manifest V1, logical snapshot V2,
other manager formats, nor their established compatibility scope.

For exact cold byte checks, reuse
`Build/Script/Validation/Invoke-DlcSnapshotCold.ps1` and the accepted DLC30 fixture.
Transient GAS handles are recreated from current correct sources, never persisted
or required to equal handles from an old process.
