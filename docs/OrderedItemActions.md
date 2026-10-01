# Ordered item actions

Wave X replaces item-row `UseActions` maps with an authored `ActionSequence` array.
Each element selects a stateless action class and exact typed `FInstancedStruct`
parameters. Array position is gameplay order; the same class can appear repeatedly.
The plugin owns one planning/execution path and the inventory owns consumption.

`HealingPotion01` is the composite consumer example:

1. `UHorizonRPGDemoHealthAdmissionAction` validates an initialized Demo character,
   finite positive health capacity, a living target, and missing health. Its typed
   parameters independently author the living/missing-health requirements. It
   rechecks mutable health during execution and creates no gameplay output.
2. Native `UHorizonGameItemUseAction_ApplyGAS` applies the existing healing effect.
   This final irreversible step runs with a prepared inventory quantity reservation.

Use the public `ExecuteConsumableItemOperation` with an operation ID, the actual
inventory-owned source instance, target context, and quantity. The operation
deducts quantity once after every action succeeds. Full-health admission returns
`Rejected` before healing, quantity mutation, or formal use publication. Callback
reentry cannot execute the in-flight request again; a terminal duplicate returns
its retained receipt. The bounded plugin receipt policy defines the replay window.

## Authored corpus

| Rows | New action intent |
| --- | --- |
| `HealingPotion01` | Project health admission, then its existing healing GE |
| `LifeEssense` | Its existing max-health GE |
| `Backpack_Small` | Its existing inventory-capacity GE |
| `Blade_DragonSword`, `Blade_BlackKnight`, `LongBow`, `Magic_StaffOfAncient` | Each existing valid ability grant and equipment GE in one native GAS step |
| `CatCoin`, `Arrow_Wooden_Fire`, `Arrow_Wooden_Ice` | Empty sequence; no configured use effect. CatCoin taxonomy is unchanged |
| QuickStart `DemoSword`, `LifeOfWater`; `DLC01_Weapon01` | Empty sequence replaces empty or `None` sample placeholder action payloads. These rows do not claim a configured gameplay effect |

The composite `DTC_GameItem` continues deriving rows from its unchanged parent
tables. All non-action row values are compared against the preserved old export,
including tags, price fragments, assets, stack limits, and display metadata.
An empty consumable sequence rejects with an explicit diagnostic and does not
deduct quantity; empty physical-only equipment sequences remain admissible.

## Content rebuild and verification

Wave X used a scoped one-time commandlet to rebuild nine table packages and four
Blueprint packages. It rejected package redirects, unexpected rows, linked
removed action pins, changed non-action data, changed surviving Blueprint
connections, and Blueprint compile errors. It reauthored only the explicit rows
above from the preserved valid GAS arrays. The removed magnitude field was
unused by native execution; extra-data arrays were empty.

The tool source and execution evidence are archived with the Wave X task
artifacts, outside the product. No legacy importer or its JSON dependencies
remain in the Demo. A separate fresh process compiled all four Blueprints
without explicit graph reconstruction or package saves and exported all nine
tables. The original non-action values, including exact localization namespace
and key identities, remain unchanged. The fresh export defines the new schema
baseline: saving the composite table can modify shared text histories in the
authoring process, so a post-save in-memory export is insufficient evidence.

The cook-map allowlist replaces the obsolete RPGDemo map path with the actual
`RPGDemo_Main` gameplay map and includes `L_QuickStart`, so package acceptance
covers the rebuilt Demo and QuickStart tables.

Run consumer cases through the repository's existing `RunValidation.ps1` lane:
`Project.HorizonRPGDemo.ItemAction.OrderedCompositePotion`. They load the actual
authored table and existing healing GE, verify typed serialization order, public
inventory use, once-only consumption/reentry, full-health rejection with no
events, full-stack finalization, and direct actor/library consumable rejection
before mutation. The dropped-source case uses public inventory drop admission
with the existing test-only native actor class resolver because the shipped
potion intentionally has no actor class. Root validation coordinates all Unreal,
AutomationTool, build, cook, and network execution serially.

Historical B5 corpus hashes and reports remain historical evidence. Wave X
creates a separate action-schema baseline; it does not rewrite old reports.
